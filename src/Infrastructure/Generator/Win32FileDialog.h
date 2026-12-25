#pragma once

#include "Application/Generator/IFileDialog.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/Result.h"

#include <string>

#ifndef _WINDOWS_
struct HWND__;
using HWND = HWND__*;
#endif

namespace TheStars
{
class Win32FileDialog final : public IFileDialog
{
public:
    explicit Win32FileDialog(HWND owner = nullptr) noexcept;

    Result<std::filesystem::path> OpenFile(
        const std::string& title,
        const std::string& filter) const override;
    Result<std::filesystem::path> SaveFile(
        const std::string& title,
        const std::string& filter,
        const std::string& suggestedName) const override;
    Result<std::filesystem::path> ChooseFolder(const std::string& title) const override;

    static Result<std::wstring> BuildFilterWide(const std::string& filterUtf8);
    static std::wstring ExtractDefaultExtension(const std::string& filterUtf8);
    static Error MapDialogCancelledOrError(unsigned long commDlgErr, const char* stage);

private:
    HWND Owner_ = nullptr;
};
}
