#pragma once

#include "AppConfig.h"

namespace TheStars
{
class Composition
{
public:
    AppConfig CreateConfig() const;
    int RunGenerator(bool smokeMode) const;
};
}
