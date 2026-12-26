#ifndef THESTARS_SHADER_LAYOUT_HLSLI
#define THESTARS_SHADER_LAYOUT_HLSLI

// StarData (StructuredBuffer stride = 48 bytes, 4-byte scalar packing):
//   0: SourceId (uint32 low 32 bits of SourceRecordId.Value; CPU-side origin tag not uploaded)
//   4: DistancePc (0.0 when C++ DistancePc is std::nullopt)
//   8: SpectralType (uint32: 0..7 spectral classes, 255 unknown)
//  12: Flags (uint32; bit 0 = Hero)
//  16: Direction.xyz (float3)
//  28: ApparentMagnitude (float)
//  32: Color.xyz (linear RGB float3)
//  44: TemperatureK (float)
struct StarData
{
    uint SourceId;
    float DistancePc;
    uint SpectralType;
    uint Flags;
    float3 Direction;
    float ApparentMagnitude;
    float3 Color;
    float TemperatureK;
};

static const float kStarSplatPi = 3.14159265f;
static const float kArcminPerRadian = 10800.0f;
static const float kMinSigmaPixels = 0.5f;
static const float kMaxSigmaPixels = 100.0f;
static const float kPsfFootprintSigmas = 3.5f;
static const float kBehindCameraLimitZ = 0.001f;
static const int kStarSizeModeAngular = 0;
static const int kStarSizeModeLegacy = 1;

#if defined(THESTARS_CLASSIC_COMPOSITE_LAYOUT) || defined(THESTARS_LAYOUT_SOFT_COMPOSITE)

// ClassicCompositeConstants (PS b0, total size 48 bytes, three 16-byte registers; 9 variables):
// Shared by ClassicComposite and SoftComposite (SoftComposite leaves BloomThreshold/ScreenSize unread).
//   offset 0:  float2 ScreenSize (8), float2 InvScreenSize (8) at 8
//   offset 16: float BloomThreshold (4), float BloomIntensity (4) at 20,
//              float ExtinctionPreview (4, strength), float DimmingPreview (4, strength) at 28
//   offset 32: int EnableTonemapping (4, 0=Off 1=ACES), int OutputSrgb (4, 0=Linear 1=Srgb) at 36,
//              float2 ReservedPad (8) at 40
// Exposure is already baked into StarHDRTexture by StarSplat; composite never multiplies Exposure again.
cbuffer ClassicCompositeConstants : register(b0)
{
    float2 ScreenSize : packoffset(c0.x);
    float2 InvScreenSize : packoffset(c0.z);
    float BloomThreshold : packoffset(c1.x);
    float BloomIntensity : packoffset(c1.y);
    float ExtinctionPreview : packoffset(c1.z);
    float DimmingPreview : packoffset(c1.w);
    int EnableTonemapping : packoffset(c2.x);
    int OutputSrgb : packoffset(c2.y);
    float2 ReservedPad : packoffset(c2.z);
};

Texture2D<float3> StarHDRTexture : register(t0);
SamplerState linearSampler : register(s0);
#ifdef THESTARS_LAYOUT_SOFT_COMPOSITE
// Half-resolution blurred bloom (SoftTempTarget) sampled directly with the same linear sampler and UV (Upscale folded).
Texture2D<float3> BloomTexture : register(t1);
#endif

#elif defined(THESTARS_LAYOUT_SOFT_PREFILTER)

// SoftPrefilterConstants (PS b0, total size 48 bytes, three 16-byte registers; 7 variables):
//   offset 0:  float2 SourceSize (8), float2 InvSourceSize (8) at 8
//   offset 16: float BloomThreshold (4, linear), float BloomKnee (4, fixed 0.65) at 20,
//              float2 OutputSize (8, half-res dims) at 24
//   offset 32: float2 InvOutputSize (8, 1/half-res dims), float2 ReservedPad (8) at 40
cbuffer SoftPrefilterConstants : register(b0)
{
    float2 SourceSize : packoffset(c0.x);
    float2 InvSourceSize : packoffset(c0.z);
    float BloomThreshold : packoffset(c1.x);
    float BloomKnee : packoffset(c1.y);
    float2 OutputSize : packoffset(c1.z);
    float2 InvOutputSize : packoffset(c2.x);
    float2 ReservedPad : packoffset(c2.z);
};

Texture2D<float3> StarHDRTexture : register(t0);
SamplerState linearSampler : register(s0);

#elif defined(THESTARS_LAYOUT_SOFT_BLUR)

// SoftBlurConstants (PS b0, total size 16 bytes, one 16-byte register; 3 variables):
//   offset 0: float2 TexelSize (8; 1/halfDims for BlurX/BlurY)
//   offset 8: float BloomSpread (4, (intensity/2)*0.65 for blur), float Pad (4) at 12
cbuffer SoftBlurConstants : register(b0)
{
    float2 TexelSize : packoffset(c0.x);
    float BloomSpread : packoffset(c0.z);
    float Pad : packoffset(c0.w);
};

Texture2D<float3> InputTexture : register(t0);
SamplerState linearSampler : register(s0);

#else

StructuredBuffer<StarData> StarCatalog : register(t0);
StructuredBuffer<uint> VisibleStarIndices : register(t1);

// StarSplatConstants (register b0, total size 96 bytes, six 16-byte registers; 12 variables):
// Explicit packoffset prevents HLSL scalar gap backfilling into float3 tails.
cbuffer StarSplatConstants : register(b0)
{
    float3 CameraRight : packoffset(c0.x);
    float3 CameraUp : packoffset(c1.x);
    float3 CameraForward : packoffset(c2.x);
    float VerticalFovRadians : packoffset(c3.x);
    float AspectRatio : packoffset(c3.y);
    float2 TargetSize : packoffset(c3.z);
    float Exposure : packoffset(c4.x);
    int StarSizeMode : packoffset(c4.y);
    float AngularSigmaArcmin : packoffset(c4.z);
    float LegacyPixelSigma : packoffset(c4.w);
    float3 CatalogRotationDegrees : packoffset(c5.x);
    uint CatalogCount : packoffset(c5.w);
};

struct StarSplatVarying
{
    float4 Position : SV_POSITION;
    nointerpolation float3 ColorFlux : TEXCOORD0;
    nointerpolation float2 StarCenterPx : TEXCOORD1;
    nointerpolation float SigmaPx : TEXCOORD2;
};

#endif

#endif
