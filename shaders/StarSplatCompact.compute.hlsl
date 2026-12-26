#include "ShaderLayout.hlsli"

#define THESTARS_COMPACTION_GROUP_SIZE 256u

RWStructuredBuffer<uint> VisibilityFlags : register(u0);
RWStructuredBuffer<uint> LocalPrefixes : register(u1);
RWStructuredBuffer<uint> BlockTotals : register(u2);
RWStructuredBuffer<uint> VisibleIndices : register(u3);
RWByteAddressBuffer IndirectArgs : register(u4);

groupshared uint ScanValues[THESTARS_COMPACTION_GROUP_SIZE];
groupshared uint RunningBlockTotal;

float3 RotateCatalogDirection(float3 v, float3 rotationDegrees)
{
    float3 r = radians(rotationDegrees);

    const float cosX = cos(r.x);
    const float sinX = sin(r.x);
    const float3 v1 = float3(
        v.x,
        v.y * cosX - v.z * sinX,
        v.y * sinX + v.z * cosX);

    const float cosY = cos(r.y);
    const float sinY = sin(r.y);
    const float3 v2 = float3(
        v1.x * cosY + v1.z * sinY,
        v1.y,
        -v1.x * sinY + v1.z * cosY);

    const float cosZ = cos(r.z);
    const float sinZ = sin(r.z);
    return float3(
        v2.x * cosZ - v2.y * sinZ,
        v2.x * sinZ + v2.y * cosZ,
        v2.z);
}

float ComputeSigmaPixels()
{
    const float angularSigmaPx = AngularSigmaArcmin
        * (kStarSplatPi / kArcminPerRadian) * TargetSize.y
        / (2.0f * tan(VerticalFovRadians * 0.5f));
    float rawSigma = (StarSizeMode == kStarSizeModeAngular)
        ? angularSigmaPx
        : LegacyPixelSigma;
    if (!isfinite(rawSigma))
    {
        rawSigma = kMinSigmaPixels;
    }
    return clamp(rawSigma, kMinSigmaPixels, kMaxSigmaPixels);
}

bool IsStarVisible(uint index)
{
    if (!isfinite(VerticalFovRadians) || VerticalFovRadians <= 0.0f
        || !isfinite(AspectRatio) || AspectRatio <= 0.0f
        || !isfinite(TargetSize.x) || TargetSize.x <= 0.0f
        || !isfinite(TargetSize.y) || TargetSize.y <= 0.0f
        || !isfinite(Exposure))
    {
        return false;
    }

    const StarData star = StarCatalog[index];
    if (!all(isfinite(star.Direction)) || !isfinite(star.ApparentMagnitude) || !all(isfinite(star.Color)))
    {
        return false;
    }

    const float3 rotatedDirection = RotateCatalogDirection(star.Direction, CatalogRotationDegrees);
    if (!all(isfinite(rotatedDirection)))
    {
        return false;
    }

    const float viewX = dot(rotatedDirection, CameraRight);
    const float viewY = dot(rotatedDirection, CameraUp);
    const float viewZ = dot(rotatedDirection, CameraForward);
    if (!isfinite(viewX) || !isfinite(viewY) || !isfinite(viewZ) || viewZ <= kBehindCameraLimitZ)
    {
        return false;
    }

    const float tanHalfFovY = tan(VerticalFovRadians * 0.5f);
    if (!isfinite(tanHalfFovY) || tanHalfFovY <= 0.0f)
    {
        return false;
    }

    const float sigmaPx = ComputeSigmaPixels();
    const float halfExtentPx = kPsfFootprintSigmas * sigmaPx;

    const float ndcX = viewX / (viewZ * tanHalfFovY * AspectRatio);
    const float ndcY = viewY / (viewZ * tanHalfFovY);
    const float2 centerPx = float2(
        (ndcX * 0.5f + 0.5f) * TargetSize.x,
        (0.5f - ndcY * 0.5f) * TargetSize.y);
    if (!isfinite(centerPx.x) || !isfinite(centerPx.y)
        || centerPx.x < -halfExtentPx || centerPx.x > TargetSize.x + halfExtentPx
        || centerPx.y < -halfExtentPx || centerPx.y > TargetSize.y + halfExtentPx)
    {
        return false;
    }

    const float flux = pow(10.0f, -0.4f * star.ApparentMagnitude);
    const float3 colorFlux = star.Color * (flux * exp2(Exposure));
    return isfinite(flux) && all(isfinite(colorFlux));
}

uint ScanGroup(uint value, uint lane)
{
    ScanValues[lane] = value;
    GroupMemoryBarrierWithGroupSync();

    [unroll]
    for (uint offset = 1u; offset < THESTARS_COMPACTION_GROUP_SIZE; offset <<= 1u)
    {
        const uint addend = lane >= offset ? ScanValues[lane - offset] : 0u;
        GroupMemoryBarrierWithGroupSync();
        if (lane >= offset)
        {
            ScanValues[lane] += addend;
        }
        GroupMemoryBarrierWithGroupSync();
    }
    return ScanValues[lane];
}

[numthreads(THESTARS_COMPACTION_GROUP_SIZE, 1, 1)]
void Visibility(
    uint3 dispatchThreadID : SV_DispatchThreadID,
    uint3 groupThreadID : SV_GroupThreadID,
    uint3 groupID : SV_GroupID)
{
    const uint index = dispatchThreadID.x;
    const uint lane = groupThreadID.x;
    const uint visible = index < CatalogCount && IsStarVisible(index) ? 1u : 0u;
    if (index < CatalogCount)
    {
        VisibilityFlags[index] = visible;
    }

    const uint inclusivePrefix = ScanGroup(visible, lane);
    if (index < CatalogCount)
    {
        LocalPrefixes[index] = inclusivePrefix;
    }
    if (lane == THESTARS_COMPACTION_GROUP_SIZE - 1u)
    {
        BlockTotals[groupID.x] = inclusivePrefix;
    }
}

[numthreads(THESTARS_COMPACTION_GROUP_SIZE, 1, 1)]
void ScanBlocks(uint3 groupThreadID : SV_GroupThreadID)
{
    const uint lane = groupThreadID.x;
    const uint blockCount = (CatalogCount + THESTARS_COMPACTION_GROUP_SIZE - 1u) / THESTARS_COMPACTION_GROUP_SIZE;
    if (lane == 0u)
    {
        RunningBlockTotal = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    for (uint blockStart = 0u; blockStart < blockCount; blockStart += THESTARS_COMPACTION_GROUP_SIZE)
    {
        const uint blockIndex = blockStart + lane;
        const uint value = blockIndex < blockCount ? BlockTotals[blockIndex] : 0u;
        const uint inclusivePrefix = ScanGroup(value, lane);
        if (blockIndex < blockCount)
        {
            BlockTotals[blockIndex] = inclusivePrefix + RunningBlockTotal;
        }
        GroupMemoryBarrierWithGroupSync();
        if (lane == 0u)
        {
            RunningBlockTotal += ScanValues[THESTARS_COMPACTION_GROUP_SIZE - 1u];
        }
        GroupMemoryBarrierWithGroupSync();
    }

    if (lane == 0u)
    {
        IndirectArgs.Store4(0u, uint4(4u, RunningBlockTotal, 0u, 0u));
    }
}

[numthreads(THESTARS_COMPACTION_GROUP_SIZE, 1, 1)]
void Scatter(uint3 dispatchThreadID : SV_DispatchThreadID)
{
    const uint index = dispatchThreadID.x;
    if (index >= CatalogCount || VisibilityFlags[index] == 0u)
    {
        return;
    }

    const uint blockIndex = index / THESTARS_COMPACTION_GROUP_SIZE;
    const uint blockBase = blockIndex == 0u ? 0u : BlockTotals[blockIndex - 1u];
    const uint localExclusivePrefix = LocalPrefixes[index] - 1u;
    VisibleIndices[blockBase + localExclusivePrefix] = index;
}
