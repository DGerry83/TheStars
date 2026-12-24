#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace TheStars
{
enum class ErrorCode : std::uint32_t
{
    InvalidInput = 1,
    InvalidField = 2,
    ValidationFailed = 3,
    UnsupportedVersion = 4,
    IoError = 5,
    FileReadFailed = 6,
    FileWriteFailed = 7,
    MalformedCatalog = 8,
    CsvEmpty = 9,
    InvalidSettings = 10,
    GenerationFailed = 11,
    RenderInitializationFailed = 12,
    DeviceRemoved = 13,
    ReadbackFailed = 14,
    EncodingFailed = 15,
    Cancelled = 16
};

struct Error
{
    ErrorCode Code = ErrorCode::InvalidInput;
    std::string Message;
    std::optional<std::filesystem::path> Path;
    std::optional<std::string> Field;
    std::optional<std::uint64_t> SourceLine;
    std::optional<std::int64_t> PlatformCode;

    Error() = default;
    Error(
        ErrorCode code,
        std::string message,
        std::optional<std::filesystem::path> path = std::nullopt,
        std::optional<std::string> field = std::nullopt,
        std::optional<std::uint64_t> sourceLine = std::nullopt,
        std::optional<std::int64_t> platformCode = std::nullopt);

    bool operator==(const Error&) const = default;
};
}
