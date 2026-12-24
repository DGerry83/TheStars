#pragma once

#include <string_view>

namespace TheStars
{
inline constexpr std::string_view ProductName = "TheStars Generator";
inline constexpr std::string_view Version = "0.1.0";

struct AppConfig
{
    std::string_view ProductName;
    std::string_view Version;
};
}
