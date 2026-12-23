#pragma once

#include <cstdint>
#include <string>
#include <stop_token>

namespace vmex::wsa
{
    class Adb final
    {
    public:
        Adb() = default;
        Adb(const Adb&) = delete;
        Adb& operator=(const Adb&) = delete;
        ~Adb();
        void Start(std::stop_token stop);
        std::string Read();

    private:
        void Send(unsigned command, unsigned first, unsigned second, std::string_view data);
        unsigned Receive();
        void Open(std::string command);
        void Transfer(char* bytes, size_t size, bool writing);
        std::stop_token cancellation;
        uintptr_t connection = ~uintptr_t{};
        unsigned remote = 0;
        unsigned first = 0;
        unsigned second = 0;
        std::string payload;
    };
}
