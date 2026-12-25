#define THESTARS_LAYOUT_SOFT_UPSCALE 1
#include "ShaderLayout.hlsli"

float4 main(float4 position : SV_POSITION) : SV_Target
{
    // TexelSize carries 1/fullOutputDims for upscale; linear sampler performs bilinear upsample.
    const float2 uv = position.xy * TexelSize;
    const float3 color = InputTexture.SampleLevel(linearSampler, uv, 0.0f);
    if (!all(isfinite(color)))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    return float4(color, 1.0f);
}
