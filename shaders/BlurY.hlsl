#define THESTARS_LAYOUT_SOFT_BLUR 1
#include "ShaderLayout.hlsli"

float4 main(float4 position : SV_POSITION) : SV_Target
{
    static const float kWeights[16] = {
        0.096710f, 0.086785f, 0.076024f, 0.064413f,
        0.052413f, 0.040721f, 0.030050f, 0.020955f,
        0.013736f, 0.008418f, 0.004802f, 0.002549f,
        0.001275f, 0.000624f, 0.000323f, 0.000200f};
    static const float kOffsets[16] = {
        0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f,
        8.0f, 9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f};

    const float2 uv = position.xy * TexelSize;
    float3 color = InputTexture.SampleLevel(linearSampler, uv, 0.0f) * kWeights[0];

    [unroll]
    for (int i = 1; i < 16; ++i)
    {
        const float2 offset = float2(0.0f, kOffsets[i] * TexelSize.y * BloomSpread);
        color += InputTexture.SampleLevel(linearSampler, uv + offset, 0.0f) * kWeights[i];
        color += InputTexture.SampleLevel(linearSampler, uv - offset, 0.0f) * kWeights[i];
    }

    if (!all(isfinite(color)))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    return float4(color, 1.0f);
}
