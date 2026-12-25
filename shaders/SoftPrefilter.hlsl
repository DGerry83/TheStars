#define THESTARS_LAYOUT_SOFT_PREFILTER 1
#include "ShaderLayout.hlsli"

float3 ApplyBloomThreshold(float3 color, float threshold, float knee)
{
    if (knee <= 0.0f)
    {
        return pow(max(color - threshold, 0.0f), 0.65f);
    }

    const float3 t = saturate((color - (threshold - knee)) / (2.0f * knee));
    const float3 raw = (color - threshold) * t * t;
    return pow(max(raw, 0.0f), 0.65f);
}

float4 main(float4 position : SV_POSITION) : SV_Target
{
    // Exact texel-center UV in half-res output mapped onto full-res source (matches linear sampling footprint).
    const float2 uv = position.xy * InvOutputSize;
    const float2 texel = InvSourceSize;

    float3 c = StarHDRTexture.SampleLevel(linearSampler, uv, 0.0f) * 4.0f;
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(-texel.x, 0.0f), 0.0f) * 2.0f;
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(texel.x, 0.0f), 0.0f) * 2.0f;
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(0.0f, -texel.y), 0.0f) * 2.0f;
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(0.0f, texel.y), 0.0f) * 2.0f;
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(-texel.x, -texel.y), 0.0f);
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(texel.x, -texel.y), 0.0f);
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(-texel.x, texel.y), 0.0f);
    c += StarHDRTexture.SampleLevel(linearSampler, uv + float2(texel.x, texel.y), 0.0f);
    c = c / 16.0f;

    const float3 thresholded = ApplyBloomThreshold(c, BloomThreshold, BloomKnee);
    if (!all(isfinite(thresholded)))
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    return float4(thresholded, 1.0f);
}
