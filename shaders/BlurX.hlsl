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

    // Paired bilinear sampling of taps (1,2), (3,4), ..., (13,14): 1 center + 14 pair + 2 unpaired = 17 fetches/pixel (was 31).
    [unroll]
    for (int p = 0; p < 7; ++p)
    {
        const int iA = 2 * p + 1;
        const int iB = iA + 1;
        const float wA = kWeights[iA];
        const float wB = kWeights[iB];
        const float combinedWeight = wA + wB;
        const float combinedOffset = (kOffsets[iA] * wA + kOffsets[iB] * wB) / combinedWeight;
        const float2 offset = float2(combinedOffset * TexelSize.x * BloomSpread, 0.0f);
        color += InputTexture.SampleLevel(linearSampler, uv + offset, 0.0f) * combinedWeight;
        color += InputTexture.SampleLevel(linearSampler, uv - offset, 0.0f) * combinedWeight;
    }

    const float2 offset15 = float2(kOffsets[15] * TexelSize.x * BloomSpread, 0.0f);
    color += InputTexture.SampleLevel(linearSampler, uv + offset15, 0.0f) * kWeights[15];
    color += InputTexture.SampleLevel(linearSampler, uv - offset15, 0.0f) * kWeights[15];

    if (!all(isfinite(color)))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    return float4(color, 1.0f);
}
