#include "ShaderLayout.hlsli"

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

StarSplatVarying CulledVertexOutput()
{
    StarSplatVarying output;
    output.Position = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.ColorFlux = float3(0.0f, 0.0f, 0.0f);
    output.StarCenterPx = float2(0.0f, 0.0f);
    output.SigmaPx = kMinSigmaPixels;
    return output;
}

StarSplatVarying main(uint vertexID : SV_VertexID, uint instanceID : SV_InstanceID)
{
    if (instanceID >= CatalogCount || vertexID >= 6u)
    {
        return CulledVertexOutput();
    }
    if (!isfinite(VerticalFovRadians) || VerticalFovRadians <= 0.0f
        || !isfinite(AspectRatio) || AspectRatio <= 0.0f
        || !isfinite(TargetSize.x) || TargetSize.x <= 0.0f
        || !isfinite(TargetSize.y) || TargetSize.y <= 0.0f
        || !isfinite(Exposure))
    {
        return CulledVertexOutput();
    }

    const StarData star = StarCatalog[instanceID];
    if (!all(isfinite(star.Direction)) || !isfinite(star.ApparentMagnitude) || !all(isfinite(star.Color)))
    {
        return CulledVertexOutput();
    }

    const float3 rotatedDirection = RotateCatalogDirection(star.Direction, CatalogRotationDegrees);
    if (!all(isfinite(rotatedDirection)))
    {
        return CulledVertexOutput();
    }

    const float viewX = dot(rotatedDirection, CameraRight);
    const float viewY = dot(rotatedDirection, CameraUp);
    const float viewZ = dot(rotatedDirection, CameraForward);
    if (!isfinite(viewX) || !isfinite(viewY) || !isfinite(viewZ) || viewZ <= kBehindCameraLimitZ)
    {
        return CulledVertexOutput();
    }

    const float tanHalfFovY = tan(VerticalFovRadians * 0.5f);
    if (!isfinite(tanHalfFovY) || tanHalfFovY <= 0.0f)
    {
        return CulledVertexOutput();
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
        return CulledVertexOutput();
    }

    const float flux = pow(10.0f, -0.4f * star.ApparentMagnitude);
    const float3 colorFlux = star.Color * (flux * exp2(Exposure));
    if (!isfinite(flux) || !all(isfinite(colorFlux)))
    {
        return CulledVertexOutput();
    }

    // Corner table by vertexID 0..5: (0,0),(1,0),(0,1),(0,1),(1,0),(1,1) in UV, mapped to [-1,1]^2.
    const float u = (vertexID == 1u || vertexID == 4u || vertexID == 5u) ? 1.0f : 0.0f;
    const float v = (vertexID == 2u || vertexID == 3u || vertexID == 5u) ? 1.0f : 0.0f;
    const float2 signedCorner = float2(u, v) * 2.0f - 1.0f;
    const float2 posPx = centerPx + signedCorner * halfExtentPx;

    StarSplatVarying output;
    output.Position = float4(
        posPx.x / TargetSize.x * 2.0f - 1.0f,
        1.0f - posPx.y / TargetSize.y * 2.0f,
        0.0f,
        1.0f);
    output.ColorFlux = colorFlux;
    output.StarCenterPx = centerPx;
    output.SigmaPx = sigmaPx;
    return output;
}
