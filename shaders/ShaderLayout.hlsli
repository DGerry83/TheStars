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

StructuredBuffer<StarData> StarCatalog : register(t0);

// StarSplatConstants (register b0, total size 96 bytes, six 16-byte registers; 12 variables):
// Explicit packoffset prevents HLSL scalar gap backfilling into float3 tails.
//   offset 0:  float3 CameraRight (12)
//   offset 16: float3 CameraUp (12)
//   offset 32: float3 CameraForward (12)
//   offset 48: float VerticalFovRadians (4), float AspectRatio (4) at 52, float2 TargetSize (8) at 56
//   offset 64: float Exposure (4, EV stops), int StarSizeMode (4, 0=Angular, 1=Legacy) at 68,
//              float AngularSigmaArcmin (4) at 72, float LegacyPixelSigma (4) at 76
//   offset 80: float3 CatalogRotationDegrees (12; X tilt then Y yaw then Z roll), uint CatalogCount (4) at 92
// C21 C++ mirror must use matching field order/types and static_assert sizeof == 96 and offsetof values.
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

static const float kStarSplatPi = 3.14159265f;
static const float kArcminPerRadian = 10800.0f;
static const float kMinSigmaPixels = 0.5f;
static const float kMaxSigmaPixels = 100.0f;
static const float kPsfFootprintSigmas = 3.5f;
static const float kBehindCameraLimitZ = 0.001f;
static const int kStarSizeModeAngular = 0;
static const int kStarSizeModeLegacy = 1;

struct StarSplatVarying
{
    float4 Position : SV_POSITION;
    nointerpolation float3 ColorFlux : TEXCOORD0;
    nointerpolation float2 StarCenterPx : TEXCOORD1;
    nointerpolation float SigmaPx : TEXCOORD2;
};

#endif
