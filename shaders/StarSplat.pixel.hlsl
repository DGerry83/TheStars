#include "ShaderLayout.hlsli"

float4 main(StarSplatVarying input) : SV_Target
{
    const float2 deltaPx = input.Position.xy - input.StarCenterPx;
    const float sigmaSq = input.SigmaPx * input.SigmaPx;
    const float distSq = dot(deltaPx, deltaPx);
    const float psf = exp(-0.5f * distSq / sigmaSq) / (2.0f * kStarSplatPi * sigmaSq);

    const float3 contribution = input.ColorFlux * psf;
    if (!all(isfinite(contribution)))
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    return float4(contribution, 0.0f);
}
