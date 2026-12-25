#define THESTARS_LAYOUT_SOFT_COMPOSITE 1
#include "ShaderLayout.hlsli"

float3 SoftAcesFilmic(float3 x)
{
    x = max(x, 0.0f);
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return (x * (a * x + b)) / (x * (c * x + d) + e);
}

float SoftSrgbChannel(float c)
{
    c = max(c, 0.0f);
    if (c <= 0.0031308f)
    {
        return 12.92f * c;
    }
    return 1.055f * pow(c, 1.0f / 2.4f) - 0.055f;
}

float3 SoftApplySrgb(float3 color)
{
    return float3(
        SoftSrgbChannel(color.x),
        SoftSrgbChannel(color.y),
        SoftSrgbChannel(color.z));
}

float SoftPreviewFactor(float strength)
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
    const float3 starColor = StarHDRTexture.SampleLevel(linearSampler, uv, 0.0f);
    // Exposure already applied in star splat into StarHDRTexture; no extra *2 factor (source fix).
    const float3 bloom = BloomTexture.SampleLevel(linearSampler, uv, 0.0f) * BloomIntensity;

    float3 linearColor = (starColor + bloom)
        * SoftPreviewFactor(ExtinctionPreview) * SoftPreviewFactor(DimmingPreview);
    if (!all(isfinite(linearColor)))
    {
        linearColor = float3(0.0f, 0.0f, 0.0f);
    }
    linearColor = max(linearColor, 0.0f);

    if (EnableTonemapping == 1)
    {
        linearColor = SoftAcesFilmic(linearColor);
    }
    if (OutputSrgb == 1)
    {
        linearColor = SoftApplySrgb(linearColor);
    }

    return float4(linearColor, 0.0f);
}
