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

#ifdef THESTARS_CLASSIC_COMPOSITE_LAYOUT

// ClassicCompositeConstants (PS b0, total size 48 bytes, three 16-byte registers; 9 variables):
//   offset 0:  float2 ScreenSize (8), float2 InvScreenSize (8) at 8
//   offset 16: float BloomThreshold (4, linear), float BloomIntensity (4, linear) at 20,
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

// PS-stage t0/b0/s0 are independent of VS-stage StarCatalog t0 and StarSplatConstants b0.
Texture2D<float3> StarHDRTexture : register(t0);
SamplerState linearSampler : register(s0);

#else

StructuredBuffer<StarData> StarCatalog : register(t0);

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
