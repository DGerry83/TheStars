#include "Composition.h"

namespace TheStars
{
AppConfig Composition::CreateConfig() const
{
    return AppConfig{TheStars::ProductName, TheStars::Version};
}
}
