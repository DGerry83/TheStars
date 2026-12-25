#pragma once

#include "Application/Session/SessionState.h"
#include "TheStars/Core/ValidationReport.h"

namespace TheStars
{
class SessionStateValidator
{
public:
    static ValidationReport Validate(const SessionState& session);
};
} // namespace TheStars
