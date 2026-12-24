#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
Error::Error(
    ErrorCode code,
    std::string message,
    std::optional<std::filesystem::path> path,
    std::optional<std::string> field,
    std::optional<std::uint64_t> sourceLine,
    std::optional<std::int64_t> platformCode)
    : Code(code),
      Message(std::move(message)),
      Path(std::move(path)),
      Field(std::move(field)),
      SourceLine(sourceLine),
      PlatformCode(platformCode)
{
}
}
