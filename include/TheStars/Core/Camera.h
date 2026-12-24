#pragma once

#include "MathTypes.h"

#include <cmath>
#include <numbers>

namespace TheStars
{
namespace Detail
{
inline Vector3 CrossProduct(const Vector3& a, const Vector3& b) noexcept
{
    return Vector3{
        a.Y * b.Z - a.Z * b.Y,
        a.Z * b.X - a.X * b.Z,
        a.X * b.Y - a.Y * b.X};
}
}

struct Camera
{
    // Orthonormal right-handed basis (Right cross Up = Forward) with vertical FOV in radians.
    Vector3 Right{1.0F, 0.0F, 0.0F};
    Vector3 Up{0.0F, 1.0F, 0.0F};
    Vector3 Forward{0.0F, 0.0F, 1.0F};
    float VerticalFovRadians = static_cast<float>(std::numbers::pi_v<double> / 3.0);

    bool IsFinite() const noexcept
    {
        return Right.IsFinite() && Up.IsFinite() && Forward.IsFinite()
            && std::isfinite(VerticalFovRadians);
    }

    bool IsOrthonormal(float tolerance = 1e-4F) const noexcept
    {
        if (!IsFinite())
        {
            return false;
        }

        if (std::fabs(Right.LengthSquared() - 1.0F) > tolerance
            || std::fabs(Up.LengthSquared() - 1.0F) > tolerance
            || std::fabs(Forward.LengthSquared() - 1.0F) > tolerance)
        {
            return false;
        }

        if (std::fabs(Right.Dot(Up)) > tolerance
            || std::fabs(Right.Dot(Forward)) > tolerance
            || std::fabs(Up.Dot(Forward)) > tolerance)
        {
            return false;
        }

        const Vector3 crossError = Detail::CrossProduct(Right, Up) - Forward;
        return crossError.LengthSquared() <= tolerance * tolerance;
    }

    bool operator==(const Camera&) const = default;
};

struct ViewportCameraState
{
    // Degrees; positive yaw turns from +Z toward +X around +Y, positive pitch tilts toward +Y.
    float YawDegrees = 0.0F;
    float PitchDegrees = 0.0F;
    float VerticalFovDegrees = 60.0F;

    bool IsFinite() const noexcept
    {
        return std::isfinite(YawDegrees) && std::isfinite(PitchDegrees)
            && std::isfinite(VerticalFovDegrees);
    }

    // Converts orientation and vertical FOV without clamping or camera translation.
    Camera ToCamera() const noexcept
    {
        constexpr double degreesToRadians = std::numbers::pi_v<double> / 180.0;
        const double yaw = static_cast<double>(YawDegrees) * degreesToRadians;
        const double pitch = static_cast<double>(PitchDegrees) * degreesToRadians;
        const float sinYaw = static_cast<float>(std::sin(yaw));
        const float cosYaw = static_cast<float>(std::cos(yaw));
        const float sinPitch = static_cast<float>(std::sin(pitch));
        const float cosPitch = static_cast<float>(std::cos(pitch));

        Camera camera{};
        camera.Right = Vector3{cosYaw, 0.0F, -sinYaw};
        camera.Forward = Vector3{sinYaw * cosPitch, sinPitch, cosYaw * cosPitch};
        camera.Up = Detail::CrossProduct(camera.Forward, camera.Right);
        camera.VerticalFovRadians = static_cast<float>(
            static_cast<double>(VerticalFovDegrees) * degreesToRadians);
        return camera;
    }

    bool operator==(const ViewportCameraState&) const = default;
};
}
