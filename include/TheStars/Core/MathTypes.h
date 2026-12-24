#pragma once

#include <cmath>
#include <optional>

namespace TheStars
{
struct Vector3
{
    // Dimensionless Cartesian components; unit length for direction vectors.
    float X = 0.0F;
    float Y = 0.0F;
    float Z = 0.0F;

    Vector3() = default;
    constexpr Vector3(float x, float y, float z) noexcept : X(x), Y(y), Z(z) {}

    bool IsFinite() const noexcept
    {
        return std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z);
    }

    constexpr Vector3 operator-() const noexcept { return Vector3{-X, -Y, -Z}; }
    constexpr Vector3 operator+(const Vector3& other) const noexcept { return Vector3{X + other.X, Y + other.Y, Z + other.Z}; }
    constexpr Vector3 operator-(const Vector3& other) const noexcept { return Vector3{X - other.X, Y - other.Y, Z - other.Z}; }
    constexpr Vector3 operator*(float scalar) const noexcept { return Vector3{X * scalar, Y * scalar, Z * scalar}; }
    constexpr Vector3 operator/(float scalar) const noexcept { return Vector3{X / scalar, Y / scalar, Z / scalar}; }

    Vector3& operator+=(const Vector3& other) noexcept
    {
        X += other.X;
        Y += other.Y;
        Z += other.Z;
        return *this;
    }

    Vector3& operator-=(const Vector3& other) noexcept
    {
        X -= other.X;
        Y -= other.Y;
        Z -= other.Z;
        return *this;
    }

    Vector3& operator*=(float scalar) noexcept
    {
        X *= scalar;
        Y *= scalar;
        Z *= scalar;
        return *this;
    }

    Vector3& operator/=(float scalar) noexcept
    {
        X /= scalar;
        Y /= scalar;
        Z /= scalar;
        return *this;
    }

    constexpr float Dot(const Vector3& other) const noexcept { return X * other.X + Y * other.Y + Z * other.Z; }
    constexpr float LengthSquared() const noexcept { return Dot(*this); }

    float Length() const noexcept
    {
        return static_cast<float>(std::sqrt(
            static_cast<double>(X) * X + static_cast<double>(Y) * Y + static_cast<double>(Z) * Z));
    }

    std::optional<Vector3> Normalized() const noexcept
    {
        if (!IsFinite())
        {
            return std::nullopt;
        }

        const double length = std::sqrt(
            static_cast<double>(X) * X + static_cast<double>(Y) * Y + static_cast<double>(Z) * Z);
        if (!(length > 0.0) || !std::isfinite(length))
        {
            return std::nullopt;
        }

        return Vector3{
            static_cast<float>(static_cast<double>(X) / length),
            static_cast<float>(static_cast<double>(Y) / length),
            static_cast<float>(static_cast<double>(Z) / length)};
    }

    bool operator==(const Vector3&) const = default;
};

constexpr Vector3 operator*(float scalar, const Vector3& value) noexcept
{
    return value * scalar;
}

struct EulerDegrees
{
    // Degrees; X = rotationX (tilt), Y = rotationY (yaw), Z = rotationZ (roll).
    float X = 0.0F;
    float Y = 0.0F;
    float Z = 0.0F;

    EulerDegrees() = default;
    constexpr EulerDegrees(float x, float y, float z) noexcept : X(x), Y(y), Z(z) {}

    bool IsFinite() const noexcept
    {
        return std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z);
    }

    bool operator==(const EulerDegrees&) const = default;
};
}
