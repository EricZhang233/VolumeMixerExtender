#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <ncrypt.h>
#include <wincrypt.h>
#include <appmodel.h>
#include <tlhelp32.h>
#include <array>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <source_location>
#include "WsaAdb.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace vmex::wsa
{
    static constexpr unsigned Connect = 0x4e584e43, Auth = 0x48545541, Okay = 0x59414b4f;
    static constexpr unsigned Write = 0x45545257, OpenStream = 0x4e45504f;

    static void Require(bool valid, std::source_location where = std::source_location::current())
    {
        if (!valid) throw std::runtime_error("WSA transport unavailable at " + std::to_string(where.line()));
    }

    static bool WsaListener()
    {
        DWORD size = 0;
        GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
        std::vector<BYTE> bytes(size);
        if (!size || GetExtendedTcpTable(bytes.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0)) return false;
        auto table = reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(bytes.data());
        for (DWORD i = 0; i < table->dwNumEntries; ++i)
        {
            auto& row = table->table[i];
            if (row.dwLocalPort != htons(58526) || row.dwLocalAddr != htonl(INADDR_LOOPBACK)) continue;
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot == INVALID_HANDLE_VALUE) return false;
            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);
            bool found = false;
            for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
                if (entry.th32ProcessID == row.dwOwningPid)
                    found = !_wcsicmp(entry.szExeFile, L"WSA-Next.exe") || !_wcsicmp(entry.szExeFile, L"WsaClient.exe");
            CloseHandle(snapshot);
            return found;
        }
        return false;
    }

    static std::string Base64(const void* data, DWORD size)
    {
        DWORD count = 0;
        constexpr DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
        auto bytes = static_cast<const BYTE*>(data);
        Require(CryptBinaryToStringA(bytes, size, flags, nullptr, &count) != FALSE);
        std::string value(count, 0);
        Require(CryptBinaryToStringA(bytes, size, flags, value.data(), &count) != FALSE);
        value.resize(count);
        return value;
    }

    struct Identity
    {
        NCRYPT_PROV_HANDLE provider{};
        NCRYPT_KEY_HANDLE key{};
        ~Identity()
        {
            if (key) NCryptFreeObject(key);
            if (provider) NCryptFreeObject(provider);
        }

        std::string Sign(std::string& token)
        {
            Require(token.size() == 20);
            Require(!NCryptOpenStorageProvider(&provider, MS_KEY_STORAGE_PROVIDER, 0));
            constexpr auto name = L"EricSoft.VolumeMixerExtender.Wsa.2048";
            auto status = NCryptOpenKey(provider, &key, name, 0, NCRYPT_SILENT_FLAG);
            if (status == NTE_BAD_KEYSET)
            {
                Require(!NCryptCreatePersistedKey(provider, &key, NCRYPT_RSA_ALGORITHM, name, 0, 0));
                DWORD bits = 2048;
                Require(!NCryptSetProperty(key, NCRYPT_LENGTH_PROPERTY, reinterpret_cast<BYTE*>(&bits), sizeof(bits), 0));
                Require(!NCryptFinalizeKey(key, 0));
            }
            else Require(status == ERROR_SUCCESS);
            BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA1_ALGORITHM};
            std::string signature(256, 0);
            DWORD written{};
            Require(!NCryptSignHash(key, &padding, reinterpret_cast<BYTE*>(token.data()), 20,
                reinterpret_cast<BYTE*>(signature.data()), 256, &written, NCRYPT_PAD_PKCS1_FLAG));
            Require(written == 256);
            return signature;
        }

        std::string PublicKey()
        {
            struct Blob { BCRYPT_RSAKEY_BLOB header; BYTE exponent[3]; BYTE modulus[256]; } blob{};
            DWORD size{};
            Require(!NCryptExportKey(key, 0, BCRYPT_RSAPUBLIC_BLOB, nullptr,
                reinterpret_cast<BYTE*>(&blob), sizeof(blob), &size, 0));
            Require(blob.header.cbModulus == 256 && blob.header.cbPublicExp == 3 &&
                blob.exponent[0] == 1 && blob.exponent[1] == 0 && blob.exponent[2] == 1);
            struct AndroidKey
            {
                DWORD words = 64, inverse = 1;
                std::array<DWORD,64> modulus{}, squared{1};
                DWORD exponent = 65537;
            } adb;
            std::reverse_copy(std::begin(blob.modulus), std::end(blob.modulus), reinterpret_cast<BYTE*>(adb.modulus.data()));
            for (int i = 0; i < 5; ++i) adb.inverse *= 2u - adb.modulus[0] * adb.inverse;
            adb.inverse = 0u - adb.inverse;
            for (int bit = 0; bit < 4096; ++bit)
            {
                DWORD carry = 0;
                for (auto& word : adb.squared)
                {
                    DWORD high = word >> 31;
                    word = (word << 1) | carry;
                    carry = high;
                }
                if (!carry && std::lexicographical_compare(adb.squared.rbegin(), adb.squared.rend(),
                    adb.modulus.rbegin(), adb.modulus.rend())) continue;
                uint64_t borrow = 0;
                for (size_t i = 0; i < adb.words; ++i)
                {
                    uint64_t difference = uint64_t(adb.squared[i]) - adb.modulus[i] - borrow;
                    adb.squared[i] = DWORD(difference);
                    borrow = difference >> 63;
                }
            }
            return Base64(&adb, sizeof(adb)) + " VMEX@localhost" + char(0);
        }
    };

    Adb::~Adb()
    {
        if (connection != INVALID_SOCKET) closesocket(connection);
    }

    void Adb::Transfer(char* bytes, size_t size, bool writing)
    {
        while (size)
        {
            Require(!cancellation.stop_requested());
            int count = writing ? send(connection, bytes, int(size), 0) : recv(connection, bytes, int(size), 0);
            Require(count > 0);
            bytes += count;
            size -= count;
        }
    }

    void Adb::Send(unsigned command, unsigned local, unsigned peer, std::string_view data)
    {
        unsigned header[]{command, local, peer, unsigned(data.size()), 0, ~command};
        for (unsigned char byte : data) header[4] += byte;
        Transfer(reinterpret_cast<char*>(header), sizeof(header), true);
        Transfer(const_cast<char*>(data.data()), data.size(), true);
    }

    unsigned Adb::Receive()
    {
        unsigned header[6]{};
        Transfer(reinterpret_cast<char*>(header), sizeof(header), false);
        Require(header[5] == ~header[0] && header[3] <= 1048576);
        first = header[1];
        second = header[2];
        payload.resize(header[3]);
        Transfer(payload.data(), payload.size(), false);
        return header[0];
    }

    void Adb::Open(std::string command)
    {
        Send(OpenStream, 1, 0, "exec:" + command + char(0));
        Require(Receive() == Okay && second == 1);
        remote = first;
    }

    void Adb::Start(std::stop_token stop)
    {
        cancellation = stop;
        Require(WsaListener());
        connection = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        Require(connection != INVALID_SOCKET);
        DWORD timeout = 3000;
        for (int option : {SO_RCVTIMEO, SO_SNDTIMEO})
            Require(!setsockopt(connection, SOL_SOCKET, option, reinterpret_cast<char*>(&timeout), sizeof(timeout)));
        BOOL immediate = TRUE;
        setsockopt(connection, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char*>(&immediate), sizeof(immediate));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(58526);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        Require(!connect(connection, reinterpret_cast<sockaddr*>(&address), sizeof(address)));
        Send(Connect, 0x01000001, 1048576, std::string("host::") + char(0));
        unsigned reply = Receive();
        if (reply == Auth && first == 1)
        {
            Identity identity;
            Send(Auth, 2, 0, identity.Sign(payload));
            reply = Receive();
            if (reply == Auth && first == 1)
            {
                Send(Auth, 3, 0, identity.PublicKey());
                reply = Receive();
            }
        }
        Require(reply == Connect && second >= 4096);
        HMODULE module = reinterpret_cast<HMODULE>(&__ImageBase);
        auto resource = FindResourceW(module, MAKEINTRESOURCEW(207), RT_RCDATA);
        Require(resource != nullptr);
        auto dex = Base64(LockResource(LoadResource(module, resource)), SizeofResource(module, resource));
        std::string command = "case $(getprop ro.product.device) in wsa_x86_64|wsa_arm64) ;; *) exit 1;; esac; "
            "f=$(mktemp /data/local/tmp/vmex.XXXXXXXX) || exit 1; trap 'rm -f \"$f\"' EXIT; "
            "head -c " + std::to_string(dex.size()) + " | base64 -d > \"$f\" && chmod 400 \"$f\" && "
            "CLASSPATH=\"$f\" app_process /system/bin WsaAudio";
        Open(command);
        for (size_t offset = 0; offset < dex.size(); offset += 4096)
        {
            Send(Write, 1, remote, std::string_view(dex).substr(offset, 4096));
            Require(Receive() == Okay && first == remote && second == 1);
        }
        timeout = 0;
        Require(!setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char*>(&timeout), sizeof(timeout)));
    }

    std::string Adb::Read()
    {
        std::stop_callback interrupt(cancellation, [this] { shutdown(connection, SD_BOTH); });
        unsigned command;
        do
        {
            command = Receive();
            Require(first == remote && second == 1);
        } while (command == Okay);
        Require(command == Write);
        Send(Okay, 1, remote, {});
        return std::move(payload);
    }
}
