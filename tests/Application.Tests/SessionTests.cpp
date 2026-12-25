#include "Application/Session/ISessionRepository.h"
#include "Application/Session/SessionLoader.h"
#include "Application/Session/SessionSaver.h"
#include "Application/Session/SessionState.h"
#include "Application/Session/SessionStateValidator.h"
#include "Application/Settings/ApplicationSettings.h"
#include "Application/Settings/ApplicationSettingsValidator.h"
#include "Application/Settings/ISettingsRepository.h"
#include "Application/Settings/SettingsLoader.h"
#include "Application/Settings/SettingsSaver.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/Result.h"

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

int Failures = 0;
int Checks = 0;

void Check(bool condition, const char* message)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

struct SettingsSaveCall
{
    std::filesystem::path Path;
    ApplicationSettings Value;
    bool Overwrite = false;
};

struct SessionSaveCall
{
    std::filesystem::path Path;
    SessionState Value;
    bool Overwrite = false;
};

class FakeSettingsRepository final : public ISettingsRepository
{
public:
    Result<ApplicationSettings> Load(const std::filesystem::path& path) const override
    {
        LoadPaths.push_back(path);
        if (LoadError.has_value())
        {
            return Result<ApplicationSettings>::Failure(*LoadError);
        }
        return Result<ApplicationSettings>::Success(ValueToReturn);
    }

    Result<None> Save(const std::filesystem::path& path, const ApplicationSettings& settings, bool overwrite) const override
    {
        SaveCalls.push_back(SettingsSaveCall{path, settings, overwrite});
        if (SaveError.has_value())
        {
            return Result<None>::Failure(*SaveError);
        }
        return Result<None>::Success();
    }

    mutable std::vector<std::filesystem::path> LoadPaths;
    mutable std::vector<SettingsSaveCall> SaveCalls;
    ApplicationSettings ValueToReturn{};
    std::optional<Error> LoadError;
    std::optional<Error> SaveError;
};

class FakeSessionRepository final : public ISessionRepository
{
public:
    Result<SessionState> Load(const std::filesystem::path& path) const override
    {
        LoadPaths.push_back(path);
        if (LoadError.has_value())
        {
            return Result<SessionState>::Failure(*LoadError);
        }
        return Result<SessionState>::Success(ValueToReturn);
    }

    Result<None> Save(const std::filesystem::path& path, const SessionState& session, bool overwrite) const override
    {
        SaveCalls.push_back(SessionSaveCall{path, session, overwrite});
        if (SaveError.has_value())
        {
            return Result<None>::Failure(*SaveError);
        }
        return Result<None>::Success();
    }

    mutable std::vector<std::filesystem::path> LoadPaths;
    mutable std::vector<SessionSaveCall> SaveCalls;
    SessionState ValueToReturn{};
    std::optional<Error> LoadError;
    std::optional<Error> SaveError;
};

SessionState MakeCustomSession()
{
    SessionState session;
    session.ViewportCamera = ViewportCameraState{-35.5F, 12.25F, 75.0F};
    session.ActiveCatalogPath = std::filesystem::path("catalogs") / "procedural.bin";
    session.Rotation = EulerDegrees{15.0F, 45.0F, 290.0F};
    session.Render.Exposure = 1.5F;
    session.Render.Bloom = BloomMode::Classic;
    session.Render.SizeMode = StarSizeMode::Legacy;
    session.Render.Tonemapping = ToneMapping::Off;
    session.Render.Output = OutputTransform::Linear;
    session.Recipe.Settings.Seed = 999;
    session.Recipe.Settings.Count = 2048;
    session.Recipe.Settings.HeroCount = 32;
    return session;
}
} // namespace

int main()
{
    {
        ApplicationSettings defaults;
        Check(defaults.SchemaVersion == 1 && defaults.Export.FaceSize == 1024U && defaults.Export.Format == 0 &&
                  defaults.Export.IncludeRecipe && defaults.Export.OutputFolder.empty() && defaults.Window.ClientWidth == 1600 &&
                  defaults.Window.ClientHeight == 900 && defaults.Window.SettingsPanelWidth == 380 && defaults.Vsync &&
                  defaults.UiScale == 100 && defaults.GpuTimings,
              "ApplicationSettings default values match approved Section 9/6.2 defaults");

        SessionState sessionDefaults;
        Check(sessionDefaults.SchemaVersion == 1 && sessionDefaults.AlgorithmVersion == 1 &&
                  sessionDefaults.ViewportCamera.VerticalFovDegrees == 60.0F && sessionDefaults.ViewportCamera.YawDegrees == 0.0F &&
                  sessionDefaults.ViewportCamera.PitchDegrees == 0.0F && sessionDefaults.ActiveCatalogPath.empty() &&
                  sessionDefaults.Rotation.X == 0.0F && sessionDefaults.Render.Exposure == 3.0F &&
                  sessionDefaults.Render.SizeMode == StarSizeMode::Legacy && sessionDefaults.Render.LegacyPixelSigma == 0.5F &&
                  sessionDefaults.Recipe == GenerationRecipe{},
              "SessionState default values match approved defaults");

        for (std::uint32_t faceSize : {256U, 512U, 1024U, 2048U, 4096U})
        {
            ApplicationSettings s = defaults;
            s.Export.FaceSize = faceSize;
            Check(ApplicationSettingsValidator::Validate(s).IsValid(), "Each approved export face size passes validator");
        }
        for (int scale : {100, 125, 150, 200})
        {
            ApplicationSettings s = defaults;
            s.UiScale = scale;
            Check(ApplicationSettingsValidator::Validate(s).IsValid(), "Each approved UI scale passes validator");
        }
        for (int badScale : {0, 50, 99, 101, 1500})
        {
            ApplicationSettings s = defaults;
            s.UiScale = badScale;
            const ValidationReport r = ApplicationSettingsValidator::Validate(s);
            Check(r.HasErrors() && r.Errors.front().Field == std::optional<std::string>{"application.uiScale"},
                  "Invalid UI scale rejected with application.uiScale field");
        }
        ApplicationSettings panelMin = defaults;
        panelMin.Window.SettingsPanelWidth = 320;
        ApplicationSettings panelMax = defaults;
        panelMax.Window.SettingsPanelWidth = 520;
        Check(ApplicationSettingsValidator::Validate(panelMin).IsValid() && ApplicationSettingsValidator::Validate(panelMax).IsValid(),
              "Panel width boundaries 320 and 520 pass");
        ApplicationSettings panelLow = defaults;
        panelLow.Window.SettingsPanelWidth = 319;
        ApplicationSettings panelHigh = defaults;
        panelHigh.Window.SettingsPanelWidth = 521;
        Check(!ApplicationSettingsValidator::Validate(panelLow).IsValid() && !ApplicationSettingsValidator::Validate(panelHigh).IsValid(),
              "Panel widths 319 and 521 fail");
        ApplicationSettings faceBad = defaults;
        faceBad.Export.FaceSize = 1000U;
        Check(!ApplicationSettingsValidator::Validate(faceBad).IsValid(), "Non-enum face size 1000 rejected");
        ApplicationSettings formatBad = defaults;
        formatBad.Export.Format = 1;
        Check(!ApplicationSettingsValidator::Validate(formatBad).IsValid(), "Non-PNG format 1 rejected");
    }

    const std::filesystem::path dir = std::filesystem::path("mem");
    const std::filesystem::path settingsPath = dir / "settings.json";
    const std::filesystem::path sessionPath = dir / "session.json";

    {
        FakeSettingsRepository repo;
        SettingsLoader loader(repo);
        SettingsSaver saver(repo);

        ApplicationSettings custom;
        custom.Export.FaceSize = 2048U;
        custom.Export.IncludeRecipe = false;
        custom.Export.OutputFolder = std::filesystem::path("exports") / "custom";
        custom.Window.ClientWidth = 1920;
        custom.Window.ClientHeight = 1080;
        custom.Window.SettingsPanelWidth = 420;
        custom.Vsync = false;
        custom.UiScale = 150;
        custom.GpuTimings = false;
        repo.ValueToReturn = custom;
        auto loaded = loader.Load(settingsPath);
        Check(loaded.HasValue() && loaded.Value() == custom, "SettingsLoader returns valid custom settings from repository");
        Check(repo.LoadPaths.size() == 1 && repo.LoadPaths[0] == settingsPath, "SettingsLoader passes explicit path to repository");

        auto defaultSave = saver.Save(settingsPath, custom);
        Check(defaultSave.HasValue() && repo.SaveCalls.size() == 1 && repo.SaveCalls[0].Overwrite &&
                  repo.SaveCalls[0].Value == custom,
              "SettingsSaver forwards default overwrite=true and value");
        auto explicitSave = saver.Save(settingsPath, custom, false);
        Check(explicitSave.HasValue() && repo.SaveCalls.size() == 2 && !repo.SaveCalls[1].Overwrite,
              "SettingsSaver forwards explicit overwrite=false");

        const std::size_t savesBeforeInvalid = repo.SaveCalls.size();
        repo.ValueToReturn = custom;
        repo.ValueToReturn.UiScale = 175;
        auto badLoaded = loader.Load(settingsPath);
        Check(!badLoaded.HasValue() && badLoaded.Error().Code == ErrorCode::InvalidSettings &&
                  badLoaded.Error().Path == std::optional<std::filesystem::path>{settingsPath},
              "SettingsLoader revalidates repository result and rejects invalid UiScale");
        ApplicationSettings badWin = custom;
        badWin.Window.ClientWidth = 800;
        repo.ValueToReturn = badWin;
        Check(!loader.Load(settingsPath).HasValue(), "SettingsLoader rejects invalid window client width from fake repo");
        repo.ValueToReturn = custom;
        repo.ValueToReturn.Export.OutputFolder = std::filesystem::path(std::string("bad\0path", 8));
        Check(!loader.Load(settingsPath).HasValue(), "SettingsLoader rejects embedded NUL in export path");

        ApplicationSettings badSaveValue = custom;
        badSaveValue.SchemaVersion = 2;
        auto badSave = saver.Save(settingsPath, badSaveValue);
        Check(!badSave.HasValue() && badSave.Error().Code == ErrorCode::InvalidSettings &&
                  repo.SaveCalls.size() == savesBeforeInvalid,
              "SettingsSaver rejects SchemaVersion 2 before repository Save");

        const Error readErr{ErrorCode::FileReadFailed, "Missing settings", settingsPath, std::nullopt, std::nullopt, 2};
        repo.LoadError = readErr;
        auto failLoad = loader.Load(settingsPath);
        Check(!failLoad.HasValue() && failLoad.Error() == readErr, "SettingsLoader propagates missing-file read error without substituting defaults");
        const Error writeErr{ErrorCode::FileWriteFailed, "Write denied", settingsPath, std::string("overwrite"), std::nullopt, 5};
        repo.SaveError = writeErr;
        auto failSave = saver.Save(settingsPath, custom, false);
        Check(!failSave.HasValue() && failSave.Error() == writeErr, "SettingsSaver propagates write error unchanged");

        auto emptyLoad = loader.Load(std::filesystem::path{});
        auto emptySave = saver.Save(std::filesystem::path{}, custom);
        Check(!emptyLoad.HasValue() && emptyLoad.Error().Code == ErrorCode::InvalidInput &&
                  !emptySave.HasValue() && emptySave.Error().Code == ErrorCode::InvalidInput,
              "Empty file path returns InvalidInput from settings use cases");
    }

    {
        FakeSessionRepository repo;
        SessionLoader loader(repo);
        SessionSaver saver(repo);
        const SessionState custom = MakeCustomSession();
        Check(SessionStateValidator::Validate(custom).IsValid(), "Custom session fixture passes SessionStateValidator");

        repo.ValueToReturn = custom;
        auto loaded = loader.Load(sessionPath);
        Check(loaded.HasValue() && loaded.Value() == custom, "SessionLoader returns valid session from repository");

        auto saveDefault = saver.Save(sessionPath, custom);
        Check(saveDefault.HasValue() && repo.SaveCalls.size() == 1 && repo.SaveCalls[0].Overwrite,
              "SessionSaver default overwrite=true forwarded");
        auto saveExplicit = saver.Save(sessionPath, custom, false);
        Check(saveExplicit.HasValue() && repo.SaveCalls.size() == 2 && !repo.SaveCalls[1].Overwrite,
              "SessionSaver explicit overwrite=false forwarded");
        const std::size_t savesBeforeInvalid = repo.SaveCalls.size();

        repo.ValueToReturn = custom;
        repo.ValueToReturn.ViewportCamera.VerticalFovDegrees = 0.5F;
        auto badFov = loader.Load(sessionPath);
        Check(!badFov.HasValue() && badFov.Error().Code == ErrorCode::InvalidSettings &&
                  badFov.Error().Field == std::optional<std::string>{"camera.verticalFov"},
              "SessionLoader revalidates camera FOV 1-100 via C06");
        Check(SessionStateValidator::Validate(custom).IsValid(), "Invalid session Load never mutates input source state");

        repo.ValueToReturn = custom;
        repo.ValueToReturn.ViewportCamera.VerticalFovDegrees = 1.0F;
        auto loadOneDeg = loader.Load(sessionPath);
        Check(loadOneDeg.HasValue() && loadOneDeg.Value().ViewportCamera.VerticalFovDegrees == 1.0F,
              "SessionLoader accepts and restores FOV 1 degree minimum");
        SessionState angularSaved = custom;
        angularSaved.Render.SizeMode = StarSizeMode::Angular;
        angularSaved.Render.LegacyPixelSigma = 0.5F;
        angularSaved.ViewportCamera.VerticalFovDegrees = 25.0F;
        Check(SessionStateValidator::Validate(angularSaved).IsValid(),
              "Previously valid Angular render mode and interior FOV remain valid without migration");

        repo.ValueToReturn = custom;
        repo.ValueToReturn.Render.Exposure = 99.0F;
        auto badRender = loader.Load(sessionPath);
        Check(!badRender.HasValue() && badRender.Error().Field == std::optional<std::string>{"render.exposure"},
              "SessionLoader revalidates render float bounds via C06");

        repo.ValueToReturn = custom;
        repo.ValueToReturn.Recipe.Settings.Count = 0;
        auto badRecipe = loader.Load(sessionPath);
        Check(!badRecipe.HasValue() && badRecipe.Error().Field == std::optional<std::string>{"generation.count"},
              "SessionLoader revalidates embedded complete recipe via C06");

        repo.ValueToReturn = custom;
        repo.ValueToReturn.Rotation.Z = 361.0F;
        auto badRot = loader.Load(sessionPath);
        Check(!badRot.HasValue() && badRot.Error().Field == std::optional<std::string>{"catalog.rotationZ"},
              "SessionLoader rejects rotation outside 0-360");

        SessionState badBloom = custom;
        badBloom.Render.Bloom = static_cast<BloomMode>(7);
        auto badEnumSave = saver.Save(sessionPath, badBloom);
        Check(!badEnumSave.HasValue() && badEnumSave.Error().Code == ErrorCode::InvalidSettings &&
                  repo.SaveCalls.size() == savesBeforeInvalid,
              "SessionSaver rejects invalid enum value before repository Save");

        SessionState nanPitch = custom;
        nanPitch.ViewportCamera.PitchDegrees = std::numeric_limits<float>::quiet_NaN();
        auto nanSave = saver.Save(sessionPath, nanPitch);
        Check(!nanSave.HasValue() && repo.SaveCalls.size() == savesBeforeInvalid,
              "SessionSaver rejects non-finite pitch before repository Save");

        SessionState badVersion = custom;
        badVersion.SchemaVersion = 2;
        Check(!saver.Save(sessionPath, badVersion).HasValue(), "SessionSaver rejects SchemaVersion 2");
        badVersion = custom;
        badVersion.AlgorithmVersion = 2;
        Check(!saver.Save(sessionPath, badVersion).HasValue(), "SessionSaver rejects AlgorithmVersion 2");

        const Error loadErr{ErrorCode::MalformedCatalog, "Corrupt session", sessionPath};
        repo.LoadError = loadErr;
        auto failLoad = loader.Load(sessionPath);
        Check(!failLoad.HasValue() && failLoad.Error() == loadErr, "SessionLoader propagates repository load error unchanged");
        const Error saveErr{ErrorCode::FileWriteFailed, "Atomic write failed", sessionPath};
        repo.SaveError = saveErr;
        auto failSave = saver.Save(sessionPath, custom);
        Check(!failSave.HasValue() && failSave.Error() == saveErr, "SessionSaver propagates repository save error unchanged");

        auto emptyLoad = loader.Load(std::filesystem::path{});
        auto emptySave = saver.Save(std::filesystem::path{}, custom);
        Check(!emptyLoad.HasValue() && emptyLoad.Error().Code == ErrorCode::InvalidInput &&
                  !emptySave.HasValue() && emptySave.Error().Code == ErrorCode::InvalidInput,
              "Empty file path returns InvalidInput from session use cases");
    }

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " SessionTests checks failed\n";
        return 1;
    }
    std::cout << "SessionTests: all " << Checks << " checks passed\n";
    return 0;
}
