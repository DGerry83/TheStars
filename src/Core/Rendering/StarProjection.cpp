#include "StarProjection.h"

#include <algorithm>
#include <cmath>

namespace TheStars
{
StarProjectionResult ProjectStar(
    const Vector3& rotatedDirection,
    const Camera& camera,
    const RenderSettings& settings,
    std::uint32_t targetWidth,
    std::uint32_t targetHeight) noexcept
{
    StarProjectionResult result{};
    const float width = static_cast<float>(targetWidth);
    const float height = static_cast<float>(targetHeight);

    if (targetWidth == 0 || targetHeight == 0
        || !camera.Right.IsFinite() || !camera.Up.IsFinite() || !camera.Forward.IsFinite()
        || !std::isfinite(camera.VerticalFovRadians) || camera.VerticalFovRadians <= 0.0F
        || !std::isfinite(settings.Exposure)
        || !rotatedDirection.IsFinite())
    {
        return result;
    }

    const float viewX = rotatedDirection.Dot(camera.Right);
    const float viewY = rotatedDirection.Dot(camera.Up);
    const float viewZ = rotatedDirection.Dot(camera.Forward);
    if (!std::isfinite(viewX) || !std::isfinite(viewY) || !std::isfinite(viewZ) || viewZ <= 0.001F)
    {
        return result;
    }

    const float tanHalfFovY = std::tan(camera.VerticalFovRadians * 0.5F);
    if (!std::isfinite(tanHalfFovY) || tanHalfFovY <= 0.0F)
    {
        return result;
    }

    const float aspect = width / height;
    if (!std::isfinite(aspect) || aspect <= 0.0F)
    {
        return result;
    }

    const float rawSigma = (settings.SizeMode == StarSizeMode::Angular)
        ? (settings.AngularSigma * (3.14159265F / 10800.0F) * height
            / (2.0F * tanHalfFovY))
        : settings.LegacyPixelSigma;
    const float sigma = std::isfinite(rawSigma)
        ? std::clamp(rawSigma, 0.5F, 100.0F)
        : 0.5F;
    const float halfExtentPx = 3.5F * sigma;

    const float ndcX = viewX / (viewZ * tanHalfFovY * aspect);
    const float ndcY = viewY / (viewZ * tanHalfFovY);
    const float centerX = (ndcX * 0.5F + 0.5F) * width;
    const float centerY = (0.5F - ndcY * 0.5F) * height;
    if (!std::isfinite(centerX) || !std::isfinite(centerY)
        || centerX < -halfExtentPx || centerX > width + halfExtentPx
        || centerY < -halfExtentPx || centerY > height + halfExtentPx)
    {
        return result;
    }

    result.IsVisible = true;
    result.CenterXPixels = centerX;
    result.CenterYPixels = centerY;
    result.SigmaPixels = sigma;
    return result;
}
}
