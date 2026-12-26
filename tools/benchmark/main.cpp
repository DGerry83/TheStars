#include "benchmark_io.h"
#include "benchmark_capture.h"

#include "Application/Performance/IClock.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/RendererStatisticsSource.h"
#include "Infrastructure/Timing/SystemClock.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/D3D11/D3D11Renderer.h"

#include <windows.h>
#include <winternl.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <winreg.h>
#include <intrin.h>

#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

constexpr const char* kUsageLine =
    "Usage: TheStarsBenchmark (--full | --smoke | --custom) --output-dir <dir> [--driver hardware|warp] "
    "[--warmup N] [--frames N] [--budget-ms N] [--sync-timeout-ms N] [--catalog-dir <dir>] [--capture-dir <dir>] "
    "[--resolutions <WxH[,WxH...]>] [--catalogs <keys>] [--blooms <modes>] [--sizes <modes>] [--bloom-intensity <float>] [--overwrite]";
constexpr const char* kBundledCatalogFileName = "hyg_v42_tycho2_400k.bin";
constexpr std::size_t kEventRingSize = 8;
constexpr int kMaxFramesInFlight = 2;
constexpr const char* kSyncStrategyName = "offscreen_flush_event_sync";
constexpr const char* kRenderTargetFormatName = "DXGI_FORMAT_R8G8B8A8_UNORM";

struct CliOptions
{
    bool Full = false;
    bool Smoke = false;
    bool Custom = false;
    bool Overwrite = false;
    bool HasDriver = false;
    bool HasWarmup = false;
    bool HasFrames = false;
    bool HasBudgetMs = false;
    bool HasSyncTimeout = false;
    bool HasResolutions = false;
    bool HasCatalogs = false;
    bool HasBlooms = false;
    bool HasSizes = false;
    bool HasBloomIntensity = false;
    bool HasCaptureDir = false;
    std::string DriverRequest = "hardware";
    std::string OutputDir;
    std::string CatalogDir;
    std::string ResolutionsArg;
    std::string CatalogsArg;
    std::string BloomsArg;
    std::string SizesArg;
    std::string BloomIntensityArg;
    std::string CaptureDir;
    int Warmup = 0;
    int Frames = 0;
    double BudgetMs = 0.0;
    double SyncTimeoutMs = 0.0;
    float BloomIntensity = 0.5F;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> Resolutions;
    std::vector<std::string> CatalogKeys;
    std::vector<BloomMode> Blooms;
    std::vector<StarSizeMode> SizeModes;
};

void PrintUsageWithError(std::string_view detail)
{
    if (!detail.empty())
    {
        std::cerr << detail << '\n';
    }
    std::cerr << kUsageLine << '\n';
}

bool ParseBoundedInt(std::string_view text, long long minValue, long long maxValue, int& out)
{
    if (text.empty()) return false;
    long long value = 0;
    const auto res = std::from_chars(text.data(), text.data() + text.size(), value);
    if (res.ec != std::errc() || res.ptr != text.data() + text.size()) return false;
    if (value < minValue || value > maxValue) return false;
    out = static_cast<int>(value);
    return true;
}

bool SplitCommaTokens(std::string_view text, std::vector<std::string>& out)
{
    out.clear();
    if (text.empty()) return false;
    std::size_t start = 0;
    while (true)
    {
        const std::size_t comma = text.find(',', start);
        const std::size_t end = (comma == std::string_view::npos) ? text.size() : comma;
        if (end == start) return false;
        out.emplace_back(text.substr(start, end - start));
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return true;
}

bool ParseResolutionList(std::string_view text, std::vector<std::pair<std::uint32_t, std::uint32_t>>& out)
{
    std::vector<std::string> tokens;
    if (!SplitCommaTokens(text, tokens) || tokens.size() > 8) return false;
    out.clear();
    for (const auto& tok : tokens)
    {
        const std::size_t xPos = tok.find('x');
        if (xPos == std::string::npos || tok.find('x', xPos + 1) != std::string::npos) return false;
        int w = 0;
        int h = 0;
        if (!ParseBoundedInt(std::string_view(tok).substr(0, xPos), 64, 8192, w)) return false;
        if (!ParseBoundedInt(std::string_view(tok).substr(xPos + 1), 64, 8192, h)) return false;
        const auto pair = std::make_pair(static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h));
        for (const auto& existing : out)
        {
            if (existing == pair) return false;
        }
        out.push_back(pair);
    }
    return true;
}

int ParseCli(int argc, char* argv[], CliOptions& out, bool& handledEarly)
{
    handledEarly = false;
    if (argc == 2 && std::string_view(argv[1]) == "--version")
    {
        std::cout << "TheStarsBenchmark 0.1.0\n";
        handledEarly = true;
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--help")
    {
        PrintUsageWithError("TheStarsBenchmark benchmark CLI help");
        handledEarly = true;
        return 2;
    }
    if (argc < 2)
    {
        PrintUsageWithError("Missing required --full, --smoke, or --custom mode and --output-dir.");
        handledEarly = true;
        return 2;
    }

    std::array<bool, 16> seenFlags{};
    auto markSeen = [&](int slot, std::string_view flagName) -> bool
    {
        if (seenFlags[static_cast<std::size_t>(slot)])
        {
            PrintUsageWithError(std::string("Duplicate flag: ") + std::string(flagName));
            return false;
        }
        seenFlags[static_cast<std::size_t>(slot)] = true;
        return true;
    };

    for (int i = 1; i < argc; ++i)
    {
        const std::string_view arg(argv[i]);
        if (arg == "--full")
        {
            if (!markSeen(0, arg)) return 2;
            out.Full = true;
        }
        else if (arg == "--smoke")
        {
            if (!markSeen(1, arg)) return 2;
            out.Smoke = true;
        }
        else if (arg == "--custom")
        {
            if (!markSeen(9, arg)) return 2;
            out.Custom = true;
        }
        else if (arg == "--output-dir")
        {
            if (!markSeen(2, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--output-dir requires a non-empty path argument.");
                return 2;
            }
            out.OutputDir = argv[++i];
        }
        else if (arg == "--driver")
        {
            if (!markSeen(3, arg)) return 2;
            if (i + 1 >= argc)
            {
                PrintUsageWithError("--driver requires 'hardware' or 'warp'.");
                return 2;
            }
            out.DriverRequest = argv[++i];
            out.HasDriver = true;
            if (out.DriverRequest != "hardware" && out.DriverRequest != "warp")
            {
                PrintUsageWithError("--driver must be 'hardware' or 'warp'.");
                return 2;
            }
        }
        else if (arg == "--warmup")
        {
            if (!markSeen(4, arg)) return 2;
            if (i + 1 >= argc || !ParseBoundedInt(argv[i + 1], 0, 10000, out.Warmup))
            {
                PrintUsageWithError("--warmup must be an integer in [0, 10000].");
                return 2;
            }
            ++i;
            out.HasWarmup = true;
        }
        else if (arg == "--frames")
        {
            if (!markSeen(5, arg)) return 2;
            if (i + 1 >= argc || !ParseBoundedInt(argv[i + 1], 1, 10000, out.Frames))
            {
                PrintUsageWithError("--frames must be an integer in [1, 10000].");
                return 2;
            }
            ++i;
            out.HasFrames = true;
        }
        else if (arg == "--budget-ms")
        {
            if (!markSeen(6, arg)) return 2;
            int budgetInt = 0;
            if (i + 1 >= argc || !ParseBoundedInt(argv[i + 1], 1, 600000, budgetInt))
            {
                PrintUsageWithError("--budget-ms must be an integer in [1, 600000].");
                return 2;
            }
            out.BudgetMs = static_cast<double>(budgetInt);
            ++i;
            out.HasBudgetMs = true;
        }
        else if (arg == "--sync-timeout-ms")
        {
            if (!markSeen(8, arg)) return 2;
            int syncMs = 0;
            if (i + 1 >= argc || !ParseBoundedInt(argv[i + 1], 50, 60000, syncMs))
            {
                PrintUsageWithError("--sync-timeout-ms must be an integer in [50, 60000].");
                return 2;
            }
            out.SyncTimeoutMs = static_cast<double>(syncMs);
            ++i;
            out.HasSyncTimeout = true;
        }
        else if (arg == "--catalog-dir")
        {
            if (!markSeen(7, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--catalog-dir requires a non-empty path argument.");
                return 2;
            }
            out.CatalogDir = argv[++i];
        }
        else if (arg == "--resolutions")
        {
            if (!markSeen(10, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--resolutions requires a non-empty comma-separated WxH list.");
                return 2;
            }
            out.ResolutionsArg = argv[++i];
            out.HasResolutions = true;
        }
        else if (arg == "--catalogs")
        {
            if (!markSeen(11, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--catalogs requires a non-empty comma-separated catalog key list.");
                return 2;
            }
            out.CatalogsArg = argv[++i];
            out.HasCatalogs = true;
        }
        else if (arg == "--blooms")
        {
            if (!markSeen(12, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--blooms requires a non-empty comma-separated list (classic,softhdr).");
                return 2;
            }
            out.BloomsArg = argv[++i];
            out.HasBlooms = true;
        }
        else if (arg == "--sizes")
        {
            if (!markSeen(13, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--sizes requires a non-empty comma-separated list (legacy,angular).");
                return 2;
            }
            out.SizesArg = argv[++i];
            out.HasSizes = true;
        }
        else if (arg == "--bloom-intensity")
        {
            if (!markSeen(15, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--bloom-intensity requires a numeric value in [0, 2].");
                return 2;
            }
            const std::string_view text = argv[i + 1];
            double value = 0.0;
            const auto res = std::from_chars(text.data(), text.data() + text.size(), value);
            if (res.ec != std::errc() || res.ptr != text.data() + text.size()
                || !std::isfinite(value) || value < 0.0 || value > 2.0)
            {
                PrintUsageWithError("--bloom-intensity must be a finite number in [0, 2].");
                return 2;
            }
            out.BloomIntensity = static_cast<float>(value);
            out.BloomIntensityArg = text;
            out.HasBloomIntensity = true;
            ++i;
        }
        else if (arg == "--capture-dir")
        {
            if (!markSeen(14, arg)) return 2;
            if (i + 1 >= argc || argv[i + 1][0] == '\0')
            {
                PrintUsageWithError("--capture-dir requires a non-empty path argument.");
                return 2;
            }
            out.CaptureDir = argv[++i];
            out.HasCaptureDir = true;
        }
        else if (arg == "--overwrite")
        {
            if (out.Overwrite)
            {
                PrintUsageWithError("Duplicate flag: --overwrite");
                return 2;
            }
            out.Overwrite = true;
        }
        else
        {
            PrintUsageWithError(std::string("Unknown argument: ") + std::string(arg));
            return 2;
        }
    }

    const int modeCount = (out.Full ? 1 : 0) + (out.Smoke ? 1 : 0) + (out.Custom ? 1 : 0);
    if (modeCount != 1)
    {
        PrintUsageWithError("Exactly one of --full, --smoke, or --custom must be specified.");
        return 2;
    }
    if (out.OutputDir.empty())
    {
        PrintUsageWithError("--output-dir is required and must be explicit.");
        return 2;
    }
    if (!out.Custom)
    {
        const char* disallowedFlag = nullptr;
        if (out.HasResolutions) disallowedFlag = "--resolutions";
        else if (out.HasCatalogs) disallowedFlag = "--catalogs";
        else if (out.HasBlooms) disallowedFlag = "--blooms";
        else if (out.HasSizes) disallowedFlag = "--sizes";
        else if (out.HasBloomIntensity) disallowedFlag = "--bloom-intensity";
        else if (out.HasCaptureDir) disallowedFlag = "--capture-dir";
        if (disallowedFlag != nullptr)
        {
            PrintUsageWithError(std::string(disallowedFlag) + " is only valid with --custom.");
            return 2;
        }
    }
    if (out.Full && out.DriverRequest == "warp")
    {
        PrintUsageWithError("--full reference matrix requires hardware driver; use --smoke --driver warp for WARP correctness.");
        return 2;
    }

    if (out.Full)
    {
        if (!out.HasWarmup) out.Warmup = 20;
        if (!out.HasFrames) out.Frames = 120;
        if (!out.HasBudgetMs) out.BudgetMs = 30000.0;
    }
    else if (out.Smoke)
    {
        if (!out.HasWarmup) out.Warmup = (out.DriverRequest == "warp") ? 2 : 3;
        if (!out.HasFrames) out.Frames = (out.DriverRequest == "warp") ? 6 : 12;
        if (!out.HasBudgetMs) out.BudgetMs = 10000.0;
    }
    else
    {
        if (!out.HasWarmup) out.Warmup = (out.DriverRequest == "warp") ? 5 : 20;
        if (!out.HasFrames) out.Frames = (out.DriverRequest == "warp") ? 30 : 120;
        if (!out.HasBudgetMs) out.BudgetMs = 30000.0;
    }
    if (!out.HasSyncTimeout)
    {
        out.SyncTimeoutMs = (out.DriverRequest == "warp") ? 5000.0 : 250.0;
    }

    if (out.Custom)
    {
        if (!out.HasResolutions)
        {
            out.Resolutions = {{2560U, 1440U}};
        }
        else if (!ParseResolutionList(out.ResolutionsArg, out.Resolutions))
        {
            PrintUsageWithError("--resolutions must contain 1 to 8 unique WxH entries with dimensions in [64, 8192].");
            return 2;
        }

        const std::array<std::string, 4> canonicalCatalogs = {"proc50k", "proc100k", "proc500k", "bundled400k"};
        std::array<bool, 4> catSeen{};
        if (!out.HasCatalogs)
        {
            catSeen = {true, false, true, true};
        }
        else
        {
            std::vector<std::string> tokens;
            if (!SplitCommaTokens(out.CatalogsArg, tokens))
            {
                PrintUsageWithError("--catalogs must be a non-empty comma-separated list of catalog keys.");
                return 2;
            }
            for (const auto& tok : tokens)
            {
                int found = -1;
                for (std::size_t c = 0; c < canonicalCatalogs.size(); ++c)
                {
                    if (canonicalCatalogs[c] == tok) found = static_cast<int>(c);
                }
                if (found < 0)
                {
                    PrintUsageWithError("Unknown catalog key in --catalogs (expected proc50k,proc100k,proc500k,bundled400k): " + tok);
                    return 2;
                }
                if (catSeen[static_cast<std::size_t>(found)])
                {
                    PrintUsageWithError("Duplicate catalog key in --catalogs: " + tok);
                    return 2;
                }
                catSeen[static_cast<std::size_t>(found)] = true;
            }
        }
        for (std::size_t c = 0; c < canonicalCatalogs.size(); ++c)
        {
            if (catSeen[c]) out.CatalogKeys.push_back(canonicalCatalogs[c]);
        }

        std::array<bool, 2> bloomSeen{};
        if (!out.HasBlooms)
        {
            bloomSeen = {true, true};
        }
        else
        {
            std::vector<std::string> tokens;
            if (!SplitCommaTokens(out.BloomsArg, tokens))
            {
                PrintUsageWithError("--blooms must be a non-empty comma-separated list (classic,softhdr).");
                return 2;
            }
            for (const auto& tok : tokens)
            {
                if (tok == "classic") { if (bloomSeen[0]) { PrintUsageWithError("Duplicate bloom mode in --blooms: classic"); return 2; } bloomSeen[0] = true; }
                else if (tok == "softhdr") { if (bloomSeen[1]) { PrintUsageWithError("Duplicate bloom mode in --blooms: softhdr"); return 2; } bloomSeen[1] = true; }
                else { PrintUsageWithError("Unknown bloom mode in --blooms (expected classic,softhdr): " + tok); return 2; }
            }
        }
        if (bloomSeen[0]) out.Blooms.push_back(BloomMode::Classic);
        if (bloomSeen[1]) out.Blooms.push_back(BloomMode::SoftHdr);

        std::array<bool, 2> sizeSeen{};
        if (!out.HasSizes)
        {
            sizeSeen = {true, true};
        }
        else
        {
            std::vector<std::string> tokens;
            if (!SplitCommaTokens(out.SizesArg, tokens))
            {
                PrintUsageWithError("--sizes must be a non-empty comma-separated list (legacy,angular).");
                return 2;
            }
            for (const auto& tok : tokens)
            {
                if (tok == "legacy") { if (sizeSeen[0]) { PrintUsageWithError("Duplicate size mode in --sizes: legacy"); return 2; } sizeSeen[0] = true; }
                else if (tok == "angular") { if (sizeSeen[1]) { PrintUsageWithError("Duplicate size mode in --sizes: angular"); return 2; } sizeSeen[1] = true; }
                else { PrintUsageWithError("Unknown size mode in --sizes (expected legacy,angular): " + tok); return 2; }
            }
        }
        if (sizeSeen[0]) out.SizeModes.push_back(StarSizeMode::Legacy);
        if (sizeSeen[1]) out.SizeModes.push_back(StarSizeMode::Angular);
    }
    return 0;
}

struct ComInitGuard
{
    HRESULT Hr = E_FAIL;
    ComInitGuard() { Hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
    ~ComInitGuard() { if (SUCCEEDED(Hr)) CoUninitialize(); }
};

std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    const int needed = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return std::string();
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string NarrowAsciiLower(std::string s)
{
    for (char& c : s)
    {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

std::string ReadRegistryString(HKEY key, const wchar_t* valueName)
{
    wchar_t buffer[512]{};
    DWORD byteCount = sizeof(buffer);
    DWORD type = 0;
    const LONG rc = RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer), &byteCount);
    if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || byteCount < 2)
    {
        return std::string();
    }
    const std::size_t chars = byteCount / sizeof(wchar_t);
    std::wstring w(buffer, chars);
    while (!w.empty() && w.back() == L'\0') w.pop_back();
    return WideToUtf8(w);
}

void QueryDriverFromRegistry(std::uint32_t vendorId, std::uint32_t deviceId, std::string& outVersion, std::string& outDate)
{
    outVersion = "unknown";
    outDate = "unknown";
    const HKEY classKeyPathRoot = HKEY_LOCAL_MACHINE;
    const wchar_t* classPath = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    HKEY rootKey = nullptr;
    if (RegOpenKeyExW(classKeyPathRoot, classPath, 0, KEY_READ, &rootKey) != ERROR_SUCCESS)
    {
        return;
    }

    char vendorHex[16]{};
    char deviceHex[16]{};
    std::snprintf(vendorHex, sizeof(vendorHex), "ven_%04x", static_cast<unsigned>(vendorId));
    std::snprintf(deviceHex, sizeof(deviceHex), "dev_%04x", static_cast<unsigned>(deviceId));
    const std::string needleVendor = vendorHex;
    const std::string needleDevice = deviceHex;

    for (int index = 0; index < 256; ++index)
    {
        wchar_t subName[128]{};
        DWORD subLen = 128;
        const LONG enumRc = RegEnumKeyExW(rootKey, static_cast<DWORD>(index), subName, &subLen, nullptr, nullptr, nullptr, nullptr);
        if (enumRc != ERROR_SUCCESS) break;
        HKEY subKey = nullptr;
        if (RegOpenKeyExW(rootKey, subName, 0, KEY_READ, &subKey) != ERROR_SUCCESS) continue;
        const std::string matchingId = NarrowAsciiLower(ReadRegistryString(subKey, L"MatchingDeviceId"));
        const std::string version = ReadRegistryString(subKey, L"DriverVersion");
        const std::string date = ReadRegistryString(subKey, L"DriverDate");
        RegCloseKey(subKey);

        if (matchingId.find(needleVendor) != std::string::npos && matchingId.find(needleDevice) != std::string::npos
            && !version.empty())
        {
            outVersion = version;
            outDate = date.empty() ? std::string("unknown") : date;
            RegCloseKey(rootKey);
            return;
        }
    }
    RegCloseKey(rootKey);
}



void FillEnvironment(BenchmarkEnvironment& env, ID3D11Device* device, const std::string& driverRequest)
{
    env.DriverType = driverRequest;
    env.IsHardware = (driverRequest == "hardware");
#ifdef _DEBUG
    env.BuildConfiguration = "Debug";
    env.IsDebugBuild = true;
#else
    env.BuildConfiguration = "Release";
    env.IsDebugBuild = false;
#endif
    env.ExecutableVersion = "0.1.0";
    env.ExecutableName = "TheStarsBenchmark";
#if defined(_MSC_FULL_VER)
    env.CompilerDescription = "MSVC " + std::to_string(_MSC_VER) + " (" + std::to_string(_MSC_FULL_VER) + ")";
#else
    env.CompilerDescription = "C++20 compiler";
#endif

    const auto nowSys = std::chrono::system_clock::now();
    const auto tt = std::chrono::system_clock::to_time_t(nowSys);
    std::tm utcTm{};
    gmtime_s(&utcTm, &tt);
    char utcBuf[64]{};
    std::snprintf(utcBuf, sizeof(utcBuf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  utcTm.tm_year + 1900, utcTm.tm_mon + 1, utcTm.tm_mday,
                  utcTm.tm_hour, utcTm.tm_min, utcTm.tm_sec);
    env.GeneratedUtcIso = utcBuf;

    int cpuInfo[4]{};
    char brand[64]{};
    __cpuid(cpuInfo, static_cast<int>(0x80000000u));
    const unsigned maxExt = static_cast<unsigned>(cpuInfo[0]);
    if (maxExt >= 0x80000004u)
    {
        char* b = brand;
        for (unsigned leaf = 0x80000002u; leaf <= 0x80000004u; ++leaf)
        {
            __cpuid(cpuInfo, static_cast<int>(leaf));
            std::memcpy(b, &cpuInfo[0], 4); b += 4;
            std::memcpy(b, &cpuInfo[1], 4); b += 4;
            std::memcpy(b, &cpuInfo[2], 4); b += 4;
            std::memcpy(b, &cpuInfo[3], 4); b += 4;
        }
    }
    std::string cpuBrand(brand);
    while (!cpuBrand.empty() && cpuBrand.front() == ' ') cpuBrand.erase(cpuBrand.begin());
    while (!cpuBrand.empty() && cpuBrand.back() == ' ') cpuBrand.pop_back();
    env.CpuName = cpuBrand.empty() ? "unknown" : cpuBrand;
    SYSTEM_INFO sysInfo{};
    GetNativeSystemInfo(&sysInfo);
    env.CpuLogicalCores = static_cast<std::uint32_t>(sysInfo.dwNumberOfProcessors);

    using RtlGetVersionFn = LONG (WINAPI*)(PRTL_OSVERSIONINFOW);
    std::string osDesc = "Windows NT (version query unavailable)";
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll != nullptr)
    {
        auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
        if (fn != nullptr)
        {
            RTL_OSVERSIONINFOW ver{};
            ver.dwOSVersionInfoSize = sizeof(ver);
            if (fn(&ver) == 0)
            {
                const std::string family = ver.dwBuildNumber >= 22000 ? "Windows 11" : "Windows 10";
                osDesc = family + " " + std::to_string(ver.dwMajorVersion) + "." + std::to_string(ver.dwMinorVersion)
                    + "." + std::to_string(ver.dwBuildNumber);
            }
        }
    }
    env.OsDescription = osDesc;

    env.GpuName = "unknown";
    ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(dxgiDevice.GetAddressOf()))) && dxgiDevice != nullptr)
    {
        ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) && adapter != nullptr)
        {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc)))
            {
                env.GpuName = WideToUtf8(std::wstring(desc.Description));
                env.GpuVendorId = desc.VendorId;
                env.GpuDeviceId = desc.DeviceId;
                env.GpuSubSysId = desc.SubSysId;
                env.GpuDedicatedVideoMemoryBytes = static_cast<std::uint64_t>(desc.DedicatedVideoMemory);
                char luidBuf[64]{};
                std::snprintf(luidBuf, sizeof(luidBuf), "%08x-%08x",
                              static_cast<unsigned>(desc.AdapterLuid.HighPart), static_cast<unsigned>(desc.AdapterLuid.LowPart));
                env.GpuAdapterLuid = luidBuf;
            }
        }
    }
    QueryDriverFromRegistry(env.GpuVendorId, env.GpuDeviceId, env.GpuDriverVersion, env.GpuDriverDate);
}

std::map<std::string, double> RecipeSettingsToMap(const GenerationSettings& s)
{
    return {
        {"generation.algorithmVersion", static_cast<double>(s.AlgorithmVersion)},
        {"generation.bandBoost", s.BandBoost},
        {"generation.bandSharpness", s.BandSharpness},
        {"generation.bulgeHeight", s.BulgeHeight},
        {"generation.bulgeIntensity", s.BulgeIntensity},
        {"generation.bulgeNoiseScale", s.BulgeNoiseScale},
        {"generation.bulgeNoiseStrength", s.BulgeNoiseStrength},
        {"generation.bulgeSoftness", s.BulgeSoftness},
        {"generation.bulgeWidth", s.BulgeWidth},
        {"generation.clustering", s.Clustering},
        {"generation.colorSaturation", s.ColorSaturation},
        {"generation.count", static_cast<double>(s.Count)},
        {"generation.discFalloff", s.DiscFalloff},
        {"generation.discFlatness", s.DiscFlatness},
        {"generation.heroCount", static_cast<double>(s.HeroCount)},
        {"generation.magnitudeBias", s.MagnitudeBias},
        {"generation.mainSequenceStrength", s.MainSequenceStrength},
        {"generation.maxMagnitude", s.MaxMagnitude},
        {"generation.minMagnitude", s.MinMagnitude},
        {"generation.populationBias", s.PopulationBias},
        {"generation.redGiantFrequency", s.RedGiantFrequency},
        {"generation.seed", static_cast<double>(s.Seed)},
    };
}

std::filesystem::path GetExecutableDir()
{
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return std::filesystem::current_path();
    return std::filesystem::path(std::wstring(buf, len)).parent_path();
}

std::filesystem::path ResolveBundled400kPath(WindowsFileSystem& fs, const std::string& catalogDirOption)
{
    if (!catalogDirOption.empty())
    {
        return std::filesystem::path(catalogDirOption) / kBundledCatalogFileName;
    }
    const std::filesystem::path exeDir = GetExecutableDir();
#ifdef THESTARS_SOURCE_DIR
    const std::filesystem::path sourceCatalogs = std::filesystem::path(THESTARS_SOURCE_DIR) / "assets" / "catalogs" / kBundledCatalogFileName;
#else
    const std::filesystem::path sourceCatalogs = std::filesystem::path("assets") / "catalogs" / kBundledCatalogFileName;
#endif
    const std::array<std::filesystem::path, 3> candidates = {
        exeDir.parent_path() / "assets" / "catalogs" / kBundledCatalogFileName,
        exeDir / "assets" / "catalogs" / kBundledCatalogFileName,
        sourceCatalogs};
    for (const auto& c : candidates)
    {
        const auto exists = fs.Exists(c);
        if (exists.HasValue() && exists.Value())
        {
            std::error_code ec;
            const auto abs = std::filesystem::absolute(c, ec);
            return ec ? c.lexically_normal() : abs.lexically_normal();
        }
    }
    return candidates.front().lexically_normal();
}

struct BenchmarkNativeContext
{
    ID3D11Device* Device = nullptr;
    ID3D11DeviceContext* Context = nullptr;
    D3D11Renderer* Renderer = nullptr;
    ComPtr<ID3D11Texture2D> TargetTexture;
    ComPtr<ID3D11RenderTargetView> TargetRtv;
    RenderTarget Target{};

    std::array<ComPtr<ID3D11Query>, kEventRingSize> EventQueries{};
    std::array<bool, kEventRingSize> EventInFlight{};
    std::array<int, kEventRingSize> PendingOrder{};
    std::size_t PendingHead = 0;
    std::size_t PendingCount = 0;
    std::size_t NextEventCursor = 0;
    double MaxEventWaitMs = 250.0;

    const Catalog* LastUploadedCatalog = nullptr;

    ~BenchmarkNativeContext()
    {
        // COM objects release automatically via ComPtr RAII on every exit path (no drain needed on teardown).
    }
};

Result<None> WaitEventBounded(BenchmarkNativeContext* ctx, ID3D11Query* query, double maxWaitMs)
{
    const auto start = std::chrono::steady_clock::now();
    while (true)
    {
        const HRESULT hr = ctx->Context->GetData(query, nullptr, 0, static_cast<UINT>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
        if (hr == S_OK)
        {
            return Result<None>::Success();
        }
        if (hr != S_FALSE)
        {
            const HRESULT reasonHr = ctx->Device->GetDeviceRemovedReason();
            const HRESULT codeHr = FAILED(reasonHr) ? reasonHr : hr;
            const bool removed = FAILED(reasonHr) || codeHr == DXGI_ERROR_DEVICE_REMOVED
                || codeHr == DXGI_ERROR_DEVICE_RESET || codeHr == DXGI_ERROR_DEVICE_HUNG;
            Error e(removed ? ErrorCode::DeviceRemoved : ErrorCode::RenderInitializationFailed,
                    "D3D11 event query GetData failed during benchmark synchronization");
            e.Field = "eventQuery";
            e.PlatformCode = static_cast<std::int64_t>(codeHr);
            return Result<None>::Failure(e);
        }
        const double elapsedMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        if (elapsedMs >= maxWaitMs)
        {
            Error e(ErrorCode::RenderInitializationFailed, "Benchmark GPU event synchronization timeout");
            e.Field = "sync";
            return Result<None>::Failure(e);
        }
        std::this_thread::yield();
    }
}

Result<None> DrainAllEvents(BenchmarkNativeContext* ctx, double maxWaitMs)
{
    while (ctx->PendingCount > 0)
    {
        const int slot = ctx->PendingOrder[ctx->PendingHead];
        if (slot < 0 || slot >= static_cast<int>(kEventRingSize) || !ctx->EventInFlight[static_cast<std::size_t>(slot)])
        {
            ctx->PendingHead = (ctx->PendingHead + 1) % kEventRingSize;
            --ctx->PendingCount;
            continue;
        }
        const Result<None> w = WaitEventBounded(ctx, ctx->EventQueries[static_cast<std::size_t>(slot)].Get(), maxWaitMs);
        if (w.HasError())
        {
            return w;
        }
        ctx->EventInFlight[static_cast<std::size_t>(slot)] = false;
        ctx->PendingHead = (ctx->PendingHead + 1) % kEventRingSize;
        --ctx->PendingCount;
    }
    return Result<None>::Success();
}

Result<None> PrepareScenarioNative(void* userContext, const BenchmarkScenario& scenario)
{
    auto* ctx = static_cast<BenchmarkNativeContext*>(userContext);
    const Result<None> drain = DrainAllEvents(ctx, ctx->MaxEventWaitMs);
    if (drain.HasError()) return drain;

    if (ctx->TargetRtv == nullptr || ctx->Target.Width != scenario.Width || ctx->Target.Height != scenario.Height)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = scenario.Width;
        desc.Height = scenario.Height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;

        ComPtr<ID3D11Texture2D> newTex;
        ComPtr<ID3D11RenderTargetView> newRtv;
        HRESULT hr = ctx->Device->CreateTexture2D(&desc, nullptr, newTex.GetAddressOf());
        if (FAILED(hr))
        {
            Error e(ErrorCode::RenderInitializationFailed, "Failed to create benchmark offscreen render target texture");
            e.Field = "benchmarkTarget";
            e.PlatformCode = static_cast<std::int64_t>(hr);
            return Result<None>::Failure(e);
        }
        hr = ctx->Device->CreateRenderTargetView(newTex.Get(), nullptr, newRtv.GetAddressOf());
        if (FAILED(hr))
        {
            Error e(ErrorCode::RenderInitializationFailed, "Failed to create benchmark offscreen RTV");
            e.Field = "benchmarkTarget";
            e.PlatformCode = static_cast<std::int64_t>(hr);
            return Result<None>::Failure(e);
        }
        const auto resizeResult = ctx->Renderer->ResizeTarget(scenario.Width, scenario.Height);
        if (resizeResult.HasError())
        {
            return resizeResult;
        }
        ctx->TargetTexture = std::move(newTex);
        ctx->TargetRtv = std::move(newRtv);
        ctx->Target = RenderTarget{ctx->TargetRtv.Get(), scenario.Width, scenario.Height};
    }

    if (scenario.CatalogSnapshot.get() != ctx->LastUploadedCatalog)
    {
        const auto setCat = ctx->Renderer->SetCatalog(*scenario.CatalogSnapshot);
        if (setCat.HasError()) return setCat;
        ctx->LastUploadedCatalog = scenario.CatalogSnapshot.get();
    }

    const float black[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    ctx->Context->ClearRenderTargetView(ctx->TargetRtv.Get(), black);
    return Result<None>::Success();
}

Result<None> RenderScenarioNative(void* userContext, const BenchmarkScenario& scenario)
{
    auto* ctx = static_cast<BenchmarkNativeContext*>(userContext);
    return ctx->Renderer->Render(scenario.Camera, scenario.Settings, ctx->Target);
}

Result<None> SyncScenarioNative(void* userContext)
{
    auto* ctx = static_cast<BenchmarkNativeContext*>(userContext);

    // Find a free preallocated event slot (invariant: PendingCount stays < kEventRingSize).
    std::size_t freeSlot = kEventRingSize;
    for (std::size_t offset = 0; offset < kEventRingSize; ++offset)
    {
        const std::size_t idx = (ctx->NextEventCursor + offset) % kEventRingSize;
        if (!ctx->EventInFlight[idx])
        {
            freeSlot = idx;
            break;
        }
    }
    if (freeSlot == kEventRingSize)
    {
        const Result<None> drained = DrainAllEvents(ctx, ctx->MaxEventWaitMs);
        if (drained.HasError()) return drained;
        freeSlot = ctx->NextEventCursor % kEventRingSize;
    }

    ctx->Context->End(ctx->EventQueries[freeSlot].Get());
    ctx->EventInFlight[freeSlot] = true;
    const std::size_t tailIndex = (ctx->PendingHead + ctx->PendingCount) % kEventRingSize;
    ctx->PendingOrder[tailIndex] = static_cast<int>(freeSlot);
    ++ctx->PendingCount;
    ctx->NextEventCursor = (freeSlot + 1u) % kEventRingSize;

    // Submit command buffer once per iteration (non-vsync flush, not Present).
    ctx->Context->Flush();

    while (ctx->PendingCount > static_cast<std::size_t>(kMaxFramesInFlight))
    {
        const int frontSlot = ctx->PendingOrder[ctx->PendingHead];
        const Result<None> w = WaitEventBounded(ctx, ctx->EventQueries[static_cast<std::size_t>(frontSlot)].Get(), ctx->MaxEventWaitMs);
        if (w.HasError()) return w;
        ctx->EventInFlight[static_cast<std::size_t>(frontSlot)] = false;
        ctx->PendingHead = (ctx->PendingHead + 1u) % kEventRingSize;
        --ctx->PendingCount;
    }

    // Prepare black background for next frame's additive Render outside CPU submit clock window.
    const float black[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    ctx->Context->ClearRenderTargetView(ctx->TargetRtv.Get(), black);
    return Result<None>::Success();
}

struct CatalogPoolEntry
{
    std::string Key;
    std::string Label;
    std::string SourcePath;
    std::uint64_t FileSizeBytes = 0;
    bool HasRecipe = false;
    GenerationRecipe Recipe{};
    std::map<std::string, double> RecipeSettings;
    double CpuGenerationMs = 0.0;
    bool CpuGenerationValid = false;
    double LoadMs = 0.0;
    bool LoadValid = false;
    std::shared_ptr<const Catalog> Snapshot;
};

bool BuildProceduralPoolEntry(
    SystemClock& clock,
    const std::string& key,
    const std::string& label,
    int starCount,
    CatalogPoolEntry& out,
    Error& outError)
{
    out.Key = key;
    out.Label = label;
    GenerationRecipe recipe{};
    recipe.Settings.Count = starCount;
    out.HasRecipe = true;
    out.Recipe = recipe;
    out.RecipeSettings = RecipeSettingsToMap(recipe.Settings);

    const MonotonicTimestamp t0 = clock.Now();
    auto gen = ProceduralCatalogGenerator::Generate(recipe);
    const MonotonicTimestamp t1 = clock.Now();
    if (!gen.HasValue())
    {
        outError = gen.Error();
        return false;
    }
    out.CpuGenerationMs = (t1 - t0).count();
    out.CpuGenerationValid = std::isfinite(out.CpuGenerationMs) && out.CpuGenerationMs >= 0.0;
    out.Snapshot = std::make_shared<Catalog>(std::move(gen.Value()));
    return true;
}

bool BuildBundledPoolEntry(
    SystemClock& clock,
    WindowsFileSystem& fs,
    const std::filesystem::path& path,
    CatalogPoolEntry& out,
    Error& outError)
{
    out.Key = "bundled400k";
    out.Label = "Expanded HYG+Tycho-2 400k";
    out.SourcePath = path.string();
    out.HasRecipe = false;
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size(path, ec);
    if (!ec) out.FileSizeBytes = static_cast<std::uint64_t>(fileSize);

    StrcCatalogRepository repo(fs);
    const MonotonicTimestamp t0 = clock.Now();
    auto loaded = repo.Load(path);
    const MonotonicTimestamp t1 = clock.Now();
    if (!loaded.HasValue())
    {
        outError = loaded.Error();
        outError.Message = "Failed to load bundled 400k benchmark catalog: " + outError.Message;
        return false;
    }
    out.LoadMs = (t1 - t0).count();
    out.LoadValid = std::isfinite(out.LoadMs) && out.LoadMs >= 0.0;
    out.Snapshot = std::make_shared<Catalog>(std::move(loaded.Value()));
    return true;
}

BenchmarkScenario MakeScenario(
    const CatalogPoolEntry& pool,
    std::uint32_t width,
    std::uint32_t height,
    BloomMode bloom,
    StarSizeMode sizeMode,
    int warmup,
    int measuredFrames,
    int targetGpuSamples)
{
    BenchmarkScenario s;
    const char* bloomTag = bloom == BloomMode::Classic ? "classic" : "softhdr";
    const char* sizeTag = sizeMode == StarSizeMode::Legacy ? "legacy" : "angular";
    const std::string resTag = std::to_string(width) + "x" + std::to_string(height);
    s.Id = resTag + "_" + pool.Key + "_" + bloomTag + "_" + sizeTag;
    s.Label = resTag + " " + pool.Label + " " + (bloom == BloomMode::Classic ? "Classic" : "Soft HDR")
        + (sizeMode == StarSizeMode::Legacy ? " Legacy" : " Angular");
    s.CatalogKey = pool.Key;
    s.CatalogDisplayName = pool.Snapshot->Metadata().DisplayName;
    s.CatalogSourcePath = pool.SourcePath;
    s.CatalogFileSizeBytes = pool.FileSizeBytes;
    s.CatalogStarCount = static_cast<std::uint64_t>(pool.Snapshot->Size());
    s.Width = width;
    s.Height = height;
    s.Bloom = bloom;
    s.SizeMode = sizeMode;
    s.Settings = RenderSettings{};
    s.Settings.Bloom = bloom;
    s.Settings.SizeMode = sizeMode;
    s.Camera = Camera{};
    s.HasRecipe = pool.HasRecipe;
    s.Recipe = pool.Recipe;
    s.RecipeSettings = pool.RecipeSettings;
    s.CpuGenerationTimeMs = pool.CpuGenerationMs;
    s.CpuGenerationTimeValid = pool.CpuGenerationValid;
    s.CatalogLoadTimeMs = pool.LoadMs;
    s.CatalogLoadTimeValid = pool.LoadValid;
    s.WarmupFrames = warmup;
    s.MeasuredFrames = measuredFrames;
    s.TargetGpuSamples = targetGpuSamples;
    s.CatalogSnapshot = pool.Snapshot;
    return s;
}
} // namespace

int main(int argc, char* argv[])
{
    CliOptions cli;
    bool handledEarly = false;
    const int parseRc = ParseCli(argc, argv, cli, handledEarly);
    if (handledEarly || parseRc != 0)
    {
        return parseRc;
    }

    const std::filesystem::path outputDir(cli.OutputDir);
    ComInitGuard comInit;
    if (FAILED(comInit.Hr))
    {
        std::cerr << "COM initialization failed (HRESULT=" << static_cast<std::int64_t>(comInit.Hr) << ")\n";
        return 1;
    }

    const D3D_DRIVER_TYPE driverType = (cli.DriverRequest == "hardware") ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const HRESULT hrDevice = D3D11CreateDevice(
        nullptr, driverType, nullptr, 0, levels, 1, D3D11_SDK_VERSION,
        device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (FAILED(hrDevice) || device == nullptr || context == nullptr)
    {
        std::cerr << "Failed to create requested D3D11 device (driver=" << cli.DriverRequest
                  << ", HRESULT=" << static_cast<std::int64_t>(hrDevice) << "). Hardware run requires a hardware GPU.\n";
        return 1;
    }

    auto rendererResult = D3D11Renderer::Create(device.Get(), context.Get());
    if (!rendererResult.HasValue())
    {
        std::cerr << "D3D11Renderer::Create failed: " << rendererResult.Error().Message << '\n';
        return 1;
    }
    auto renderer = std::move(rendererResult).Value();
    renderer->SetGpuTimingEnabled(true);

    BenchmarkNativeContext nativeCtx;
    nativeCtx.Device = device.Get();
    nativeCtx.Context = context.Get();
    nativeCtx.Renderer = renderer.get();
    nativeCtx.MaxEventWaitMs = cli.SyncTimeoutMs;
    for (std::size_t i = 0; i < kEventRingSize; ++i)
    {
        D3D11_QUERY_DESC qdesc{};
        qdesc.Query = D3D11_QUERY_EVENT;
        const HRESULT qhr = device->CreateQuery(&qdesc, nativeCtx.EventQueries[i].GetAddressOf());
        if (FAILED(qhr))
        {
            std::cerr << "Failed to preallocate benchmark D3D11 event query " << i << '\n';
            return 1;
        }
        nativeCtx.EventInFlight[i] = false;
        nativeCtx.PendingOrder[i] = -1;
    }

    SystemClock systemClock;
    WindowsFileSystem fileSystem;

    auto writeFailureBeforeScenarios = [&](const Error& err) -> int
    {
        BenchmarkReport failedReport;
        FillEnvironment(failedReport.Environment, device.Get(), cli.DriverRequest);
        failedReport.Mode = cli.Full ? "full" : (cli.Smoke ? "smoke" : "custom");
        failedReport.DriverRequest = cli.DriverRequest;
        failedReport.Complete = false;
        failedReport.ReferenceGrade = false;
        failedReport.ExpectedScenarioCount = 0;
        failedReport.CompletedScenarioCount = 0;
        failedReport.Errors.push_back(err);
        failedReport.ScenarioBudgetMs = cli.BudgetMs;
        const auto writeRes = BenchmarkIo::WriteBenchmarkReports(fileSystem, outputDir, cli.Overwrite, failedReport);
        if (writeRes.HasError())
        {
            std::cerr << "Benchmark failure report write failed: " << writeRes.Error().Message << '\n';
        }
        std::cerr << "Benchmark catalog setup failed: " << err.Message << '\n';
        return 1;
    };

    auto hasCatalogKey = [&](const std::string& key) -> bool
    {
        for (const auto& selected : cli.CatalogKeys)
        {
            if (selected == key) return true;
        }
        return false;
    };

    std::vector<CatalogPoolEntry> pool;
    pool.reserve(cli.Full ? 4u : (cli.Smoke ? 2u : cli.CatalogKeys.size()));
    {
        Error buildError;
        if (!cli.Custom || hasCatalogKey("proc50k"))
        {
            CatalogPoolEntry p50;
            if (!BuildProceduralPoolEntry(systemClock, "proc50k", "Procedural 50k", 50000, p50, buildError))
            {
                return writeFailureBeforeScenarios(buildError);
            }
            pool.push_back(std::move(p50));
        }

        if (cli.Full || (cli.Custom && hasCatalogKey("proc100k")))
        {
            CatalogPoolEntry p100;
            if (!BuildProceduralPoolEntry(systemClock, "proc100k", "Procedural 100k", 100000, p100, buildError))
            {
                return writeFailureBeforeScenarios(buildError);
            }
            pool.push_back(std::move(p100));
        }

        if (cli.Full || (cli.Custom && hasCatalogKey("proc500k")))
        {
            CatalogPoolEntry p500;
            if (!BuildProceduralPoolEntry(systemClock, "proc500k", "Procedural 500k", 500000, p500, buildError))
            {
                return writeFailureBeforeScenarios(buildError);
            }
            pool.push_back(std::move(p500));
        }

        if (!cli.Custom || hasCatalogKey("bundled400k"))
        {
            CatalogPoolEntry bundled;
            const std::filesystem::path bundledPath = ResolveBundled400kPath(fileSystem, cli.CatalogDir);
            if (!BuildBundledPoolEntry(systemClock, fileSystem, bundledPath, bundled, buildError))
            {
                return writeFailureBeforeScenarios(buildError);
            }
            if (bundled.Snapshot->Size() != 400000U)
            {
                Error countErr(ErrorCode::MalformedCatalog, "Bundled 400k benchmark catalog has unexpected star count "
                              + std::to_string(bundled.Snapshot->Size()) + " (expected 400000)");
                countErr.Path = bundledPath;
                return writeFailureBeforeScenarios(countErr);
            }
            pool.push_back(std::move(bundled));
        }
    }

    std::vector<std::pair<std::uint32_t, std::uint32_t>> resolutions = {{1920U, 1080U}, {3840U, 2160U}};
    std::vector<BloomMode> blooms = {BloomMode::Classic, BloomMode::SoftHdr};
    std::vector<StarSizeMode> sizeModes = {StarSizeMode::Legacy, StarSizeMode::Angular};
    if (cli.Custom)
    {
        resolutions = cli.Resolutions;
        blooms = cli.Blooms;
        sizeModes = cli.SizeModes;
    }

    std::vector<BenchmarkScenario> scenarios;
    scenarios.reserve(resolutions.size() * pool.size() * blooms.size() * sizeModes.size());
    for (const auto& res : resolutions)
    {
        for (const CatalogPoolEntry& entry : pool)
        {
            for (const BloomMode bloom : blooms)
            {
                for (const StarSizeMode sizeMode : sizeModes)
                {
                    BenchmarkScenario scenario = MakeScenario(entry, res.first, res.second, bloom, sizeMode,
                                                             cli.Warmup, cli.Frames, cli.Frames);
                    if (bloom == BloomMode::SoftHdr && cli.HasBloomIntensity)
                    {
                        scenario.Settings.BloomIntensity = cli.BloomIntensity;
                        std::string tag = cli.BloomIntensityArg;
                        std::string cleanTag;
                        for (const char ch : tag)
                        {
                            if (ch == '.') cleanTag += 'p';
                            else if (ch == '-' ) cleanTag += 'm';
                            else if (ch != '+') cleanTag += ch;
                        }
                        scenario.Id += "_bi" + cleanTag;
                        scenario.Label += " BloomIntensity=" + cli.BloomIntensityArg;
                    }
                    scenarios.push_back(std::move(scenario));
                }
            }
        }
    }

    BenchmarkRunMetadata metadata;
    FillEnvironment(metadata.Environment, device.Get(), cli.DriverRequest);
    metadata.Mode = cli.Full ? "full" : (cli.Smoke ? "smoke" : "custom");
    metadata.DriverRequest = cli.DriverRequest;
    metadata.SyncStrategy = kSyncStrategyName;
    metadata.EventRingSize = static_cast<int>(kEventRingSize);
    metadata.MaxFramesInFlight = kMaxFramesInFlight;
    metadata.MaxEventWaitMs = cli.SyncTimeoutMs;
    metadata.RenderTargetFormat = kRenderTargetFormatName;

    BenchmarkRunOptions runOptions;
    runOptions.ScenarioBudgetMs = cli.BudgetMs;
    runOptions.StopOnFailure = true;

    BenchmarkCallbacks callbacks;
    callbacks.UserContext = &nativeCtx;
    callbacks.PrepareFn = &PrepareScenarioNative;
    callbacks.RenderFn = &RenderScenarioNative;
    callbacks.SyncFn = &SyncScenarioNative;

    RendererStatisticsSource statsSource(*renderer);
    BenchmarkRunner runner(systemClock, statsSource);
    auto runResult = runner.Run(scenarios, runOptions, callbacks, metadata);
    if (!runResult.HasValue())
    {
        std::cerr << "BenchmarkRunner rejected run parameters: " << runResult.Error().Message << '\n';
        return 1;
    }

    BenchmarkReport report = std::move(runResult.Value());
    if (cli.Custom)
    {
        report.ReferenceGrade = false;
    }
    const Result<None> finalDrain = DrainAllEvents(&nativeCtx, nativeCtx.MaxEventWaitMs);
    if (finalDrain.HasError())
    {
        report.Errors.push_back(finalDrain.Error());
        report.Complete = false;
        report.ReferenceGrade = false;
    }

    const auto writeResult = BenchmarkIo::WriteBenchmarkReports(fileSystem, outputDir, cli.Overwrite, report);
    if (writeResult.HasError())
    {
        std::cerr << "Write benchmark reports failed: " << writeResult.Error().Message << '\n';
        return 1;
    }

    if (!report.Complete)
    {
        std::cerr << "Benchmark incomplete: " << report.FailedScenarioIds.size() << " failed scenario(s)";
        if (!report.FailedScenarioIds.empty())
        {
            std::cerr << "; first failed=" << report.FailedScenarioIds.front();
        }
        std::cerr << ". Partial report marked complete=false written to " << outputDir.string() << '\n';
        return 1;
    }

    if (!cli.CaptureDir.empty())
    {
        const auto captureResult = CaptureBenchmarkPixels(
            device.Get(), context.Get(), renderer.get(), fileSystem,
            std::filesystem::path(cli.CaptureDir), cli.Overwrite, cli.SyncTimeoutMs, scenarios);
        if (captureResult.HasError())
        {
            std::cerr << "Benchmark pixel capture failed: " << captureResult.Error().Message << '\n';
            return 1;
        }
    }

    std::cout << "TheStarsBenchmark complete: mode=" << report.Mode
              << " scenarios=" << report.CompletedScenarioCount << "/" << report.ExpectedScenarioCount
              << " referenceGrade=" << (report.ReferenceGrade ? 1 : 0)
              << " outputDir=" << outputDir.string() << '\n';
    return 0;
}
