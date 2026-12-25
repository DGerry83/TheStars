#include "WicImageEncoder.h"

#include "Application/Persistence/IFileSystem.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

class ScopedComInit
{
public:
    ScopedComInit() noexcept
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr))
        {
            OwnsInit_ = true;
            ResultHr_ = S_OK;
        }
        else
        {
            OwnsInit_ = false;
            ResultHr_ = hr;
        }
    }

    ~ScopedComInit()
    {
        if (OwnsInit_)
        {
            CoUninitialize();
        }
    }

    ScopedComInit(const ScopedComInit&) = delete;
    ScopedComInit& operator=(const ScopedComInit&) = delete;

    bool Succeeded() const noexcept { return OwnsInit_; }
    HRESULT Result() const noexcept { return ResultHr_; }

private:
    bool OwnsInit_ = false;
    HRESULT ResultHr_ = E_FAIL;
};

Error MakeInvalidFieldError(ErrorCode code, const char* field, const char* message, const std::filesystem::path& path)
{
    return Error{code, message, path, field};
}

Error MakeWicError(HRESULT hr, const char* stage, const std::filesystem::path& path)
{
    return Error{
        ErrorCode::EncodingFailed,
        std::string("WIC PNG encoding failed at stage: ") + stage,
        path,
        std::string("wic"),
        std::nullopt,
        static_cast<std::int64_t>(hr)};
}

bool IsSupportedPixelFormat(const WICPixelFormatGUID& guid)
{
    return IsEqualGUID(guid, GUID_WICPixelFormat32bppRGBA) || IsEqualGUID(guid, GUID_WICPixelFormat32bppBGRA);
}
}

namespace TheStars
{
WicImageEncoder::WicImageEncoder(IFileSystem& fileSystem) noexcept : FileSystem_(&fileSystem)
{
}

Result<None> WicImageEncoder::EncodePng(
    const std::filesystem::path& path,
    const ImagePixels& image,
    bool overwrite) const
{
    try
    {
        if (path.empty() || path.filename().empty())
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "path", "Output path is empty or has no filename", path));
        }
        if (image.Width == 0U)
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "width", "Image width must be nonzero", path));
        }
        if (image.Height == 0U)
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "height", "Image height must be nonzero", path));
        }
        if (image.Pixels.size() % 4U != 0U
            || static_cast<std::uint64_t>(image.Width) * static_cast<std::uint64_t>(image.Height)
                != static_cast<std::uint64_t>(image.Pixels.size() / 4U))
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "pixels", "Image Pixels must contain exactly Width*Height*4 floats", path));
        }
        if (image.Width > (std::numeric_limits<UINT>::max() / 4U))
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "width", "Image width exceeds WIC stride range", path));
        }
        if (FileSystem_ == nullptr)
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "fileSystem", "WicImageEncoder requires a non-null IFileSystem", path));
        }

        auto existsResult = FileSystem_->Exists(path);
        if (existsResult.HasError())
        {
            return Result<None>::Failure(existsResult.Error());
        }
        if (existsResult.Value() && !overwrite)
        {
            return Result<None>::Failure(Error{
                ErrorCode::FileWriteFailed,
                "Target file already exists and overwrite is false",
                path,
                std::string("overwrite")});
        }

        std::vector<std::uint8_t> pixelBytes(image.Pixels.size());
        for (std::size_t i = 0; i < image.Pixels.size(); ++i)
        {
            const float v = image.Pixels[i];
            if (!std::isfinite(v))
            {
                return Result<None>::Failure(MakeInvalidFieldError(
                    ErrorCode::InvalidInput, "pixels", "Image channel values must be finite", path));
            }
            const double clamped = static_cast<double>(std::clamp(v, 0.0F, 1.0F));
            pixelBytes[i] = static_cast<std::uint8_t>(std::lround(clamped * 255.0));
        }

        if (pixelBytes.size() > static_cast<std::size_t>(std::numeric_limits<UINT>::max()))
        {
            return Result<None>::Failure(MakeInvalidFieldError(
                ErrorCode::InvalidInput, "pixels", "Image byte buffer exceeds WIC WritePixels size range", path));
        }

        std::vector<std::byte> pngBytes;
        {
            ScopedComInit comInit;
            if (!comInit.Succeeded())
            {
                Error error{
                    ErrorCode::EncodingFailed,
                    "Scoped CoInitializeEx(COINIT_MULTITHREADED) failed",
                    path,
                    std::string("comInit"),
                    std::nullopt,
                    static_cast<std::int64_t>(comInit.Result())};
                return Result<None>::Failure(std::move(error));
            }

            ComPtr<IWICImagingFactory> factory;
            HRESULT hr = CoCreateInstance(
                CLSID_WICImagingFactory,
                nullptr,
                CLSCTX_INPROC_SERVER,
                __uuidof(IWICImagingFactory),
                reinterpret_cast<void**>(factory.GetAddressOf()));
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "CoCreateInstance(WICImagingFactory)", path));
            }

            ComPtr<IStream> stream;
            hr = CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf());
            if (FAILED(hr) || stream == nullptr)
            {
                return Result<None>::Failure(MakeWicError(FAILED(hr) ? hr : E_FAIL, "CreateStreamOnHGlobal", path));
            }

            ComPtr<IWICBitmapEncoder> encoder;
            hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf());
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "CreateEncoder", path));
            }

            hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "Initialize", path));
            }

            ComPtr<IWICBitmapFrameEncode> frame;
            hr = encoder->CreateNewFrame(frame.GetAddressOf(), nullptr);
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "CreateNewFrame", path));
            }

            hr = frame->Initialize(nullptr);
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "FrameInitialize", path));
            }

            hr = frame->SetSize(image.Width, image.Height);
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "SetSize", path));
            }

            WICPixelFormatGUID pixelFormat = GUID_WICPixelFormat32bppRGBA;
            hr = frame->SetPixelFormat(&pixelFormat);
            if (FAILED(hr) || !IsSupportedPixelFormat(pixelFormat))
            {
                const HRESULT failHr = FAILED(hr) ? hr : static_cast<HRESULT>(E_NOTIMPL);
                return Result<None>::Failure(MakeWicError(failHr, "SetPixelFormat", path));
            }

            if (IsEqualGUID(pixelFormat, GUID_WICPixelFormat32bppBGRA))
            {
                for (std::size_t i = 0; i < pixelBytes.size(); i += 4U)
                {
                    std::swap(pixelBytes[i], pixelBytes[i + 2U]);
                }
            }

            const UINT stride = image.Width * 4U;
            const UINT bufferSize = static_cast<UINT>(pixelBytes.size());
            hr = frame->WritePixels(image.Height, stride, bufferSize, pixelBytes.data());
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "WritePixels", path));
            }

            hr = frame->Commit();
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "FrameCommit", path));
            }

            hr = encoder->Commit();
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "EncoderCommit", path));
            }

            frame.Reset();
            encoder.Reset();

            STATSTG stat{};
            hr = stream->Stat(&stat, STATFLAG_NONAME);
            if (FAILED(hr) || stat.cbSize.QuadPart <= 0
                || static_cast<std::uint64_t>(stat.cbSize.QuadPart) > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()))
            {
                return Result<None>::Failure(MakeWicError(FAILED(hr) ? hr : E_UNEXPECTED, "IStream::Stat", path));
            }

            pngBytes.resize(static_cast<std::size_t>(stat.cbSize.QuadPart));
            const LARGE_INTEGER origin{};
            hr = stream->Seek(origin, STREAM_SEEK_SET, nullptr);
            if (FAILED(hr))
            {
                return Result<None>::Failure(MakeWicError(hr, "IStream::Seek", path));
            }

            std::size_t totalRead = 0;
            constexpr std::size_t kMaxChunk = 4U * 1024U * 1024U;
            while (totalRead < pngBytes.size())
            {
                const std::size_t remaining = pngBytes.size() - totalRead;
                const ULONG chunk = static_cast<ULONG>(remaining < kMaxChunk ? remaining : kMaxChunk);
                ULONG readNow = 0;
                hr = stream->Read(
                    reinterpret_cast<std::uint8_t*>(pngBytes.data()) + totalRead, chunk, &readNow);
                if (FAILED(hr) || readNow == 0)
                {
                    const HRESULT failHr = FAILED(hr) ? hr : E_UNEXPECTED;
                    return Result<None>::Failure(MakeWicError(failHr, "IStream::Read", path));
                }
                totalRead += static_cast<std::size_t>(readNow);
            }
        }

        return FileSystem_->WriteAtomic(path, std::span<const std::byte>(pngBytes), overwrite);
    }
    catch (const std::bad_alloc&)
    {
        return Result<None>::Failure(Error{
            ErrorCode::EncodingFailed,
            "PNG encoding buffer allocation failed",
            path,
            std::string("buffer")});
    }
}
} // namespace TheStars
