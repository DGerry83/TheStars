#define THESTARS_CLASSIC_COMPOSITE_LAYOUT 1
#include "ShaderLayout.hlsli"

float3 AcesFilmic(float3 x)
{
    x = max(x, 0.0f);
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return (x * (a * x + b)) / (x * (c * x + d) + e);
}

float SrgbEncodeChannel(float c)
{
    c = max(c, 0.0f);
    if (c <= 0.0031308f)
    {
        return 12.92f * c;
    }
    return 1.055f * pow(c, 1.0f / 2.4f) - 0.055f;
}

float3 ApplySrgbOetf(float3 color)
{
    return float3(
        SrgbEncodeChannel(color.x),
        SrgbEncodeChannel(color.y),
        SrgbEncodeChannel(color.z));
}

float3 SampleBloom(
    Texture2D<float3> tex,
    SamplerState samp,
    float2 uv,
    float2 direction,
    float threshold)
{
    static const float kWeights[3] = {0.38774f, 0.24477f, 0.06136f};
    static const float kOffsets[3] = {0.0f, 1.3846153846f, 3.2307692308f};
    const float3 thresh3 = float3(threshold, threshold, threshold);

    const float3 centerTap = tex.SampleLevel(samp, uv, 0.0f);
    float3 color = max(centerTap - thresh3, 0.0f) * kWeights[0];

    [unroll]
    for (int i = 1; i < 3; ++i)
    {
        const float2 offset = direction * kOffsets[i] * InvScreenSize;
        const float3 positiveTap = tex.SampleLevel(samp, uv + offset, 0.0f);
        color += max(positiveTap - thresh3, 0.0f) * kWeights[i];
        const float3 negativeTap = tex.SampleLevel(samp, uv - offset, 0.0f);
        color += max(negativeTap - thresh3, 0.0f) * kWeights[i];
    }
    return color;
}

float PreviewFactor(float strength)
{
    if (strength > 0.0f)
    {
        return 1.0f / (1.0f + strength);
    }
    return 1.0f;
}

float4 main(float4 position : SV_POSITION) : SV_Target
{
    const float2 uv = position.xy * InvScreenSize;
    const float3 hdrColor = StarHDRTexture.SampleLevel(linearSampler, uv, 0.0f);
    const float3 bloomH = SampleBloom(StarHDRTexture, linearSampler, uv, float2(1.0f, 0.0f), BloomThreshold);
    const float3 bloomV = SampleBloom(StarHDRTexture, linearSampler, uv, float2(0.0f, 1.0f), BloomThreshold);
    const float3 bloom = (bloomH + bloomV) * 0.5f;

    float3 linearColor = hdrColor + bloom * BloomIntensity;
    linearColor = linearColor * PreviewFactor(ExtinctionPreview) * PreviewFactor(DimmingPreview);
    if (!all(isfinite(linearColor)))
    {
        linearColor = float3(0.0f, 0.0f, 0.0f);
    }
    linearColor = max(linearColor, 0.0f);

    if (EnableTonemapping == 1)
    {
        linearColor = AcesFilmic(linearColor);
    }
    if (OutputSrgb == 1)
    {
        linearColor = ApplySrgbOetf(linearColor);
    }

    return float4(linearColor, 0.0f);
}
