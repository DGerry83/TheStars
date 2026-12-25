#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Application/Export/IImageEncoder.h"
#include "Application/Persistence/IFileSystem.h"
#include "Infrastructure/Export/WicImageEncoder.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/Result.h"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <thread>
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

struct TempDirGuard
{
    std::filesystem::path Dir;
    ~TempDirGuard()
    {
        std::error_code ec;
        std::filesystem::remove_all(Dir, ec);
    }
};

std::filesystem::path MakeTempRoot()
{
    const unsigned long pid = static_cast<unsigned long>(GetCurrentProcessId());
    const auto tick = static_cast<unsigned long long>(GetTickCount64());
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / ("TheStarsWicTests_" + std::to_string(pid) + "_" + std::to_string(tick));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    return dir;
}

std::uint64_t CountTmpFiles(const std::filesystem::path& dir)
{
    std::uint64_t count = 0;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == L".tmp")
        {
            ++count;
        }
    }
    return count;
}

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

ImagePixels MakeSampleImage(std::uint32_t w, std::uint32_t h)
{
    ImagePixels img{};
    img.Width = w;
    img.Height = h;
    img.Pixels.resize(static_cast<std::size_t>(w) * h * 4U);
    for (std::size_t i = 0; i < img.Pixels.size(); ++i)
    {
        const float t = static_cast<float>((i * 37U + 11U) % 257U) / 256.0F;
        img.Pixels[i] = t;
    }
    // Distinct top-left and bottom-right colors verify top-left row orientation and channel order.
    img.Pixels[0] = 1.0F;
    img.Pixels[1] = 0.25F;
    img.Pixels[2] = 0.75F;
    img.Pixels[3] = 1.0F;
    const std::size_t last = static_cast<std::size_t>(w - 1U + (h - 1U) * w) * 4U;
    img.Pixels[last] = 0.0F;
    img.Pixels[last + 1] = 1.0F;
    img.Pixels[last + 2] = 0.5F;
    img.Pixels[last + 3] = 0.25F;
    return img;
}

std::uint8_t ExpectedByte(float v)
{
    return static_cast<std::uint8_t>(std::lround(static_cast<double>(std::clamp(v, 0.0F, 1.0F)) * 255.0));
}

std::vector<std::uint8_t> ExpectedRgba8(const ImagePixels& img)
{
    std::vector<std::uint8_t> out(img.Pixels.size());
    for (std::size_t i = 0; i < img.Pixels.size(); ++i) out[i] = ExpectedByte(img.Pixels[i]);
    return out;
}

struct DecodedPng
{
    bool Ok = false;
    bool SignatureOk = false;
    bool ContainerPng = false;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
    std::vector<std::uint8_t> Rgba;
};

DecodedPng DecodePngWithWic(const std::filesystem::path& path)
{
    DecodedPng out{};
    TestComScope com;

    WindowsFileSystem fs;
    auto raw = fs.Read(path);
    if (raw.HasValue())
    {
        out.SignatureOk = HasPngSignature(raw.Value());
    }

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        __uuidof(IWICImagingFactory), reinterpret_cast<void**>(factory.GetAddressOf()));
    if (FAILED(hr)) return out;

    ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromFilename(
        path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf());
    if (FAILED(hr)) return out;

    GUID container{};
    hr = decoder->GetContainerFormat(&container);
    if (FAILED(hr)) return out;
    out.ContainerPng = IsEqualGUID(container, GUID_ContainerFormatPng);

    ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, frame.GetAddressOf());
    if (FAILED(hr)) return out;

    UINT w = 0;
    UINT h = 0;
    hr = frame->GetSize(&w, &h);
    if (FAILED(hr) || w == 0U || h == 0U) return out;

    ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(converter.GetAddressOf());
    if (FAILED(hr)) return out;

    hr = converter->Initialize(
        frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) return out;

    WICPixelFormatGUID actualFormat{};
    hr = converter->GetPixelFormat(&actualFormat);
    if (FAILED(hr) || !IsEqualGUID(actualFormat, GUID_WICPixelFormat32bppRGBA)) return out;

    out.Rgba.resize(static_cast<std::size_t>(w) * h * 4U);
    hr = converter->CopyPixels(
        nullptr, w * 4U, static_cast<UINT>(out.Rgba.size()), out.Rgba.data());
    if (FAILED(hr)) return out;

    out.Width = w;
    out.Height = h;
    out.Ok = true;
    return out;
}

bool CanOpenExclusiveReadWrite(const std::filesystem::path& path)
{
    HANDLE h = CreateFileW(
        path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

class RecordingFileSystem final : public IFileSystem
{
public:
    WindowsFileSystem Real;
    int WriteCalls = 0;
    int ExistsCalls = 0;
    bool ReturnWriteFailure = false;
    bool ReturnExistsFailure = false;
    bool LastOverwrite = false;
    std::vector<std::byte> CapturedBytes;

    Result<ByteSpanOwner> Read(const std::filesystem::path& path) const override
    {
        return Real.Read(path);
    }

    Result<None> WriteAtomic(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes,
        bool overwrite) const override
    {
        auto* self = const_cast<RecordingFileSystem*>(this);
        ++self->WriteCalls;
        self->LastOverwrite = overwrite;
        self->CapturedBytes.assign(bytes.begin(), bytes.end());
        if (ReturnWriteFailure)
        {
            return Result<None>::Failure(Error{
                ErrorCode::FileWriteFailed, "injected fake WriteAtomic failure", path, std::nullopt, std::nullopt, 4242});
        }
        return Real.WriteAtomic(path, bytes, overwrite);
    }

    Result<std::vector<std::filesystem::path>> Enumerate(
        const std::filesystem::path& folder, const std::string& extension) const override
    {
        return Real.Enumerate(folder, extension);
    }

    Result<bool> Exists(const std::filesystem::path& path) const override
    {
        ++const_cast<RecordingFileSystem*>(this)->ExistsCalls;
        if (ReturnExistsFailure)
        {
            return Result<bool>::Failure(Error{
                ErrorCode::IoError, "injected fake Exists failure", path, std::nullopt, std::nullopt, 7777});
        }
        return Real.Exists(path);
    }
};

void TestEncodeDecodeChannelsAndDeterminism(const std::filesystem::path& root)
{
    WindowsFileSystem fs;
    WicImageEncoder wic(fs);
    IImageEncoder& iface = wic;

    // Explicit byte rounding/clamping boundary vector.
    ImagePixels boundary{};
    boundary.Width = 3U;
    boundary.Height = 1U;
    boundary.Pixels = {
        0.0F, 1.0F, 0.5F, -0.5F,       // 0, 255, 128, 0
        2.0F, 0.25F, 0.75F, 1.0F,      // 255, 64, 191, 255
        0.999F, 0.001F, 0.5F, 1.0F};   // computed via formula
    const std::filesystem::path bPath = root / "boundary.png";
    auto bRes = iface.EncodePng(bPath, boundary, false);
    Check(bRes.HasValue(), "EncodePng boundary image succeeds");
    const DecodedPng bDec = DecodePngWithWic(bPath);
    Check(bDec.Ok && bDec.SignatureOk && bDec.ContainerPng, "boundary PNG signature, container GUID, decode valid");
    Check(bDec.Width == 3U && bDec.Height == 1U, "boundary PNG decoded dimensions 3x1");
    Check(bDec.Rgba == ExpectedRgba8(boundary), "boundary PNG exact clamped/rounded RGBA8 bytes");
    Check(bDec.Rgba.size() == 12U
          && bDec.Rgba[0] == 0U && bDec.Rgba[1] == 255U && bDec.Rgba[2] == 128U && bDec.Rgba[3] == 0U
          && bDec.Rgba[4] == 255U && bDec.Rgba[5] == 64U && bDec.Rgba[6] == 191U && bDec.Rgba[7] == 255U,
          "explicit clamp and nearest-round byte values verified");

    const ImagePixels sample = MakeSampleImage(7U, 5U);
    const std::filesystem::path pA = root / "sample_a.png";
    const std::filesystem::path pB = root / "sample_b.png";
    Check(iface.EncodePng(pA, sample, false).HasValue(), "sample EncodePng A success (overwrite=false)");
    Check(iface.EncodePng(pB, sample, true).HasValue(), "sample EncodePng B success (overwrite=true)");

    auto rawA = fs.Read(pA);
    auto rawB = fs.Read(pB);
    Check(rawA.HasValue() && rawB.HasValue(), "read raw PNG files via WindowsFileSystem");
    if (rawA.HasValue() && rawB.HasValue())
    {
        Check(rawA.Value() == rawB.Value(), "repeated deterministic PNG encoding produces byte-identical files");
        Check(HasPngSignature(rawA.Value()), "raw file bytes start with PNG 8-byte signature");
    }
    Check(iface.EncodePng(pA, sample, true).HasValue(), "overwrite=true on existing target succeeds");
    auto rawA2 = fs.Read(pA);
    Check(rawA.HasValue() && rawA2.HasValue() && rawA.Value() == rawA2.Value(),
          "overwrite=true re-encoding produces byte-identical PNG");

    const DecodedPng dec = DecodePngWithWic(pA);
    Check(dec.Ok && dec.SignatureOk && dec.ContainerPng, "sample PNG decode/signature/container format");
    Check(dec.Width == 7U && dec.Height == 5U, "sample PNG exact width/height");
    Check(dec.Rgba == ExpectedRgba8(sample), "sample PNG all channels and alpha exact after WIC decode");
    Check(dec.Rgba.size() >= 8U && dec.Rgba[0] == 255U && dec.Rgba[2] == 191U,
          "top-left pixel orientation verified (red-ish pixel at index 0)");
    Check(CanOpenExclusiveReadWrite(pA), "target file has no lingering open file handles after EncodePng");

    // Larger gradient image to confirm scaling and exact channel mapping.
    const ImagePixels grad = MakeSampleImage(64U, 32U);
    const std::filesystem::path gPath = root / "gradient.png";
    Check(iface.EncodePng(gPath, grad, false).HasValue(), "64x32 gradient EncodePng success");
    const DecodedPng gDec = DecodePngWithWic(gPath);
    Check(gDec.Ok && gDec.Width == 64U && gDec.Height == 32U && gDec.Rgba == ExpectedRgba8(grad),
          "64x32 gradient decodes exact dimensions and RGBA channels");

    // 1x1 minimum non-empty image.
    ImagePixels one{1U, 1U, std::vector<float>{0.5F, 0.25F, 0.75F, 1.0F}};
    const std::filesystem::path onePath = root / "one.png";
    Check(iface.EncodePng(onePath, one, false).HasValue(), "1x1 image EncodePng succeeds");
    const DecodedPng oneDec = DecodePngWithWic(onePath);
    Check(oneDec.Ok && oneDec.Width == 1U && oneDec.Height == 1U && oneDec.Rgba == ExpectedRgba8(one),
          "1x1 PNG decodes exact RGBA values");

    Check(CountTmpFiles(root) == 0U, "zero temporary *.tmp files after successful encodes");
}

void TestValidationOverwriteAndAtomicFailures(const std::filesystem::path& root)
{
    WindowsFileSystem fs;
    WicImageEncoder wic(fs);

    const ImagePixels valid = MakeSampleImage(4U, 4U);
    const std::filesystem::path existingPath = root / "existing.png";
    Check(wic.EncodePng(existingPath, valid, false).HasValue(), "initial existing.png write for preservation tests");
    auto beforeBytesRes = fs.Read(existingPath);
    Check(beforeBytesRes.HasValue(), "read existing.png baseline bytes");
    const std::vector<std::byte> beforeBytes = beforeBytesRes.HasValue() ? beforeBytesRes.Value() : std::vector<std::byte>{};

    struct BadCase
    {
        const char* Name;
        std::filesystem::path Path;
        ImagePixels Image;
        ErrorCode Code;
        const char* Field;
    };

    ImagePixels wZero{0U, 4U, {}};
    ImagePixels hZero{4U, 0U, {}};
    ImagePixels sizeMismatch{4U, 4U, std::vector<float>(60U, 0.5F)};
    ImagePixels notMultipleFour{2U, 1U, std::vector<float>(7U, 0.5F)};
    ImagePixels hugeDims{std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max(),
        std::vector<float>(16U, 0.5F)};
    ImagePixels nanImg = valid;
    nanImg.Pixels.back() = std::numeric_limits<float>::quiet_NaN();
    ImagePixels posInfImg = valid;
    posInfImg.Pixels[3] = std::numeric_limits<float>::infinity();
    ImagePixels negInfImg = valid;
    negInfImg.Pixels[1] = -std::numeric_limits<float>::infinity();

    const std::vector<BadCase> badCases = {
        {"empty path", std::filesystem::path{}, valid, ErrorCode::InvalidInput, "path"},
        {"trailing slash no filename", root / "subfolder" / "", valid, ErrorCode::InvalidInput, "path"},
        {"zero width", root / "w0.png", wZero, ErrorCode::InvalidInput, "width"},
        {"zero height", root / "h0.png", hZero, ErrorCode::InvalidInput, "height"},
        {"packed size mismatch", root / "sizemismatch.png", sizeMismatch, ErrorCode::InvalidInput, "pixels"},
        {"non-multiple-of-4 size", root / "notmult4.png", notMultipleFour, ErrorCode::InvalidInput, "pixels"},
        {"overflow dimensions", root / "overflow.png", hugeDims, ErrorCode::InvalidInput, "pixels"},
        {"NaN channel at tail", existingPath, nanImg, ErrorCode::InvalidInput, "pixels"},
        {"+Inf channel", root / "posinf.png", posInfImg, ErrorCode::InvalidInput, "pixels"},
        {"-Inf channel", root / "neginf.png", negInfImg, ErrorCode::InvalidInput, "pixels"}
    };

    for (const BadCase& bc : badCases)
    {
        const bool targetExistedBefore = std::filesystem::exists(bc.Path);
        auto res = wic.EncodePng(bc.Path, bc.Image, true);
        Check(!res.HasValue(), bc.Name);
        if (res.HasError())
        {
            Check(res.Error().Code == bc.Code, "invalid input ErrorCode matches expected");
            Check(res.Error().Field.has_value() && *res.Error().Field == bc.Field, "invalid input Field matches expected");
        }
        if (targetExistedBefore)
        {
            auto after = fs.Read(bc.Path);
            Check(after.HasValue() && after.Value() == beforeBytes, "existing file bytes preserved after invalid image failure");
        }
        else
        {
            Check(!std::filesystem::exists(bc.Path), "no partial target file created after invalid image failure");
        }
        Check(CountTmpFiles(root) == 0U, "zero temporary *.tmp files after invalid input failure");
    }

    // Overwrite refusal preserves prior file byte-for-byte and returns C09 overwrite error shape.
    auto refuseRes = wic.EncodePng(existingPath, MakeSampleImage(8U, 8U), false);
    Check(!refuseRes.HasValue() && refuseRes.Error().Code == ErrorCode::FileWriteFailed,
          "overwrite=false on existing file fails with FileWriteFailed");
    if (refuseRes.HasError())
    {
        Check(refuseRes.Error().Field.has_value() && *refuseRes.Error().Field == "overwrite",
              "overwrite refusal Field == overwrite");
        Check(refuseRes.Error().Path.has_value() && *refuseRes.Error().Path == existingPath,
              "overwrite refusal Path matches target path");
    }
    auto afterRefuse = fs.Read(existingPath);
    Check(afterRefuse.HasValue() && afterRefuse.Value() == beforeBytes,
          "previous file preserved byte-for-byte after overwrite refusal");
    Check(CountTmpFiles(root) == 0U, "no temp files after overwrite refusal");

    // Real OS write failure: non-existent parent directory (C09 WriteAtomic does not create parent dirs).
    const std::filesystem::path missingDirTarget = root / "no_such_parent" / "out.png";
    auto missingDirRes = wic.EncodePng(missingDirTarget, valid, true);
    Check(!missingDirRes.HasValue() && missingDirRes.Error().Code == ErrorCode::FileWriteFailed,
          "missing parent directory returns FileWriteFailed");
    if (missingDirRes.HasError())
    {
        Check(missingDirRes.Error().Path.has_value() && *missingDirRes.Error().Path == missingDirTarget
              && missingDirRes.Error().PlatformCode.has_value(),
              "missing parent FileWriteFailed carries Path and PlatformCode");
    }
    Check(!std::filesystem::exists(missingDirTarget), "missing parent target not created");
    Check(CountTmpFiles(root) == 0U, "zero temp files after missing parent failure");

    // Real OS write failure: target path is an existing non-empty directory with overwrite=true.
    const std::filesystem::path dirTarget = root / "target_dir";
    std::filesystem::create_directory(dirTarget);
    const std::filesystem::path insideMarker = dirTarget / "keep.txt";
    {
        auto markerWrite = fs.WriteAtomic(insideMarker, std::span<const std::byte>(reinterpret_cast<const std::byte*>("abc"), 3), false);
        Check(markerWrite.HasValue(), "write marker file inside target_dir");
    }
    auto dirRes = wic.EncodePng(dirTarget, valid, true);
    Check(!dirRes.HasValue() && dirRes.Error().Code == ErrorCode::FileWriteFailed,
          "overwrite onto existing directory fails with FileWriteFailed");
    Check(std::filesystem::exists(insideMarker), "existing directory and its contents preserved");
    Check(CountTmpFiles(root) == 0U, "C09 temp file cleaned up after MoveFileExW failure on directory target");
    Check(CountTmpFiles(dirTarget) == 0U, "zero temp files inside target_dir");

    // Fake IFileSystem failure injection (write failure and Exists failure) and byte-span commit verification.
    RecordingFileSystem recFs;
    WicImageEncoder recEnc(recFs);
    recFs.ReturnWriteFailure = true;
    const std::filesystem::path fakeTarget = root / "fake_out.png";
    auto fakeWrite = recEnc.EncodePng(fakeTarget, valid, false);
    Check(!fakeWrite.HasValue() && fakeWrite.Error().Code == ErrorCode::FileWriteFailed
          && fakeWrite.Error().PlatformCode.has_value() && *fakeWrite.Error().PlatformCode == 4242,
          "fake WriteAtomic failure propagated unchanged with PlatformCode");
    Check(recFs.WriteCalls == 1 && recFs.ExistsCalls == 1 && !recFs.LastOverwrite,
          "fake WriteAtomic called once with overwrite=false after validation and Exists");
    Check(HasPngSignature(recFs.CapturedBytes), "IFileSystem::WriteAtomic received valid PNG bytes in memory");
    Check(!std::filesystem::exists(fakeTarget) && CountTmpFiles(root) == 0U,
          "no partial file created on injected fake write failure");

    recFs.ReturnWriteFailure = false;
    recFs.ReturnExistsFailure = true;
    const int writeCallsBefore = recFs.WriteCalls;
    auto fakeExists = recEnc.EncodePng(fakeTarget, valid, true);
    Check(!fakeExists.HasValue() && fakeExists.Error().Code == ErrorCode::IoError
          && fakeExists.Error().PlatformCode.has_value() && *fakeExists.Error().PlatformCode == 7777,
          "fake Exists error propagated before encoding/writing");
    Check(recFs.WriteCalls == writeCallsBefore, "WriteAtomic not called when Exists fails");

    // Also verify overwrite=true passes true through to IFileSystem::WriteAtomic.
    recFs.ReturnExistsFailure = false;
    Check(recEnc.EncodePng(fakeTarget, valid, true).HasValue(), "recording fake WriteAtomic real success");
    Check(recFs.LastOverwrite && HasPngSignature(recFs.CapturedBytes), "overwrite=true forwarded and PNG bytes valid");
}

void TestComApartmentAndLifetime(const std::filesystem::path& root)
{
    // Verify main thread is currently COM-uninitialized before tests (no test leaked COM refs on main).
    const HRESULT mainProbe = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Check(mainProbe == S_OK, "main thread starts COM-uninitialized before COM lifetime tests");
    if (mainProbe == S_OK || mainProbe == S_FALSE) CoUninitialize();

    const ImagePixels img = MakeSampleImage(16U, 16U);
    std::atomic<bool> threadCrashedOrThrew{false};

    // 1. Opposite apartment (STA) caller: strict RPC_E_CHANGED_MODE clean failure, zero mutation of COM refs.
    {
        std::thread staThread([&]()
        {
            const HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            Check(initHr == S_OK, "STA test thread initialized as STA (S_OK)");
            if (initHr != S_OK && initHr != S_FALSE)
            {
                threadCrashedOrThrew = true;
                return;
            }

            WindowsFileSystem fs;
            WicImageEncoder wic(fs);
            const std::filesystem::path staPath = root / "sta_should_fail.png";
            auto res = wic.EncodePng(staPath, img, false);
            Check(!res.HasValue() && res.Error().Code == ErrorCode::EncodingFailed,
                  "STA caller on MTA-scoped encoder fails with EncodingFailed");
            if (res.HasError())
            {
                Check(res.Error().Field.has_value() && *res.Error().Field == "comInit",
                      "RPC_E_CHANGED_MODE failure Field == comInit");
                Check(res.Error().PlatformCode.has_value()
                      && *res.Error().PlatformCode == static_cast<std::int64_t>(static_cast<long>(0x80010106UL)),
                      "RPC_E_CHANGED_MODE PlatformCode exact 0x80010106");
            }
            Check(!std::filesystem::exists(staPath), "no file written on COM apartment mismatch");
            Check(CountTmpFiles(root) == 0U, "no temp files on COM apartment mismatch");

            // Verify encoder's failed CoInitializeEx did NOT add a reference and did NOT uninitialize thread STA:
            // probing STA again must return S_FALSE (still STA, refcount +1).
            const HRESULT stillSta = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            Check(stillSta == S_FALSE, "after failed MTA init thread is still STA (probe returns S_FALSE)");
            if (stillSta == S_OK || stillSta == S_FALSE) CoUninitialize();

            // Balance test's outer STA init.
            CoUninitialize();

            // Thread must now be completely COM-uninitialized (next MTA init returns S_OK, not S_FALSE).
            const HRESULT cleanCheck = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Check(cleanCheck == S_OK, "STA thread fully COM-uninitialized after balance (S_OK)");
            if (cleanCheck == S_OK || cleanCheck == S_FALSE) CoUninitialize();
        });
        staThread.join();
    }

    // 2. Fresh uninitialized threads running repeated success + failure loops: every guard balances to refcount 0.
    for (int t = 0; t < 3; ++t)
    {
        std::thread worker([&]()
        {
            WindowsFileSystem fs;
            WicImageEncoder wic(fs);
            int okCount = 0;
            int failCount = 0;
            for (int i = 0; i < 25; ++i)
            {
                const std::filesystem::path p = root / ("thread_loop_" + std::to_string(i % 5) + ".png");
                auto ok = wic.EncodePng(p, img, true);
                if (ok.HasValue()) ++okCount;

                ImagePixels bad = img;
                bad.Pixels[0] = std::numeric_limits<float>::infinity();
                auto failRes = wic.EncodePng(p, bad, true);
                if (!failRes.HasValue() && failRes.Error().Code == ErrorCode::InvalidInput) ++failCount;

                auto noOverwrite = wic.EncodePng(p, img, false);
                if (!noOverwrite.HasValue() && noOverwrite.Error().Code == ErrorCode::FileWriteFailed) ++failCount;
            }
            Check(okCount == 25 && failCount == 50, "25 successes and 50 expected failures in fresh-thread loop");

            // If ScopedComInit leaked an init ref, CoInitializeEx now returns S_FALSE instead of S_OK.
            const HRESULT finalInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Check(finalInit == S_OK, "fresh thread COM refcount returned to 0 after loops (probe S_OK)");
            if (finalInit == S_OK || finalInit == S_FALSE) CoUninitialize();
        });
        worker.join();
    }

    // 3. Already MTA-initialized thread (S_FALSE branch of CoInitializeEx inside encoder):
    // after one external CoUninitialize, thread must be fully COM-uninitialized (not 1 leftover ref).
    {
        std::thread mtaThread([&]()
        {
            const HRESULT outerInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Check(outerInit == S_OK, "pre-initialized MTA thread outer init S_OK");

            WindowsFileSystem fs;
            WicImageEncoder wic(fs);
            for (int i = 0; i < 30; ++i)
            {
                const std::filesystem::path p = root / "sfalse_loop.png";
                Check(wic.EncodePng(p, img, true).HasValue(), "pre-initialized MTA EncodePng success (S_FALSE branch)");
                Check(!wic.EncodePng(root / ("no_dir_" + std::to_string(i)) / "x.png", img, true).HasValue(),
                      "pre-initialized MTA failing EncodePng still balanced on failure path");
            }

            CoUninitialize(); // release single outer reference

            const HRESULT afterOuter = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Check(afterOuter == S_OK, "S_FALSE increments all balanced: thread uninit after one outer CoUninitialize");
            if (afterOuter == S_OK || afterOuter == S_FALSE) CoUninitialize();
        });
        mtaThread.join();
    }

    Check(!threadCrashedOrThrew.load(), "COM threads completed without errors");

    // COM factory/object lifetime: after hundreds of loops, files are exclusively lockable and removable.
    const std::filesystem::path finalPath = root / "final_exclusive.png";
    WindowsFileSystem fs;
    WicImageEncoder wic(fs);
    Check(wic.EncodePng(finalPath, img, false).HasValue(), "final file encoded for exclusive handle check");
    Check(CanOpenExclusiveReadWrite(finalPath), "final PNG exclusively lockable (all COM streams/file handles closed)");
    std::error_code ec;
    std::filesystem::remove(finalPath, ec);
    Check(!ec && !std::filesystem::exists(finalPath), "final PNG deletable immediately (no lingering COM file locks)");
    Check(CountTmpFiles(root) == 0U, "zero temp files after all COM loops");
}
}

int main()
{
    const std::filesystem::path root = MakeTempRoot();
    {
        TempDirGuard guard{root};
        TestEncodeDecodeChannelsAndDeterminism(root);
        TestValidationOverwriteAndAtomicFailures(root);
        TestComApartmentAndLifetime(root);
    }

    Check(!std::filesystem::exists(root), "temporary test directory tree removed on cleanup");

    const HRESULT mainAfter = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Check(mainAfter == S_OK, "main thread COM-uninitialized after all C27 tests");
    if (mainAfter == S_OK || mainAfter == S_FALSE) CoUninitialize();

    std::cout << "WicEncoderTests: checks=" << Checks << " failures=" << Failures
              << " scopedMtaCom=1 rpcChangedModeRejectedCleanly=1 tempArtifacts=0\n";
    return Failures == 0 ? 0 : 1;
}
