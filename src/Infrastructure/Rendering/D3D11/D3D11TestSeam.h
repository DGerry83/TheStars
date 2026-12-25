#pragma once

namespace TheStars
{
class D3D11Renderer;

namespace Testing
{
void SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult);
}
}
