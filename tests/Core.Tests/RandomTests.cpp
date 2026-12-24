#include "../../src/Core/Generation/IntegerHash.h"
#include "../../src/Core/Generation/PcgStream.h"
#include "../../src/Core/Generation/SphereSampler.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace
{
using namespace TheStars;

int Failures = 0;
int Checks = 0;

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

constexpr std::array<std::uint32_t, 6> kPcgGoldenSeeds{
    0x00000000U, 0x00000001U, 0x0000002AU, 0x00003039U, 0x7FFFFFFFU, 0xFFFFFFFFU};

constexpr std::array<std::array<std::uint32_t, 8>, 6> kPcgUint32Golden{{
    { 0x07BB2FE2U, 0x22B6B6BCU, 0x3BF6E0B1U, 0x572F7439U, 0x86FC4DDCU, 0x34659162U, 0x68794667U, 0xDDE7C4D9U },
    { 0x9031965FU, 0x68879918U, 0x90B1BF09U, 0x50B33943U, 0x71ADBBD6U, 0x918693EDU, 0xFB4D336AU, 0xC456468DU },
    { 0xE7CCBDE2U, 0xA92D07B6U, 0xE9A17EE1U, 0xAF0D057DU, 0xC429CFE3U, 0x46B035CDU, 0x345E4354U, 0x8829A131U },
    { 0x15ADCB66U, 0x76941145U, 0x567A5E7FU, 0xC4F11356U, 0x48424310U, 0x5B443EA8U, 0xADC7D198U, 0xEC93EEBFU },
    { 0x1048F525U, 0x37BE25FAU, 0x589A7A6FU, 0xD9417988U, 0x505F04C6U, 0x57B0908FU, 0xA0429012U, 0xA2438DCCU },
    { 0x7345F343U, 0xC8D8C9F3U, 0x2B9A879AU, 0x570E0185U, 0xB905C798U, 0xAD1A3916U, 0x1F40B48EU, 0xE602EA12U },
}};

constexpr std::array<std::array<std::uint32_t, 8>, 2> kPcgFloatBitsGolden{{
    { 0x3CF765FCU, 0x3E0ADADBU, 0x3E6FDB83U, 0x3EAE5EE8U, 0x3F06FC4EU, 0x3E519646U, 0x3ED0F28DU, 0x3F5DE7C5U },
    { 0x3DAD6E5BU, 0x3EED2823U, 0x3EACF4BDU, 0x3F44F113U, 0x3E908486U, 0x3EB6887DU, 0x3F2DC7D2U, 0x3F6C93EFU },
}};

constexpr std::array<std::uint64_t, 4> kPcgUint64Golden12345{
    0x15ADCB6676941145ULL, 0x567A5E7FC4F11356ULL, 0x484243105B443EA8ULL, 0xADC7D198EC93EEBFULL};

constexpr std::array<std::uint32_t, 8> kHashUInt32Inputs{
    0x00000000U, 0x00000001U, 0x00000002U, 0x0000002AU, 0x00003039U, 0x7FFFFFFFU, 0x80000000U, 0xFFFFFFFFU};
constexpr std::array<std::uint32_t, 8> kHashUInt32Expected{
    0x00000000U, 0x108EF29BU, 0x211DE536U, 0x9655F3B1U, 0x3AC440C1U, 0x52700149U, 0x16C8005BU, 0x21A4E086U};

struct CombineCase { std::uint32_t Seed; std::uint32_t Value; std::uint32_t Expected; };
constexpr std::array<CombineCase, 6> kCombineGolden{{
    {0x00000000U, 0x00000000U, 0x07BB2FE2U},
    {0x00000000U, 0x00000001U, 0x39680862U},
    {0x00000001U, 0x00000000U, 0xA8BEEA3CU},
    {0x00003039U, 0x00010932U, 0x1CCF57AFU},
    {0xFFFFFFFFU, 0xFFFFFFFFU, 0x9C4EBB9CU},
    {0x80000000U, 0x7FFFFFFFU, 0x184A22B4U},
}};

struct Hash2Case { std::int32_t X; std::int32_t Y; std::uint32_t Seed; std::uint32_t Expected; };
constexpr std::array<Hash2Case, 5> kHash2DGolden{{
    {0, 0, 0x00000000U, 0x30BE035EU},
    {1, 2, 0x00000003U, 0xE81FCFF5U},
    {-1, 2, 0x00003039U, 0x266C5402U},
    {-10, -20, 0x0000002AU, 0x6320DEFBU},
    {-2147483647 - 1, 2147483647, 0xFFFFFFFFU, 0x7AA3C960U},
}};

struct Hash3Case { std::int32_t X; std::int32_t Y; std::int32_t Z; std::uint32_t Seed; std::uint32_t Expected; };
constexpr std::array<Hash3Case, 6> kHash3DGolden{{
    {0, 0, 0, 0x00000000U, 0x7FDDB461U},
    {1, 2, 3, 0x00000004U, 0x5EA434E5U},
    {-1, -2, -3, 0x00003039U, 0x29604A80U},
    {-10, 20, -30, 0x0000002AU, 0x3A99E2A5U},
    {-2147483647 - 1, 2147483647, -1, 0xFFFFFFFFU, 0x5A90B149U},
    {7, -7, 13, 0x80000000U, 0xE99AF509U},
}};

struct HashIndexCase { std::uint32_t Index; std::uint32_t Channel; std::uint32_t Seed; std::uint32_t Expected; };
constexpr std::array<HashIndexCase, 5> kHashIndexGolden{{
    {0x00000000U, 0x00000000U, 0x00000000U, 0x30BE035EU},
    {0x00000001U, 0x00000000U, 0x00003039U, 0xBD9F4733U},
    {0x00000001U, 0x00000001U, 0x00003039U, 0xAD105058U},
    {0x0000C350U, 0x00000002U, 0x00003039U, 0x64EC38AFU},
    {0xFFFFFFFFU, 0x00000003U, 0xFFFFFFFFU, 0x47146D13U},
}};

struct UnitFloatBitsCase { std::uint32_t Input; std::uint32_t ExpectedBits; };
constexpr std::array<UnitFloatBitsCase, 5> kHashUnitFloatGolden{{
    {0x00000000U, 0x00000000U},
    {0xFFFFFFFFU, 0x3F800000U},
    {0x7FFFFFFFU, 0x3F000000U},
    {0x80000000U, 0x3F000000U},
    {0x12345678U, 0x3D91A2B4U},
}};

struct MarsagliaGoldenCase { float U; float V; std::array<std::uint32_t, 3> Bits; };
constexpr std::array<MarsagliaGoldenCase, 6> kMarsagliaGolden{{
    {0.25F, 0.5F, {0xBF5DB3D7U, 0x00000000U, 0x3F000000U}},
    {0.2F, 0.3F, {0xBF54D59CU, 0xBF0DE3BCU, 0xBD23D700U}},
    {0.8F, 0.25F, {0x3F3FD8AAU, 0xBF1FDF38U, 0xBE6147B0U}},
    {0.75F, 0.125F, {0x3EDDB3D7U, 0xBF2646E1U, 0xBF200000U}},
    {0.1F, 0.5F, {0xBF75C28FU, 0x00000000U, 0xBE8F5C2CU}},
    {0.5F, 0.75F, {0x00000000U, 0x3F5DB3D7U, 0x3F000000U}},
}};

struct SampleGoldenCase { std::uint32_t Trials; std::array<std::uint32_t, 3> Bits; };
constexpr std::array<SampleGoldenCase, 4> kSampleGoldenSeed0{{
    {2U, {0xBF558F0AU, 0xBF001D35U, 0x3E6D2A34U}},
    {1U, {0x3DB3F74EU, 0xBF737775U, 0x3E97B59CU}},
    {1U, {0xBE76427AU, 0x3F75BCAEU, 0xBE137668U}},
    {1U, {0xBEB6D81CU, 0x3E9C0ECAU, 0x3F6207A4U}},
}};
constexpr std::array<SampleGoldenCase, 4> kSampleGoldenSeed12345{{
    {1U, {0xBF6ABA7BU, 0xBDA6672DU, 0xBEC80F20U}},
    {1U, {0xBF0126B8U, 0x3F567034U, 0x3E565EECU}},
    {1U, {0xBF3E3D7BU, 0xBEFABC8BU, 0x3EE97940U}},
    {1U, {0x3E8F0907U, 0x3F299E5CU, 0xBF31E818U}},
}};

constexpr std::uint64_t kCorpusGoldenDigest = 0x47DE1CA0C58D3B8CULL;

std::uint64_t FnvMixWord(std::uint64_t hash, std::uint32_t word) noexcept
{
    return (hash ^ static_cast<std::uint64_t>(word)) * 0x100000001B3ULL;
}

std::uint64_t ComputeCorpusDigest()
{
    std::uint64_t digest = 0xCBF29CE484222325ULL;
    PcgStream a(12345U);
    PcgStream b(0xFFFFFFFFU);
    for (int i = 0; i < 65536; ++i)
    {
        digest = FnvMixWord(digest, a.NextUInt32());
        if (i < 4096)
        {
            digest = FnvMixWord(digest, std::bit_cast<std::uint32_t>(b.NextFloat()));
        }
    }
    for (std::int32_t x = -32; x < 32; ++x)
    {
        for (std::int32_t y = -32; y < 32; ++y)
        {
            digest = FnvMixWord(digest, Hash3D(x, y, x - y, 0x12345678U));
        }
    }
    for (std::uint32_t i = 0; i < 4096U; ++i)
    {
        for (std::uint32_t c = 0; c < 4U; ++c)
        {
            digest = FnvMixWord(digest, HashIndex(i, c, 0x9E3779B9U));
        }
    }
    for (std::uint32_t i = 0; i < 1024U; ++i)
    {
        const std::uint32_t h = HashUInt32(i * 2654435761U);
        digest = FnvMixWord(digest, std::bit_cast<std::uint32_t>(HashToUnitFloat(h)));
    }
    return digest;
}

void TestPcgStream()
{
    for (std::size_t s = 0; s < kPcgGoldenSeeds.size(); ++s)
    {
        PcgStream stream(kPcgGoldenSeeds[s]);
        for (std::size_t i = 0; i < 8; ++i)
        {
            Check(stream.NextUInt32() == kPcgUint32Golden[s][i], "PcgStream NextUInt32 golden row " + std::to_string(s) + " index " + std::to_string(i));
        }
    }

    const std::array<std::uint32_t, 2> floatSeeds{0U, 12345U};
    for (std::size_t row = 0; row < floatSeeds.size(); ++row)
    {
        PcgStream stream(floatSeeds[row]);
        for (std::size_t i = 0; i < 8; ++i)
        {
            const float value = stream.NextFloat();
            Check(std::isfinite(value) && value >= 0.0F && value <= 1.0F, "NextFloat closed [0,1] range");
            Check(std::bit_cast<std::uint32_t>(value) == kPcgFloatBitsGolden[row][i], "NextFloat bit-exact golden");
        }
    }

    PcgStream u64Stream(12345U);
    for (const std::uint64_t expected : kPcgUint64Golden12345)
    {
        Check(u64Stream.NextUInt64() == expected, "NextUInt64 golden seed 12345");
    }

    PcgStream twinA(77U);
    PcgStream twinB(77U);
    for (int i = 0; i < 16; ++i)
    {
        Check(twinA.NextUInt64() == ((static_cast<std::uint64_t>(twinB.NextUInt32()) << 32U) | twinB.NextUInt32()), "NextUInt64 order matches two NextUInt32 calls");
    }

    PcgStream defaultStream;
    PcgStream zeroSeedStream(0U);
    for (int i = 0; i < 16; ++i)
    {
        Check(defaultStream.NextUInt32() == zeroSeedStream.NextUInt32(), "Default PcgStream seed equals explicit seed 0");
    }

    PcgStream copied(12345U);
    for (int i = 0; i < 5; ++i)
    {
        (void)copied.NextUInt32();
    }
    PcgStream copy = copied;
    for (int i = 0; i < 32; ++i)
    {
        Check(copied.NextUInt32() == copy.NextUInt32(), "Copied stream cursor is independent and identical");
    }

    PcgStream isolated(12345U);
    PcgStream other(999U);
    PcgStream reference(12345U);
    for (int i = 0; i < 10; ++i)
    {
        for (int j = 0; j < 5; ++j)
        {
            (void)other.NextUInt32();
        }
        Check(isolated.NextUInt32() == reference.NextUInt32(), "Interleaved other stream does not perturb isolated cursor");
    }

    PcgStream seedA(12345U);
    PcgStream seedB(12346U);
    Check(seedA.NextUInt32() != seedB.NextUInt32(), "Different adjacent seeds produce different first uint32");
    PcgStream fStream(54321U);
    PcgStream uStream(54321U);
    for (int i = 0; i < 100000; ++i)
    {
        const float f = fStream.NextFloat();
        Check(f >= 0.0F && f <= 1.0F && std::isfinite(f), "Large sample NextFloat range and finite");
        if (i < 64)
        {
            Check(std::bit_cast<std::uint32_t>(f) == std::bit_cast<std::uint32_t>(HashToUnitFloat(uStream.NextUInt32())), "NextFloat matches HashToUnitFloat conversion rule");
        }
        else
        {
            (void)uStream.NextUInt32();
        }
    }
}

void TestIntegerHash()
{
    for (std::size_t i = 0; i < kHashUInt32Inputs.size(); ++i)
    {
        Check(HashUInt32(kHashUInt32Inputs[i]) == kHashUInt32Expected[i], "HashUInt32 golden");
    }
    for (const CombineCase& c : kCombineGolden)
    {
        Check(HashCombine(c.Seed, c.Value) == c.Expected, "HashCombine golden");
    }
    for (const Hash2Case& c : kHash2DGolden)
    {
        Check(Hash2D(c.X, c.Y, c.Seed) == c.Expected, "Hash2D golden");
    }
    for (const Hash3Case& c : kHash3DGolden)
    {
        Check(Hash3D(c.X, c.Y, c.Z, c.Seed) == c.Expected, "Hash3D golden");
    }
    for (const HashIndexCase& c : kHashIndexGolden)
    {
        Check(HashIndex(c.Index, c.Channel, c.Seed) == c.Expected, "HashIndex golden");
    }
    for (const UnitFloatBitsCase& c : kHashUnitFloatGolden)
    {
        Check(std::bit_cast<std::uint32_t>(HashToUnitFloat(c.Input)) == c.ExpectedBits, "HashToUnitFloat bits golden");
    }

    Check(HashUInt32(0U) == 0U, "PCG permutation maps zero to zero (bijection)");
    Check(Hash3D(0, 0, 0, 0U) != 0U, "Seed-mixed Hash3D origin hash is nonzero");
    Check(Hash2D(-1, -2, 99U) == Hash2D(-1, -2, 99U), "Hash2D deterministic pure call");
    Check(Hash3D(-1, -2, -3, 99U) != Hash3D(1, 2, 3, 99U), "Negative vs positive lattice coordinates differ");
    Check(Hash3D(1, 2, 3, 99U) != Hash3D(1, 2, 3, 100U), "Hash3D seed changes output");

    for (std::int32_t x = -16; x <= 16; ++x)
    {
        for (std::int32_t y = -16; y <= 16; ++y)
        {
            const std::uint32_t h = Hash3D(x, y, x - y, 77U);
            const float u = HashToUnitFloat(h);
            Check(std::isfinite(u) && u >= 0.0F && u <= 1.0F, "HashToUnitFloat range over lattice");
        }
    }

    Check(ComputeCorpusDigest() == kCorpusGoldenDigest, "Large PCG/hash/float corpus FNV-1a-64 golden digest");
}

void TestMarsagliaPrimitive()
{
    for (const MarsagliaGoldenCase& c : kMarsagliaGolden)
    {
        const std::optional<Vector3> result = SphereSampler::TryMarsaglia(c.U, c.V);
        Check(result.has_value(), "TryMarsaglia interior point accepted");
        if (result.has_value())
        {
            Check(std::bit_cast<std::uint32_t>(result->X) == c.Bits[0]
                && std::bit_cast<std::uint32_t>(result->Y) == c.Bits[1]
                && std::bit_cast<std::uint32_t>(result->Z) == c.Bits[2],
                "TryMarsaglia direction component bits golden");
            Check(result->IsFinite() && std::fabs(result->LengthSquared() - 1.0F) <= 1e-4F, "TryMarsaglia unit length within 1e-4");
        }
    }

    const std::array<std::array<float, 2>, 8> rejectedPairs{{
        {0.5F, 0.5F}, // center s == 0
        {0.1F, 0.2F}, // circle boundary (-0.8, -0.6)
        {0.0F, 0.5F}, // u boundary maps x = -1
        {1.0F, 0.5F}, // u boundary maps x = +1
        {0.5F, 0.0F}, // v boundary maps y = -1
        {0.5F, 1.0F}, // v boundary maps y = +1
        {0.0F, 0.0F}, // corner
        {1.0F, 1.0F}, // corner
    }};
    for (const auto& pair : rejectedPairs)
    {
        Check(!SphereSampler::TryMarsaglia(pair[0], pair[1]).has_value(), "Deterministic rejection pair returns nullopt");
    }

    const std::array<float, 3> nonFinite{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    for (const float bad : nonFinite)
    {
        Check(!SphereSampler::TryMarsaglia(bad, 0.5F).has_value(), "Non-finite u rejected");
        Check(!SphereSampler::TryMarsaglia(0.5F, bad).has_value(), "Non-finite v rejected");
        Check(!SphereSampler::TryMarsaglia(bad, bad).has_value(), "Both non-finite rejected");
    }

    const float belowZero = std::nextafter(0.0F, -1.0F);
    const float aboveOne = std::nextafter(1.0F, 2.0F);
    Check(!SphereSampler::TryMarsaglia(belowZero, 0.5F).has_value(), "Finite u just below 0 rejected");
    Check(!SphereSampler::TryMarsaglia(aboveOne, 0.5F).has_value(), "Finite u just above 1 rejected");
    Check(!SphereSampler::TryMarsaglia(0.5F, belowZero).has_value(), "Finite v just below 0 rejected");
    Check(!SphereSampler::TryMarsaglia(0.5F, aboveOne).has_value(), "Finite v just above 1 rejected");

    Check(SphereSampler::TryMarsaglia(0.5F, 0.499F).has_value() || SphereSampler::TryMarsaglia(0.5F, 0.501F).has_value(), "Points near degenerate center off-axis accepted");
    const auto nearZero = SphereSampler::TryMarsaglia(0.5F + 1e-4F, 0.5F);
    Check(nearZero.has_value() && std::fabs(nearZero->X) > 0.0F, "Non-degenerate tiny radius direction has nonzero horizontal component");
}

void CheckStreamSampleGolden(std::uint32_t seed, const std::array<SampleGoldenCase, 4>& expected, const std::string& label)
{
    PcgStream stream(seed);
    PcgStream reference(seed);
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const Vector3 direction = SphereSampler::Sample(stream);
        Check(direction.IsFinite(), label + " sampled direction finite");
        Check(std::fabs(direction.LengthSquared() - 1.0F) <= 1e-4F, label + " sampled direction unit length");
        Check(std::bit_cast<std::uint32_t>(direction.X) == expected[i].Bits[0]
            && std::bit_cast<std::uint32_t>(direction.Y) == expected[i].Bits[1]
            && std::bit_cast<std::uint32_t>(direction.Z) == expected[i].Bits[2],
            label + " sampled direction bits match independent golden");

        const std::uint64_t draws = static_cast<std::uint64_t>(expected[i].Trials) * 2ULL;
        for (std::uint64_t d = 0; d < draws; ++d)
        {
            (void)reference.NextUInt32();
        }
        PcgStream streamProbe = stream;
        PcgStream referenceProbe = reference;
        Check(streamProbe.NextUInt32() == referenceProbe.NextUInt32(), label + " stream cursor advanced exact 2*trials draws");
    }
}

void TestStreamSamplerAndDistribution()
{
    CheckStreamSampleGolden(0U, kSampleGoldenSeed0, "seed 0 stream sample");
    CheckStreamSampleGolden(12345U, kSampleGoldenSeed12345, "seed 12345 stream sample");

    PcgStream seedZero(0U);
    (void)SphereSampler::Sample(seedZero);
    Check(seedZero.NextUInt32() == kPcgUint32Golden[0][4], "Seed 0 first sample consumes exactly 2 pairs (4 draws) after 1 rejection");

    PcgStream isoA(42U);
    PcgStream isoB(43U);
    const Vector3 dirA1 = SphereSampler::Sample(isoA);
    const Vector3 dirB1 = SphereSampler::Sample(isoB);
    PcgStream isoARepeat(42U);
    const Vector3 dirA2 = SphereSampler::Sample(isoARepeat);
    Check(dirA1 == dirA2, "Same seed stream sampling identical directions");
    Check(!(dirA1 == dirB1), "Different seed stream sampling different first directions");

    constexpr int sampleCount = 65536;
    for (const std::uint32_t seed : {12345U, 42U})
    {
        PcgStream stream(seed);
        std::array<int, 8> octants{};
        double sumX = 0.0;
        double sumY = 0.0;
        double sumZ = 0.0;
        for (int i = 0; i < sampleCount; ++i)
        {
            const Vector3 d = SphereSampler::Sample(stream);
            Check(d.IsFinite(), "Distribution direction finite");
            Check(std::fabs(d.LengthSquared() - 1.0F) <= 1e-4F, "Distribution direction unit length");
            Check(d.X >= -1.0F && d.X <= 1.0F && d.Y >= -1.0F && d.Y <= 1.0F && d.Z >= -1.0F && d.Z <= 1.0F, "Distribution direction components bounded");
            const int octant = (d.X < 0.0F ? 4 : 0) | (d.Y < 0.0F ? 2 : 0) | (d.Z < 0.0F ? 1 : 0);
            ++octants[static_cast<std::size_t>(octant)];
            sumX += static_cast<double>(d.X);
            sumY += static_cast<double>(d.Y);
            sumZ += static_cast<double>(d.Z);
        }

        for (const int count : octants)
        {
            Check(count >= 6553 && count <= 9830, "Fixed octant count within [6553, 9830]");
        }
        Check(std::fabs(sumX / sampleCount) <= 0.01, "Fixed mean X within [-0.01, 0.01]");
        Check(std::fabs(sumY / sampleCount) <= 0.01, "Fixed mean Y within [-0.01, 0.01]");
        Check(std::fabs(sumZ / sampleCount) <= 0.01, "Fixed mean Z within [-0.01, 0.01]");
    }
}

std::string HexU32(std::uint32_t value)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::string text(10, '0');
    text[0] = '0';
    text[1] = 'x';
    for (int i = 0; i < 8; ++i)
    {
        const unsigned shift = static_cast<unsigned>((7 - i) * 4);
        text[static_cast<std::size_t>(2 + i)] = digits[(value >> shift) & 0xFU];
    }
    return text;
}

std::string HexU64(std::uint64_t value)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::string text(18, '0');
    text[0] = '0';
    text[1] = 'x';
    for (int i = 0; i < 16; ++i)
    {
        const unsigned shift = static_cast<unsigned>((15 - i) * 4);
        text[static_cast<std::size_t>(2 + i)] = digits[(value >> shift) & 0xFU];
    }
    return text;
}

void PrintGolden()
{
    const std::array<std::uint32_t, 8> dumpSeeds{0U, 1U, 42U, 12345U, 0x7FFFFFFFU, 0x80000000U, 0xDEADBEEFU, 0xFFFFFFFFU};
    for (const std::uint32_t seed : dumpSeeds)
    {
        PcgStream u32Stream(seed);
        PcgStream floatStream(seed);
        PcgStream u64Stream(seed);
        std::cout << "PCG_U32 " << HexU32(seed);
        for (int i = 0; i < 16; ++i)
        {
            std::cout << ' ' << HexU32(u32Stream.NextUInt32());
        }
        std::cout << "\nPCG_F32BITS " << HexU32(seed);
        for (int i = 0; i < 8; ++i)
        {
            std::cout << ' ' << HexU32(std::bit_cast<std::uint32_t>(floatStream.NextFloat()));
        }
        std::cout << "\nPCG_U64 " << HexU32(seed);
        for (int i = 0; i < 4; ++i)
        {
            std::cout << ' ' << HexU64(u64Stream.NextUInt64());
        }
        std::cout << '\n';
    }

    for (std::uint32_t i = 0; i < 64U; ++i)
    {
        std::cout << "HASH_U32 " << HexU32(i * 747796405U) << ' ' << HexU32(HashUInt32(i * 747796405U)) << '\n';
    }

    std::uint64_t gridDigest = 0xCBF29CE484222325ULL;
    for (std::int32_t x = -64; x < 64; ++x)
    {
        for (std::int32_t y = -64; y < 64; ++y)
        {
            gridDigest = FnvMixWord(gridDigest, Hash3D(x, y, x * y, 12345U));
        }
    }
    std::cout << "HASH3D_GRID_DIGEST " << HexU64(gridDigest) << '\n';

    for (const std::uint32_t seed : {0U, 12345U})
    {
        PcgStream sampleStream(seed);
        for (int i = 0; i < 16; ++i)
        {
            const Vector3 d = SphereSampler::Sample(sampleStream);
            std::cout << "SAMPLE_DIR " << HexU32(seed) << ' ' << i
                << ' ' << HexU32(std::bit_cast<std::uint32_t>(d.X))
                << ' ' << HexU32(std::bit_cast<std::uint32_t>(d.Y))
                << ' ' << HexU32(std::bit_cast<std::uint32_t>(d.Z)) << '\n';
        }
    }
    std::cout << "CORPUS_DIGEST " << HexU64(ComputeCorpusDigest()) << '\n';
}
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--golden")
    {
        PrintGolden();
        return 0;
    }
    if (argc != 1)
    {
        std::cerr << "Usage: RandomTests.exe [--golden]\n";
        return 2;
    }

    TestPcgStream();
    TestIntegerHash();
    TestMarsagliaPrimitive();
    TestStreamSamplerAndDistribution();

    if (Failures != 0)
    {
        std::cerr << Failures << " RandomTests checks failed\n";
        return 1;
    }

    std::cout << "RandomTests: all checks passed (" << Checks << " checks)\n";
    return 0;
}
