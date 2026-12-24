#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/ValidationReport.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace
{
using namespace TheStars;

static_assert(std::is_same_v<std::underlying_type_t<ErrorCode>, std::uint32_t>);
static_assert(static_cast<std::uint32_t>(ErrorCode::InvalidInput) == 1);
static_assert(static_cast<std::uint32_t>(ErrorCode::InvalidField) == 2);
static_assert(static_cast<std::uint32_t>(ErrorCode::ValidationFailed) == 3);
static_assert(static_cast<std::uint32_t>(ErrorCode::UnsupportedVersion) == 4);
static_assert(static_cast<std::uint32_t>(ErrorCode::IoError) == 5);
static_assert(static_cast<std::uint32_t>(ErrorCode::FileReadFailed) == 6);
static_assert(static_cast<std::uint32_t>(ErrorCode::FileWriteFailed) == 7);
static_assert(static_cast<std::uint32_t>(ErrorCode::MalformedCatalog) == 8);
static_assert(static_cast<std::uint32_t>(ErrorCode::CsvEmpty) == 9);
static_assert(static_cast<std::uint32_t>(ErrorCode::InvalidSettings) == 10);
static_assert(static_cast<std::uint32_t>(ErrorCode::GenerationFailed) == 11);
static_assert(static_cast<std::uint32_t>(ErrorCode::RenderInitializationFailed) == 12);
static_assert(static_cast<std::uint32_t>(ErrorCode::DeviceRemoved) == 13);
static_assert(static_cast<std::uint32_t>(ErrorCode::ReadbackFailed) == 14);
static_assert(static_cast<std::uint32_t>(ErrorCode::EncodingFailed) == 15);
static_assert(static_cast<std::uint32_t>(ErrorCode::Cancelled) == 16);
static_assert(!std::is_same_v<Result<None>, Result<int>>);

int Failures = 0;

void Check(bool condition, const char* label)
{
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

bool Near(float a, float b, float tolerance = 1e-5F)
{
    return std::fabs(a - b) <= tolerance;
}

Result<int> ParsePositive(int value)
{
    if (value <= 0)
    {
        return Result<int>::Failure(
            Error{ErrorCode::InvalidInput, "value must be positive", std::nullopt, "value", 7, -2147024809});
    }
    return Result<int>::Success(value);
}

Result<int> ScaleChecked(int value)
{
    auto parsed = ParsePositive(value);
    if (!parsed.HasValue())
    {
        return Result<int>::Failure(parsed.Error());
    }
    return Result<int>::Success(parsed.Value() * 2);
}

Result<None> ValidatePositiveNonThrowing(int value)
{
    if (value <= 0)
    {
        return Result<None>::Failure(Error{ErrorCode::InvalidInput, "expected positive"});
    }
    return Result<None>::Success();
}
}

int main()
{
    using namespace TheStars;

    const Error fullError{
        ErrorCode::InvalidField,
        "magnitude out of range",
        std::filesystem::path{"assets/catalogs/RealSky.bin"},
        std::string{"maxMagnitude"},
        std::uint64_t{42},
        std::int64_t{-2147024891}};
    Check(fullError.Code == ErrorCode::InvalidField, "Error code field");
    Check(fullError.Message == "magnitude out of range", "Error message field");
    Check(fullError.Path == std::filesystem::path{"assets/catalogs/RealSky.bin"}, "Error path field");
    Check(fullError.Field == std::optional<std::string>{"maxMagnitude"}, "Error field field");
    Check(fullError.SourceLine == std::optional<std::uint64_t>{42}, "Error source line field");
    Check(fullError.PlatformCode == std::optional<std::int64_t>{-2147024891}, "Error platform code field");
    const Error defaultError{};
    Check(defaultError.Message.empty() && !defaultError.Path.has_value() && !defaultError.Field.has_value(), "Default Error optional context");
    Check(defaultError != fullError, "Error inequality");

    auto intSuccess = Result<int>::Success(42);
    Check(intSuccess.HasValue() && !intSuccess.HasError() && static_cast<bool>(intSuccess), "Result success state");
    Check(intSuccess.Value() == 42, "Result success value");
    intSuccess.Value() = 43;
    Check(intSuccess.Value() == 43, "Result mutable value accessor");
    const int movedValue = std::move(intSuccess).Value();
    Check(movedValue == 43, "Result rvalue value accessor");

    const std::string textValue = "star";
    auto stringCopy = Result<std::string>::Success(textValue);
    auto stringMove = Result<std::string>::Success(std::string{"sky"});
    Check(stringCopy.Value() == "star" && stringMove.Value() == "sky", "Result string success overloads");

    auto intFailure = Result<int>::Failure(fullError);
    Check(intFailure.HasError() && !intFailure.HasValue() && !static_cast<bool>(intFailure), "Result failure state");
    Check(intFailure.Error() == fullError, "Result failure error payload");
    Check(intFailure.Error().SourceLine == 42 && intFailure.Error().PlatformCode == -2147024891, "Result error context preserved");

    auto scaledOk = ScaleChecked(21);
    auto scaledBad = ScaleChecked(0);
    Check(scaledOk.HasValue() && scaledOk.Value() == 42, "Result chain success");
    Check(scaledBad.HasError() && scaledBad.Error().Code == ErrorCode::InvalidInput, "Result chain propagates error code");
    Check(scaledBad.Error().Field == std::optional<std::string>{"value"} && scaledBad.Error().SourceLine == 7, "Result chain propagates field and line");

    Result<None> noneDefault;
    Check(noneDefault.HasValue() && noneDefault.Value() == None{}, "Result<None> default success");
    auto noneSuccess = ValidatePositiveNonThrowing(5);
    auto noneFailure = ValidatePositiveNonThrowing(0);
    Check(noneSuccess.HasValue() && static_cast<bool>(noneSuccess), "Result<None> factory success");
    Check(noneFailure.HasError() && noneFailure.Error().Code == ErrorCode::InvalidInput, "Result<None> failure");

    const Vector3 zero{};
    const Vector3 a{1.0F, 2.0F, 3.0F};
    const Vector3 b{4.0F, 5.0F, 6.0F};
    Check(zero == Vector3{0.0F, 0.0F, 0.0F}, "Vector3 default components");
    Check(a + b == Vector3{5.0F, 7.0F, 9.0F}, "Vector3 addition");
    Check(b - a == Vector3{3.0F, 3.0F, 3.0F}, "Vector3 subtraction");
    Check(-a == Vector3{-1.0F, -2.0F, -3.0F}, "Vector3 unary negation");
    Check(a * 2.0F == Vector3{2.0F, 4.0F, 6.0F} && 2.0F * a == a * 2.0F, "Vector3 scalar multiplication");
    Check(b / 2.0F == Vector3{2.0F, 2.5F, 3.0F}, "Vector3 scalar division");
    Vector3 compound{1.0F, 2.0F, 3.0F};
    compound += Vector3{1.0F, 1.0F, 1.0F};
    compound -= Vector3{2.0F, 0.0F, 1.0F};
    compound *= 3.0F;
    compound /= 2.0F;
    Check(Near(compound.X, 0.0F) && Near(compound.Y, 4.5F) && Near(compound.Z, 4.5F), "Vector3 compound operators");
    Check(a.Dot(b) == 32.0F && Vector3{3.0F, 0.0F, 4.0F}.LengthSquared() == 25.0F, "Vector3 dot and length squared");
    Check(Near(Vector3{3.0F, 0.0F, 4.0F}.Length(), 5.0F) && Near(a.Length(), std::sqrt(14.0F)), "Vector3 length");

    const auto unit = Vector3{0.0F, 0.0F, 5.0F}.Normalized();
    Check(unit.has_value() && Near(unit->X, 0.0F) && Near(unit->Y, 0.0F) && Near(unit->Z, 1.0F), "Vector3 normalization");
    const auto diag = Vector3{1.0F, 1.0F, 1.0F}.Normalized();
    Check(diag.has_value() && Near(diag->Length(), 1.0F), "Vector3 normalized length one");
    Check(!Vector3{}.Normalized().has_value(), "Zero vector normalization returns nullopt");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    Check(Vector3{1.0F, 2.0F, 3.0F}.IsFinite(), "Vector3 finite check true");
    Check(!Vector3{nan, 0.0F, 0.0F}.IsFinite() && !Vector3{0.0F, inf, 0.0F}.IsFinite() && !Vector3{0.0F, 0.0F, -inf}.IsFinite(), "Vector3 non-finite checks");
    Check(!Vector3{nan, 1.0F, 1.0F}.Normalized().has_value() && !Vector3{inf, 0.0F, 0.0F}.Normalized().has_value(), "Non-finite normalization returns nullopt");

    const Color3 defaultColor{};
    const Color3 linearColor{0.125F, 0.5F, 2.0F};
    Check(defaultColor == Color3{0.0F, 0.0F, 0.0F}, "Color3 default linear RGB");
    Check(linearColor.R == 0.125F && linearColor.G == 0.5F && linearColor.B == 2.0F, "Color3 component values");
    Check(linearColor.IsFinite() && !Color3{nan, 0.0F, 0.0F}.IsFinite() && !Color3{0.0F, inf, 0.0F}.IsFinite() && !Color3{0.0F, 0.0F, -inf}.IsFinite(), "Color3 finite checks");

    const EulerDegrees defaultEuler{};
    const EulerDegrees realSkyRotation{290.0F, 0.0F, 23.33F};
    Check(defaultEuler == EulerDegrees{0.0F, 0.0F, 0.0F}, "EulerDegrees default values");
    Check(realSkyRotation.X == 290.0F && realSkyRotation.Y == 0.0F && realSkyRotation.Z == 23.33F, "EulerDegrees explicit degree components");
    Check(EulerDegrees{360.0F, -90.0F, 180.0F}.IsFinite(), "EulerDegrees finite check true");
    Check(!EulerDegrees{nan, 0.0F, 0.0F}.IsFinite() && !EulerDegrees{0.0F, 0.0F, inf}.IsFinite(), "EulerDegrees finite check false");

    ValidationReport report;
    Check(report.Source.empty() && report.ErrorCount() == 0 && report.WarningCount() == 0, "ValidationReport initial counts");
    Check(!report.HasErrors() && report.IsValid(), "ValidationReport initially valid");
    report.Source = "RealSky.bin";
    report.AcceptedCount = 109390;
    report.RejectedCount = 10;
    report.AddWarning(Error{ErrorCode::InvalidField, "minor range note", std::nullopt, "magnitude", 12, std::nullopt});
    report.AddWarning(Error{ErrorCode::InvalidInput, "second warning"});
    Check(report.WarningCount() == 2 && report.ErrorCount() == 0 && !report.HasErrors() && report.IsValid(), "Warnings counted separately from errors");
    Check(report.AcceptedCount == 109390 && report.RejectedCount == 10, "Counts unchanged by warnings");
    report.AddError(fullError);
    Check(report.ErrorCount() == 1 && report.HasErrors() && !report.IsValid(), "Error added updates error state");
    Check(report.Errors.front() == fullError && report.Warnings.front().SourceLine == 12, "ValidationReport stores full Error entries");
    Check(report.AcceptedCount == 109390 && report.RejectedCount == 10, "Counts independent from error entries");
    report.AcceptedCount = 0;
    report.RejectedCount = 3;
    Check(report.AcceptedCount == 0 && report.RejectedCount == 3 && report.ErrorCount() == 1, "Manual count assignment independent");

    if (Failures != 0)
    {
        std::cerr << Failures << " MathTests checks failed\n";
        return 1;
    }

    std::cout << "MathTests: all checks passed\n";
    return 0;
}
