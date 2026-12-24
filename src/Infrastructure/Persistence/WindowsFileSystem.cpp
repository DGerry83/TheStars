#include "WindowsFileSystem.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>

namespace
{
constexpr std::size_t MaxChunkBytes = 4u * 1024u * 1024u;
constexpr int MaxTempNameAttempts = 16;

class UniqueFileHandle
{
public:
    explicit UniqueFileHandle(HANDLE handle = INVALID_HANDLE_VALUE) noexcept
        : Handle_(handle)
    {
    }

    ~UniqueFileHandle()
    {
        CloseNoThrow();
    }

    UniqueFileHandle(const UniqueFileHandle&) = delete;
    UniqueFileHandle& operator=(const UniqueFileHandle&) = delete;

    UniqueFileHandle(UniqueFileHandle&& other) noexcept
        : Handle_(other.Handle_)
    {
        other.Handle_ = INVALID_HANDLE_VALUE;
    }

    UniqueFileHandle& operator=(UniqueFileHandle&& other) noexcept
    {
        if (this != &other)
        {
            CloseNoThrow();
            Handle_ = other.Handle_;
            other.Handle_ = INVALID_HANDLE_VALUE;
        }
        return *this;
    }

    bool IsValid() const noexcept { return Handle_ != INVALID_HANDLE_VALUE; }
    HANDLE Get() const noexcept { return Handle_; }

    void CloseNoThrow() noexcept
    {
        if (Handle_ != INVALID_HANDLE_VALUE)
        {
            const HANDLE h = Handle_;
            Handle_ = INVALID_HANDLE_VALUE;
            CloseHandle(h);
        }
    }

    bool CloseChecked(DWORD& outError) noexcept
    {
        if (Handle_ == INVALID_HANDLE_VALUE)
        {
            return true;
        }
        const HANDLE h = Handle_;
        Handle_ = INVALID_HANDLE_VALUE;
        if (CloseHandle(h) == 0)
        {
            outError = GetLastError();
            return false;
        }
        return true;
    }

private:
    HANDLE Handle_;
};

class UniqueFindHandle
{
public:
    explicit UniqueFindHandle(HANDLE handle = INVALID_HANDLE_VALUE) noexcept
        : Handle_(handle)
    {
    }

    ~UniqueFindHandle()
    {
        if (Handle_ != INVALID_HANDLE_VALUE)
        {
            FindClose(Handle_);
        }
    }

    UniqueFindHandle(const UniqueFindHandle&) = delete;
    UniqueFindHandle& operator=(const UniqueFindHandle&) = delete;

private:
    HANDLE Handle_;
};

std::string NormalizeExtension(const std::string& extension)
{
    if (extension.empty() || extension == ".")
    {
        return {};
    }
    std::string ext = extension.front() == '.' ? extension : "." + extension;
    for (char& ch : ext)
    {
        if (ch >= 'A' && ch <= 'Z')
        {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return ext;
}

bool WideExtensionMatches(const std::wstring& candidateExt, const std::string& normalizedLowerExt)
{
    if (candidateExt.size() != normalizedLowerExt.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < candidateExt.size(); ++i)
    {
        wchar_t wc = candidateExt[i];
        if (wc >= L'A' && wc <= L'Z')
        {
            wc = static_cast<wchar_t>(wc - L'A' + L'a');
        }
        if (wc < 0 || wc > 0x7F || static_cast<char>(wc) != normalizedLowerExt[i])
        {
            return false;
        }
    }
    return true;
}

} // namespace

namespace TheStars
{
Result<ByteSpanOwner> WindowsFileSystem::Read(const std::filesystem::path& path) const
{
    if (path.empty())
    {
        return Result<ByteSpanOwner>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    HANDLE raw = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (raw == INVALID_HANDLE_VALUE)
    {
        const DWORD err = GetLastError();
        return Result<ByteSpanOwner>::Failure(
            Error{ErrorCode::FileReadFailed, "Failed to open file for reading", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
    }

    UniqueFileHandle handle(raw);
    LARGE_INTEGER fileSize{};
    if (GetFileSizeEx(handle.Get(), &fileSize) == 0)
    {
        const DWORD err = GetLastError();
        return Result<ByteSpanOwner>::Failure(
            Error{ErrorCode::FileReadFailed, "Failed to query file size", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
    }

    if (fileSize.QuadPart < 0 ||
        static_cast<std::uint64_t>(fileSize.QuadPart) > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()))
    {
        return Result<ByteSpanOwner>::Failure(
            Error{ErrorCode::FileReadFailed, "File size cannot be represented on this platform", path});
    }

    ByteSpanOwner data(static_cast<std::size_t>(fileSize.QuadPart));
    std::size_t totalRead = 0;
    while (totalRead < data.size())
    {
        const std::size_t remaining = data.size() - totalRead;
        const DWORD chunk = static_cast<DWORD>(remaining < MaxChunkBytes ? remaining : MaxChunkBytes);
        DWORD readNow = 0;
        if (ReadFile(handle.Get(), data.data() + totalRead, chunk, &readNow, nullptr) == 0)
        {
            const DWORD err = GetLastError();
            return Result<ByteSpanOwner>::Failure(
                Error{ErrorCode::FileReadFailed, "ReadFile failed", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
        }
        if (readNow == 0)
        {
            return Result<ByteSpanOwner>::Failure(
                Error{ErrorCode::FileReadFailed, "Unexpected end of file while reading complete file", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(ERROR_HANDLE_EOF)});
        }
        totalRead += static_cast<std::size_t>(readNow);
    }

    return Result<ByteSpanOwner>::Success(std::move(data));
}

Result<bool> WindowsFileSystem::Exists(const std::filesystem::path& path) const
{
    if (path.empty())
    {
        return Result<bool>::Failure(Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES)
    {
        return Result<bool>::Success(true);
    }

    const DWORD err = GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
    {
        return Result<bool>::Success(false);
    }

    return Result<bool>::Failure(
        Error{ErrorCode::IoError, "Failed to query path attributes", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
}

Result<std::vector<std::filesystem::path>> WindowsFileSystem::Enumerate(
    const std::filesystem::path& folder,
    const std::string& extension) const
{
    if (folder.empty())
    {
        return Result<std::vector<std::filesystem::path>>::Failure(
            Error{ErrorCode::InvalidInput, "Folder path is empty", folder});
    }

    const std::string normalizedExt = NormalizeExtension(extension);
    if (normalizedExt.empty())
    {
        return Result<std::vector<std::filesystem::path>>::Failure(
            Error{ErrorCode::InvalidInput, "Extension must be a non-empty file extension", folder, "extension"});
    }

    const std::filesystem::path searchPattern = folder / L"*";
    WIN32_FIND_DATAW findData{};
    HANDLE rawFind = FindFirstFileW(searchPattern.c_str(), &findData);
    if (rawFind == INVALID_HANDLE_VALUE)
    {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND)
        {
            const DWORD folderAttrs = GetFileAttributesW(folder.c_str());
            if (folderAttrs != INVALID_FILE_ATTRIBUTES && (folderAttrs & FILE_ATTRIBUTE_DIRECTORY) != 0)
            {
                return Result<std::vector<std::filesystem::path>>::Success(std::vector<std::filesystem::path>{});
            }
        }
        return Result<std::vector<std::filesystem::path>>::Failure(
            Error{ErrorCode::FileReadFailed, "Failed to enumerate folder", folder, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
    }

    UniqueFindHandle findGuard(rawFind);
    (void)findGuard;
    std::vector<std::filesystem::path> paths;

    while (true)
    {
        const bool isDirectory = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (!isDirectory)
        {
            const std::filesystem::path candidate = folder / findData.cFileName;
            if (WideExtensionMatches(candidate.extension().wstring(), normalizedExt))
            {
                paths.push_back(candidate);
            }
        }

        if (FindNextFileW(rawFind, &findData) == 0)
        {
            const DWORD loopErr = GetLastError();
            if (loopErr != ERROR_NO_MORE_FILES)
            {
                return Result<std::vector<std::filesystem::path>>::Failure(
                    Error{ErrorCode::FileReadFailed, "FindNextFileW failed during folder enumeration", folder, std::nullopt, std::nullopt, static_cast<std::int64_t>(loopErr)});
            }
            break;
        }
    }

    std::sort(
        paths.begin(),
        paths.end(),
        [](const std::filesystem::path& lhs, const std::filesystem::path& rhs)
        {
            return lhs.native() < rhs.native();
        });

    return Result<std::vector<std::filesystem::path>>::Success(std::move(paths));
}

Result<None> WindowsFileSystem::WriteAtomic(
    const std::filesystem::path& path,
    std::span<const std::byte> bytes,
    bool overwrite) const
{
    if (path.empty() || path.filename().empty())
    {
        return Result<None>::Failure(
            Error{ErrorCode::InvalidInput, "Target file path is empty or has no filename", path});
    }

    const std::filesystem::path targetDir = path.parent_path().empty() ? std::filesystem::path(L".") : path.parent_path();
    const std::wstring stem = path.filename().wstring();
    const std::wstring pidPart = std::to_wstring(static_cast<unsigned long>(GetCurrentProcessId()));
    const unsigned long long tick = static_cast<unsigned long long>(GetTickCount64());

    std::random_device randomDevice;
    std::filesystem::path tempPath;
    UniqueFileHandle tempHandle;

    for (int attempt = 0; attempt < MaxTempNameAttempts; ++attempt)
    {
        const std::wstring randomPart = std::to_wstring(randomDevice()) + L"_" +
                                       std::to_wstring(static_cast<unsigned long long>(randomDevice()));
        const std::filesystem::path candidateName =
            L"." + stem + L"." + pidPart + L"." + std::to_wstring(tick + static_cast<unsigned long long>(attempt)) + L"." + randomPart + L".tmp";
        const std::filesystem::path candidateTemp = targetDir / candidateName;

        HANDLE raw = CreateFileW(
            candidateTemp.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (raw != INVALID_HANDLE_VALUE)
        {
            tempPath = candidateTemp;
            tempHandle = UniqueFileHandle(raw);
            break;
        }

        const DWORD err = GetLastError();
        if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS)
        {
            return Result<None>::Failure(
                Error{ErrorCode::FileWriteFailed, "Failed to create same-directory temporary file", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
        }
    }

    if (!tempHandle.IsValid())
    {
        return Result<None>::Failure(
            Error{ErrorCode::FileWriteFailed, "Failed to allocate a unique temporary file name", path});
    }

    auto failAfterCleanup = [&](DWORD errorCode, const char* message)
    {
        tempHandle.CloseNoThrow();
        DeleteFileW(tempPath.c_str());
        return Result<None>::Failure(
            Error{ErrorCode::FileWriteFailed, message, path, std::nullopt, std::nullopt, static_cast<std::int64_t>(errorCode)});
    };

    std::size_t totalWritten = 0;
    while (totalWritten < bytes.size())
    {
        const std::size_t remaining = bytes.size() - totalWritten;
        const DWORD chunk = static_cast<DWORD>(remaining < MaxChunkBytes ? remaining : MaxChunkBytes);
        DWORD writtenNow = 0;
        if (WriteFile(tempHandle.Get(), bytes.data() + totalWritten, chunk, &writtenNow, nullptr) == 0)
        {
            const DWORD err = GetLastError();
            return failAfterCleanup(err, "WriteFile failed for temporary file");
        }
        if (writtenNow == 0)
        {
            return failAfterCleanup(ERROR_WRITE_FAULT, "WriteFile reported zero bytes written");
        }
        totalWritten += static_cast<std::size_t>(writtenNow);
    }

    if (FlushFileBuffers(tempHandle.Get()) == 0)
    {
        const DWORD err = GetLastError();
        return failAfterCleanup(err, "FlushFileBuffers failed for temporary file");
    }

    DWORD closeError = 0;
    if (!tempHandle.CloseChecked(closeError))
    {
        return failAfterCleanup(closeError, "CloseHandle failed for temporary file before atomic replacement");
    }

    DWORD moveFlags = MOVEFILE_WRITE_THROUGH;
    if (overwrite)
    {
        moveFlags |= MOVEFILE_REPLACE_EXISTING;
    }

    if (MoveFileExW(tempPath.c_str(), path.c_str(), moveFlags) == 0)
    {
        const DWORD err = GetLastError();
        DeleteFileW(tempPath.c_str());
        if (!overwrite && (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS))
        {
            return Result<None>::Failure(
                Error{ErrorCode::FileWriteFailed, "Target file already exists and overwrite is false", path, "overwrite", std::nullopt, static_cast<std::int64_t>(err)});
        }
        return Result<None>::Failure(
            Error{ErrorCode::FileWriteFailed, "Atomic replacement MoveFileExW failed", path, std::nullopt, std::nullopt, static_cast<std::int64_t>(err)});
    }

    return Result<None>::Success();
}
} // namespace TheStars
