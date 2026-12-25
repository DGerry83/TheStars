#include "Win32FileDialog.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <objbase.h>

#include <algorithm>
#include <climits>
#include <utility>

namespace
{
using namespace TheStars;

constexpr std::size_t kDialogPathCapacity = 4096U;

Error DialogInputError(const char* field, const char* message)
{
    return Error{ErrorCode::InvalidInput, message, std::nullopt, std::string(field)};
}

Result<std::wstring> Utf8ToWideChecked(const std::string& text, const char* field, bool allowEmpty)
{
    if (text.empty())
    {
        if (allowEmpty)
        {
            return Result<std::wstring>::Success(std::wstring{});
        }
        return Result<std::wstring>::Failure(DialogInputError(field, "Required text must not be empty"));
    }
    if (text.size() > static_cast<std::size_t>(INT_MAX))
    {
        return Result<std::wstring>::Failure(DialogInputError(field, "UTF-8 text exceeds Win32 conversion limit"));
    }

    const int length = static_cast<int>(text.size());
    const int wideLength = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
    if (wideLength <= 0)
    {
        return Result<std::wstring>::Failure(DialogInputError(field, "Invalid UTF-8 string passed to native dialog"));
    }

    std::wstring wide(static_cast<std::size_t>(wideLength), L'\0');
    const int written = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, wide.data(), wideLength);
    if (written != wideLength)
    {
        return Result<std::wstring>::Failure(DialogInputError(field, "UTF-8 to wide conversion failed"));
    }
    return Result<std::wstring>::Success(std::move(wide));
}
}

namespace TheStars
{
Win32FileDialog::Win32FileDialog(HWND owner) noexcept : Owner_(owner)
{
}

Result<std::wstring> Win32FileDialog::BuildFilterWide(const std::string& filterUtf8)
{
    if (filterUtf8.empty())
    {
        return Result<std::wstring>::Success(std::wstring{});
    }
    auto wide = Utf8ToWideChecked(filterUtf8, "filter", false);
    if (!wide.HasValue())
    {
        return Result<std::wstring>::Failure(wide.Error());
    }

    std::wstring result = std::move(wide).Value();
    std::replace(result.begin(), result.end(), L'|', L'\0');
    result.push_back(L'\0');
    if (result.size() < 2U || result[result.size() - 2U] != L'\0')
    {
        result.push_back(L'\0');
    }
    return Result<std::wstring>::Success(std::move(result));
}

std::wstring Win32FileDialog::ExtractDefaultExtension(const std::string& filterUtf8)
{
    auto wide = Utf8ToWideChecked(filterUtf8, "filter", true);
    if (!wide.HasValue())
    {
        return std::wstring{};
    }
    const std::wstring& value = wide.Value();
    const std::size_t pipePos = value.find(L'|');
    const std::size_t specStart = pipePos == std::wstring::npos ? 0U : pipePos + 1U;
    const std::size_t starDot = value.find(L"*.", specStart);
    if (starDot == std::wstring::npos || starDot < specStart)
    {
        return std::wstring{};
    }
    const std::size_t extStart = starDot + 2U;
    std::size_t extEnd = value.find_first_of(L"|;\0", extStart, 3);
    if (extEnd == std::wstring::npos)
    {
        extEnd = value.size();
    }
    std::wstring ext = value.substr(extStart, extEnd - extStart);
    if (ext.find(L'\\') != std::wstring::npos || ext.find(L'/') != std::wstring::npos || ext.empty())
    {
        return std::wstring{};
    }
    return ext;
}

Error Win32FileDialog::MapDialogCancelledOrError(unsigned long commDlgErr, const char* stage)
{
    const char* stageName = stage != nullptr ? stage : "File";
    if (commDlgErr == 0UL)
    {
        return Error{
            ErrorCode::Cancelled,
            std::string(stageName) + " dialog cancelled",
            std::nullopt,
            std::string("dialog"),
            std::nullopt,
            std::nullopt};
    }
    return Error{
        ErrorCode::IoError,
        std::string(stageName) + " dialog failed (CommDlgExtendedError=" + std::to_string(commDlgErr) + ")",
        std::nullopt,
        std::string("commonDialog"),
        std::nullopt,
        static_cast<std::int64_t>(commDlgErr)};
}

Result<std::filesystem::path> Win32FileDialog::OpenFile(
    const std::string& title,
    const std::string& filter) const
{
    auto filterWide = BuildFilterWide(filter);
    if (!filterWide.HasValue())
    {
        return Result<std::filesystem::path>::Failure(filterWide.Error());
    }
    auto titleWide = Utf8ToWideChecked(title, "title", true);
    if (!titleWide.HasValue())
    {
        return Result<std::filesystem::path>::Failure(titleWide.Error());
    }

    wchar_t fileBuffer[kDialogPathCapacity]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = Owner_;
    ofn.lpstrFile = fileBuffer;
    ofn.nMaxFile = static_cast<DWORD>(kDialogPathCapacity);
    ofn.lpstrFilter = filterWide.Value().empty() ? nullptr : filterWide.Value().c_str();
    ofn.lpstrTitle = titleWide.Value().empty() ? nullptr : titleWide.Value().c_str();
    ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;

    const BOOL ok = GetOpenFileNameW(&ofn);
    const DWORD extError = ok ? 0UL : CommDlgExtendedError();
    if (!ok)
    {
        return Result<std::filesystem::path>::Failure(
            MapDialogCancelledOrError(static_cast<unsigned long>(extError), "Open file"));
    }
    return Result<std::filesystem::path>::Success(std::filesystem::path(std::wstring(fileBuffer)));
}

Result<std::filesystem::path> Win32FileDialog::SaveFile(
    const std::string& title,
    const std::string& filter,
    const std::string& suggestedName) const
{
    auto filterWide = BuildFilterWide(filter);
    if (!filterWide.HasValue())
    {
        return Result<std::filesystem::path>::Failure(filterWide.Error());
    }
    auto titleWide = Utf8ToWideChecked(title, "title", true);
    if (!titleWide.HasValue())
    {
        return Result<std::filesystem::path>::Failure(titleWide.Error());
    }
    auto suggestedWide = Utf8ToWideChecked(suggestedName, "suggestedName", true);
    if (!suggestedWide.HasValue())
    {
        return Result<std::filesystem::path>::Failure(suggestedWide.Error());
    }
    if (suggestedWide.Value().size() >= kDialogPathCapacity - 1U)
    {
        return Result<std::filesystem::path>::Failure(
            DialogInputError("suggestedName", "Suggested file name exceeds Win32 path buffer"));
    }

    wchar_t fileBuffer[kDialogPathCapacity]{};
    if (!suggestedWide.Value().empty())
    {
        std::copy(suggestedWide.Value().begin(), suggestedWide.Value().end(), fileBuffer);
    }
    const std::wstring defaultExt = ExtractDefaultExtension(filter);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = Owner_;
    ofn.lpstrFile = fileBuffer;
    ofn.nMaxFile = static_cast<DWORD>(kDialogPathCapacity);
    ofn.lpstrFilter = filterWide.Value().empty() ? nullptr : filterWide.Value().c_str();
    ofn.lpstrTitle = titleWide.Value().empty() ? nullptr : titleWide.Value().c_str();
    ofn.lpstrDefExt = defaultExt.empty() ? nullptr : defaultExt.c_str();
    ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;

    const BOOL ok = GetSaveFileNameW(&ofn);
    const DWORD extError = ok ? 0UL : CommDlgExtendedError();
    if (!ok)
    {
        return Result<std::filesystem::path>::Failure(
            MapDialogCancelledOrError(static_cast<unsigned long>(extError), "Save file"));
    }
    return Result<std::filesystem::path>::Success(std::filesystem::path(std::wstring(fileBuffer)));
}

Result<std::filesystem::path> Win32FileDialog::ChooseFolder(const std::string& title) const
{
    auto titleWide = Utf8ToWideChecked(title, "title", true);
    if (!titleWide.HasValue())
    {
        return Result<std::filesystem::path>::Failure(titleWide.Error());
    }

    BROWSEINFOW info{};
    info.hwndOwner = Owner_;
    info.lpszTitle = titleWide.Value().empty() ? nullptr : titleWide.Value().c_str();
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

    const PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&info);
    if (pidl == nullptr)
    {
        return Result<std::filesystem::path>::Failure(
            Error{ErrorCode::Cancelled, "Folder selection dialog cancelled", std::nullopt, std::string("dialog")});
    }

    wchar_t folderBuffer[kDialogPathCapacity]{};
    const BOOL resolved = SHGetPathFromIDListW(pidl, folderBuffer);
    CoTaskMemFree(pidl);

    if (!resolved)
    {
        return Result<std::filesystem::path>::Failure(
            Error{ErrorCode::IoError, "Folder selection returned a non-filesystem path", std::nullopt, std::string("folder")});
    }
    return Result<std::filesystem::path>::Success(std::filesystem::path(std::wstring(folderBuffer)));
}
}
