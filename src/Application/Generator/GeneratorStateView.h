#pragma once

#include "Application/Generator/GeneratorViewState.h"

namespace TheStars
{
class GeneratorPresenter;

class GeneratorStateView
{
public:
    GeneratorViewState Project(const GeneratorPresenter& presenter) const;
};
} // namespace TheStars
