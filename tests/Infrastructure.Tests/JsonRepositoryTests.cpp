#include "Application/Generation/RecipeLoader.h"
#include "Application/Generation/RecipeSaver.h"
#include "Application/Persistence/IFileSystem.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/SettingDescriptor.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace
{
using namespace TheStars;
using nlohmann::json;

int Failures = 0;
int Checks = 0;

void Check(bool condition, const std::string& message)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

ByteSpanOwner StringToBytes(const std::string& text)
{
    ByteSpanOwner bytes(text.size());
    if (!text.empty())
    {
        std::memcpy(bytes.data(), text.data(), text.size());
    }
    return bytes;
}

std::string ReadTextFile(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

bool WriteTextFile(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.close();
    return stream.good();
}

std::vector<std::string> SortedRequiredKeys(const json& obj)
{
    std::vector<std::string> keys;
    for (const auto& item : obj)
    {
        keys.push_back(item.get<std::string>());
    }
    std::sort(keys.begin(), keys.end());
    return keys;
}

std::vector<std::string> GenerationDescriptorIds()
{
    std::vector<std::string> ids;
    for (const SettingDescriptor& descriptor : AllSettingDescriptors())
    {
        const std::string id = descriptor.Id;
        if (id.rfind("generation.", 0) == 0)
        {
            ids.push_back(id);
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

struct TempDir
{
    std::filesystem::path Path;

    TempDir()
    {
        std::random_device device;
        const auto a = static_cast<unsigned long long>(device());
        const auto b = static_cast<unsigned long long>(device());
        Path = std::filesystem::temp_directory_path()
            / ("thestars_jsonrepo_" + std::to_string(a) + "_" + std::to_string(b));
        std::filesystem::create_directories(Path);
    }

    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(Path, ec);
    }
};

class FakeFileSystem final : public IFileSystem
{
public:
    Result<ByteSpanOwner> Read(const std::filesystem::path& path) const override
    {
        ReadPaths.push_back(path);
        if (ReadFailure.has_value())
        {
            return Result<ByteSpanOwner>::Failure(*ReadFailure);
        }
        const auto it = Files.find(path.generic_string());
        if (it == Files.end())
        {
            return Result<ByteSpanOwner>::Failure(Error{ErrorCode::FileReadFailed, "Fake missing file", path});
        }
        return Result<ByteSpanOwner>::Success(it->second);
    }

    Result<None> WriteAtomic(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes,
        bool overwrite) const override
    {
        WriteCount += 1;
        LastWritePath = path;
        LastWriteOverwrite = overwrite;
        LastWriteBytes.assign(bytes.begin(), bytes.end());
        if (WriteFailure.has_value())
        {
            return Result<None>::Failure(*WriteFailure);
        }
        if (!overwrite && Files.find(path.generic_string()) != Files.end())
        {
            return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "Fake overwrite refused", path, std::string("overwrite")});
        }
        Files[path.generic_string()] = LastWriteBytes;
        return Result<None>::Success();
    }

    Result<std::vector<std::filesystem::path>> Enumerate(
        const std::filesystem::path& folder,
        const std::string&) const override
    {
        std::vector<std::filesystem::path> out;
        for (const auto& pair : Files)
        {
            const std::filesystem::path p(pair.first);
            if (p.parent_path() == folder)
            {
                out.push_back(p);
            }
        }
        return Result<std::vector<std::filesystem::path>>::Success(std::move(out));
    }

    Result<bool> Exists(const std::filesystem::path& path) const override
    {
        return Result<bool>::Success(Files.find(path.generic_string()) != Files.end());
    }

    mutable std::vector<std::filesystem::path> ReadPaths;
    mutable ByteSpanOwner LastWriteBytes;
    mutable std::filesystem::path LastWritePath;
    mutable bool LastWriteOverwrite = false;
    mutable int WriteCount = 0;
    mutable std::map<std::string, ByteSpanOwner> Files;
    std::optional<Error> ReadFailure;
    std::optional<Error> WriteFailure;
};

void ExpectRepoAndLoaderFailure(
    JsonRecipeRepository& repo,
    const std::filesystem::path& path,
    const std::string& label,
    ErrorCode expectedCode,
    const std::optional<std::string>& expectedField = std::nullopt)
{
    auto direct = repo.Load(path);
    Check(!direct.HasValue() && direct.HasError(), label + " (repo.Load must fail without value)");
    if (direct.HasError())
    {
        Check(direct.Error().Code == expectedCode,
              label + " (repo.Load code expected " + std::to_string(static_cast<unsigned>(expectedCode))
                  + " got " + std::to_string(static_cast<unsigned>(direct.Error().Code)) + " msg=" + direct.Error().Message + ")");
        Check(direct.Error().Path.has_value() && direct.Error().Path.value() == path,
              label + " (repo.Load error Path set)");
        if (expectedField.has_value())
        {
            Check(direct.Error().Field == expectedField,
                  label + " (repo.Load field expected '" + *expectedField + "' got '"
                      + direct.Error().Field.value_or("<none>") + "')");
        }
    }

    RecipeLoader loader(repo);
    auto viaLoader = loader.Load(path);
    Check(!viaLoader.HasValue() && viaLoader.HasError(), label + " (RecipeLoader must fail)");
    if (direct.HasError() && viaLoader.HasError())
    {
        Check(direct.Error() == viaLoader.Error(), label + " (RecipeLoader propagates repo error unchanged)");
    }
}

void WriteAndExpectFailure(
    JsonRecipeRepository& repo,
    const std::filesystem::path& dir,
    const std::string& label,
    const std::string& jsonText,
    ErrorCode expectedCode,
    const std::optional<std::string>& expectedField = std::nullopt)
{
    static int sequence = 0;
    ++sequence;
    std::string safeName = label;
    for (char& ch : safeName)
    {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
        if (!ok)
        {
            ch = '_';
        }
    }
    const std::filesystem::path path = dir / (safeName + "_" + std::to_string(sequence) + ".json");
    Check(WriteTextFile(path, jsonText), label + " (wrote test JSON file)");
    ExpectRepoAndLoaderFailure(repo, path, label, expectedCode, expectedField);
}
} // namespace

int main()
{
    const std::filesystem::path sourceRoot = std::filesystem::path(THESTARS_SOURCE_DIR);
    const std::filesystem::path dataDir = std::filesystem::path(THESTARS_TEST_DATA_DIR);
    const std::filesystem::path assetDefaultPath = sourceRoot / "assets" / "config" / "default.recipe.json";
    const std::filesystem::path testDefaultPath = dataDir / "default.recipe.json";
    const std::filesystem::path schemaPath = sourceRoot / "assets" / "config" / "recipe.schema.json";

    const std::string assetText = ReadTextFile(assetDefaultPath);
    const std::string testText = ReadTextFile(testDefaultPath);

    Check(!assetText.empty(), "assets/config/default.recipe.json exists and is non-empty");
    Check(assetText == testText, "tests/data/default.recipe.json is byte-identical to asset default recipe");

    TempDir temp;
    Check(std::filesystem::is_directory(temp.Path), "Test temp directory created");
    WindowsFileSystem fs;
    JsonRecipeRepository repo(fs);

    {
        const json schema = json::parse(ReadTextFile(schemaPath));
        Check(schema.is_object(), "recipe.schema.json parses as JSON object");
        Check(schema.value("$schema", std::string{}).find("2020-12") != std::string::npos, "Schema uses Draft 2020-12");
        Check(schema.value("type", std::string{}) == "object", "Schema root type object");
        Check(schema.value("additionalProperties", true) == false, "Schema root additionalProperties false");

        const std::vector<std::string> expectedRootReq = {"algorithmVersion", "schemaVersion", "settings"};
        Check(SortedRequiredKeys(schema.at("required")) == expectedRootReq, "Schema root required keys exact");

        const json& settingsSchema = schema.at("properties").at("settings");
        Check(settingsSchema.value("type", std::string{}) == "object", "Schema settings type object");
        Check(settingsSchema.value("additionalProperties", true) == false, "Schema settings additionalProperties false");

        const std::vector<std::string> expectedIds = GenerationDescriptorIds();
        Check(expectedIds.size() == 22, "Exactly 22 generation descriptors");
        Check(SortedRequiredKeys(settingsSchema.at("required")) == expectedIds, "Schema settings required keys match all 22 descriptor IDs");

        int checkedDescriptors = 0;
        for (const SettingDescriptor& descriptor : AllSettingDescriptors())
        {
            const std::string id = descriptor.Id;
            if (id.rfind("generation.", 0) != 0)
            {
                continue;
            }
            ++checkedDescriptors;
            Check(settingsSchema.at("properties").contains(id), "Schema properties contains " + id);
            const json& fieldSchema = settingsSchema.at("properties").at(id);
            const std::string expectedType = descriptor.Type == SettingValueType::Integer ? "integer" : "number";
            Check(fieldSchema.value("type", std::string{}) == expectedType, "Schema type matches descriptor for " + id);
            Check(fieldSchema.at("minimum").get<double>() == descriptor.Minimum &&
                      fieldSchema.at("maximum").get<double>() == descriptor.Maximum,
                  "Schema bounds match canonical descriptor for " + id);
        }
        Check(checkedDescriptors == 22, "Validated all 22 descriptors against schema");
    }

    {
        auto loadedAsset = repo.Load(assetDefaultPath);
        Check(loadedAsset.HasValue(), "Repository loads default asset recipe");
        if (loadedAsset.HasValue())
        {
            Check(loadedAsset.Value() == GenerationRecipe{}, "Loaded asset default recipe equals GenerationRecipe{} defaults");
        }
        auto loadedTest = repo.Load(testDefaultPath);
        Check(loadedTest.HasValue() && loadedTest.Value() == GenerationRecipe{}, "Repository loads test default fixture equal to defaults");

        const std::filesystem::path roundTripPath = temp.Path / "round_trip_default.recipe.json";
        auto saved = repo.Save(roundTripPath, loadedAsset.Value(), false);
        Check(saved.HasValue(), "Repository saves default recipe atomically to temp path");
        const std::string savedText = ReadTextFile(roundTripPath);
        if (savedText != assetText)
        {
            std::cerr << "ROUND_TRIP_SAVED_BEGIN\n" << savedText << "ROUND_TRIP_SAVED_END\n";
        }
        Check(savedText == assetText, "Saved default recipe bytes are byte-identical to default fixture (golden round-trip)");
        auto reloaded = repo.Load(roundTripPath);
        Check(reloaded.HasValue() && reloaded.Value() == GenerationRecipe{}, "Reloaded round-trip recipe equals defaults");

        RecipeLoader loader(repo);
        RecipeSaver saver(repo);
        GenerationRecipe custom;
        custom.Settings.Seed = 777;
        custom.Settings.Count = 4096;
        custom.Settings.HeroCount = 64;
        custom.Settings.MinMagnitude = 0.5F;
        custom.Settings.MaxMagnitude = 9.25F;
        custom.Settings.MainSequenceStrength = 0.65F;
        custom.Settings.RedGiantFrequency = 0.12F;
        custom.Settings.ColorSaturation = 1.4F;
        custom.Settings.MagnitudeBias = 0.31F;
        custom.Settings.PopulationBias = -0.2F;
        custom.Settings.Clustering = 0.7F;
        custom.Settings.DiscFlatness = 0.75F;
        custom.Settings.DiscFalloff = 4.5F;
        custom.Settings.BandBoost = 1.25F;
        custom.Settings.BandSharpness = 15.0F;
        custom.Settings.BulgeIntensity = 3.5F;
        custom.Settings.BulgeWidth = 0.4F;
        custom.Settings.BulgeHeight = 0.6F;
        custom.Settings.BulgeSoftness = 0.25F;
        custom.Settings.BulgeNoiseScale = 12.0F;
        custom.Settings.BulgeNoiseStrength = 0.3F;
        const std::filesystem::path customPath = temp.Path / "custom.recipe.json";
        auto customSave = saver.Save(customPath, custom, false);
        Check(customSave.HasValue(), "RecipeSaver saves custom recipe through JsonRecipeRepository");
        auto customLoad = loader.Load(customPath);
        Check(customLoad.HasValue() && customLoad.Value() == custom, "Use-case round-trip preserves every custom recipe field exactly");

        const json base = json::parse(assetText);
        auto expectJsonFail = [&](const std::string& label, json doc, ErrorCode code,
                                  const std::optional<std::string>& field = std::nullopt) {
            WriteAndExpectFailure(repo, temp.Path, label, doc.dump(), code, field);
        };

        WriteAndExpectFailure(repo, temp.Path, "empty_file", "", ErrorCode::InvalidSettings);
        WriteAndExpectFailure(repo, temp.Path, "truncated_brace", "{", ErrorCode::InvalidSettings);
        WriteAndExpectFailure(repo, temp.Path, "trailing_garbage", assetText + " garbage", ErrorCode::InvalidSettings);
        WriteAndExpectFailure(repo, temp.Path, "root_array", "[]", ErrorCode::InvalidSettings, std::string("recipe"));
        WriteAndExpectFailure(repo, temp.Path, "root_number", "42", ErrorCode::InvalidSettings, std::string("recipe"));
        WriteAndExpectFailure(repo, temp.Path, "root_empty_obj", "{}", ErrorCode::InvalidSettings, std::string("schemaVersion"));

        for (const char* key : {"schemaVersion", "algorithmVersion", "settings"})
        {
            json doc = base;
            doc.erase(key);
            expectJsonFail(std::string("missing_root_") + key, doc, ErrorCode::InvalidSettings, std::string(key));
        }
        {
            json doc = base;
            doc["unknownRootKey"] = 1;
            expectJsonFail("unknown_root_key", doc, ErrorCode::InvalidSettings, std::string("unknownRootKey"));
        }
        for (const char* badSettings : {R"([])", "1", "null", R"("text")"}) {
            json doc = base;
            doc["settings"] = json::parse(badSettings);
            expectJsonFail(std::string("bad_settings_container_") + badSettings, doc, ErrorCode::InvalidSettings, std::string("settings"));
        }

        for (const std::string& id : GenerationDescriptorIds())
        {
            json doc = base;
            doc["settings"].erase(id);
            expectJsonFail("missing_setting_" + id, doc, ErrorCode::InvalidSettings, id);
        }
        {
            json doc = base;
            doc["settings"]["generation.unknownExtra"] = 1;
            expectJsonFail("unknown_setting_key", doc, ErrorCode::InvalidSettings, std::string("generation.unknownExtra"));
        }

        for (const std::string& intId : {"generation.seed", "generation.count", "generation.heroCount"})
        {
            for (const std::string& badVal : {R"("16")", "true", "false", "null", "[]", "{}", "16.0", "16.5"}) {
                json doc = base;
                doc["settings"][intId] = json::parse(badVal);
                expectJsonFail("bad_int_type_" + intId + "_" + badVal, doc, ErrorCode::InvalidSettings, intId);
            }
            {
                json doc = base;
                doc["settings"][intId] = 2147483648LL;
                expectJsonFail("int32_overflow_" + intId, doc, ErrorCode::InvalidSettings, intId);
            }
        }

        for (const std::string& floatId : {"generation.minMagnitude", "generation.bulgeWidth", "generation.maxMagnitude"}) {
            for (const std::string& badVal : {R"("0.5")", "true", "null", "[]", "{}"}) {
                json doc = base;
                doc["settings"][floatId] = json::parse(badVal);
                expectJsonFail("bad_float_type_" + floatId + "_" + badVal, doc, ErrorCode::InvalidSettings, floatId);
            }
            {
                json doc = base;
                doc["settings"][floatId] = 1e39;
                expectJsonFail("float_overflow_" + floatId, doc, ErrorCode::InvalidSettings, floatId);
            }
        }
        {
            std::string text = assetText;
            const std::string needle = "\"generation.minMagnitude\": -1.0";
            const std::size_t pos = text.find(needle);
            Check(pos != std::string::npos, "Found minMagnitude key in fixture for overflow injection");
            text.replace(pos, needle.size(), "\"generation.minMagnitude\": 1e400");
            WriteAndExpectFailure(repo, temp.Path, "json_float_1e400_overflow", text, ErrorCode::InvalidSettings, std::string("schemaVersion"));
        }
        WriteAndExpectFailure(repo, temp.Path, "nan_literal", R"({"schemaVersion": 1, "algorithmVersion": 1, "settings": NaN})", ErrorCode::InvalidSettings);
        WriteAndExpectFailure(repo, temp.Path, "infinity_literal", R"({"schemaVersion": 1, "algorithmVersion": 1, "settings": Infinity})", ErrorCode::InvalidSettings);

        {
            struct RangeCase { const char* Label; const char* Key; double Value; const char* ExpectedField; };
            const RangeCase cases[] = {
                {"count_zero", "generation.count", 0.0, "generation.count"},
                {"count_max_plus_one", "generation.count", 500001.0, "generation.count"},
                {"seed_negative", "generation.seed", -1.0, "generation.seed"},
                {"hero_too_small", "generation.heroCount", 15.0, "generation.heroCount"},
                {"hero_too_large", "generation.heroCount", 1025.0, "generation.heroCount"},
                {"min_mag_too_low", "generation.minMagnitude", -2.5, "generation.minMagnitude"},
                {"min_mag_too_high", "generation.minMagnitude", 3.5, "generation.minMagnitude"},
                {"saturation_too_low", "generation.colorSaturation", 0.1, "generation.colorSaturation"},
            };
            for (const RangeCase& rc : cases)
            {
                json doc = base;
                const std::string key = rc.Key;
                if (key == "generation.count" || key == "generation.seed" || key == "generation.heroCount")
                {
                    doc["settings"][rc.Key] = static_cast<int>(rc.Value);
                }
                else
                {
                    doc["settings"][rc.Key] = rc.Value;
                }
                expectJsonFail(rc.Label, doc, ErrorCode::InvalidSettings, std::string(rc.ExpectedField));
            }
        }
        {
            json doc = base;
            doc["settings"]["generation.maxMagnitude"] = 0.0;
            expectJsonFail("cross_field_magnitude_separation", doc, ErrorCode::InvalidSettings, std::string("generation.maxMagnitude"));
        }
        {
            json doc = base;
            doc["settings"]["generation.count"] = 100;
            doc["settings"]["generation.heroCount"] = 30;
            expectJsonFail("cross_field_hero_partition", doc, ErrorCode::InvalidSettings, std::string("generation.heroCount"));
        }

        for (const std::int64_t badSchema : {0LL, -1LL, 2LL, 99LL}) {
            json doc = base;
            doc["schemaVersion"] = badSchema;
            expectJsonFail("unsupported_schema_version_" + std::to_string(badSchema), doc,
                           ErrorCode::UnsupportedVersion, std::string("recipe.schemaVersion"));
        }
        {
            json doc = base;
            doc["schemaVersion"] = 18446744073709551615ULL;
            expectJsonFail("unsupported_schema_version_uint64_max", doc, ErrorCode::UnsupportedVersion, std::string("recipe.schemaVersion"));
            doc = base;
            doc["schemaVersion"] = 1.0;
            expectJsonFail("schema_version_float_literal", doc, ErrorCode::InvalidSettings, std::string("schemaVersion"));
            doc = base;
            doc["algorithmVersion"] = 2;
            expectJsonFail("root_algorithm_version_2", doc, ErrorCode::UnsupportedVersion, std::string("recipe.algorithmVersion"));
            doc = base;
            doc["algorithmVersion"] = 0;
            expectJsonFail("root_algorithm_version_0", doc, ErrorCode::UnsupportedVersion, std::string("recipe.algorithmVersion"));
            doc = base;
            doc["algorithmVersion"] = "1";
            expectJsonFail("root_algorithm_version_string", doc, ErrorCode::InvalidSettings, std::string("algorithmVersion"));
            doc = base;
            doc["settings"]["generation.algorithmVersion"] = 2;
            expectJsonFail("settings_algorithm_version_2", doc, ErrorCode::UnsupportedVersion, std::string("recipe.algorithmVersion"));
        }

        {
            const std::filesystem::path protectedPath = temp.Path / "protected.recipe.json";
            const std::string sentinel = "SENTINEL_PREVIOUS_FILE_BYTES\n";
            Check(WriteTextFile(protectedPath, sentinel), "Wrote sentinel file before invalid Save tests");

            GenerationRecipe invalid = GenerationRecipe{};
            invalid.Settings.Count = 0;
            auto badSave = repo.Save(protectedPath, invalid, true);
            Check(!badSave.HasValue() && badSave.Error().Code == ErrorCode::InvalidSettings &&
                      badSave.Error().Path == std::optional<std::filesystem::path>{protectedPath},
                  "Direct repository Save rejects invalid recipe with InvalidSettings and Path");
            Check(ReadTextFile(protectedPath) == sentinel, "Invalid repository Save preserves existing file bytes");

            auto badRecipeSaverSave = RecipeSaver(repo).Save(protectedPath, invalid, true);
            Check(!badRecipeSaverSave.HasValue() && ReadTextFile(protectedPath) == sentinel,
                  "RecipeSaver invalid Save preserves previous file bytes");

            auto refused = repo.Save(protectedPath, GenerationRecipe{}, false);
            Check(!refused.HasValue() && refused.Error().Code == ErrorCode::FileWriteFailed &&
                      refused.Error().Field == std::optional<std::string>{"overwrite"},
                  "Repository Save with overwrite=false onto existing file fails with overwrite field");
            Check(ReadTextFile(protectedPath) == sentinel, "Refused overwrite leaves previous file byte-identical");

            int tempLeftovers = 0;
            for (const auto& entry : std::filesystem::directory_iterator(temp.Path))
            {
                const std::string ext = entry.path().extension().string();
                if (ext == ".tmp")
                {
                    ++tempLeftovers;
                }
            }
            Check(tempLeftovers == 0, "No leftover .tmp files remain in temp directory after failed/succeeded saves");

            auto allowed = repo.Save(protectedPath, GenerationRecipe{}, true);
            Check(allowed.HasValue() && ReadTextFile(protectedPath) == assetText,
                  "Repository Save with overwrite=true atomically replaces previous file with canonical bytes");
        }
    }

    {
        FakeFileSystem fakeFs;
        const std::filesystem::path virtualPath = "virtual_recipe_only.json";
        fakeFs.Files[virtualPath.generic_string()] = StringToBytes(assetText);
        JsonRecipeRepository virtualRepo(fakeFs);
        auto loaded = virtualRepo.Load(virtualPath);
        Check(loaded.HasValue() && loaded.Value() == GenerationRecipe{} && fakeFs.ReadPaths.size() == 1,
              "JsonRecipeRepository.Load uses IFileSystem::Read rather than direct disk access");

        fakeFs.ReadFailure = Error{ErrorCode::FileReadFailed, "Injected read error", virtualPath, std::nullopt, std::nullopt, 123};
        auto readFail = virtualRepo.Load(virtualPath);
        Check(!readFail.HasValue() && readFail.Error() == *fakeFs.ReadFailure,
              "JsonRecipeRepository.Load propagates IFileSystem read error unchanged");

        fakeFs.ReadFailure.reset();
        fakeFs.WriteFailure = Error{ErrorCode::FileWriteFailed, "Injected write failure", virtualPath, std::string("overwrite"), std::nullopt, 112};
        const int beforeWrites = fakeFs.WriteCount;
        auto writeFail = virtualRepo.Save(virtualPath, GenerationRecipe{}, false);
        Check(!writeFail.HasValue() && writeFail.Error() == *fakeFs.WriteFailure &&
                  fakeFs.LastWriteOverwrite == false && fakeFs.WriteCount == beforeWrites + 1,
              "JsonRecipeRepository.Save propagates IFileSystem WriteAtomic failure and overwrite flag unchanged");
        Check(fakeFs.Files.at(virtualPath.generic_string()) == StringToBytes(assetText),
              "Fake atomic failure leaves prior stored bytes unchanged");

        fakeFs.WriteFailure.reset();
        GenerationRecipe invalid = GenerationRecipe{};
        invalid.Settings.HeroCount = 1;
        const int beforeInvalidWrites = fakeFs.WriteCount;
        auto invalidSave = virtualRepo.Save(virtualPath, invalid, true);
        Check(!invalidSave.HasValue() && fakeFs.WriteCount == beforeInvalidWrites,
              "JsonRecipeRepository.Save never calls IFileSystem::WriteAtomic for invalid recipes");
    }

    std::error_code ec;
    const std::filesystem::path tempToRemove = temp.Path;
    std::filesystem::remove_all(tempToRemove, ec);
    Check(!ec && !std::filesystem::exists(tempToRemove), "Test temporary directory removed cleanly");

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " JsonRepositoryTests checks failed\n";
        return 1;
    }
    std::cout << "JsonRepositoryTests: all " << Checks << " checks passed\n";
    return 0;
}
