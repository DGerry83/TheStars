#include "Application/Persistence/IFileSystem.h"
#include "Application/Session/SessionLoader.h"
#include "Application/Session/SessionSaver.h"
#include "Application/Settings/SettingsLoader.h"
#include "Application/Settings/SettingsSaver.h"
#include "Infrastructure/Persistence/JsonSessionRepository.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/SettingDescriptor.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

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

std::string BytesToString(const ByteSpanOwner& bytes)
{
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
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

std::string CompactJson(const std::string& pretty)
{
    std::string out;
    out.reserve(pretty.size());
    bool inString = false;
    bool escaped = false;
    for (char ch : pretty)
    {
        if (inString)
        {
            out.push_back(ch);
            if (escaped)
            {
                escaped = false;
            }
            else if (ch == '\\')
            {
                escaped = true;
            }
            else if (ch == '"')
            {
                inString = false;
            }
        }
        else
        {
            if (ch == '"')
            {
                inString = true;
                out.push_back(ch);
            }
            else if (ch != ' ' && ch != '\n' && ch != '\r' && ch != '\t')
            {
                out.push_back(ch);
            }
        }
    }
    return out;
}

std::size_t FindValueEnd(const std::string& compact, std::size_t valueStart)
{
    bool inString = false;
    bool escaped = false;
    int depth = 0;
    for (std::size_t i = valueStart; i < compact.size(); ++i)
    {
        const char ch = compact[i];
        if (inString)
        {
            if (escaped)
            {
                escaped = false;
            }
            else if (ch == '\\')
            {
                escaped = true;
            }
            else if (ch == '"')
            {
                inString = false;
            }
            continue;
        }
        if (ch == '"')
        {
            inString = true;
        }
        else if (ch == '{' || ch == '[')
        {
            ++depth;
        }
        else if (ch == '}' || ch == ']')
        {
            if (depth == 0)
            {
                return i;
            }
            --depth;
        }
        else if (ch == ',' && depth == 0)
        {
            return i;
        }
    }
    return compact.size();
}

std::string ReplaceCompactField(const std::string& compact, std::string_view key, const std::string& rawValue, std::size_t fromIndex = 0)
{
    const std::string needle = "\"" + std::string(key) + "\":";
    const std::size_t pos = compact.find(needle, fromIndex);
    if (pos == std::string::npos)
    {
        return "";
    }
    const std::size_t valueStart = pos + needle.size();
    const std::size_t valueEnd = FindValueEnd(compact, valueStart);
    return compact.substr(0, valueStart) + rawValue + compact.substr(valueEnd);
}

std::string EraseCompactField(const std::string& compact, std::string_view key, std::size_t fromIndex = 0)
{
    const std::string needle = "\"" + std::string(key) + "\":";
    const std::size_t pos = compact.find(needle, fromIndex);
    if (pos == std::string::npos)
    {
        return "";
    }
    const std::size_t valueEnd = FindValueEnd(compact, pos + needle.size());
    if (valueEnd < compact.size() && compact[valueEnd] == ',')
    {
        return compact.substr(0, pos) + compact.substr(valueEnd + 1);
    }
    if (pos > 0 && compact[pos - 1] == ',')
    {
        return compact.substr(0, pos - 1) + compact.substr(valueEnd);
    }
    return compact.substr(0, pos) + compact.substr(valueEnd);
}

std::string InsertCompactFieldBefore(
    const std::string& compact,
    std::string_view anchorKey,
    std::string_view newKey,
    const std::string& rawValue,
    std::size_t fromIndex = 0)
{
    const std::string needle = "\"" + std::string(anchorKey) + "\":";
    const std::size_t pos = compact.find(needle, fromIndex);
    if (pos == std::string::npos)
    {
        return "";
    }
    const std::string insertion = "\"" + std::string(newKey) + "\":" + rawValue + ",";
    return compact.substr(0, pos) + insertion + compact.substr(pos);
}

struct TempDir
{
    std::filesystem::path Path;

    TempDir()
    {
        std::random_device device;
        Path = std::filesystem::temp_directory_path()
            / ("thestars_c32_test_" + std::to_string(static_cast<unsigned long long>(device()))
               + "_" + std::to_string(static_cast<unsigned long long>(device())));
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
        if (ReadError.has_value())
        {
            return Result<ByteSpanOwner>::Failure(*ReadError);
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
        ++WriteCalls;
        LastWriteOverwrite = overwrite;
        LastWrittenBytes.assign(bytes.begin(), bytes.end());
        if (WriteError.has_value())
        {
            return Result<None>::Failure(*WriteError);
        }
        Files[path.generic_string()] = LastWrittenBytes;
        return Result<None>::Success();
    }

    Result<std::vector<std::filesystem::path>> Enumerate(const std::filesystem::path&, const std::string&) const override
    {
        return Result<std::vector<std::filesystem::path>>::Success({});
    }

    Result<bool> Exists(const std::filesystem::path& path) const override
    {
        return Result<bool>::Success(Files.find(path.generic_string()) != Files.end());
    }

    mutable std::vector<std::filesystem::path> ReadPaths;
    mutable ByteSpanOwner LastWrittenBytes;
    mutable bool LastWriteOverwrite = true;
    mutable int WriteCalls = 0;
    mutable std::map<std::string, ByteSpanOwner> Files;
    std::optional<Error> ReadError;
    std::optional<Error> WriteError;
};

int TempFilesLeft(const std::filesystem::path& dir)
{
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir))
    {
        if (entry.path().extension() == ".tmp")
        {
            ++count;
        }
    }
    return count;
}

void ExpectSettingsFailure(
    JsonSettingsRepository& repo,
    const std::filesystem::path& filePath,
    const std::string& label,
    ErrorCode code,
    const std::optional<std::string>& field = std::nullopt)
{
    auto direct = repo.Load(filePath);
    Check(!direct.HasValue() && direct.HasError(), label + " (repo.Load fails)");
    SettingsLoader loader(repo);
    auto viaLoader = loader.Load(filePath);
    Check(!viaLoader.HasValue() && viaLoader.HasError(), label + " (SettingsLoader fails)");
    if (direct.HasError() && viaLoader.HasError())
    {
        Check(direct.Error() == viaLoader.Error(), label + " (loader propagates identical repo error)");
        Check(direct.Error().Code == code, label + " (error code matches expected " + std::to_string(static_cast<unsigned>(code))
                  + " got " + std::to_string(static_cast<unsigned>(direct.Error().Code)) + ")");
        Check(direct.Error().Path == std::optional<std::filesystem::path>{filePath}, label + " (error Path set)");
        if (field.has_value())
        {
            Check(direct.Error().Field == field, label + " (field expected " + *field + " got " + direct.Error().Field.value_or("<none>") + ")");
        }
    }
}

void ExpectSessionFailure(
    JsonSessionRepository& repo,
    const std::filesystem::path& filePath,
    const std::string& label,
    ErrorCode code,
    const std::optional<std::string>& field = std::nullopt)
{
    auto direct = repo.Load(filePath);
    Check(!direct.HasValue() && direct.HasError(), label + " (repo.Load fails)");
    SessionLoader loader(repo);
    auto viaLoader = loader.Load(filePath);
    Check(!viaLoader.HasValue() && viaLoader.HasError(), label + " (SessionLoader fails)");
    if (direct.HasError() && viaLoader.HasError())
    {
        Check(direct.Error() == viaLoader.Error(), label + " (loader propagates identical repo error)");
        Check(direct.Error().Code == code, label + " (error code expected " + std::to_string(static_cast<unsigned>(code))
                  + " got " + std::to_string(static_cast<unsigned>(direct.Error().Code)) + ")");
        Check(direct.Error().Path == std::optional<std::filesystem::path>{filePath}, label + " (error Path set)");
        if (field.has_value())
        {
            Check(direct.Error().Field == field, label + " (field expected " + *field + " got " + direct.Error().Field.value_or("<none>") + ")");
        }
    }
}

SessionState MakeFullCustomSession()
{
    SessionState s;
    s.SchemaVersion = 1;
    s.AlgorithmVersion = 1;
    s.ViewportCamera = ViewportCameraState{-123.4F, 45.6F, 88.5F};
    s.ActiveCatalogPath = std::filesystem::path(L"catalogs\\Stären\\sky file.bin");
    s.Rotation = EulerDegrees{290.0F, 180.5F, 23.33F};
    s.Render.Exposure = 5.25F;
    s.Render.SizeMode = StarSizeMode::Legacy;
    s.Render.AngularSigma = 1.75F;
    s.Render.LegacyPixelSigma = 1.5F;
    s.Render.BloomThreshold = 0.04F;
    s.Render.BloomIntensity = 1.25F;
    s.Render.Bloom = BloomMode::Classic;
    s.Render.Tonemapping = ToneMapping::Off;
    s.Render.Output = OutputTransform::Linear;
    s.Render.ExtinctionPreview = 1.5F;
    s.Render.DimmingPreview = 0.75F;
    s.Recipe.SchemaVersion = 1;
    s.Recipe.AlgorithmVersion = 1;
    s.Recipe.Settings.Seed = 4242;
    s.Recipe.Settings.Count = 10000;
    s.Recipe.Settings.HeroCount = 500;
    s.Recipe.Settings.MinMagnitude = 0.0F;
    s.Recipe.Settings.MaxMagnitude = 11.0F;
    s.Recipe.Settings.MainSequenceStrength = 0.55F;
    s.Recipe.Settings.RedGiantFrequency = 0.1F;
    s.Recipe.Settings.ColorSaturation = 2.0F;
    s.Recipe.Settings.MagnitudeBias = 0.35F;
    s.Recipe.Settings.PopulationBias = 0.5F;
    s.Recipe.Settings.Clustering = 0.9F;
    s.Recipe.Settings.DiscFlatness = 0.7F;
    s.Recipe.Settings.DiscFalloff = 5.0F;
    s.Recipe.Settings.BandBoost = 2.5F;
    s.Recipe.Settings.BandSharpness = 25.0F;
    s.Recipe.Settings.BulgeIntensity = 8.0F;
    s.Recipe.Settings.BulgeWidth = 0.8F;
    s.Recipe.Settings.BulgeHeight = 0.7F;
    s.Recipe.Settings.BulgeSoftness = 0.4F;
    s.Recipe.Settings.BulgeNoiseScale = 40.0F;
    s.Recipe.Settings.BulgeNoiseStrength = 0.6F;
    return s;
}
} // namespace

int main()
{
    const std::filesystem::path sourceRoot = std::filesystem::path(THESTARS_SOURCE_DIR);
    const std::filesystem::path configDir = sourceRoot / "assets" / "config";
    const std::filesystem::path defaultSettingsPath = configDir / "default_settings.json";

    TempDir temp;
    Check(std::filesystem::is_directory(temp.Path), "Temp test directory created");
    WindowsFileSystem fs;
    JsonSettingsRepository settingsRepo(fs);
    JsonSessionRepository sessionRepo(fs);
    SettingsLoader settingsLoader(settingsRepo);
    SettingsSaver settingsSaver(settingsRepo);
    SessionLoader sessionLoader(sessionRepo);
    SessionSaver sessionSaver(sessionRepo);

    const std::string defaultSettingsAssetText = ReadTextFile(defaultSettingsPath);
    Check(!defaultSettingsAssetText.empty(), "default_settings.json exists and is non-empty");
    for (const char* schemaFile : {"settings.schema.json", "session.schema.json"})
    {
        const std::string text = ReadTextFile(configDir / schemaFile);
        Check(text.size() > 100 && text.find("2020-12") != std::string::npos && text.find("additionalProperties") != std::string::npos,
              std::string(schemaFile) + " exists with Draft 2020-12 additionalProperties constraints");
    }

    std::vector<std::string> generationIds;
    std::vector<std::string> renderIds;
    for (const SettingDescriptor& d : AllSettingDescriptors())
    {
        const std::string id = d.Id;
        if (id.rfind("generation.", 0) == 0) generationIds.push_back(id);
        if (id.rfind("render.", 0) == 0) renderIds.push_back(id);
    }
    Check(generationIds.size() == 22 && renderIds.size() == 11, "Descriptor count prerequisites: 22 generation and 11 render IDs");

    // Settings golden/default/round-trip tests
    {
        auto loaded = settingsRepo.Load(defaultSettingsPath);
        Check(loaded.HasValue() && loaded.Value() == ApplicationSettings{}, "default_settings.json loads as ApplicationSettings{} defaults");
        const std::filesystem::path rtPath = temp.Path / "settings_rt.json";
        auto saved = settingsRepo.Save(rtPath, ApplicationSettings{}, false);
        Check(saved.HasValue() && ReadTextFile(rtPath) == defaultSettingsAssetText,
              "Save(ApplicationSettings{}) produces byte-identical default_settings.json golden bytes");

        ApplicationSettings custom = ApplicationSettings{};
        custom.Export.FaceSize = 4096U;
        custom.Export.Format = 0;
        custom.Export.IncludeRecipe = false;
        custom.Export.OutputFolder = std::filesystem::path(L"exports\\Custom Sky");
        custom.Window.ClientWidth = 2560;
        custom.Window.ClientHeight = 1440;
        custom.Window.SettingsPanelWidth = 512;
        custom.Vsync = false;
        custom.UiScale = 200;
        custom.GpuTimings = false;

        const std::filesystem::path customPath = temp.Path / "custom_settings.json";
        auto saveCustom = settingsSaver.Save(customPath, custom, false);
        Check(saveCustom.HasValue(), "SettingsSaver saves custom settings via JsonSettingsRepository");
        auto loadCustom = settingsLoader.Load(customPath);
        Check(loadCustom.HasValue() && loadCustom.Value() == custom, "Settings use-case round-trip preserves every field including UTF-16/non-ASCII path");

        const std::string compact = CompactJson(defaultSettingsAssetText);
        const std::vector<std::string> optionalKeys = {
            "export.faceSize", "export.format", "export.includeRecipe", "export.outputFolder",
            "application.vsync", "application.uiScale", "performance.gpuTimings",
            "window.clientWidth", "window.clientHeight", "window.settingsPanelWidth",
        };
        for (const std::string& key : optionalKeys)
        {
            const std::string doc = EraseCompactField(compact, key);
            Check(!doc.empty() && doc != compact, "Erase helper removed settings key " + key);
            const std::filesystem::path p = temp.Path / ("omit_one_" + key + ".json");
            Check(WriteTextFile(p, doc), "Wrote omit-one settings doc");
            auto result = settingsRepo.Load(p);
            Check(result.HasValue() && result.Value() == ApplicationSettings{},
                  "Omitting optional settings key " + key + " yields documented defaults");
        }
        std::string onlyVersion = compact;
        for (const std::string& key : optionalKeys)
        {
            onlyVersion = EraseCompactField(onlyVersion, key);
        }
        Check(onlyVersion == R"({"schemaVersion":1})", "Erasing all optional keys leaves exactly {\"schemaVersion\":1}");
        const std::filesystem::path minPath = temp.Path / "minimal_settings.json";
        WriteTextFile(minPath, onlyVersion);
        auto minLoad = settingsRepo.Load(minPath);
        Check(minLoad.HasValue() && minLoad.Value() == ApplicationSettings{}, "Minimal {\"schemaVersion\":1} loads all 10 optional preferences as defaults");
    }

    // Settings negative matrix
    {
        const std::filesystem::path p = temp.Path / "neg_settings.json";
        auto writeFail = [&](const std::string& label, const std::string& text, ErrorCode code,
                             const std::optional<std::string>& field = std::nullopt) {
            WriteTextFile(p, text);
            ExpectSettingsFailure(settingsRepo, p, label, code, field);
        };

        for (const std::string& bad : std::vector<std::string>{"", "{", "[]", "42", "null", "true", "\"text\"", defaultSettingsAssetText + " extra"}) {
            writeFail("bad_json_" + std::to_string(bad.size()) + "_" + std::to_string(Checks), bad, ErrorCode::InvalidSettings);
        }
        writeFail("missing_schema_version", R"({})", ErrorCode::InvalidSettings, std::string("schemaVersion"));
        writeFail("unknown_root_key", InsertCompactFieldBefore(CompactJson(defaultSettingsAssetText), "schemaVersion", "zzz.unknown", "1"),
                  ErrorCode::InvalidSettings, std::string("zzz.unknown"));

        const std::string compact = CompactJson(defaultSettingsAssetText);
        for (const std::string& badVal : std::vector<std::string>{R"("1")", "1.0", "true", "null", "[]", "{}"}) {
            writeFail("schema_type_" + badVal, ReplaceCompactField(compact, "schemaVersion", badVal),
                      ErrorCode::InvalidSettings, std::string("schemaVersion"));
        }
        for (const std::string& badVer : std::vector<std::string>{"0", "-1", "2", "999", "18446744073709551615"}) {
            writeFail("schema_version_" + badVer, ReplaceCompactField(compact, "schemaVersion", badVer),
                      ErrorCode::UnsupportedVersion, std::string("schemaVersion"));
        }

        const std::vector<std::string> optionalKeys = {
            "export.faceSize", "export.format", "export.includeRecipe", "export.outputFolder",
            "application.vsync", "application.uiScale", "performance.gpuTimings",
            "window.clientWidth", "window.clientHeight", "window.settingsPanelWidth",
        };
        for (const std::string& key : optionalKeys)
        {
            const std::string firstBad = key == "export.outputFolder" ? "42" : R"("bad")";
            for (const std::string& badType : std::vector<std::string>{firstBad, "null", "[]", "{}"}) {
                writeFail("key_type_" + key + "_" + badType, ReplaceCompactField(compact, key, badType),
                          ErrorCode::InvalidSettings, key);
            }
        }
        writeFail("vsync_number_not_bool", ReplaceCompactField(compact, "application.vsync", "1"),
                  ErrorCode::InvalidSettings, std::string("application.vsync"));
        writeFail("uiScale_float_literal", ReplaceCompactField(compact, "application.uiScale", "100.0"),
                  ErrorCode::InvalidSettings, std::string("application.uiScale"));
        writeFail("clientWidth_float_literal", ReplaceCompactField(compact, "window.clientWidth", "1600.0"),
                  ErrorCode::InvalidSettings, std::string("window.clientWidth"));

        struct RangeCase { const char* Key; const char* Value; };
        const RangeCase ranges[] = {
            {"export.faceSize", "100"},
            {"export.faceSize", "8192"},
            {"export.format", "1"},
            {"application.uiScale", "130"},
            {"window.clientWidth", "1023"},
            {"window.clientHeight", "639"},
            {"window.clientWidth", "16385"},
            {"window.clientWidth", "2147483648"},
            {"window.settingsPanelWidth", "319"},
            {"window.settingsPanelWidth", "521"},
        };
        for (const RangeCase& rc : ranges)
        {
            writeFail(std::string("range_") + rc.Key + "_" + rc.Value, ReplaceCompactField(compact, rc.Key, rc.Value),
                      ErrorCode::InvalidSettings, std::string(rc.Key));
        }

        const std::string nulJson = "{\"schemaVersion\":1,\"export.outputFolder\":\"a\\u0000b\"}";
        writeFail("nul_in_output_folder", nulJson, ErrorCode::InvalidSettings, std::string("export.outputFolder"));

        const std::string invalidUtf8 = std::string("{\"schemaVersion\":1,\"export.outputFolder\":\"") + static_cast<char>(0xFF) + "\"}";
        writeFail("invalid_utf8_output_folder", invalidUtf8, ErrorCode::InvalidSettings);

        const std::filesystem::path missingPath = temp.Path / "does_not_exist_settings.json";
        auto missingLoad = settingsLoader.Load(missingPath);
        Check(!missingLoad.HasValue() && missingLoad.Error().Code == ErrorCode::FileReadFailed,
              "Missing settings file propagates FileReadFailed error rather than silently defaulting");
    }

    // Session round-trip / defaults / negative matrix
    {
        const std::filesystem::path defaultSessionPath = temp.Path / "default_session.json";
        auto saveDef = sessionRepo.Save(defaultSessionPath, SessionState{}, false);
        Check(saveDef.HasValue(), "Save default SessionState succeeds");
        auto loadDef = sessionRepo.Load(defaultSessionPath);
        Check(loadDef.HasValue() && loadDef.Value() == SessionState{}, "Default SessionState round-trips equal via repository");

        const std::filesystem::path p = temp.Path / "session_test.json";
        const SessionState full = MakeFullCustomSession();
        auto saveFull = sessionSaver.Save(p, full, false);
        Check(saveFull.HasValue(), "SessionSaver saves full custom session");
        auto loadFull = sessionLoader.Load(p);
        Check(loadFull.HasValue() && loadFull.Value() == full,
              "Full custom session round-trips all fields (camera, path with non-ASCII/backslash/quote, rotation, render, recipe) exactly");
        const std::string fullPretty = ReadTextFile(p);
        const std::filesystem::path p2 = temp.Path / "session_rt2.json";
        Check(sessionRepo.Save(p2, loadFull.Value(), true).HasValue() && ReadTextFile(p2) == fullPretty,
              "Session Load->Save round-trip is byte-identical to original serialization");

        Check(loadDef.HasValue() && loadDef.Value().Render.SizeMode == StarSizeMode::Legacy &&
                  loadDef.Value().Render.LegacyPixelSigma == 0.5F,
              "Default session round-trip restores Legacy 0.5 px render defaults");
        SessionState oneDegAngular = full;
        oneDegAngular.ViewportCamera.VerticalFovDegrees = 1.0F;
        oneDegAngular.Render.SizeMode = StarSizeMode::Angular;
        const std::filesystem::path oneDegPath = temp.Path / "session_fov1.json";
        Check(sessionSaver.Save(oneDegPath, oneDegAngular, false).HasValue(),
              "FOV 1 degree session Save succeeds");
        const auto loadOneDeg = sessionLoader.Load(oneDegPath);
        Check(loadOneDeg.HasValue() && loadOneDeg.Value() == oneDegAngular &&
                  oneDegAngular.SchemaVersion == 1 && sessionRepo.Load(oneDegPath).Value().SchemaVersion == 1,
              "FOV 1 degree session round-trips at schemaVersion 1 preserving saved Angular render mode");

        const std::string compactFull = CompactJson(fullPretty);
        const std::string noRotation = EraseCompactField(compactFull, "rotation");
        Check(!noRotation.empty() && noRotation != compactFull, "Removed optional root rotation field");
        const std::filesystem::path noRotPath = temp.Path / "session_no_rotation.json";
        WriteTextFile(noRotPath, noRotation);
        auto noRotLoad = sessionRepo.Load(noRotPath);
        Check(noRotLoad.HasValue() && noRotLoad.Value().Rotation == EulerDegrees{0.0F, 0.0F, 0.0F} &&
                  noRotLoad.Value().Render == full.Render && noRotLoad.Value().Recipe == full.Recipe &&
                  noRotLoad.Value().ActiveCatalogPath == full.ActiveCatalogPath,
              "Omitting optional rotation loads Rotation {0,0,0} while preserving all required session fields");

        const std::string nonexistentCatalogSession = ReplaceCompactField(
            compactFull, "activeCatalogPath", R"("Z:/definitely/missing/folder/sky.bin")");
        const std::filesystem::path ncPath = temp.Path / "session_missing_catalog_path.json";
        WriteTextFile(ncPath, nonexistentCatalogSession);
        auto ncLoad = sessionRepo.Load(ncPath);
        Check(ncLoad.HasValue() && ncLoad.Value().ActiveCatalogPath == std::filesystem::path("Z:/definitely/missing/folder/sky.bin"),
              "Session repository preserves nonexistent catalog path without checking existence (fallback belongs to caller)");
        const std::string emptyPathSession = ReplaceCompactField(compactFull, "activeCatalogPath", R"("")");
        WriteTextFile(ncPath, emptyPathSession);
        auto emptyPathLoad = sessionRepo.Load(ncPath);
        Check(emptyPathLoad.HasValue() && emptyPathLoad.Value().ActiveCatalogPath.empty(), "Empty activeCatalogPath string is accepted as unset");

        auto writeSessionFail = [&](const std::string& label, const std::string& text, ErrorCode code,
                                    const std::optional<std::string>& field = std::nullopt) {
            WriteTextFile(p, text);
            ExpectSessionFailure(sessionRepo, p, label, code, field);
        };

        for (const std::string& bad : std::vector<std::string>{"", "{", "[]", "null", compactFull + "x"}) {
            writeSessionFail("session_syntax_" + std::to_string(Checks), bad, ErrorCode::InvalidSettings);
        }
        const std::size_t rootSchemaPos = compactFull.rfind("\"schemaVersion\":");
        Check(rootSchemaPos != std::string::npos && rootSchemaPos > compactFull.find("\"recipe\":"),
              "Root schemaVersion located after embedded recipe");
        for (const std::string& reqKey : std::vector<std::string>{"schemaVersion", "algorithmVersion", "camera", "activeCatalogPath", "renderSettings", "recipe"}) {
            const std::size_t fromPos = reqKey == "schemaVersion" ? rootSchemaPos : 0;
            writeSessionFail("missing_root_" + reqKey, EraseCompactField(compactFull, reqKey, fromPos),
                             ErrorCode::InvalidSettings, reqKey);
        }
        writeSessionFail("unknown_session_root_key",
                         InsertCompactFieldBefore(compactFull, "schemaVersion", "unknownSessionField", "1", rootSchemaPos),
                         ErrorCode::InvalidSettings, std::string("unknownSessionField"));
        writeSessionFail("session_schema_0", ReplaceCompactField(compactFull, "schemaVersion", "0", rootSchemaPos),
                         ErrorCode::UnsupportedVersion, std::string("schemaVersion"));
        writeSessionFail("session_schema_2", ReplaceCompactField(compactFull, "schemaVersion", "2", rootSchemaPos),
                         ErrorCode::UnsupportedVersion, std::string("schemaVersion"));
        writeSessionFail("session_schema_float", ReplaceCompactField(compactFull, "schemaVersion", "1.0", rootSchemaPos),
                         ErrorCode::InvalidSettings, std::string("schemaVersion"));
        writeSessionFail("session_algo_0", ReplaceCompactField(compactFull, "algorithmVersion", "0"),
                         ErrorCode::UnsupportedVersion, std::string("algorithmVersion"));
        writeSessionFail("session_algo_2", ReplaceCompactField(compactFull, "algorithmVersion", "2"),
                         ErrorCode::UnsupportedVersion, std::string("algorithmVersion"));
        writeSessionFail("session_algo_string", ReplaceCompactField(compactFull, "algorithmVersion", R"("1")"),
                         ErrorCode::InvalidSettings, std::string("algorithmVersion"));

        writeSessionFail("activeCatalogPath_number", ReplaceCompactField(compactFull, "activeCatalogPath", "42"),
                         ErrorCode::InvalidSettings, std::string("activeCatalogPath"));
        writeSessionFail("activeCatalogPath_null", ReplaceCompactField(compactFull, "activeCatalogPath", "null"),
                         ErrorCode::InvalidSettings, std::string("activeCatalogPath"));
        writeSessionFail("activeCatalogPath_nul", ReplaceCompactField(compactFull, "activeCatalogPath", R"("a\u0000b")"),
                         ErrorCode::InvalidSettings, std::string("activeCatalogPath"));

        writeSessionFail("camera_not_object", ReplaceCompactField(compactFull, "camera", "[]"),
                         ErrorCode::InvalidSettings, std::string("camera"));
        writeSessionFail("camera_missing_yaw", EraseCompactField(compactFull, "yawDegrees"),
                         ErrorCode::InvalidSettings, std::string("camera.yawDegrees"));
        writeSessionFail("camera_unknown_key", InsertCompactFieldBefore(compactFull, "yawDegrees", "roll", "1"),
                         ErrorCode::InvalidSettings, std::string("camera.roll"));
        writeSessionFail("camera_yaw_string", ReplaceCompactField(compactFull, "yawDegrees", R"("0")"),
                         ErrorCode::InvalidSettings, std::string("camera.yawDegrees"));
        writeSessionFail("camera_fov_low", ReplaceCompactField(compactFull, "verticalFovDegrees", "0.5"),
                         ErrorCode::InvalidSettings, std::string("camera.verticalFov"));
        writeSessionFail("camera_fov_high", ReplaceCompactField(compactFull, "verticalFovDegrees", "100.5"),
                         ErrorCode::InvalidSettings, std::string("camera.verticalFov"));
        writeSessionFail("camera_pitch_overflow_float", ReplaceCompactField(compactFull, "pitchDegrees", "1e39"),
                         ErrorCode::InvalidSettings, std::string("camera.pitchDegrees"));

        writeSessionFail("rotation_not_object", ReplaceCompactField(compactFull, "rotation", "0"),
                         ErrorCode::InvalidSettings, std::string("rotation"));
        writeSessionFail("rotation_missing_z", EraseCompactField(compactFull, "z"),
                         ErrorCode::InvalidSettings, std::string("rotation.z"));
        writeSessionFail("rotation_over_360", ReplaceCompactField(compactFull, "x", "360.5"),
                         ErrorCode::InvalidSettings, std::string("catalog.rotationX"));
        writeSessionFail("rotation_negative", ReplaceCompactField(compactFull, "y", "-0.5"),
                         ErrorCode::InvalidSettings, std::string("catalog.rotationY"));

        for (const std::string& rid : renderIds)
        {
            writeSessionFail("missing_render_" + rid, EraseCompactField(compactFull, rid),
                             ErrorCode::InvalidSettings, rid);
        }
        writeSessionFail("unknown_render_key", InsertCompactFieldBefore(compactFull, "render.exposure", "render.unknown", "1"),
                         ErrorCode::InvalidSettings, std::string("render.unknown"));
        writeSessionFail("render_exposure_string", ReplaceCompactField(compactFull, "render.exposure", R"("3")"),
                         ErrorCode::InvalidSettings, std::string("render.exposure"));
        writeSessionFail("render_bloom_enum_float", ReplaceCompactField(compactFull, "render.bloomMode", "1.0"),
                         ErrorCode::InvalidSettings, std::string("render.bloomMode"));
        writeSessionFail("render_bloom_enum_bad_value", ReplaceCompactField(compactFull, "render.bloomMode", "5"),
                         ErrorCode::InvalidSettings, std::string("render.bloomMode"));
        writeSessionFail("render_size_mode_bad_value", ReplaceCompactField(compactFull, "render.starSizeMode", "-1"),
                         ErrorCode::InvalidSettings, std::string("render.starSizeMode"));
        writeSessionFail("render_angular_sigma_out_of_range", ReplaceCompactField(compactFull, "render.angularSigma", "0.5"),
                         ErrorCode::InvalidSettings, std::string("render.angularSigma"));
        writeSessionFail("render_tonemap_bool", ReplaceCompactField(compactFull, "render.toneMapping", "true"),
                         ErrorCode::InvalidSettings, std::string("render.toneMapping"));

        const std::size_t recipePos = compactFull.find("\"recipe\":");
        Check(recipePos != std::string::npos, "Found embedded recipe start position in compact session JSON");
        writeSessionFail("recipe_not_object", ReplaceCompactField(compactFull, "recipe", "[]", recipePos),
                         ErrorCode::InvalidSettings, std::string("recipe"));
        writeSessionFail("recipe_missing_settings", EraseCompactField(compactFull, "settings", recipePos),
                         ErrorCode::InvalidSettings, std::string("recipe.settings"));
        writeSessionFail("recipe_schema_2", ReplaceCompactField(compactFull, "schemaVersion", "2", recipePos),
                         ErrorCode::UnsupportedVersion, std::string("recipe.schemaVersion"));
        writeSessionFail("recipe_algo_2", ReplaceCompactField(compactFull, "algorithmVersion", "2", recipePos),
                         ErrorCode::UnsupportedVersion, std::string("recipe.algorithmVersion"));
        writeSessionFail("recipe_settings_algo_2",
                         ReplaceCompactField(compactFull, "generation.algorithmVersion", "2", recipePos),
                         ErrorCode::UnsupportedVersion, std::string("recipe.algorithmVersion"));
        writeSessionFail("recipe_settings_unknown_key",
                         InsertCompactFieldBefore(compactFull, "generation.seed", "generation.extra", "1", recipePos),
                         ErrorCode::InvalidSettings, std::string("generation.extra"));
        for (const std::string& gid : generationIds)
        {
            writeSessionFail("recipe_missing_" + gid, EraseCompactField(compactFull, gid, recipePos),
                             ErrorCode::InvalidSettings, gid);
        }
        writeSessionFail("recipe_count_zero", ReplaceCompactField(compactFull, "generation.count", "0", recipePos),
                         ErrorCode::InvalidSettings, std::string("generation.count"));
        writeSessionFail("recipe_seed_string", ReplaceCompactField(compactFull, "generation.seed", R"("12")", recipePos),
                         ErrorCode::InvalidSettings, std::string("generation.seed"));
        writeSessionFail("recipe_min_mag_wrong_type",
                         ReplaceCompactField(compactFull, "generation.minMagnitude", "null", recipePos),
                         ErrorCode::InvalidSettings, std::string("generation.minMagnitude"));
    }

    // Atomic failure preservation, path errors, and IFileSystem abstraction checks
    {
        const std::filesystem::path protectedSettings = temp.Path / "protected_settings.json";
        auto initialSave = settingsSaver.Save(protectedSettings, ApplicationSettings{}, false);
        Check(initialSave.HasValue(), "Initial atomic settings save succeeds");
        const std::string beforeBytes = ReadTextFile(protectedSettings);

        ApplicationSettings badSettings = ApplicationSettings{};
        badSettings.Window.SettingsPanelWidth = 1000;
        auto badSave = settingsSaver.Save(protectedSettings, badSettings, true);
        Check(!badSave.HasValue() && badSave.Error().Code == ErrorCode::InvalidSettings &&
                  ReadTextFile(protectedSettings) == beforeBytes,
              "Invalid settings Save leaves previous file bytes unchanged");
        auto directBadSave = settingsRepo.Save(protectedSettings, badSettings, true);
        Check(!directBadSave.HasValue() && ReadTextFile(protectedSettings) == beforeBytes,
              "Direct repository invalid Save also leaves previous file unchanged");

        auto refusedOverwrite = settingsSaver.Save(protectedSettings, ApplicationSettings{}, false);
        Check(!refusedOverwrite.HasValue() && refusedOverwrite.Error().Code == ErrorCode::FileWriteFailed &&
                  refusedOverwrite.Error().Field == std::optional<std::string>{"overwrite"} &&
                  ReadTextFile(protectedSettings) == beforeBytes,
              "overwrite=false refusal preserves previous settings file byte-identically");

        ApplicationSettings newValid = ApplicationSettings{};
        newValid.UiScale = 125;
        newValid.Vsync = false;
        Check(settingsSaver.Save(protectedSettings, newValid, true).HasValue() &&
                  settingsLoader.Load(protectedSettings).Value() == newValid,
              "overwrite=true replaces settings atomically and reloads new valid values");
        Check(TempFilesLeft(temp.Path) == 0, "Zero leftover .tmp files after settings save success/failure cases");

        const std::filesystem::path protectedSession = temp.Path / "protected_session.json";
        Check(sessionSaver.Save(protectedSession, SessionState{}, false).HasValue(), "Initial atomic session save succeeds");
        const std::string beforeSessionBytes = ReadTextFile(protectedSession);
        SessionState badSession = SessionState{};
        badSession.Render.BloomThreshold = -5.0F;
        Check(!sessionSaver.Save(protectedSession, badSession, true).HasValue() &&
                  ReadTextFile(protectedSession) == beforeSessionBytes &&
                  !sessionRepo.Save(protectedSession, badSession, true).HasValue() &&
                  ReadTextFile(protectedSession) == beforeSessionBytes &&
                  !sessionSaver.Save(protectedSession, SessionState{}, false).HasValue() &&
                  ReadTextFile(protectedSession) == beforeSessionBytes,
              "Session Save invalid value and overwrite=false refusal preserve previous file bytes");
        Check(TempFilesLeft(temp.Path) == 0, "Zero leftover .tmp files after session save failure cases");

        const std::filesystem::path noParent = temp.Path / "nonexistent_subdir" / "settings.json";
        auto noParentSave = settingsSaver.Save(noParent, ApplicationSettings{});
        Check(!noParentSave.HasValue() && !std::filesystem::exists(noParent.parent_path()),
              "Missing parent directory fails cleanly and is NOT auto-created");

        auto emptyLoad = settingsRepo.Load(std::filesystem::path{});
        auto emptySave = sessionRepo.Save(std::filesystem::path{}, SessionState{});
        Check(!emptyLoad.HasValue() && emptyLoad.Error().Code == ErrorCode::InvalidInput &&
                  !emptySave.HasValue() && emptySave.Error().Code == ErrorCode::InvalidInput,
              "Repositories reject empty path argument with InvalidInput");
    }

    {
        FakeFileSystem fakeFs;
        const std::filesystem::path vSettings = "virtual/settings.json";
        const std::filesystem::path vSession = "virtual/session.json";
        JsonSettingsRepository fakeSettingsRepo(fakeFs);
        JsonSessionRepository fakeSessionRepo(fakeFs);

        Check(fakeSettingsRepo.Save(vSettings, ApplicationSettings{}, true).HasValue(), "Fake FS settings Save succeeds");
        Check(fakeFs.WriteCalls == 1 && fakeFs.LastWriteOverwrite, "Settings Save went through IFileSystem::WriteAtomic with overwrite=true");
        auto loadedSettings = fakeSettingsRepo.Load(vSettings);
        Check(loadedSettings.HasValue() && loadedSettings.Value() == ApplicationSettings{} && fakeFs.ReadPaths.size() == 1,
              "Settings Load went through IFileSystem::Read on in-memory path");

        Check(fakeSessionRepo.Save(vSession, MakeFullCustomSession(), false).HasValue(), "Fake FS session Save succeeds");
        Check(fakeFs.LastWriteOverwrite == false, "Session Save forwarded overwrite=false to IFileSystem::WriteAtomic");
        auto loadedSession = fakeSessionRepo.Load(vSession);
        Check(loadedSession.HasValue() && loadedSession.Value() == MakeFullCustomSession(), "Session Load from fake FS round-trips value");

        const Error writeErr{ErrorCode::FileWriteFailed, "Injected fake write failure", vSettings, std::string("overwrite"), std::nullopt, 12345};
        fakeFs.WriteError = writeErr;
        const int beforeWc = fakeFs.WriteCalls;
        auto failedWrite = fakeSettingsRepo.Save(vSettings, ApplicationSettings{}, false);
        Check(!failedWrite.HasValue() && failedWrite.Error() == writeErr && fakeFs.WriteCalls == beforeWc + 1,
              "Settings repository propagates IFileSystem WriteAtomic error unchanged");

        ApplicationSettings invalidSettings = ApplicationSettings{};
        invalidSettings.UiScale = 50;
        auto invalidWrite = fakeSettingsRepo.Save(vSettings, invalidSettings, true);
        Check(!invalidWrite.HasValue() && fakeFs.WriteCalls == beforeWc + 1,
              "Invalid settings never call IFileSystem::WriteAtomic");

        const Error readErr{ErrorCode::FileReadFailed, "Injected fake read failure", vSession, std::nullopt, std::nullopt, 99};
        fakeFs.ReadError = readErr;
        auto failedRead = fakeSessionRepo.Load(vSession);
        Check(!failedRead.HasValue() && failedRead.Error() == readErr, "Session repository propagates IFileSystem Read error unchanged");
    }

    std::error_code ec;
    const std::filesystem::path removeTarget = temp.Path;
    std::filesystem::remove_all(removeTarget, ec);
    Check(!ec && !std::filesystem::exists(removeTarget), "Test temp directory cleaned up completely");

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " SettingsSessionRepositoryTests checks failed\n";
        return 1;
    }
    std::cout << "SettingsSessionRepositoryTests: all " << Checks << " checks passed\n";
    return 0;
}
