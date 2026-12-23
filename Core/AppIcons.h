#pragma once

#include "Foundation.h"

namespace vmex::icons
{
    void CacheWsaIcon(std::uint32_t id, std::string_view encoded);
    [[nodiscard]] Status FileForProcess(std::uint32_t processId, const std::filesystem::path& cacheRoot, std::wstring& pngFile);

    [[nodiscard]] Status FileForImage(const std::filesystem::path& image, const std::filesystem::path& cacheRoot, std::wstring& pngFile);
}
