#include "CoordinateTransform.h"

#include <cmath>
#include <numbers>

namespace TheStars
{
Vector3 RotateDirection(const Vector3& direction, const EulerDegrees& rotationDegrees) noexcept
{
    constexpr double degToRad = std::numbers::pi_v<double> / 180.0;
    const float rx = static_cast<float>(static_cast<double>(rotationDegrees.X) * degToRad);
    const float ry = static_cast<float>(static_cast<double>(rotationDegrees.Y) * degToRad);
    const float rz = static_cast<float>(static_cast<double>(rotationDegrees.Z) * degToRad);

    const float cosX = std::cos(rx);
    const float sinX = std::sin(rx);
    const Vector3 v1{
        direction.X,
        direction.Y * cosX - direction.Z * sinX,
        direction.Y * sinX + direction.Z * cosX};

    const float cosY = std::cos(ry);
    const float sinY = std::sin(ry);
    const Vector3 v2{
        v1.X * cosY + v1.Z * sinY,
        v1.Y,
        -v1.X * sinY + v1.Z * cosY};

    const float cosZ = std::cos(rz);
    const float sinZ = std::sin(rz);
    return Vector3{
        v2.X * cosZ - v2.Y * sinZ,
        v2.X * sinZ + v2.Y * cosZ,
        v2.Z};
}
}
