#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Application/Export/ExportCoordinator.h"
#include "Application/Export/IImageEncoder.h"
#include "Application/Export/ICubemapRenderer.h"
#include "Application/Generation/IRecipeRepository.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Export/D3D11CubemapRenderer.h"
#include "Infrastructure/Export/WicImageEncoder.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/RenderSettingsValidator.h"

#include "TheStars/D3D11/D3D11Renderer.h"

#include <d3d11.h>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const char* label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

constexpr std::array<CubemapFace, 6> kFaceEnums = {
    CubemapFace::PositiveX, CubemapFace::NegativeX, CubemapFace::PositiveY,
    CubemapFace::NegativeY, CubemapFace::PositiveZ, CubemapFace::NegativeZ};
constexpr std::array<const char*, 6> kSuffixes = {"PX", "NX", "PY", "NY", "PZ", "NZ"};

struct TempDirGuard
{
    std::filesystem::path Dir;
    ~TempDirGuard()
    {
        std::error_code ec;
        std::filesystem::remove_all(Dir, ec);
    }
};

std::filesystem::path MakeTempRoot(const char* tag)
{
    static std::uint32_t counter = 0U;
    const unsigned long pid = static_cast<unsigned long>(GetCurrentProcessId());
    ++counter;
    return std::filesystem::temp_directory_path()
        / ("TheStarsC28Tests_" + std::string(tag) + "_" + std::to_string(pid) + "_" + std::to_string(counter));
}

std::uint64_t CountTmpFiles(const std::filesystem::path& dir)
{
    std::uint64_t count = 0;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == L".tmp") ++count;
    }
    return count;
}

std::size_t CountRegularFiles(const std::filesystem::path& dir)
{
    std::size_t count = 0;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (entry.is_regular_file()) ++count;
    }
    return count;
}

std::filesystem::path ExpectedPngPath(const std::filesystem::path& dir, const std::string& base, std::size_t index)
{
    return dir / (base + "_" + kSuffixes[index] + ".png");
}

struct RenderCall
{
    CubemapFace Face;
    std::uint32_t Size;
    RenderSettings Settings;
};

struct EncodeCall
{
    std::filesystem::path Path;
    ImagePixels Image;
    bool Overwrite;
};

class FakeRenderer final : public ICubemapRenderer
{
public:
    mutable std::vector<RenderCall> Calls;
    mutable std::vector<std::string>* Events = nullptr;
    int FailAtCall = -1;
    int InvalidImageAtCall = -1;
    Error FailureError;

    Result<ImagePixels> RenderFace(
        CubemapFace face,
        std::uint32_t size,
        const RenderSettings& settings) const override
    {
        const int index = static_cast<int>(Calls.size());
        Calls.push_back(RenderCall{face, size, settings});
        if (Events != nullptr) Events->push_back("render:" + std::to_string(index));

        if (index == FailAtCall)
        {
            return Result<ImagePixels>::Failure(FailureError);
        }
        if (index == InvalidImageAtCall)
        {
            return Result<ImagePixels>::Success(ImagePixels{4U, 4U, std::vector<float>(10U, 0.0F)});
        }

        ImagePixels img{};
        img.Width = size;
        img.Height = size;
        img.Pixels.assign(static_cast<std::size_t>(size) * size * 4U, static_cast<float>(index + 1));
        return Result<ImagePixels>::Success(std::move(img));
    }
};

class FakeEncoder final : public IImageEncoder
{
public:
    mutable std::vector<EncodeCall> Calls;
    mutable std::vector<std::string>* Events = nullptr;
    int FailAtCall = -1;
    Error FailureError;

    Result<None> EncodePng(
        const std::filesystem::path& path,
        const ImagePixels& image,
        bool overwrite) const override
    {
        const int index = static_cast<int>(Calls.size());
        Calls.push_back(EncodeCall{path, image, overwrite});
        if (Events != nullptr) Events->push_back("encode:" + std::to_string(index));
        if (index == FailAtCall)
        {
            return Result<None>::Failure(FailureError);
        }
        return Result<None>::Success();
    }
};

class FakeRecipeRepo final : public IRecipeRepository
{
public:
    mutable int SaveCalls = 0;
    mutable std::filesystem::path LastPath;
    mutable GenerationRecipe LastRecipe;
    mutable bool LastOverwrite = false;
    mutable std::vector<std::string>* Events = nullptr;
    bool FailSave = false;
    Error SaveError;

    Result<GenerationRecipe> Load(const std::filesystem::path&) const override
    {
        return Result<GenerationRecipe>::Success(LastRecipe);
    }

    Result<None> Save(
        const std::filesystem::path& path,
        const GenerationRecipe& recipe,
        bool overwrite) const override
    {
        ++SaveCalls;
        LastPath = path;
        LastRecipe = recipe;
        LastOverwrite = overwrite;
        if (Events != nullptr) Events->push_back("recipe:save");
        if (FailSave) return Result<None>::Failure(SaveError);
        return Result<None>::Success();
    }
};

ExportRequest MakeBaseRequest(const std::filesystem::path& outDir)
{
    ExportRequest req{};
    req.OutputFolder = outDir;
    req.CatalogDisplayName = "Test Sky";
    req.SourceCatalogId = CatalogId{101U, 202U};
    req.FaceSize = 256U;
    req.Format = 0;
    req.IncludeRecipe = true;
    req.Overwrite = true;
    req.Settings = RenderSettings{};
    req.Recipe = GenerationRecipe{};
    req.Recipe->Settings.Seed = 4242;
    req.Recipe->Settings.Count = 60000;
    return req;
}

void TestFakeSuccessAndOrder()
{
    const std::filesystem::path root = MakeTempRoot("success");
    TempDirGuard guard{root};

    std::vector<std::string> events;
    FakeRenderer renderer;
    FakeEncoder encoder;
    FakeRecipeRepo recipes;
    renderer.Events = &events;
    encoder.Events = &events;
    recipes.Events = &events;

    ExportCoordinator coordinator(renderer, encoder, recipes);

    ExportRequest req = MakeBaseRequest(root / "out_all");
    req.FaceSize = 512U;
    req.Overwrite = false;
    req.Settings.Exposure = 1.75F;
    req.Settings.Bloom = BloomMode::Classic;

    std::vector<ExportProgress> progress;
    auto res = coordinator.Export(req, [&](const ExportProgress& p) { progress.push_back(p); });
    Check(res.HasValue(), "fake full export with recipe succeeds");
    Check(renderer.Calls.size() == 6U && encoder.Calls.size() == 6U && recipes.SaveCalls == 1,
          "fake call counts: 6 renders, 6 encodes, 1 recipe Save");

    std::vector<std::string> expectedEvents;
    for (int i = 0; i < 6; ++i)
    {
        expectedEvents.push_back("render:" + std::to_string(i));
        expectedEvents.push_back("encode:" + std::to_string(i));
    }
    expectedEvents.push_back("recipe:save");
    Check(events == expectedEvents, "exact call order: render/encode pairs 0..5 then recipe Save last");

    const std::string base = "Test Sky";
    for (std::size_t i = 0; i < 6; ++i)
    {
        const std::filesystem::path expectedPath = ExpectedPngPath(req.OutputFolder, base, i);
        Check(renderer.Calls[i].Face == kFaceEnums[i] && renderer.Calls[i].Size == 512U
              && renderer.Calls[i].Settings == req.Settings,
              "renderer received expected face, size, and exact settings snapshot");
        Check(encoder.Calls[i].Path == expectedPath && !encoder.Calls[i].Overwrite
              && encoder.Calls[i].Image.Pixels.size() == 512U * 512U * 4U
              && encoder.Calls[i].Image.Pixels[0] == static_cast<float>(i + 1),
              "encoder received exact face path, overwrite flag, and matching render output");
        if (res.HasValue())
        {
            const auto& fe = res.Value().Faces[i];
            Check(fe.Face == kFaceEnums[i] && fe.Path == expectedPath && fe.Size == 512U,
                  "ExportReport face entry order/path/size");
        }
    }

    if (res.HasValue())
    {
        const ExportReport& r = res.Value();
        Check(r.Faces.size() == 6U && r.FaceCount == 6U && r.RecipePath.has_value(),
              "ExportReport has 6 faces, FaceCount 6, and recipe path");
        Check(r.SourceCatalogId == req.SourceCatalogId && r.CatalogDisplayName == base
              && r.OutputFolder == req.OutputFolder,
              "ExportReport metadata matches request deterministically");
        Check(*r.RecipePath == req.OutputFolder / (base + ".recipe.json"), "recipe filename uses .recipe.json");
    }

    Check(recipes.LastPath == root / "out_all" / (base + ".recipe.json")
          && recipes.LastRecipe == *req.Recipe && !recipes.LastOverwrite,
          "IRecipeRepository::Save received exact path, recipe snapshot, and overwrite policy");
    Check(progress.size() == 6U, "progress callback called exactly 6 times");
    for (std::size_t i = 0; i < progress.size(); ++i)
    {
        Check(progress[i].Current == i + 1U && progress[i].Total == 6U
              && progress[i].Face == kFaceEnums[i]
              && progress[i].Path == ExpectedPngPath(req.OutputFolder, base, i),
              "progress entry has 1-based Current, Total=6, face, and target PNG path");
    }
    Check(std::filesystem::is_directory(req.OutputFolder), "output directory created when missing");
    Check(CountRegularFiles(req.OutputFolder) == 0U, "fakes wrote no direct files; coordinator wrote none itself");

    std::vector<ExportProgress> repeatProgress;
    auto res2 = coordinator.Export(req, [&](const ExportProgress& p) { repeatProgress.push_back(p); });
    Check(res2.HasValue() && res.HasValue() && res2.Value() == res.Value(),
          "repeated export produces deterministic identical ExportReport");
    Check(coordinator.Export(req).HasValue(), "export without progress callback succeeds (callback not retained)");

    FakeRecipeRepo recipes2;
    FakeRenderer renderer2;
    FakeEncoder encoder2;
    ExportCoordinator noRecipeCoord(renderer2, encoder2, recipes2);
    ExportRequest noRec = req;
    noRec.IncludeRecipe = false;
    auto noRecRes = noRecipeCoord.Export(noRec);
    Check(noRecRes.HasValue() && !noRecRes.Value().RecipePath.has_value()
          && noRecRes.Value().Faces.size() == 6U && recipes2.SaveCalls == 0 && encoder2.Calls.size() == 6U,
          "IncludeRecipe=false skips recipe write and leaves RecipePath empty");
}

void TestSanitizationAndValidation()
{
    const std::filesystem::path root = MakeTempRoot("validation");

    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "san1");
        req.CatalogDisplayName = "A/B:C*D";
        auto res = coord.Export(req);
        Check(res.HasValue(), "unsafe filename characters sanitized successfully");
        Check(std::filesystem::exists(root / "san1" / "A_B_C_D_PX.png") == false, "fake encoder wrote no file");
        Check(e.Calls.size() == 6U && e.Calls[0].Path == root / "san1" / "A_B_C_D_PX.png"
              && e.Calls[5].Path == root / "san1" / "A_B_C_D_NZ.png"
              && rec.LastPath == root / "san1" / "A_B_C_D.recipe.json",
              "sanitized A/B:C*D -> A_B_C_D with PX..NZ and .recipe.json names");
    }
    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "san2");
        req.CatalogDisplayName = "  ..SkyName..  ";
        auto res = coord.Export(req);
        Check(res.HasValue() && !e.Calls.empty()
              && e.Calls[0].Path == root / "san2" / "SkyName_PX.png",
              "leading/trailing spaces and dots trimmed from base name");
    }
    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "utf8_long");
        req.CatalogDisplayName = std::string(78U, 'a') + "ééé";
        auto res = coord.Export(req);
        Check(res.HasValue() && !e.Calls.empty()
              && e.Calls[0].Path.filename().wstring().find(std::wstring(78U, L'a')) == 0,
              "long UTF-8 name truncates cleanly on codepoint boundary");
    }

    const std::vector<std::string> badNames = {
        "", "   ", "...", ". . ", "CON", "con", "PRN", "AUX", "NUL", "COM1", "com9", "LPT1", "lpt9"};
    for (const std::string& badName : badNames)
    {
        const std::filesystem::path outDir = root / ("badname_" + std::to_string(Checks));
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(outDir);
        req.CatalogDisplayName = badName;
        auto res = coord.Export(req);
        Check(!res.HasValue() && res.Error().Code == ErrorCode::InvalidInput
              && res.Error().Field.has_value() && *res.Error().Field == "catalogDisplayName",
              "unsafe/reserved display name rejected with InvalidInput catalogDisplayName");
        Check(r.Calls.empty() && e.Calls.empty() && rec.SaveCalls == 0
              && !std::filesystem::exists(outDir), "bad name fails before mkdir or rendering");
    }

    struct FieldCase
    {
        const char* Label;
        ExportRequest Req;
        ErrorCode Code;
        const char* Field;
    };
    ExportRequest emptyFolder = MakeBaseRequest(root / "unused");
    emptyFolder.OutputFolder.clear();
    ExportRequest badSize = MakeBaseRequest(root / "badsize");
    badSize.FaceSize = 300U;
    ExportRequest size8192 = MakeBaseRequest(root / "size8192");
    size8192.FaceSize = 8192U;
    ExportRequest badFormat = MakeBaseRequest(root / "badformat");
    badFormat.Format = 1;
    ExportRequest missingRecipe = MakeBaseRequest(root / "missrecipe");
    missingRecipe.Recipe.reset();
    ExportRequest badSettings = MakeBaseRequest(root / "badsettings");
    badSettings.Settings.Bloom = static_cast<BloomMode>(77);

    for (const FieldCase& fc : std::vector<FieldCase>{
        {"empty output folder", emptyFolder, ErrorCode::InvalidInput, "outputFolder"},
        {"faceSize 300", badSize, ErrorCode::InvalidInput, "faceSize"},
        {"faceSize 8192", size8192, ErrorCode::InvalidInput, "faceSize"},
        {"Format != PNG", badFormat, ErrorCode::InvalidInput, "format"},
        {"IncludeRecipe without Recipe", missingRecipe, ErrorCode::InvalidInput, "recipe"},
        {"invalid RenderSettings", badSettings, ErrorCode::InvalidSettings, "render.bloomMode"}})
    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        auto res = coord.Export(fc.Req);
        Check(!res.HasValue() && res.Error().Code == fc.Code
              && res.Error().Field.has_value() && *res.Error().Field == fc.Field, fc.Label);
        if (!fc.Req.OutputFolder.empty())
        {
            Check(!std::filesystem::exists(fc.Req.OutputFolder), "validation failure creates no output folder");
        }
        Check(r.Calls.empty() && e.Calls.empty() && rec.SaveCalls == 0, "validation failure has zero collaborator calls");
    }

    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "invalid_recipe");
        req.Recipe->Settings.HeroCount = -1;
        const ValidationReport expectedReport = GenerationSettingsValidator::Validate(*req.Recipe);
        Check(expectedReport.HasErrors(), "test constructed an invalid GenerationRecipe");
        auto res = coord.Export(req);
        Check(!res.HasValue() && expectedReport.HasErrors()
              && res.Error() == expectedReport.Errors.front(),
              "invalid recipe validator Error propagated verbatim before any rendering");
        Check(r.Calls.empty() && e.Calls.empty() && rec.SaveCalls == 0
              && !std::filesystem::exists(req.OutputFolder), "invalid recipe fails before render or mkdir");
    }

    {
        std::error_code ec;
        std::filesystem::create_directories(root);
        const std::filesystem::path blocker = root / "blocker_file";
        {
            std::ofstream stream(blocker, std::ios::binary | std::ios::trunc);
            stream << "keep me";
        }
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(blocker);
        auto res = coord.Export(req);
        Check(!res.HasValue() && res.Error().Code == ErrorCode::FileWriteFailed
              && res.Error().Field.has_value() && *res.Error().Field == "outputFolder"
              && res.Error().Path.has_value() && *res.Error().Path == blocker,
              "output folder path pointing to existing regular file fails FileWriteFailed outputFolder");
        Check(r.Calls.empty() && e.Calls.empty(), "output directory failure occurs before any face render");
        std::ifstream checkStream(blocker);
        std::string contents;
        std::getline(checkStream, contents);
        Check(contents == "keep me", "blocker file contents unchanged");
        std::filesystem::remove_all(root, ec);
    }

    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        ExportCoordinator coord(r, e, rec);
        const std::filesystem::path nested = root / "deep" / "a" / "b" / "c";
        auto res = coord.Export(MakeBaseRequest(nested));
        Check(res.HasValue() && std::filesystem::is_directory(nested),
              "create_directories creates nested output directories when needed");
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
}

void TestFakeFailuresAndAbort()
{
    const std::filesystem::path root = MakeTempRoot("failures");

    // Render failure at face index 2 (PY).
    {
        std::vector<std::string> events;
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        r.Events = &events;
        e.Events = &events;
        rec.Events = &events;
        r.FailAtCall = 2;
        r.FailureError = Error{ErrorCode::DeviceRemoved, "simulated device lost", std::nullopt, "device", std::nullopt, -2005270523};

        ExportCoordinator coord(r, e, rec);
        const ExportRequest req = MakeBaseRequest(root / "render_fail");
        std::vector<ExportProgress> progress;
        auto res = coord.Export(req, [&](const ExportProgress& p) { progress.push_back(p); });
        Check(!res.HasValue(), "render failure returns failure (no partial success report)");
        if (res.HasError())
        {
            Check(res.Error().Code == ErrorCode::DeviceRemoved
                  && res.Error().Field.has_value() && *res.Error().Field == "device"
                  && res.Error().PlatformCode.has_value() && *res.Error().PlatformCode == -2005270523,
                  "render failure preserves original Code/Field/PlatformCode");
            Check(res.Error().Path.has_value() && *res.Error().Path == ExpectedPngPath(req.OutputFolder, "Test Sky", 2),
                  "render failure Error.Path is exact failed face path");
            Check(res.Error().Message.rfind("Face PY [3/6]: ", 0) == 0, "render failure message names PY [3/6]");
        }
        Check(r.Calls.size() == 3U && e.Calls.size() == 2U && rec.SaveCalls == 0,
              "render failure aborts remaining faces (no encode for failed face, no recipe)");
        Check(progress.size() == 3U, "progress fired only for attempted faces 1..3");
        const std::vector<std::string> expectedEvents = {"render:0", "encode:0", "render:1", "encode:1", "render:2"};
        Check(events == expectedEvents, "render failure exact event order stops after failed render");
    }

    // Invalid ImagePixels returned by renderer at face index 1 (NX).
    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        r.InvalidImageAtCall = 1;
        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "invalid_img");
        auto res = coord.Export(req);
        Check(!res.HasValue() && res.Error().Code == ErrorCode::ReadbackFailed
              && res.Error().Field.has_value() && *res.Error().Field == "pixels"
              && res.Error().Path.has_value() && *res.Error().Path == ExpectedPngPath(req.OutputFolder, "Test Sky", 1),
              "renderer returning invalid ImagePixels fails ReadbackFailed pixels with exact path");
        Check(r.Calls.size() == 2U && e.Calls.size() == 1U && rec.SaveCalls == 0,
              "invalid renderer pixels never reach encoder and abort export");
    }

    // Encode failure at face index 3 (NY) with fake Path wrong -> coordinator overrides Path with exact face path.
    {
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        e.FailAtCall = 3;
        e.FailureError = Error{ErrorCode::FileWriteFailed, "fake disk write error", std::filesystem::path("D:/wrong_path.png"), "overwrite", std::nullopt, 112};

        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "encode_fail");
        req.Overwrite = false;
        std::vector<ExportProgress> progress;
        auto res = coord.Export(req, [&](const ExportProgress& p) { progress.push_back(p); });
        Check(!res.HasValue(), "encode failure returns failure");
        if (res.HasError())
        {
            Check(res.Error().Code == ErrorCode::FileWriteFailed
                  && res.Error().Field.has_value() && *res.Error().Field == "overwrite"
                  && res.Error().PlatformCode.has_value() && *res.Error().PlatformCode == 112,
                  "encode failure preserves Code/Field(overwrite)/PlatformCode");
            Check(res.Error().Path.has_value() && *res.Error().Path == ExpectedPngPath(req.OutputFolder, "Test Sky", 3),
                  "coordinator overwrites wrong inner Path with exact failing face path");
            Check(res.Error().Message.rfind("Face NY [4/6]: ", 0) == 0, "encode failure message names NY [4/6]");
        }
        Check(r.Calls.size() == 4U && e.Calls.size() == 4U && rec.SaveCalls == 0 && progress.size() == 4U,
              "encode failure stops after failed face 3 and skips faces 4..5 and recipe");
        for (const auto& c : e.Calls) Check(!c.Overwrite, "encoder received request Overwrite=false on every call");
    }

    // Recipe Save failure after all 6 faces succeed.
    {
        std::vector<std::string> events;
        FakeRenderer r;
        FakeEncoder e;
        FakeRecipeRepo rec;
        r.Events = &events;
        e.Events = &events;
        rec.Events = &events;
        rec.FailSave = true;
        rec.SaveError = Error{ErrorCode::FileWriteFailed, "recipe target exists", std::nullopt, "overwrite", std::nullopt, 80};

        ExportCoordinator coord(r, e, rec);
        ExportRequest req = MakeBaseRequest(root / "recipe_fail");
        req.Overwrite = false;
        std::vector<ExportProgress> progress;
        auto res = coord.Export(req, [&](const ExportProgress& p) { progress.push_back(p); });
        Check(!res.HasValue(), "recipe failure returns failure (no partial success report)");
        if (res.HasError())
        {
            Check(res.Error().Code == ErrorCode::FileWriteFailed
                  && res.Error().Field.has_value() && *res.Error().Field == "overwrite"
                  && res.Error().PlatformCode.has_value() && *res.Error().PlatformCode == 80,
                  "recipe failure preserves Code/Field/PlatformCode");
            Check(res.Error().Path.has_value() && *res.Error().Path == req.OutputFolder / "Test Sky.recipe.json"
                  && res.Error().Message.rfind("Recipe: ", 0) == 0,
                  "recipe failure reports exact recipe path and Recipe: prefix");
        }
        Check(r.Calls.size() == 6U && e.Calls.size() == 6U && rec.SaveCalls == 1
              && progress.size() == 6U && !rec.LastOverwrite,
              "all 6 faces completed before recipe Save with Overwrite=false");
        Check(events.size() == 13U && events.back() == "recipe:save", "recipe failure occurs strictly after 6 PNG encodes");
    }

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

class TestComScope
{
public:
    TestComScope() noexcept
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) Owns_ = true;
    }
    ~TestComScope()
    {
        if (Owns_) CoUninitialize();
    }
    TestComScope(const TestComScope&) = delete;
    TestComScope& operator=(const TestComScope&) = delete;

private:
    bool Owns_ = false;
};

bool HasPngSignature(const std::vector<std::byte>& bytes)
{
    constexpr unsigned char sig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes.size() < 8U) return false;
    for (std::size_t i = 0; i < 8; ++i)
    {
        if (std::to_integer<unsigned char>(bytes[i]) != sig[i]) return false;
    }
    return true;
}

std::uint64_t Fnv1a64(const std::vector<std::byte>& bytes)
{
    std::uint64_t hash = 14695981039346656037ULL;
    for (std::byte b : bytes)
    {
        hash ^= static_cast<std::uint64_t>(std::to_integer<unsigned char>(b));
        hash *= 1099511628211ULL;
    }
    return hash;
}

struct PngCheck
{
    bool SignatureOk = false;
    bool ContainerPng = false;
    bool DimensionsOk = false;
    bool AlphaAllOpaque = false;
    std::uint64_t NonBackgroundPixels = 0;
};

PngCheck DecodeAndCheckPng(const std::filesystem::path& path, std::uint32_t expectedSize)
{
    PngCheck out{};
    WindowsFileSystem fs;
    auto raw = fs.Read(path);
    if (raw.HasValue()) out.SignatureOk = HasPngSignature(raw.Value());

    TestComScope com;
    {
        ComPtr<IWICImagingFactory> factory;
        if (FAILED(CoCreateInstance(
                CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                __uuidof(IWICImagingFactory), reinterpret_cast<void**>(factory.GetAddressOf())))) return out;

        ComPtr<IWICBitmapDecoder> decoder;
        if (FAILED(factory->CreateDecoderFromFilename(
                path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()))) return out;

        GUID container{};
        if (FAILED(decoder->GetContainerFormat(&container))) return out;
        out.ContainerPng = IsEqualGUID(container, GUID_ContainerFormatPng);

        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return out;

        UINT w = 0;
        UINT h = 0;
        if (FAILED(frame->GetSize(&w, &h))) return out;
        out.DimensionsOk = (w == expectedSize && h == expectedSize);
        if (w == 0U || h == 0U) return out;

        ComPtr<IWICFormatConverter> converter;
        if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))) return out;
        if (FAILED(converter->Initialize(
                frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                WICBitmapPaletteTypeCustom))) return out;

        std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4U);
        if (FAILED(converter->CopyPixels(nullptr, w * 4U, static_cast<UINT>(rgba.size()), rgba.data()))) return out;

        out.AlphaAllOpaque = true;
        for (std::size_t i = 0; i < rgba.size(); i += 4U)
        {
            if (rgba[i + 3] != 255U) out.AlphaAllOpaque = false;
            if (rgba[i] + rgba[i + 1] + rgba[i + 2] > 0U) ++out.NonBackgroundPixels;
        }
    }
    return out;
}

void TestRealD3D11WicExport()
{
    WindowsFileSystem fs;
    StrcCatalogRepository catalogRepo(fs);
    const std::filesystem::path realPath =
        std::filesystem::path(THESTARS_SOURCE_DIR) / "assets/catalogs" / "RealSky.bin";
    auto loaded = catalogRepo.Load(realPath);
    Check(loaded.HasValue(), "RealSky.bin loaded via StrcCatalogRepository for real export (never skipped)");
    if (!loaded.HasValue()) return;
    const Catalog& catalog = loaded.Value();
    Check(catalog.Size() == 109400U && catalog.Metadata().HeroCount == 492U, "RealSky star and hero counts");
    Check(catalog.Metadata().DisplayName == "HYG v42 Full Catalog (Real Sky)", "RealSky DisplayName exact string");

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_DEBUG,
        levels, 2, D3D11_SDK_VERSION, device.GetAddressOf(), &chosen, context.GetAddressOf());
    if (FAILED(hr))
    {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, device.GetAddressOf(), &chosen, context.GetAddressOf());
    }
    Check(SUCCEEDED(hr) && device != nullptr && context != nullptr, "WARP device/context created for real export");
    if (FAILED(hr) || device == nullptr || context == nullptr) return;

    auto rendererRes = D3D11Renderer::Create(device.Get(), context.Get());
    Check(rendererRes.HasValue(), "D3D11Renderer::Create for real export");
    if (!rendererRes.HasValue()) return;
    auto renderer = std::move(rendererRes).Value();
    Check(renderer->SetCatalog(catalog).HasValue(), "RealSky SetCatalog on D3D11Renderer");
    Check(renderer->ResizeTarget(640, 360).HasValue(), "D3D11Renderer ResizeTarget 640x360 viewport");

    D3D11_TEXTURE2D_DESC rtDesc{};
    rtDesc.Width = 640;
    rtDesc.Height = 360;
    rtDesc.MipLevels = 1;
    rtDesc.ArraySize = 1;
    rtDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    rtDesc.SampleDesc.Count = 1;
    rtDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> rtTex;
    ComPtr<ID3D11RenderTargetView> rtRtv;
    Check(SUCCEEDED(device->CreateTexture2D(&rtDesc, nullptr, rtTex.GetAddressOf()))
          && SUCCEEDED(device->CreateRenderTargetView(rtTex.Get(), nullptr, rtRtv.GetAddressOf())),
          "caller 640x360 RTV created");

    const float clearBg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    context->ClearRenderTargetView(rtRtv.Get(), clearBg);
    Check(renderer->Render(Camera{}, RenderSettings{}, RenderTarget{rtRtv.Get(), 640, 360}).HasValue(),
          "reference viewport Render at 640x360 before export");
    const RenderStatistics statsBefore = renderer->GetStatistics();

    D3D11CubemapRenderer adapter(*renderer);
    auto directFace = adapter.RenderFace(CubemapFace::PositiveZ, 256U, RenderSettings{});
    Check(directFace.HasValue() && directFace.Value().IsValid() && directFace.Value().Width == 256U,
          "D3D11CubemapRenderer adapter delegates current catalog face rendering");
    auto adapterBadSize = adapter.RenderFace(CubemapFace::PositiveZ, 300U, RenderSettings{});
    Check(!adapterBadSize.HasValue() && adapterBadSize.Error().Code == ErrorCode::InvalidInput
          && adapterBadSize.Error().Field.has_value() && *adapterBadSize.Error().Field == "faceSize",
          "D3D11CubemapRenderer adapter passes through RenderCubemapFace errors unchanged");

    WicImageEncoder wicEncoder(fs);
    JsonRecipeRepository recipeRepo(fs);
    ExportCoordinator coordinator(adapter, wicEncoder, recipeRepo);

    const std::filesystem::path outDir = std::filesystem::path(THESTARS_SOURCE_DIR) / "build" / "c28-real-export";
    std::error_code ec;
    std::filesystem::remove_all(outDir, ec);
    Check(!std::filesystem::exists(outDir), "clean baseline before real export folder creation");

    ExportRequest req{};
    req.OutputFolder = outDir;
    req.CatalogDisplayName = catalog.Metadata().DisplayName;
    req.SourceCatalogId = catalog.Id();
    req.FaceSize = 256U;
    req.Format = 0;
    req.IncludeRecipe = true;
    req.Overwrite = true;
    req.Settings = RenderSettings{};
    req.Recipe = GenerationRecipe{}; // explicit default test-data snapshot, not RealSky provenance

    std::cout << "C28RecipeNotice snapshot=explicit_default_test_data_not_RealSky_provenance\n";
    std::cout << "C28LicenseNotice real=HYG_v42_CC_BY-SA_4.0\n";

    std::vector<ExportProgress> progress;
    auto exp = coordinator.Export(req, [&](const ExportProgress& p) { progress.push_back(p); });
    Check(exp.HasValue(), "real D3D11+WIC six-face export to build/c28-real-export succeeds");
    if (!exp.HasValue())
    {
        std::cerr << "Real export error: " << exp.Error().Message << " path="
                  << (exp.Error().Path.has_value() ? exp.Error().Path->string() : std::string("<none>")) << '\n';
        return;
    }

    const std::string base = catalog.Metadata().DisplayName;
    std::vector<std::filesystem::path> allPaths;
    for (std::size_t i = 0; i < 6; ++i) allPaths.push_back(ExpectedPngPath(outDir, base, i));
    const std::filesystem::path recipePath = outDir / (base + ".recipe.json");
    allPaths.push_back(recipePath);

    Check(progress.size() == 6U, "real export progress callback ran 6 times");
    Check(CountRegularFiles(outDir) == 7U && CountTmpFiles(outDir) == 0U,
          "build/c28-real-export contains exactly 7 files and zero .tmp artifacts");

    std::vector<std::vector<std::byte>> originalBytes(7U);
    for (std::size_t i = 0; i < 6; ++i)
    {
        auto raw = fs.Read(allPaths[i]);
        Check(raw.HasValue(), "read exported real face PNG");
        if (raw.HasValue()) originalBytes[i] = raw.Value();

        const PngCheck check = DecodeAndCheckPng(allPaths[i], 256U);
        Check(check.SignatureOk && check.ContainerPng && check.DimensionsOk,
              "real face PNG signature, PNG container, and 256x256 dimensions verified");
        Check(check.NonBackgroundPixels > 0U && check.AlphaAllOpaque,
              "real face PNG has non-background content and opaque alpha 255");
        std::cout << "C28RealFace index=" << i << " suffix=" << kSuffixes[i]
                  << " width=256 height=256 nonBackgroundPx=" << check.NonBackgroundPixels
                  << " rawPngFnv1a64=0x" << std::hex << Fnv1a64(originalBytes[i]) << std::dec << '\n';
    }

    auto loadedRecipe = recipeRepo.Load(recipePath);
    Check(loadedRecipe.HasValue() && loadedRecipe.Value() == *req.Recipe,
          "exported .recipe.json round-trips via JsonRecipeRepository::Load to exact recipe snapshot");
    auto recipeRaw = fs.Read(recipePath);
    Check(recipeRaw.HasValue(), "read exported recipe raw bytes");
    if (recipeRaw.HasValue()) originalBytes[6] = recipeRaw.Value();

    Check(renderer->GetStatistics() == statsBefore,
          "GetStatistics() bit-identical after full six-face real export");
    context->ClearRenderTargetView(rtRtv.Get(), clearBg);
    Check(renderer->Render(Camera{}, RenderSettings{}, RenderTarget{rtRtv.Get(), 640, 360}).HasValue(),
          "viewport geometry 640x360 still intact and Render succeeds after real export");

    auto repeat = coordinator.Export(req);
    Check(repeat.HasValue() && repeat.Value() == exp.Value(), "real repeated export produces identical ExportReport");
    bool allBytesEqual = true;
    for (std::size_t i = 0; i < 7; ++i)
    {
        auto raw = fs.Read(allPaths[i]);
        if (!raw.HasValue() || raw.Value() != originalBytes[i]) allBytesEqual = false;
    }
    Check(allBytesEqual, "real repeated export produces bit-identical bytes for all 6 PNGs and recipe JSON");

    ExportRequest refuseReq = req;
    refuseReq.Overwrite = false;
    auto refuseRes = coordinator.Export(refuseReq);
    Check(!refuseRes.HasValue() && refuseRes.Error().Code == ErrorCode::FileWriteFailed
          && refuseRes.Error().Field.has_value() && *refuseRes.Error().Field == "overwrite"
          && refuseRes.Error().Path.has_value() && *refuseRes.Error().Path == ExpectedPngPath(outDir, base, 0)
          && refuseRes.Error().Message.rfind("Face PX [1/6]: ", 0) == 0,
          "real export Overwrite=false refuses face PX with FileWriteFailed/overwrite and exact path");

    bool preservedBytes = true;
    for (std::size_t i = 0; i < 7; ++i)
    {
        auto raw = fs.Read(allPaths[i]);
        if (!raw.HasValue() || raw.Value() != originalBytes[i]) preservedBytes = false;
    }
    Check(preservedBytes, "real no-overwrite refusal leaves all 7 previous files byte-identical");
    Check(CountTmpFiles(outDir) == 0U && CountRegularFiles(outDir) == 7U,
          "real no-overwrite refusal leaves zero temporary files and exact 7 outputs");

    std::cout << "C28RealExportSummary dir=" << outDir.string()
              << " faceCount=" << exp.Value().Faces.size()
              << " recipeRoundTrip=" << (loadedRecipe.HasValue() && loadedRecipe.Value() == *req.Recipe ? 1 : 0)
              << " deterministicRepeat=" << (allBytesEqual ? 1 : 0)
              << " noOverwritePreserved=" << (preservedBytes ? 1 : 0) << '\n';

    // Note: adapter wrapped renderer's current catalog; renderer teardown after adapter scope ends in reverse order.
}
}

int main()
{
    TestFakeSuccessAndOrder();
    TestSanitizationAndValidation();
    TestFakeFailuresAndAbort();
    TestRealD3D11WicExport();

    const HRESULT comProbe = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Check(comProbe == S_OK, "main thread COM-uninitialized at end of C28 tests");
    if (comProbe == S_OK || comProbe == S_FALSE) CoUninitialize();

    std::cout << "ExportTests: checks=" << Checks << " failures=" << Failures << '\n';
    return Failures == 0 ? 0 : 1;
}
