#pragma once

#include "TheStars/Core/Result.h"

#include <memory>

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace TheStars
{
class D3D11Renderer;
class IGpuTimerQueryBackend;
struct D3D11FaultContext;

namespace Testing
{
void SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult);
Result<std::unique_ptr<D3D11Renderer>> CreateWithFaultContextForTesting(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    D3D11FaultContext* faultContext,
    IGpuTimerQueryBackend* timerBackend);
void SetResourceFaultContextForTesting(D3D11Renderer* renderer, D3D11FaultContext* faultContext);
}
}
