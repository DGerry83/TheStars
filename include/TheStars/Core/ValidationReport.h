#pragma once

#include "Error.h"

#include <cstddef>
#include <string>
#include <vector>

namespace TheStars
{
struct ValidationReport
{
    std::string Source;
    std::vector<Error> Errors;
    std::vector<Error> Warnings;
    std::size_t AcceptedCount = 0;
    std::size_t RejectedCount = 0;

    bool HasErrors() const noexcept { return !Errors.empty(); }
    bool IsValid() const noexcept { return !HasErrors(); }
    std::size_t ErrorCount() const noexcept { return Errors.size(); }
    std::size_t WarningCount() const noexcept { return Warnings.size(); }

    void AddError(const Error& error) { Errors.push_back(error); }
    void AddWarning(const Error& warning) { Warnings.push_back(warning); }

    bool operator==(const ValidationReport&) const = default;
};
}
