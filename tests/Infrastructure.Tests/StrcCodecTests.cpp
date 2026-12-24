#include "Infrastructure/Catalog/StrcReader.h"
#include "Infrastructure/Catalog/StrcWriter.h"

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/StarRecord.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

constexpr std::size_t HeaderSize = 256;
constexpr std::size_t RecordSize = 48;

int Failures = 0;
std::size_t Checks = 0;

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

std::uint16_t TestReadU16(const std::vector<std::byte>& data, std::size_t offset)
{
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint32_t>(data[offset]) |
        (std::to_integer<std::uint32_t>(data[offset + 1]) << 8));
}

std::uint32_t TestReadU32(const std::vector<std::byte>& data, std::size_t offset)
{
    return std::to_integer<std::uint32_t>(data[offset]) |
           (std::to_integer<std::uint32_t>(data[offset + 1]) << 8) |
           (std::to_integer<std::uint32_t>(data[offset + 2]) << 16) |
           (std::to_integer<std::uint32_t>(data[offset + 3]) << 24);
}

std::int32_t TestReadI32(const std::vector<std::byte>& data, std::size_t offset)
{
    return std::bit_cast<std::int32_t>(TestReadU32(data, offset));
}

float TestReadF32(const std::vector<std::byte>& data, std::size_t offset)
{
    return std::bit_cast<float>(TestReadU32(data, offset));
}

void TestWriteU16(std::vector<std::byte>& data, std::size_t offset, std::uint16_t value)
{
    data[offset] = static_cast<std::byte>(value & 0xFFu);
    data[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFu);
}

void TestWriteU32(std::vector<std::byte>& data, std::size_t offset, std::uint32_t value)
{
    data[offset] = static_cast<std::byte>(value & 0xFFu);
    data[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFu);
    data[offset + 2] = static_cast<std::byte>((value >> 16) & 0xFFu);
    data[offset + 3] = static_cast<std::byte>((value >> 24) & 0xFFu);
}

void TestWriteI32(std::vector<std::byte>& data, std::size_t offset, std::int32_t value)
{
    TestWriteU32(data, offset, std::bit_cast<std::uint32_t>(value));
}

void TestWriteF32(std::vector<std::byte>& data, std::size_t offset, float value)
{
    TestWriteU32(data, offset, std::bit_cast<std::uint32_t>(value));
}

void WriteBytesAt(std::vector<std::byte>& data, std::size_t offset, const std::string& text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        data[offset + i] = static_cast<std::byte>(static_cast<unsigned char>(text[i]));
    }
}

std::vector<std::byte> ReadFileBytes(const std::string& filename)
{
    const std::filesystem::path fullPath = std::filesystem::path(THESTARS_TEST_DATA_DIR) / filename;
    std::ifstream file(fullPath, std::ios::binary | std::ios::ate);
    if (!file)
    {
        ++Failures;
        std::cerr << "FAIL: cannot open fixture " << fullPath.string() << '\n';
        return {};
    }
    const std::streamsize size = static_cast<std::streamsize>(file.tellg());
    file.seekg(0, std::ios::beg);
    std::vector<std::byte> data(static_cast<std::size_t>(size), std::byte{0});
    if (size > 0)
    {
        file.read(reinterpret_cast<char*>(data.data()), size);
    }
    if (!file)
    {
        ++Failures;
        std::cerr << "FAIL: cannot read fixture " << fullPath.string() << '\n';
    }
    return data;
}

std::string ReadAsciiField(const std::vector<std::byte>& data, std::size_t offset, std::size_t maxLen)
{
    std::string out;
    for (std::size_t i = 0; i < maxLen && data[offset + i] != std::byte{0}; ++i)
    {
        out.push_back(static_cast<char>(std::to_integer<unsigned char>(data[offset + i])));
    }
    return out;
}

bool RangeAllZero(const std::vector<std::byte>& data, std::size_t begin, std::size_t end)
{
    for (std::size_t i = begin; i < end; ++i)
    {
        if (data[i] != std::byte{0})
        {
            return false;
        }
    }
    return true;
}

std::vector<std::byte> BuildIndependentExpectedFixture(std::uint16_t version)
{
    std::vector<std::byte> out(HeaderSize + 3 * RecordSize, std::byte{0});
    TestWriteU32(out, 0, 0x53545243u);
    TestWriteU16(out, 4, version);
    TestWriteU16(out, 6, 3);
    TestWriteI32(out, 8, 3);
    TestWriteI32(out, 12, 1);
    TestWriteI32(out, 16, 42);
    const std::size_t nameOffset = version == 4 ? 52 : 64;
    WriteBytesAt(out, nameOffset, "Minimal V" + std::to_string(version));
    WriteBytesAt(out, nameOffset + 64, "2026-12-24T00:00:00Z");
    if (version >= 5)
    {
        TestWriteF32(out, 52, 10.0F);
        TestWriteF32(out, 56, 20.0F);
        TestWriteF32(out, 60, 30.0F);
    }

    struct ExpectedStar
    {
        std::int32_t Hip;
        float Distance;
        std::int32_t Spectral;
        std::int32_t Flags;
        Vector3 Direction;
        float Magnitude;
        Color3 Color;
        float Temperature;
    };
    const std::array<ExpectedStar, 3> expected{{
        {10001, 10.0F, 1, 1, Vector3{1.0F, 0.0F, 0.0F}, 1.25F, Color3{1.0F, 0.5F, 0.25F}, 10000.0F},
        {0, 0.0F, 2, 0, Vector3{0.0F, 1.0F, 0.0F}, 2.5F, Color3{0.25F, 0.5F, 1.0F}, 7500.0F},
        {20002, 25.0F, 255, 0, Vector3{0.0F, 0.0F, 1.0F}, -0.75F, Color3{1.0F, 1.0F, 1.0F}, 3200.0F},
    }};
    for (std::size_t i = 0; i < 3; ++i)
    {
        const std::size_t base = HeaderSize + i * RecordSize;
        TestWriteI32(out, base + 0, expected[i].Hip);
        TestWriteF32(out, base + 4, expected[i].Distance);
        TestWriteI32(out, base + 8, expected[i].Spectral);
        TestWriteI32(out, base + 12, expected[i].Flags);
        TestWriteF32(out, base + 16, expected[i].Direction.X);
        TestWriteF32(out, base + 20, expected[i].Direction.Y);
        TestWriteF32(out, base + 24, expected[i].Direction.Z);
        TestWriteF32(out, base + 28, expected[i].Magnitude);
        TestWriteF32(out, base + 32, expected[i].Color.R);
        TestWriteF32(out, base + 36, expected[i].Color.G);
        TestWriteF32(out, base + 40, expected[i].Color.B);
        TestWriteF32(out, base + 44, expected[i].Temperature);
    }
    return out;
}

Catalog MakeValidCatalog()
{
    CatalogMetadata metadata;
    metadata.DisplayName = "Valid Catalog";
    metadata.Origin = CatalogOrigin::Hyg;
    metadata.ReadOnly = true;
    metadata.HeroCount = 1;
    metadata.Rotation = EulerDegrees{10.0F, 20.0F, 30.0F};
    metadata.CreatedUtc = "2026-12-24T00:00:00Z";
    metadata.GenerationSeed = 42;
    metadata.GenerationParams = {-1.0F, 8.0F, 0.25F, 0.5F, -0.75F, 1.25F, 0.125F, 0.875F};
    metadata.HasCustomName = true;

    StarRecord s0;
    s0.Id = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 10001, 0);
    s0.DistancePc = 10.0F;
    s0.SpectralType = SpectralType::B;
    s0.Flags = StarFlags::Hero;
    s0.Direction = Vector3{1.0F, 0.0F, 0.0F};
    s0.ApparentMagnitude = 1.25F;
    s0.Color = Color3{1.0F, 0.5F, 0.25F};
    s0.TemperatureK = 10000.0F;

    StarRecord s1;
    s1.Id = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 1);
    s1.DistancePc = std::nullopt;
    s1.SpectralType = SpectralType::A;
    s1.Flags = StarFlags::None;
    s1.Direction = Vector3{0.0F, 1.0F, 0.0F};
    s1.ApparentMagnitude = 2.5F;
    s1.Color = Color3{0.25F, 0.5F, 1.0F};
    s1.TemperatureK = 7500.0F;

    StarRecord s2;
    s2.Id = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 20002, 2);
    s2.DistancePc = 25.0F;
    s2.SpectralType = SpectralType::Unknown;
    s2.Flags = StarFlags::None;
    s2.Direction = Vector3{0.0F, 0.0F, 1.0F};
    s2.ApparentMagnitude = -0.75F;
    s2.Color = Color3{1.0F, 1.0F, 1.0F};
    s2.TemperatureK = 3200.0F;

    return Catalog(CatalogId{}, metadata, {s0, s1, s2}, std::nullopt);
}

void CheckDecodeFailure(
    const std::vector<std::byte>& data,
    ErrorCode expectedCode,
    const std::string& expectedField,
    const std::string& label,
    std::optional<std::filesystem::path> path = std::nullopt)
{
    const Result<Catalog> result = StrcReader::Decode(data, path);
    Check(!result.HasValue() && result.HasError(), label + " -> HasError");
    if (result.HasError())
    {
        Check(result.Error().Code == expectedCode, label + " -> ErrorCode");
        Check(
            result.Error().Field.has_value() && *result.Error().Field == expectedField,
            label + " -> Field expected=" + expectedField + " actual=" +
                (result.Error().Field.has_value() ? *result.Error().Field : "<none>"));
        Check(result.Error().Path == path, label + " -> Path context");
        Check(!result.Error().Message.empty(), label + " -> non-empty Message");
    }
}

void CheckEncodeFailure(const Catalog& catalog, const std::string& expectedField, const std::string& label)
{
    const Result<std::vector<std::byte>> result = StrcWriter::Encode(catalog);
    Check(!result.HasValue() && result.HasError(), label + " -> Encode HasError");
    if (result.HasError())
    {
        Check(result.Error().Code == ErrorCode::InvalidField, label + " -> InvalidField ErrorCode");
        Check(
            result.Error().Field.has_value() && *result.Error().Field == expectedField,
            label + " -> Field expected=" + expectedField + " actual=" +
                (result.Error().Field.has_value() ? *result.Error().Field : "<none>"));
        Check(!result.Error().Message.empty(), label + " -> non-empty Message");
    }
}

void TestGoldenFixtures()
{
    const std::array<std::string, 3> names{{"minimal_v4.bin", "minimal_v5.bin", "minimal_v6.bin"}};
    for (std::size_t v = 0; v < 3; ++v)
    {
        const std::uint16_t version = static_cast<std::uint16_t>(4 + v);
        const std::string label = "v" + std::to_string(version) + " fixture";
        const std::vector<std::byte> raw = ReadFileBytes(names[v]);
        Check(raw.size() == 400, label + " size is 400");
        if (raw.size() != 400)
        {
            continue;
        }

        Check(TestReadU32(raw, 0) == 0x53545243u, label + " magic uint32");
        Check(raw[0] == std::byte{0x43} && raw[1] == std::byte{0x52} && raw[2] == std::byte{0x54} && raw[3] == std::byte{0x53},
              label + " magic raw bytes 43 52 54 53");
        Check(TestReadU16(raw, 4) == version, label + " version offset 4");
        Check(TestReadU16(raw, 6) == 3, label + " header flags offset 6");
        Check(TestReadI32(raw, 8) == 3, label + " star count offset 8");
        Check(TestReadI32(raw, 12) == 1, label + " hero count offset 12");
        Check(TestReadI32(raw, 16) == 42, label + " seed offset 16");
        Check(RangeAllZero(raw, 20, 52), label + " gen_params zero at 20..52");

        if (version == 4)
        {
            Check(ReadAsciiField(raw, 52, 64) == "Minimal V4", label + " name at 52");
            Check(RangeAllZero(raw, 62, 116), label + " name padding at 62..116");
            Check(ReadAsciiField(raw, 116, 32) == "2026-12-24T00:00:00Z", label + " date at 116");
            Check(RangeAllZero(raw, 136, 256), label + " reserved zero at 136..256");
        }
        else
        {
            Check(TestReadF32(raw, 52) == 10.0F && TestReadF32(raw, 56) == 20.0F && TestReadF32(raw, 60) == 30.0F,
                  label + " rotation at 52..64");
            Check(ReadAsciiField(raw, 64, 64) == "Minimal V" + std::to_string(version), label + " name at 64");
            Check(RangeAllZero(raw, 74, 128), label + " name padding at 74..128");
            Check(ReadAsciiField(raw, 128, 32) == "2026-12-24T00:00:00Z", label + " date at 128");
            Check(RangeAllZero(raw, 148, 256), label + " reserved zero at 148..256");
        }

        for (std::size_t i = 0; i < 3; ++i)
        {
            const std::size_t base = HeaderSize + i * RecordSize;
            const float expDist = i == 0 ? 10.0F : (i == 1 ? 0.0F : 25.0F);
            const std::int32_t expHip = i == 0 ? 10001 : (i == 1 ? 0 : 20002);
            const std::int32_t expSpec = i == 0 ? 1 : (i == 1 ? 2 : 255);
            const std::int32_t expFlags = i == 0 ? 1 : 0;
            Check(TestReadI32(raw, base + 0) == expHip, label + " record hip independent offset " + std::to_string(i));
            Check(TestReadF32(raw, base + 4) == expDist, label + " record distance independent offset " + std::to_string(i));
            Check(TestReadI32(raw, base + 8) == expSpec, label + " record spectral independent offset " + std::to_string(i));
            Check(TestReadI32(raw, base + 12) == expFlags, label + " record flags independent offset " + std::to_string(i));
            if (i == 0)
            {
                Check(TestReadF32(raw, base + 16) == 1.0F && TestReadF32(raw, base + 20) == 0.0F && TestReadF32(raw, base + 24) == 0.0F,
                      label + " record 0 direction at +16");
                Check(TestReadF32(raw, base + 28) == 1.25F, label + " record 0 magnitude at +28");
                Check(TestReadF32(raw, base + 32) == 1.0F && TestReadF32(raw, base + 36) == 0.5F && TestReadF32(raw, base + 40) == 0.25F,
                      label + " record 0 color at +32");
                Check(TestReadF32(raw, base + 44) == 10000.0F, label + " record 0 temp at +44");
            }
        }

        const std::vector<std::byte> independentlyBuilt = BuildIndependentExpectedFixture(version);
        Check(raw == independentlyBuilt, label + " equals independently packed expected bytes");

        const Result<Catalog> decoded = StrcReader::Decode(raw);
        Check(decoded.HasValue(), label + " decodes");
        if (!decoded.HasValue())
        {
            continue;
        }
        const Catalog& cat = decoded.Value();
        const CatalogMetadata& meta = cat.Metadata();
        Check(meta.DisplayName == "Minimal V" + std::to_string(version), label + " DisplayName");
        Check(meta.Origin == CatalogOrigin::Hyg, label + " Origin Hyg");
        Check(meta.ReadOnly, label + " ReadOnly");
        Check(meta.HasCustomName, label + " HasCustomName");
        Check(meta.HeroCount == 1, label + " HeroCount");
        const EulerDegrees expectedRot = version == 4 ? EulerDegrees{0.0F, 0.0F, 0.0F} : EulerDegrees{10.0F, 20.0F, 30.0F};
        Check(meta.Rotation == expectedRot, label + " Rotation");
        Check(meta.CreatedUtc == "2026-12-24T00:00:00Z", label + " CreatedUtc");
        Check(meta.GenerationSeed == 42, label + " GenerationSeed");
        Check(meta.GenerationParams == std::array<float, 8>{0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F}, label + " GenerationParams");
        Check(meta.SourceName.empty() && meta.SourceVersion.empty() && meta.DataLicense.empty(), label + " non-disk strings default empty");
        Check(cat.Id() == CatalogId{0, 0} && !cat.RecipeVersion().has_value(), label + " Id and RecipeVersion defaults");
        Check(cat.Size() == 3 && !cat.IsEmpty(), label + " Size/IsEmpty");

        const StarRecord& s0 = cat.Stars()[0];
        Check(s0.Id == SourceRecordId{CatalogOrigin::Hyg, 10001} && !s0.Id.IsSynthesizedZeroHip(), label + " s0 Id");
        Check(s0.DistancePc == std::optional<float>(10.0F), label + " s0 DistancePc");
        Check(s0.SpectralType == SpectralType::B && s0.IsHero() && s0.Flags == StarFlags::Hero, label + " s0 spectral/hero");
        Check(s0.Direction == Vector3{1.0F, 0.0F, 0.0F} && s0.ApparentMagnitude == 1.25F &&
                  s0.Color == Color3{1.0F, 0.5F, 0.25F} && s0.TemperatureK == 10000.0F,
              label + " s0 geometry/color/temp");

        const StarRecord& s1 = cat.Stars()[1];
        Check(s1.Id.Value == (SourceRecordId::ZeroHipMarker | 1u) && s1.Id.Origin == CatalogOrigin::Hyg &&
                  s1.Id.IsSynthesizedZeroHip() && s1.Id.ToLegacyHipparcos() == 0,
              label + " s1 zero-HIP synthesized identity");
        Check(!s1.DistancePc.has_value(), label + " s1 unknown distance -> nullopt");
        Check(s1.SpectralType == SpectralType::A && !s1.IsHero(), label + " s1 spectral/non-hero");

        const StarRecord& s2 = cat.Stars()[2];
        Check(s2.Id.Value == 20002 && s2.SpectralType == SpectralType::Unknown && s2.ApparentMagnitude == -0.75F &&
                  s2.DistancePc == std::optional<float>(25.0F),
              label + " s2 values");

        const ValidationReport report = CatalogValidator::Validate(cat);
        Check(report.IsValid(), label + " decoded catalog passes C04 CatalogValidator");

        if (version == 6)
        {
            const Result<std::vector<std::byte>> reencoded = StrcWriter::Encode(cat);
            Check(reencoded.HasValue(), label + " re-encode succeeds");
            if (reencoded.HasValue())
            {
                Check(reencoded.Value() == raw, label + " v6 round-trip is byte-exact");
                Check(reencoded.Value() == BuildIndependentExpectedFixture(6), label + " v6 encode matches independent bytes");
            }
        }
        else
        {
            const Result<std::vector<std::byte>> rebasedBytes = StrcWriter::Encode(cat);
            Check(rebasedBytes.HasValue(), label + " v6 rebase encode succeeds");
            if (rebasedBytes.HasValue())
            {
                const std::vector<std::byte>& b = rebasedBytes.Value();
                Check(b.size() == 400, label + " rebased v6 size 400");
                Check(TestReadU16(b, 4) == 6, label + " rebased version 6");
                Check(TestReadU16(b, 6) == 3, label + " rebased header flags 3 (Hyg origin, ReadOnly, HasCustomName)");
                Check(TestReadF32(b, 52) == expectedRot.X && TestReadF32(b, 56) == expectedRot.Y && TestReadF32(b, 60) == expectedRot.Z,
                      label + " rebased rotation at 52");
                Check(ReadAsciiField(b, 64, 64) == "Minimal V" + std::to_string(version), label + " rebased name at 64");
                Check(RangeAllZero(b, 74, 128), label + " rebased name padding zero");
                Check(ReadAsciiField(b, 128, 32) == "2026-12-24T00:00:00Z", label + " rebased date at 128");
                Check(RangeAllZero(b, 148, 256), label + " rebased reserved zero");
                Check(TestReadI32(b, 256) == 10001 && TestReadF32(b, 260) == 10.0F &&
                          TestReadI32(b, 256 + 48) == 0 && TestReadF32(b, 256 + 52) == 0.0F,
                      label + " rebased record offsets 256/304 hip+distance");

                const Result<Catalog> roundTrip = StrcReader::Decode(b);
                Check(roundTrip.HasValue() && roundTrip.Value() == cat, label + " v4/v5 -> canonical v6 rebase preserves canonical catalog");
            }
        }
    }
}

void TestRoundTripAndMappings()
{
    const Catalog base = MakeValidCatalog();
    CatalogMetadata meta = base.Metadata();

    meta.Origin = CatalogOrigin::Procedural;
    meta.ReadOnly = false;
    meta.HasCustomName = true;
    meta.HeroCount = 1;
    meta.Rotation = EulerDegrees{360.0F, 0.0F, 12.5F};
    meta.DisplayName = std::string("Sirius ") + "\xC3\xA9" + " " + "\xE2\x98\x85";
    meta.CreatedUtc = "custom free-text date";
    meta.GenerationSeed = -123456789;
    meta.GenerationParams = {-2.5F, 15.0F, -0.125F, 0.75F, -0.5F, 1.5F, 0.25F, 0.95F};

    std::vector<StarRecord> stars = base.Stars();
    stars[0].Id = SourceRecordId::FromLegacy(CatalogOrigin::Procedural, -1, 0);
    stars[0].Color = Color3{2.5F, 0.0F, 1.5F};
    stars[1].Id = SourceRecordId::FromLegacy(CatalogOrigin::Procedural, 0, 1);
    stars[2].Id = SourceRecordId::FromLegacy(CatalogOrigin::Procedural, 20002, 2);

    Catalog procedural(CatalogId{11, 22}, meta, stars, 7);
    const Result<std::vector<std::byte>> encoded = StrcWriter::Encode(procedural);
    Check(encoded.HasValue(), "procedural catalog encode succeeds");
    if (encoded.HasValue())
    {
        const std::vector<std::byte>& b = encoded.Value();
        Check(TestReadU16(b, 4) == 6 && TestReadU16(b, 6) == 6, "procedural v6 header flags HasCustomName=2 IsProcedural=4 -> 6");
        Check(TestReadI32(b, 16) == -123456789, "negative generation seed round-trips bytes");
        Check(TestReadI32(b, 256) == -1, "negative HIP -1 written as int32");
        const Result<Catalog> decoded = StrcReader::Decode(b);
        Check(decoded.HasValue(), "procedural v6 decode succeeds");
        if (decoded.HasValue())
        {
            const Catalog& rt = decoded.Value();
            Check(rt.Metadata().Origin == CatalogOrigin::Procedural, "decoded metadata origin Procedural");
            Check(rt.Stars()[0].Id.Origin == CatalogOrigin::Procedural && rt.Stars()[0].Id.Value == 0xFFFFFFFFULL &&
                      rt.Stars()[0].Id.ToLegacyHipparcos() == -1,
                  "procedural star source IDs use Procedural origin and exact uint32 pattern");
            Check(rt.Stars()[1].Id.Value == (SourceRecordId::ZeroHipMarker | 1u), "zero-HIP ordinal preserved");
            Check(rt.Metadata().GenerationSeed == meta.GenerationSeed && rt.Metadata().GenerationParams == meta.GenerationParams,
                  "seed and 8 gen_params preserved");
            Check(rt.Metadata().DisplayName == meta.DisplayName && rt.Metadata().CreatedUtc == meta.CreatedUtc,
                  "UTF-8 display name and free-text date preserved");
            Check(rt.Metadata().Rotation == meta.Rotation, "rotation boundary 360 and fractions preserved");
            Check(rt.Id() == CatalogId{0, 0} && !rt.RecipeVersion().has_value(), "CatalogId/RecipeVersion not on disk -> defaults");
            Check(rt.Metadata() == meta && rt.Stars() == stars, "procedural metadata and stars round-trip exactly");

            const Result<std::vector<std::byte>> secondEncode = StrcWriter::Encode(rt);
            Check(secondEncode.HasValue() && secondEncode.Value() == b, "procedural v6 byte-exact round-trip after decode");
        }

        // Raw header flag combinations (ReadOnly/HasCustomName/procedural) round-trip byte-exactly.
        for (const std::uint16_t flagValue : {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{2}, std::uint16_t{3}, std::uint16_t{4}, std::uint16_t{5}, std::uint16_t{6}, std::uint16_t{7}})
        {
            std::vector<std::byte> mutated = BuildIndependentExpectedFixture(6);
            TestWriteU16(mutated, 6, flagValue);
            const Result<Catalog> d = StrcReader::Decode(mutated);
            Check(d.HasValue(), "header flag combo accepted: " + std::to_string(flagValue));
            if (d.HasValue())
            {
                const bool expRO = (flagValue & 1u) != 0;
                const bool expCustom = (flagValue & 2u) != 0;
                const bool expProc = (flagValue & 4u) != 0;
                Check(d.Value().Metadata().ReadOnly == expRO && d.Value().Metadata().HasCustomName == expCustom &&
                          (d.Value().Metadata().Origin == CatalogOrigin::Procedural) == expProc,
                      "header flag bits map to metadata fields for flags=" + std::to_string(flagValue));
                const Result<std::vector<std::byte>> e = StrcWriter::Encode(d.Value());
                Check(e.HasValue() && e.Value() == mutated, "flag combo byte-exact round-trip flags=" + std::to_string(flagValue));
            }
        }

        // Non-Procedural origins without a STRC flag decode as Hyg per contract.
        for (const CatalogOrigin nonProcOrigin : {CatalogOrigin::Legacy, CatalogOrigin::Synthetic})
        {
            CatalogMetadata legacyMeta = meta;
            legacyMeta.Origin = nonProcOrigin;
            const Catalog legacyCat(CatalogId{}, legacyMeta, procedural.Stars(), std::nullopt);
            const Result<std::vector<std::byte>> enc = StrcWriter::Encode(legacyCat);
            const std::uint16_t expectedFlags = static_cast<std::uint16_t>((legacyMeta.ReadOnly ? 1u : 0u) | (legacyMeta.HasCustomName ? 2u : 0u));
            Check(enc.HasValue() && TestReadU16(enc.Value(), 6) == expectedFlags, "Legacy/Synthetic metadata origin writes IsProcedural=0");
            const Result<Catalog> dec = StrcReader::Decode(enc.Value());
            Check(dec.HasValue() && dec.Value().Metadata().Origin == CatalogOrigin::Hyg &&
                      dec.Value().Stars()[0].Id.Origin == CatalogOrigin::Hyg,
                  "Legacy/Synthetic header origin re-decodes metadata and star origins as Hyg");
        }

        // Multiple zero-HIP ordinals, -0.0 distance, and negative HIP values.
        std::vector<std::byte> zeroHipRaw = BuildIndependentExpectedFixture(6);
        TestWriteI32(zeroHipRaw, HeaderSize + 0 * RecordSize + 0, 0);
        TestWriteI32(zeroHipRaw, HeaderSize + 2 * RecordSize + 0, 0);
        TestWriteU32(zeroHipRaw, HeaderSize + 2 * RecordSize + 4, 0x80000000u); // -0.0f distance
        TestWriteI32(zeroHipRaw, HeaderSize + 0 * RecordSize + 12, 0); // clear hero on star 0 to vary hero flags
        TestWriteI32(zeroHipRaw, 12, 0); // header hero_count = 0
        const Result<Catalog> zhDecoded = StrcReader::Decode(zeroHipRaw);
        Check(zhDecoded.HasValue(), "multiple zero-HIP and -0.0 distance decode");
        if (zhDecoded.HasValue())
        {
            const auto& s = zhDecoded.Value().Stars();
            Check(s[0].Id.Value == SourceRecordId::ZeroHipMarker && s[1].Id.Value == (SourceRecordId::ZeroHipMarker | 1u) &&
                      s[2].Id.Value == (SourceRecordId::ZeroHipMarker | 2u),
                  "zero-HIP records map to distinct bit-63 ordinal values");
            Check(s[0].DistancePc == std::optional<float>(10.0F) && !s[1].DistancePc.has_value() && !s[2].DistancePc.has_value(),
                  "-0.0f and 0.0f distances map to nullopt while positive distance stays present");
            Check(zhDecoded.Value().Metadata().HeroCount == 0, "zero HeroCount metadata preserved");
            const Result<std::vector<std::byte>> zhEnc = StrcWriter::Encode(zhDecoded.Value());
            Check(zhEnc.HasValue() && TestReadU32(zhEnc.Value(), HeaderSize + 2 * RecordSize + 4) == 0x00000000u &&
                      TestReadI32(zhEnc.Value(), 12) == 0,
                  "nullopt distances and computed hero_count encode to disk zeros");
        }

        // Duplicate raw nonzero disk HIPs are accepted by codec, left to C04/C09 full validation.
        std::vector<std::byte> dupRaw = BuildIndependentExpectedFixture(6);
        TestWriteI32(dupRaw, HeaderSize + 2 * RecordSize, 10001);
        const Result<Catalog> dupDecoded = StrcReader::Decode(dupRaw);
        Check(dupDecoded.HasValue(), "duplicate raw nonzero disk HIPs accepted by codec");
        if (dupDecoded.HasValue())
        {
            Check(dupDecoded.Value().Stars()[0].Id == dupDecoded.Value().Stars()[2].Id, "duplicate HIPs map to equal SourceRecordId values");
            Check(!CatalogValidator::Validate(dupDecoded.Value()).IsValid(), "C04 CatalogValidator still catches duplicate IDs");
            const Result<std::vector<std::byte>> dupEnc = StrcWriter::Encode(dupDecoded.Value());
            Check(dupEnc.HasValue() && dupEnc.Value() == dupRaw, "duplicate disk HIPs round-trip byte-exactly");
        }

        // Empty catalogs (v4/v5/v6 decode, v6 encode).
        for (const std::uint16_t version : {std::uint16_t{4}, std::uint16_t{5}, std::uint16_t{6}})
        {
            std::vector<std::byte> emptyRaw(HeaderSize, std::byte{0});
            TestWriteU32(emptyRaw, 0, 0x53545243u);
            TestWriteU16(emptyRaw, 4, version);
            TestWriteU16(emptyRaw, 6, 0);
            const Result<Catalog> d = StrcReader::Decode(emptyRaw);
            Check(d.HasValue() && d.Value().IsEmpty() && d.Value().Size() == 0 && d.Value().Metadata().HeroCount == 0,
                  "empty v" + std::to_string(version) + " header decodes to empty catalog");
            if (d.HasValue())
            {
                const Result<std::vector<std::byte>> e = StrcWriter::Encode(d.Value());
                Check(e.HasValue() && e.Value().size() == HeaderSize && TestReadU16(e.Value(), 4) == 6 &&
                          TestReadI32(e.Value(), 8) == 0 && TestReadI32(e.Value(), 12) == 0,
                      "empty catalog encodes to canonical 256-byte v6");
            }
        }

        // Stale metadata HeroCount on input is ignored in favor of computed count on encode (Python parity).
        CatalogMetadata staleMeta = base.Metadata();
        staleMeta.HeroCount = 99;
        const Catalog staleCat(CatalogId{}, staleMeta, base.Stars(), std::nullopt);
        const Result<std::vector<std::byte>> staleEnc = StrcWriter::Encode(staleCat);
        Check(staleEnc.HasValue() && TestReadI32(staleEnc.Value(), 12) == 1, "encode computes hero_count from stars");
        const Result<Catalog> staleDec = StrcReader::Decode(staleEnc.Value());
        Check(staleDec.HasValue() && staleDec.Value().Metadata().HeroCount == 1, "re-decoded HeroCount is canonical");
    }
}

void TestNegativeDecode()
{
    const std::vector<std::byte> v6 = BuildIndependentExpectedFixture(6);
    const std::filesystem::path contextPath = std::filesystem::path("fixtures") / "corrupt.strc";

    for (const std::size_t cut : {std::size_t{0}, std::size_t{4}, std::size_t{10}, std::size_t{255}, std::size_t{256}, std::size_t{303}, std::size_t{399}})
    {
        std::vector<std::byte> slice(v6.begin(), v6.begin() + static_cast<std::ptrdiff_t>(cut));
        CheckDecodeFailure(slice, ErrorCode::MalformedCatalog, "file_size", "truncated at " + std::to_string(cut));
    }
    for (const std::size_t extra : {std::size_t{1}, std::size_t{48}, std::size_t{7}})
    {
        std::vector<std::byte> padded = v6;
        padded.resize(padded.size() + extra, std::byte{0});
        CheckDecodeFailure(padded, ErrorCode::MalformedCatalog, "file_size", "trailing bytes +" + std::to_string(extra));
    }
    {
        std::vector<std::byte> b = v6;
        TestWriteI32(b, 8, 0x7FFFFFFF);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "file_size", "huge star count rejected before record read", contextPath);
        TestWriteI32(b, 8, 0x40000000);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "file_size", "overflow-scale star count rejected safely");
    }

    {
        std::vector<std::byte> b = v6;
        b[0] = std::byte{0x44};
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "magic", "bad magic byte");
        TestWriteU32(b, 0, 0x12345678u);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "magic", "bad magic uint32");
    }

    for (const std::uint16_t badVer : {std::uint16_t{0}, std::uint16_t{3}, std::uint16_t{7}, std::uint16_t{9}, std::uint16_t{0xFFFF}})
    {
        std::vector<std::byte> b = v6;
        TestWriteU16(b, 4, badVer);
        CheckDecodeFailure(b, ErrorCode::UnsupportedVersion, "version", "unsupported version " + std::to_string(badVer));
    }

    for (const std::uint16_t version : {std::uint16_t{4}, std::uint16_t{5}, std::uint16_t{6}})
    {
        for (const std::uint16_t badBits : {std::uint16_t{0x8}, std::uint16_t{0x10}, std::uint16_t{0x8000}})
        {
            std::vector<std::byte> b = BuildIndependentExpectedFixture(version);
            TestWriteU16(b, 6, static_cast<std::uint16_t>(3u | badBits));
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "header.flags",
                               "header flags exceed mask v" + std::to_string(version) + " bits=" + std::to_string(badBits));
        }
        if (version < 6)
        {
            std::vector<std::byte> b = BuildIndependentExpectedFixture(version);
            TestWriteU16(b, 6, 3 | 4);
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "header.flags", "v4/v5 reject procedural flag bit");
        }
    }

    {
        std::vector<std::byte> b = v6;
        TestWriteI32(b, 8, -1);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "star_count", "negative star count");
        std::vector<std::byte> hn = v6;
        TestWriteI32(hn, 12, -1);
        CheckDecodeFailure(hn, ErrorCode::MalformedCatalog, "hero_count", "negative hero count");

        for (const std::int32_t badHero : {std::int32_t{0}, std::int32_t{2}, std::int32_t{4}, std::int32_t{100}})
        {
            std::vector<std::byte> h = v6;
            TestWriteI32(h, 12, badHero);
            CheckDecodeFailure(h, ErrorCode::MalformedCatalog, "hero_count", "hero count mismatch value " + std::to_string(badHero));
        }
        std::vector<std::byte> flagClear = v6;
        TestWriteI32(flagClear, HeaderSize + 12, 0);
        CheckDecodeFailure(flagClear, ErrorCode::MalformedCatalog, "hero_count", "hero flag cleared without header update");
    }

    for (const std::uint32_t badFlags : {0x2u, 0x4u, 0x80000000u, 0xFFFFFFFFu})
    {
        std::vector<std::byte> b = v6;
        TestWriteU32(b, HeaderSize + 12, badFlags);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "stars[0].flags", "invalid star flags " + std::to_string(badFlags));
    }

    for (const std::int32_t badSpec : {-1, 8, 9, 254, 256, 65536, 0x7FFFFFFF})
    {
        std::vector<std::byte> b = v6;
        TestWriteI32(b, HeaderSize + 8, badSpec);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "stars[0].spectral_type", "invalid spectral " + std::to_string(badSpec));
    }

    const std::uint32_t nanBits = 0x7FC00000u;
    const std::uint32_t infBits = 0x7F800000u;
    const std::uint32_t negInfBits = 0xFF800000u;
    for (const std::uint32_t nonFiniteBits : {nanBits, infBits, negInfBits})
    {
        struct FieldCase
        {
            std::size_t RecordOffset;
            const char* Field;
            const char* Label;
        };
        const std::array<FieldCase, 5> cases{{
            {4, "stars[0].distance_pc", "distance"},
            {16, "stars[0].direction", "direction dx"},
            {28, "stars[0].apparent_magnitude", "magnitude"},
            {36, "stars[0].color", "color g"},
            {44, "stars[0].temperature_k", "temperature"},
        }};
        for (const FieldCase& fc : cases)
        {
            std::vector<std::byte> b = v6;
            TestWriteU32(b, HeaderSize + fc.RecordOffset, nonFiniteBits);
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, fc.Field, std::string("non-finite ") + fc.Label);
        }
        for (std::size_t p = 0; p < 8; ++p)
        {
            std::vector<std::byte> b = v6;
            TestWriteU32(b, 20 + p * 4, nonFiniteBits);
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "header.gen_params", "non-finite gen_param index " + std::to_string(p));
        }
        for (std::size_t r = 0; r < 3; ++r)
        {
            std::vector<std::byte> b = BuildIndependentExpectedFixture(5);
            TestWriteU32(b, 52 + r * 4, nonFiniteBits);
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "header.rotation", "non-finite v5 rotation component " + std::to_string(r));
        }
    }

    for (const auto& dir : {std::array<float, 3>{0.0F, 0.0F, 0.0F}, std::array<float, 3>{1.0F, 1.0F, 0.0F}, std::array<float, 3>{1.0002F, 0.0F, 0.0F}})
    {
        std::vector<std::byte> b = v6;
        TestWriteF32(b, HeaderSize + 16, dir[0]);
        TestWriteF32(b, HeaderSize + 20, dir[1]);
        TestWriteF32(b, HeaderSize + 24, dir[2]);
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "stars[0].direction", "non-unit direction rejected");
    }
    {
        std::vector<std::byte> nearUnit = v6;
        TestWriteF32(nearUnit, HeaderSize + 16, 1.0F - 0.00005F);
        Check(StrcReader::Decode(nearUnit).HasValue(), "direction within 1e-4 tolerance accepted");
        std::vector<std::byte> outsideUnit = v6;
        TestWriteF32(outsideUnit, HeaderSize + 16, 1.0001F);
        CheckDecodeFailure(outsideUnit, ErrorCode::MalformedCatalog, "stars[0].direction", "direction outside 1e-4 tolerance rejected");
    }

    {
        std::vector<std::byte> negDist = v6;
        TestWriteF32(negDist, HeaderSize + 4, -1.0F);
        CheckDecodeFailure(negDist, ErrorCode::MalformedCatalog, "stars[0].distance_pc", "negative nonzero distance rejected");

        std::vector<std::byte> negZeroDist = v6;
        TestWriteU32(negZeroDist, HeaderSize + 4, 0x80000000u);
        const Result<Catalog> nz = StrcReader::Decode(negZeroDist);
        Check(nz.HasValue() && !nz.Value().Stars()[0].DistancePc.has_value(), "-0.0f distance on decode maps to nullopt");

        for (const float badTemp : {0.0F, -100.0F})
        {
            std::vector<std::byte> b = v6;
            TestWriteF32(b, HeaderSize + 44, badTemp);
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "stars[0].temperature_k", "non-positive temperature rejected");
        }
        {
            std::vector<std::byte> b = v6;
            TestWriteF32(b, HeaderSize + 32, -0.001F);
            CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "stars[0].color", "negative color rejected");
        }
        for (const float badRot : {-0.1F, 360.1F})
        {
            for (const std::uint16_t ver : {std::uint16_t{5}, std::uint16_t{6}})
            {
                std::vector<std::byte> b = BuildIndependentExpectedFixture(ver);
                TestWriteF32(b, 56, badRot);
                CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "header.rotation",
                                   "out-of-range rotation rejected v" + std::to_string(ver));
            }
        }
    }

    const std::array<std::vector<std::byte>, 5> badUtf8{{
        std::vector<std::byte>{std::byte{0xFF}},
        std::vector<std::byte>{std::byte{0x80}},
        std::vector<std::byte>{std::byte{0xC0}, std::byte{0x80}},
        std::vector<std::byte>{std::byte{0xED}, std::byte{0xA0}, std::byte{0x80}},
        std::vector<std::byte>{std::byte{0xE2}, std::byte{0x82}},
    }};
    for (std::size_t u = 0; u < badUtf8.size(); ++u)
    {
        for (const std::uint16_t ver : {std::uint16_t{4}, std::uint16_t{5}, std::uint16_t{6}})
        {
            const std::size_t nameOff = ver == 4 ? 52 : 64;
            const std::size_t dateOff = nameOff + 64;
            std::vector<std::byte> nb = BuildIndependentExpectedFixture(ver);
            for (std::size_t k = 0; k < badUtf8[u].size(); ++k)
            {
                nb[nameOff + k] = badUtf8[u][k];
            }
            CheckDecodeFailure(nb, ErrorCode::MalformedCatalog, "header.display_name",
                               "invalid UTF-8 in display name index=" + std::to_string(u) + " v" + std::to_string(ver));

            std::vector<std::byte> db = BuildIndependentExpectedFixture(ver);
            for (std::size_t k = 0; k < badUtf8[u].size(); ++k)
            {
                db[dateOff + k] = badUtf8[u][k];
            }
            CheckDecodeFailure(db, ErrorCode::MalformedCatalog, "header.date",
                               "invalid UTF-8 in date index=" + std::to_string(u) + " v" + std::to_string(ver));
        }
    }

    // Overlong 4-byte lead / above U+10FFFF: F4 90 80 80 is U+110000 (out of range).
    {
        std::vector<std::byte> b = v6;
        b[64] = std::byte{0xF4};
        b[65] = std::byte{0x90};
        b[66] = std::byte{0x80};
        b[67] = std::byte{0x80};
        CheckDecodeFailure(b, ErrorCode::MalformedCatalog, "header.display_name", "codepoint above U+10FFFF rejected");
    }

    // Garbage bytes after first NUL are ignored; full-width non-NUL valid UTF-8 allowed on decode, rejected on encode.
    {
        std::vector<std::byte> b = v6;
        b[64 + 4] = std::byte{0x00};
        b[64 + 10] = std::byte{0xFF};
        const Result<Catalog> d = StrcReader::Decode(b);
        Check(d.HasValue() && d.Value().Metadata().DisplayName == "Mini", "bytes after first NUL ignored on string decode");

        std::vector<std::byte> fullWidth = v6;
        for (std::size_t i = 64; i < 128; ++i)
        {
            fullWidth[i] = static_cast<std::byte>('A');
        }
        const Result<Catalog> fw = StrcReader::Decode(fullWidth);
        Check(fw.HasValue() && fw.Value().Metadata().DisplayName.size() == 64, "full 64-byte non-NUL string allowed on decode");
        if (fw.HasValue())
        {
            CheckEncodeFailure(fw.Value(), "header.display_name", "64-byte decoded name cannot re-encode over 63-byte max");
        }
    }
}

void TestNegativeEncode()
{
    const Catalog base = MakeValidCatalog();

    auto withMetadata = [&](auto mutate)
    {
        CatalogMetadata meta = base.Metadata();
        mutate(meta);
        return Catalog(CatalogId{}, meta, base.Stars(), std::nullopt);
    };
    auto withStar = [&](std::size_t index, auto mutate)
    {
        std::vector<StarRecord> stars = base.Stars();
        mutate(stars[index]);
        return Catalog(CatalogId{}, base.Metadata(), std::move(stars), std::nullopt);
    };

    Check(StrcWriter::Encode(withMetadata([](CatalogMetadata& m) { m.DisplayName = std::string(63, 'a'); })).HasValue(),
          "63-byte ASCII display name accepted");
    CheckEncodeFailure(withMetadata([](CatalogMetadata& m) { m.DisplayName = std::string(64, 'a'); }), "header.display_name", "64-byte name rejected");
    CheckEncodeFailure(
        withMetadata([](CatalogMetadata& m) { m.DisplayName = std::string("ab\0cd", 5); }),
        "header.display_name",
        "embedded NUL in display name rejected");

    {
        std::string utf8Name;
        for (int i = 0; i < 21; ++i)
        {
            utf8Name += "\xE2\x98\x85";
        }
        Check(utf8Name.size() == 63, "test precondition: 21 three-byte glyphs == 63 bytes");
        CatalogMetadata okMeta = base.Metadata();
        okMeta.DisplayName = utf8Name;
        Check(StrcWriter::Encode(Catalog(CatalogId{}, okMeta, base.Stars(), std::nullopt)).HasValue(),
              "63-byte multibyte UTF-8 name accepted");
        utf8Name += "\xE2\x98\x85";
        CatalogMetadata overMeta = base.Metadata();
        overMeta.DisplayName = utf8Name;
        CheckEncodeFailure(Catalog(CatalogId{}, overMeta, base.Stars(), std::nullopt), "header.display_name", "66-byte multibyte name rejected without truncation");
    }

    CheckEncodeFailure(
        withMetadata([](CatalogMetadata& m) { m.DisplayName = std::string("\xFF\xFE", 2); }),
        "header.display_name",
        "invalid UTF-8 bytes in std::string name rejected");
    CheckEncodeFailure(
        withMetadata([](CatalogMetadata& m) { m.DisplayName = std::string("\xC3\x28", 2); }),
        "header.display_name",
        "broken UTF-8 continuation in std::string name rejected");
    CheckEncodeFailure(
        withMetadata([](CatalogMetadata& m) { m.CreatedUtc = std::string("\xED\xA0\x80", 3); }),
        "header.date",
        "UTF-8 surrogate encoding in date rejected");

    Check(StrcWriter::Encode(withMetadata([](CatalogMetadata& m) { m.CreatedUtc = std::string(31, 'd'); })).HasValue(),
          "31-byte date accepted");
    CheckEncodeFailure(withMetadata([](CatalogMetadata& m) { m.CreatedUtc = std::string(32, 'd'); }), "header.date", "32-byte date rejected");
    CheckEncodeFailure(withMetadata([](CatalogMetadata& m) { m.CreatedUtc = std::string("x\0y", 3); }), "header.date", "embedded NUL in date rejected");
    Check(StrcWriter::Encode(withMetadata([](CatalogMetadata& m) { m.CreatedUtc = "not an ISO date"; })).HasValue(),
          "free-text non-ISO date accepted on encode");

    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();
    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.DistancePc = 0.0F; }), "stars[0].distance_pc", "present 0.0 distance rejected on encode");
    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.DistancePc = -5.0F; }), "stars[0].distance_pc", "negative present distance rejected");
    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.DistancePc = infVal; }), "stars[0].distance_pc", "inf distance rejected");
    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.DistancePc = nanVal; }), "stars[0].distance_pc", "NaN distance rejected");

    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.SpectralType = static_cast<SpectralType>(8); }), "stars[0].spectral_type", "spectral 8 rejected");
    CheckEncodeFailure(withStar(1, [](StarRecord& s) { s.SpectralType = static_cast<SpectralType>(256); }), "stars[1].spectral_type", "spectral 256 rejected");
    Check(StrcWriter::Encode(withStar(0, [](StarRecord& s) { s.SpectralType = SpectralType::Unknown; })).HasValue(), "spectral 255 accepted");

    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.Flags = static_cast<StarFlags>(2); }), "stars[0].flags", "flag bit 1 rejected");
    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.Flags = static_cast<StarFlags>(0x80000001u); }), "stars[0].flags", "flag bit 31 rejected");

    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.Direction = Vector3{0.0F, 0.0F, 0.0F}; }), "stars[0].direction", "zero direction rejected");
    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.Direction = Vector3{nanVal, 0.0F, 1.0F}; }), "stars[0].direction", "NaN direction component rejected");
    CheckEncodeFailure(withStar(2, [](StarRecord& s) { s.Direction = Vector3{2.0F, 0.0F, 0.0F}; }), "stars[2].direction", "length-2 direction rejected");

    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.ApparentMagnitude = infVal; }), "stars[0].apparent_magnitude", "inf magnitude rejected");
    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.Color = Color3{1.0F, -0.01F, 1.0F}; }), "stars[0].color", "negative color rejected");
    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.Color = Color3{nanVal, 1.0F, 1.0F}; }), "stars[0].color", "NaN color rejected");
    Check(StrcWriter::Encode(withStar(0, [](StarRecord& s) { s.Color = Color3{3.0F, 0.0F, 10.0F}; })).HasValue(), "HDR color > 1 accepted");
    CheckEncodeFailure(withStar(0, [](StarRecord& s) { s.TemperatureK = 0.0F; }), "stars[0].temperature_k", "zero temperature rejected");
    CheckEncodeFailure(withStar(0, [&](StarRecord& s) { s.TemperatureK = -1.0F; }), "stars[0].temperature_k", "negative temperature rejected");

    CheckEncodeFailure(withMetadata([](CatalogMetadata& m) { m.Rotation.X = -0.5F; }), "header.rotation", "negative rotation rejected");
    CheckEncodeFailure(withMetadata([](CatalogMetadata& m) { m.Rotation.Z = 360.5F; }), "header.rotation", "rotation > 360 rejected");
    CheckEncodeFailure(withMetadata([&](CatalogMetadata& m) { m.Rotation.Y = nanVal; }), "header.rotation", "NaN rotation rejected");
    Check(StrcWriter::Encode(withMetadata([](CatalogMetadata& m) { m.Rotation = EulerDegrees{0.0F, 360.0F, 180.0F}; })).HasValue(),
          "rotation boundary 0 and 360 accepted");

    for (std::size_t i = 0; i < 8; ++i)
    {
        CheckEncodeFailure(withMetadata([&](CatalogMetadata& m) { m.GenerationParams[i] = infVal; }), "header.gen_params",
                           "non-finite gen_param index " + std::to_string(i) + " rejected on encode");
    }
    Check(StrcWriter::Encode(withMetadata([](CatalogMetadata& m) { m.GenerationParams[0] = -50.0F; })).HasValue(),
          "negative finite gen_param accepted");
}

} // namespace

int main()
{
    TestGoldenFixtures();
    TestRoundTripAndMappings();
    TestNegativeDecode();
    TestNegativeEncode();

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " StrcCodecTests checks failed\n";
        return 1;
    }

    std::cout << "StrcCodecTests: all " << Checks << " checks passed\n";
    return 0;
}
