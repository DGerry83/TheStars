#include "Application/Catalog/ICatalogRepository.h"
#include "Application/Persistence/IFileSystem.h"

#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Catalog/StrcReader.h"
#include "Infrastructure/Catalog/StrcWriter.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/StarRecord.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

int Failures = 0;
std::size_t Checks = 0;

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

std::vector<std::byte> ReadGroundTruth(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        ++Failures;
        std::cerr << "FAIL: ground-truth open failed for " << path.string() << '\n';
        return {};
    }
    const std::streamsize size = static_cast<std::streamsize>(file.tellg());
    file.seekg(0, std::ios::beg);
    std::vector<std::byte> data(static_cast<std::size_t>(size), std::byte{0});
    if (size > 0)
    {
        file.read(reinterpret_cast<char*>(data.data()), size);
    }
    return data;
}

std::size_t CountEntriesWithExtension(const std::filesystem::path& dir, const std::wstring& ext)
{
    std::size_t count = 0;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (entry.path().extension().wstring() == ext)
        {
            ++count;
        }
    }
    return count;
}

bool CanOpenAndCloseExclusive(const std::filesystem::path& path)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    CloseHandle(h);
    return true;
}

std::vector<std::byte> FixtureBytes(const std::string& name)
{
    return ReadGroundTruth(std::filesystem::path(THESTARS_TEST_DATA_DIR) / name);
}

Catalog MakeSampleCatalog(CatalogOrigin origin, const std::string& name, std::int32_t hipBase)
{
    CatalogMetadata metadata;
    metadata.DisplayName = name;
    metadata.Origin = origin;
    metadata.ReadOnly = false;
    metadata.HeroCount = 1;
    metadata.Rotation = EulerDegrees{15.0F, 45.0F, 90.0F};
    metadata.CreatedUtc = "2026-12-24T02:00:00Z";
    metadata.GenerationSeed = -777;
    metadata.GenerationParams = {-2.0F, 12.0F, 0.3F, 0.4F, -0.2F, 0.9F, 0.1F, 0.8F};
    metadata.HasCustomName = true;

    StarRecord s0;
    s0.Id = SourceRecordId::FromLegacy(origin, hipBase + 1, 0);
    s0.DistancePc = 12.5F;
    s0.SpectralType = SpectralType::G;
    s0.Flags = StarFlags::Hero;
    s0.Direction = Vector3{1.0F, 0.0F, 0.0F};
    s0.ApparentMagnitude = 0.5F;
    s0.Color = Color3{1.0F, 0.9F, 0.8F};
    s0.TemperatureK = 5800.0F;

    StarRecord s1;
    s1.Id = SourceRecordId::FromLegacy(origin, 0, 1);
    s1.DistancePc = std::nullopt;
    s1.SpectralType = SpectralType::K;
    s1.Flags = StarFlags::None;
    s1.Direction = Vector3{0.0F, 1.0F, 0.0F};
    s1.ApparentMagnitude = 3.2F;
    s1.Color = Color3{1.0F, 0.6F, 0.3F};
    s1.TemperatureK = 4100.0F;

    StarRecord s2;
    s2.Id = SourceRecordId::FromLegacy(origin, hipBase + 2, 2);
    s2.DistancePc = 42.0F;
    s2.SpectralType = SpectralType::Unknown;
    s2.Flags = StarFlags::None;
    s2.Direction = Vector3{0.0F, 0.0F, 1.0F};
    s2.ApparentMagnitude = -1.0F;
    s2.Color = Color3{0.7F, 0.8F, 1.0F};
    s2.TemperatureK = 9000.0F;

    return Catalog(CatalogId{}, metadata, {s0, s1, s2}, std::nullopt);
}

class TempWorkspace
{
public:
    TempWorkspace()
    {
        std::random_device rd;
        Root = std::filesystem::temp_directory_path() /
               (L"thestars_c09_" + std::to_wstring(static_cast<unsigned long>(GetCurrentProcessId())) +
                L"_" + std::to_wstring(rd()));
        std::error_code ec;
        std::filesystem::create_directories(Root, ec);
        ExistsInitially = !ec && std::filesystem::exists(Root);
    }

    ~TempWorkspace() { RemoveBestEffort(); }

    TempWorkspace(const TempWorkspace&) = delete;
    TempWorkspace& operator=(const TempWorkspace&) = delete;

    const std::filesystem::path& GetRoot() const noexcept { return Root; }

    void RemoveBestEffort() noexcept
    {
        std::error_code ec;
        if (!std::filesystem::exists(Root, ec))
        {
            return;
        }
        std::error_code iterEc;
        for (auto it = std::filesystem::recursive_directory_iterator(Root, iterEc);
             !iterEc && it != std::filesystem::recursive_directory_iterator();
             it.increment(iterEc))
        {
            if (it->is_regular_file(ec))
            {
                SetFileAttributesW(it->path().c_str(), FILE_ATTRIBUTE_NORMAL);
            }
        }
        std::filesystem::remove_all(Root, ec);
    }

    bool ExistsInitially = false;

private:
    std::filesystem::path Root;
};

class FakeFileSystem final : public IFileSystem
{
public:
    mutable std::map<std::filesystem::path, ByteSpanOwner> Files;
    std::vector<std::filesystem::path> EnumeratePaths;
    bool EnumerateFails = false;
    bool ReadFails = false;
    bool WriteFails = false;
    Error ReadError{ErrorCode::IoError, "fake read failure", std::nullopt, std::nullopt, std::nullopt, 12345};
    Error WriteError{ErrorCode::FileWriteFailed, "fake write failure", std::nullopt, std::nullopt, std::nullopt, 112};

    mutable int ReadCalls = 0;
    mutable int WriteAtomicCalls = 0;
    mutable int EnumerateCalls = 0;
    mutable bool LastOverwrite = false;
    mutable std::filesystem::path LastWritePath;
    mutable std::vector<std::byte> LastWriteBytes;

    Result<ByteSpanOwner> Read(const std::filesystem::path& path) const override
    {
        ++ReadCalls;
        if (ReadFails)
        {
            return Result<ByteSpanOwner>::Failure(ReadError);
        }
        const auto it = Files.find(path);
        if (it == Files.end())
        {
            return Result<ByteSpanOwner>::Failure(
                Error{ErrorCode::FileReadFailed, "missing fake file", path, std::nullopt, std::nullopt, 2});
        }
        return Result<ByteSpanOwner>::Success(it->second);
    }

    Result<None> WriteAtomic(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes,
        bool overwrite) const override
    {
        ++WriteAtomicCalls;
        LastWritePath = path;
        LastOverwrite = overwrite;
        LastWriteBytes.assign(bytes.begin(), bytes.end());
        if (WriteFails)
        {
            return Result<None>::Failure(WriteError);
        }
        Files[path] = LastWriteBytes;
        return Result<None>::Success();
    }

    Result<std::vector<std::filesystem::path>> Enumerate(
        const std::filesystem::path& folder,
        const std::string&) const override
    {
        ++EnumerateCalls;
        if (EnumerateFails)
        {
            return Result<std::vector<std::filesystem::path>>::Failure(
                Error{ErrorCode::FileReadFailed, "fake enumerate failure", folder, std::nullopt, std::nullopt, 3});
        }
        return Result<std::vector<std::filesystem::path>>::Success(EnumeratePaths);
    }

    Result<bool> Exists(const std::filesystem::path& path) const override
    {
        return Result<bool>::Success(Files.find(path) != Files.end());
    }
};

void TestFileSystemReal(const std::filesystem::path& root)
{
    WindowsFileSystem fs;

    Check(fs.Exists(root).HasValue() && fs.Exists(root).Value(), "Exists true for existing folder");
    Check(fs.Exists(root / "definitely_missing.bin").HasValue() && !fs.Exists(root / "definitely_missing.bin").Value(),
          "Exists false for missing file");
    Check(fs.Exists(root / "no_dir" / "also_missing.bin").HasValue() && !fs.Exists(root / "no_dir" / "also_missing.bin").Value(),
          "Exists false for missing parent folder");
    const auto emptyExists = fs.Exists("");
    Check(!emptyExists.HasValue() && emptyExists.Error().Code == ErrorCode::InvalidInput, "Exists empty path -> InvalidInput");

    // Read complete bytes matches independent ground truth.
    const std::filesystem::path fixtureV6 = std::filesystem::path(THESTARS_TEST_DATA_DIR) / "minimal_v6.bin";
    const std::vector<std::byte> groundV6 = FixtureBytes("minimal_v6.bin");
    const auto readV6 = fs.Read(fixtureV6);
    Check(readV6.HasValue() && readV6.Value() == groundV6, "fs.Read returns complete fixture v6 bytes");

    const auto readMissing = fs.Read(root / "missing.bin");
    Check(!readMissing.HasValue() && readMissing.Error().Code == ErrorCode::FileReadFailed &&
              readMissing.Error().Path == root / "missing.bin" && readMissing.Error().PlatformCode.has_value(),
          "fs.Read missing file -> FileReadFailed with Path and PlatformCode");
    const auto readDir = fs.Read(root);
    Check(!readDir.HasValue() && readDir.Error().Code == ErrorCode::FileReadFailed, "fs.Read on folder fails");
    const auto readEmptyPath = fs.Read("");
    Check(!readEmptyPath.HasValue() && readEmptyPath.Error().Code == ErrorCode::InvalidInput, "fs.Read empty path -> InvalidInput");

    // Exclusive OS lock -> deterministic read failure, then success after unlock (no leaked reader handle).
    const std::filesystem::path lockedPath = root / "locked.bin";
    Check(fs.WriteAtomic(lockedPath, groundV6, false).HasValue(), "write locked.bin succeeds");
    HANDLE lockHandle = CreateFileW(lockedPath.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(lockHandle != INVALID_HANDLE_VALUE, "test acquires exclusive lock on locked.bin");
    const auto lockedRead = fs.Read(lockedPath);
    Check(!lockedRead.HasValue() && lockedRead.Error().Code == ErrorCode::FileReadFailed &&
              lockedRead.Error().PlatformCode == static_cast<std::int64_t>(ERROR_SHARING_VIOLATION),
          "fs.Read on exclusively locked file -> FileReadFailed ERROR_SHARING_VIOLATION");
    StrcCatalogRepository repo(fs);
    const auto lockedLoad = repo.Load(lockedPath);
    Check(!lockedLoad.HasValue() && lockedLoad.Error().Code == ErrorCode::FileReadFailed &&
              lockedLoad.Error().PlatformCode == static_cast<std::int64_t>(ERROR_SHARING_VIOLATION) &&
              lockedLoad.Error().Path == lockedPath,
          "repo.Load propagates locked read FileReadFailed and platform code");
    if (lockHandle != INVALID_HANDLE_VALUE)
    {
        CloseHandle(lockHandle);
    }
    const auto unlockedRead = fs.Read(lockedPath);
    Check(unlockedRead.HasValue() && unlockedRead.Value() == groundV6, "fs.Read succeeds after external lock released");

    // Empty file write/read.
    const std::filesystem::path emptyPath = root / "empty_file.bin";
    const auto writeEmpty = fs.WriteAtomic(emptyPath, std::span<const std::byte>{}, false);
    Check(writeEmpty.HasValue(), "WriteAtomic empty byte span succeeds");
    Check(std::filesystem::exists(emptyPath) && std::filesystem::file_size(emptyPath) == 0, "empty file on disk has size 0");
    const auto readEmpty = fs.Read(emptyPath);
    Check(readEmpty.HasValue() && readEmpty.Value().empty(), "fs.Read empty file returns empty vector");

    // Overwrite / no-overwrite atomic behavior.
    const std::filesystem::path target = root / "target.bin";
    const std::vector<std::byte> bytesA(100, std::byte{0xAA});
    const std::vector<std::byte> bytesB(70, std::byte{0xBB});
    Check(fs.WriteAtomic(target, bytesA, false).HasValue(), "WriteAtomic create new target");
    Check(CanOpenAndCloseExclusive(target), "no leaked write handle on target after create");

    const auto noOverwrite = fs.WriteAtomic(target, bytesB, false);
    Check(!noOverwrite.HasValue() && noOverwrite.Error().Code == ErrorCode::FileWriteFailed &&
              noOverwrite.Error().Path == target &&
              (noOverwrite.Error().PlatformCode == static_cast<std::int64_t>(ERROR_FILE_EXISTS) ||
               noOverwrite.Error().PlatformCode == static_cast<std::int64_t>(ERROR_ALREADY_EXISTS)),
          "WriteAtomic overwrite=false fails FileWriteFailed with ERROR_FILE_EXISTS");
    Check(ReadGroundTruth(target) == bytesA, "previous file bytes unchanged after failed no-overwrite");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files after failed no-overwrite");

    Check(fs.WriteAtomic(target, bytesB, true).HasValue(), "WriteAtomic overwrite=true replaces existing target");
    Check(ReadGroundTruth(target) == bytesB, "target file now has new complete bytes after overwrite");
    Check(CanOpenAndCloseExclusive(target), "no leaked handle after overwrite");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files after overwrite");

    // Win32 read-only target attribute: MoveFileExW fails, previous file preserved, temp cleaned.
    const std::filesystem::path roTarget = root / "readonly_target.bin";
    Check(fs.WriteAtomic(roTarget, bytesA, false).HasValue(), "create roTarget");
    Check(SetFileAttributesW(roTarget.c_str(), FILE_ATTRIBUTE_READONLY) != 0, "set OS read-only attribute");
    const auto roWrite = fs.WriteAtomic(roTarget, bytesB, true);
    Check(!roWrite.HasValue() && roWrite.Error().Code == ErrorCode::FileWriteFailed &&
              roWrite.Error().Path == roTarget && roWrite.Error().PlatformCode.has_value(),
          "WriteAtomic over OS read-only file fails FileWriteFailed with platform code");
    Check(ReadGroundTruth(roTarget) == bytesA, "OS read-only target previous bytes preserved");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files after OS read-only failure");
    SetFileAttributesW(roTarget.c_str(), FILE_ATTRIBUTE_NORMAL);

    // Write failure onto existing directory target.
    const std::filesystem::path dirTarget = root / "existing_dir_target";
    std::filesystem::create_directories(dirTarget);
    const auto writeToDir = fs.WriteAtomic(dirTarget, bytesA, true);
    Check(!writeToDir.HasValue() && writeToDir.Error().Code == ErrorCode::FileWriteFailed &&
              writeToDir.Error().PlatformCode.has_value(),
          "WriteAtomic onto directory target fails FileWriteFailed");
    Check(std::filesystem::is_directory(dirTarget) && CountEntriesWithExtension(dirTarget, L".tmp") == 0 &&
              std::filesystem::is_empty(dirTarget),
          "directory target intact and temp cleaned after failed replace onto directory");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files in root after directory-target failure");

    // Missing parent folder not auto-created.
    const std::filesystem::path missingParent = root / "missing_parent" / "out.bin";
    const auto writeMissingParent = fs.WriteAtomic(missingParent, bytesA, false);
    Check(!writeMissingParent.HasValue() && writeMissingParent.Error().Code == ErrorCode::FileWriteFailed &&
              writeMissingParent.Error().PlatformCode == static_cast<std::int64_t>(ERROR_PATH_NOT_FOUND),
          "WriteAtomic into missing parent fails FileWriteFailed ERROR_PATH_NOT_FOUND");
    Check(!std::filesystem::exists(root / "missing_parent"), "missing parent folder not auto-created");

    // Enumerate semantics: extension normalization/case, non-recursive, files only, sorted.
    const std::filesystem::path enumDir = root / "enum_dir";
    std::filesystem::create_directories(enumDir);
    fs.WriteAtomic(enumDir / "b.bin", bytesA, false);
    fs.WriteAtomic(enumDir / "a.BIN", bytesA, false);
    fs.WriteAtomic(enumDir / "c.bin.bak", bytesA, false);
    fs.WriteAtomic(enumDir / "notes.txt", bytesA, false);
    fs.WriteAtomic(enumDir / ".bin", bytesA, false); // dotfile with no extension
    std::filesystem::create_directories(enumDir / "dir_only.bin");
    std::filesystem::create_directories(enumDir / "sub");
    fs.WriteAtomic(enumDir / "sub" / "nested.bin", bytesA, false);

    const auto enum1 = fs.Enumerate(enumDir, ".bin");
    const auto enum2 = fs.Enumerate(enumDir, "bin");
    const auto enum3 = fs.Enumerate(enumDir, ".BIN");
    const std::vector<std::filesystem::path> expectedEnum{enumDir / "a.BIN", enumDir / "b.bin"};
    Check(enum1.HasValue() && enum1.Value() == expectedEnum, "fs.Enumerate('.bin') returns sorted matching files only");
    Check(enum2.HasValue() && enum2.Value() == expectedEnum && enum3.HasValue() && enum3.Value() == expectedEnum,
          "fs.Enumerate extension accepts 'bin' and case-insensitive '.BIN'");

    const auto emptyFolderEnum = fs.Enumerate(dirTarget, ".bin");
    Check(emptyFolderEnum.HasValue() && emptyFolderEnum.Value().empty(), "fs.Enumerate existing empty folder -> Success empty");
    const auto missingEnum = fs.Enumerate(root / "no_such_folder_for_enum", ".bin");
    Check(!missingEnum.HasValue() && missingEnum.Error().Code == ErrorCode::FileReadFailed &&
              missingEnum.Error().Path == root / "no_such_folder_for_enum",
          "fs.Enumerate missing folder -> FileReadFailed with Path");
    const auto emptyExtEnum = fs.Enumerate(enumDir, "");
    Check(!emptyExtEnum.HasValue() && emptyExtEnum.Error().Code == ErrorCode::InvalidInput &&
              emptyExtEnum.Error().Field == std::optional<std::string>("extension"),
          "fs.Enumerate empty extension -> InvalidInput Field=extension");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files anywhere after filesystem tests");
}

void TestRepositoryReal(const std::filesystem::path& root)
{
    WindowsFileSystem fs;
    StrcCatalogRepository repo(fs);
    const ICatalogRepository& repoInterface = repo;
    const std::filesystem::path dataDir(THESTARS_TEST_DATA_DIR);

    // All C07 fixtures load through repository and match direct codec decode.
    for (const std::string& fileName : {std::string("minimal_v4.bin"), std::string("minimal_v5.bin"), std::string("minimal_v6.bin")})
    {
        const std::filesystem::path path = dataDir / fileName;
        const auto loaded = repoInterface.Load(path);
        Check(loaded.HasValue(), "repo.Load fixture " + fileName);
        if (loaded.HasValue())
        {
            const auto direct = StrcReader::Decode(FixtureBytes(fileName), path);
            Check(direct.HasValue() && loaded.Value() == direct.Value(), "repo.Load matches direct StrcReader decode " + fileName);
        }
        const auto meta = repoInterface.ReadMetadata(path);
        Check(meta.HasValue() && meta.Value() == loaded.Value().Metadata() && meta.Value().GenerationSeed == 42,
              "repo.ReadMetadata matches Load metadata " + fileName);
    }

    // Save / round-trip v6 including ReadOnly metadata and procedural origin.
    const Catalog procCat = MakeSampleCatalog(CatalogOrigin::Procedural, "Proc Sky", 50000);
    const std::filesystem::path savedPath = root / "saved_proc.bin";
    Check(repoInterface.Save(savedPath, procCat, false).HasValue(), "repo.Save new v6 file");
    Check(ReadGroundTruth(savedPath) == StrcWriter::Encode(procCat).Value(), "saved file bytes equal canonical v6 encode");
    Check(CanOpenAndCloseExclusive(savedPath), "no leaked handles on saved file");

    const auto loadedProc = repoInterface.Load(savedPath);
    Check(loadedProc.HasValue(), "repo.Load saved procedural v6");
    if (loadedProc.HasValue())
    {
        Check(loadedProc.Value().Metadata() == procCat.Metadata(), "round-trip metadata exact (Origin/flags/seed/params/name/date)");
        Check(loadedProc.Value().Stars() == procCat.Stars(), "round-trip star records exact");
    }

    // ReadOnly metadata is preserved on disk and does not block overwrite=true at FS/repository level.
    Catalog roMetaCat = procCat;
    CatalogMetadata roMeta = roMetaCat.Metadata();
    roMeta.ReadOnly = true;
    roMetaCat = Catalog(CatalogId{}, roMeta, roMetaCat.Stars(), std::nullopt);
    const std::filesystem::path roMetaPath = root / "readonly_metadata.bin";
    Check(repo.Save(roMetaPath, roMetaCat, false).HasValue(), "Save catalog with ReadOnly metadata=true succeeds");
    const auto roLoaded = repo.Load(roMetaPath);
    Check(roLoaded.HasValue() && roLoaded.Value().Metadata().ReadOnly, "reloaded catalog Metadata.ReadOnly == true");

    // Overwrite=false on repository Save fails and leaves prior file untouched; overwrite=true succeeds.
    const Catalog secondCat = MakeSampleCatalog(CatalogOrigin::Hyg, "Second Sky", 70000);
    const auto refuseOverwrite = repo.Save(roMetaPath, secondCat, false);
    Check(!refuseOverwrite.HasValue() && refuseOverwrite.Error().Code == ErrorCode::FileWriteFailed &&
              refuseOverwrite.Error().Path == roMetaPath,
          "repo.Save overwrite=false rejects existing target with path error");
    Check(repo.Save(roMetaPath, secondCat, true).HasValue(), "repo.Save overwrite=true replaces existing target");
    const auto afterReplace = repo.Load(roMetaPath);
    Check(afterReplace.HasValue() && afterReplace.Value().Metadata().DisplayName == "Second Sky",
          "overwritten file loads replacement catalog");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files after repository save/overwrite tests");

    // Invalid catalog encode failure never touches FS (even with overwrite=true on existing file).
    Catalog invalidCat = secondCat;
    {
        CatalogMetadata im = invalidCat.Metadata();
        im.DisplayName = std::string(64, 'x');
        std::vector<StarRecord> st = invalidCat.Stars();
        st[0].TemperatureK = 0.0F;
        invalidCat = Catalog(CatalogId{}, im, std::move(st), std::nullopt);
    }
    const std::vector<std::byte> beforeInvalidSave = ReadGroundTruth(savedPath);
    const auto saveInvalid = repo.Save(savedPath, invalidCat, true);
    Check(!saveInvalid.HasValue() && saveInvalid.Error().Code == ErrorCode::InvalidField &&
              saveInvalid.Error().Path == savedPath,
          "Save invalid catalog returns InvalidField with target Path");
    Check(ReadGroundTruth(savedPath) == beforeInvalidSave, "existing target bytes preserved when Save encode fails");

    const std::filesystem::path neverCreated = root / "never_created.bin";
    Check(!repo.Save(neverCreated, invalidCat, false).HasValue() && !fs.Exists(neverCreated).Value(),
          "invalid catalog Save does not create target file");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files after invalid catalog Save attempts");

    // Repository Save onto OS read-only target fails and preserves old file.
    const std::filesystem::path osRoRepoPath = root / "repo_os_readonly.bin";
    Check(repo.Save(osRoRepoPath, secondCat, false).HasValue(), "create target for OS read-only repo Save test");
    SetFileAttributesW(osRoRepoPath.c_str(), FILE_ATTRIBUTE_READONLY);
    const auto roRepoSave = repo.Save(osRoRepoPath, procCat, true);
    Check(!roRepoSave.HasValue() && roRepoSave.Error().Code == ErrorCode::FileWriteFailed &&
              roRepoSave.Error().Path == osRoRepoPath,
          "repo.Save overwrite onto OS read-only target fails with path error");
    Check(ReadGroundTruth(osRoRepoPath) == StrcWriter::Encode(secondCat).Value(), "OS read-only repo target bytes unchanged");
    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files after failed OS read-only repo Save");
    SetFileAttributesW(osRoRepoPath.c_str(), FILE_ATTRIBUTE_NORMAL);

    // Direct load/metadata on missing, malformed, unsupported, and duplicate-HIP files.
    const auto loadMissing = repo.Load(root / "missing_load.bin");
    Check(!loadMissing.HasValue() && loadMissing.Error().Code == ErrorCode::FileReadFailed &&
              loadMissing.Error().Path == root / "missing_load.bin",
          "repo.Load missing file -> FileReadFailed with Path");

    const std::filesystem::path mixedDir = root / "mixed";
    std::filesystem::create_directories(mixedDir);

    const std::vector<std::byte> v4Bytes = FixtureBytes("minimal_v4.bin");
    const std::vector<std::byte> v6Bytes = FixtureBytes("minimal_v6.bin");
    const std::vector<std::byte> procBytes = StrcWriter::Encode(procCat).Value();

    fs.WriteAtomic(mixedDir / "a_v4.bin", v4Bytes, false);
    fs.WriteAtomic(mixedDir / "b_v6.bin", v6Bytes, false);
    fs.WriteAtomic(mixedDir / "c_upper.BIN", v6Bytes, false);
    fs.WriteAtomic(mixedDir / "d_procedural.bin", procBytes, false);

    std::vector<std::byte> badMagic = v6Bytes;
    badMagic[0] = std::byte{0x00};
    fs.WriteAtomic(mixedDir / "bad_magic.bin", badMagic, false);

    std::vector<std::byte> badTrunc(v6Bytes.begin(), v6Bytes.begin() + 120);
    fs.WriteAtomic(mixedDir / "bad_trunc.bin", badTrunc, false);

    std::vector<std::byte> badVersion = v6Bytes;
    badVersion[4] = std::byte{9};
    badVersion[5] = std::byte{0};
    fs.WriteAtomic(mixedDir / "bad_version.bin", badVersion, false);

    // Duplicate nonzero disk HIP: set record 2 hip (offset 352) to 10001 (record 0 hip).
    std::vector<std::byte> dupHip = v6Bytes;
    dupHip[352] = std::byte{10001 & 0xFF};
    dupHip[353] = std::byte{(10001 >> 8) & 0xFF};
    dupHip[354] = std::byte{0};
    dupHip[355] = std::byte{0};
    fs.WriteAtomic(mixedDir / "dup_ids.bin", dupHip, false);

    fs.WriteAtomic(mixedDir / "zero_byte.bin", std::span<const std::byte>{}, false);
    fs.WriteAtomic(mixedDir / "notes.txt", v6Bytes, false);
    fs.WriteAtomic(mixedDir / "almost.bin.bak", v6Bytes, false);
    std::filesystem::create_directories(mixedDir / "sub.bin");
    fs.WriteAtomic(mixedDir / "sub.bin" / "nested.bin", v6Bytes, false);

    // Codec allows duplicate HIPs, repository C04 validation rejects them with ValidationFailed.
    Check(StrcReader::Decode(dupHip).HasValue(), "precondition: C08 codec allows duplicate nonzero HIPs");
    const auto dupLoad = repo.Load(mixedDir / "dup_ids.bin");
    Check(!dupLoad.HasValue() && dupLoad.Error().Code == ErrorCode::ValidationFailed &&
              dupLoad.Error().Path == mixedDir / "dup_ids.bin" && dupLoad.Error().Field.has_value(),
          "repo.Load rejects duplicate-HIP file with ValidationFailed + Path + Field");
    const auto dupMeta = repo.ReadMetadata(mixedDir / "dup_ids.bin");
    Check(!dupMeta.HasValue() && dupMeta.Error().Code == ErrorCode::ValidationFailed,
          "repo.ReadMetadata rejects duplicate-HIP file with ValidationFailed");

    const auto badMagicMeta = repo.ReadMetadata(mixedDir / "bad_magic.bin");
    Check(!badMagicMeta.HasValue() && badMagicMeta.Error().Code == ErrorCode::MalformedCatalog &&
              badMagicMeta.Error().Field == std::optional<std::string>("magic") &&
              badMagicMeta.Error().Path == mixedDir / "bad_magic.bin",
          "repo.ReadMetadata on bad magic -> MalformedCatalog field=magic with Path");

    const auto badVerLoad = repo.Load(mixedDir / "bad_version.bin");
    Check(!badVerLoad.HasValue() && badVerLoad.Error().Code == ErrorCode::UnsupportedVersion &&
              badVerLoad.Error().Field == std::optional<std::string>("version"),
          "repo.Load on unsupported version -> UnsupportedVersion field=version");

    const auto enumerated = repoInterface.Enumerate(mixedDir);
    Check(enumerated.HasValue(), "repo.Enumerate mixed folder succeeds");
    if (enumerated.HasValue())
    {
        const std::vector<std::filesystem::path> expectedPaths{
            mixedDir / "a_v4.bin",
            mixedDir / "b_v6.bin",
            mixedDir / "c_upper.BIN",
            mixedDir / "d_procedural.bin"};
        Check(enumerated.Value().size() == expectedPaths.size(), "Enumerate returns exactly the 4 valid catalog entries");
        if (enumerated.Value().size() == expectedPaths.size())
        {
            for (std::size_t i = 0; i < expectedPaths.size(); ++i)
            {
                Check(enumerated.Value()[i].Path == expectedPaths[i], "Enumerate entry path sorted index " + std::to_string(i));
                const auto directLoad = repo.Load(expectedPaths[i]);
                Check(directLoad.HasValue() && enumerated.Value()[i].Metadata == directLoad.Value().Metadata(),
                      "Enumerate metadata matches Load metadata index " + std::to_string(i));
            }
            Check(enumerated.Value()[0].Metadata.DisplayName == "Minimal V4" &&
                      enumerated.Value()[1].Metadata.DisplayName == "Minimal V6" &&
                      enumerated.Value()[3].Metadata.DisplayName == "Proc Sky",
                  "Enumerate metadata display names match source files");
        }
    }

    const auto folderFailEnum = repo.Enumerate(root / "does_not_exist_for_repo_enum");
    Check(!folderFailEnum.HasValue() && folderFailEnum.Error().Code == ErrorCode::FileReadFailed &&
              folderFailEnum.Error().Path == root / "does_not_exist_for_repo_enum",
          "repo.Enumerate missing folder returns Failure with folder Path");

    const std::filesystem::path allInvalidDir = root / "all_invalid";
    std::filesystem::create_directories(allInvalidDir);
    fs.WriteAtomic(allInvalidDir / "broken.bin", badMagic, false);
    const auto onlyInvalidEnum = repo.Enumerate(allInvalidDir);
    Check(onlyInvalidEnum.HasValue() && onlyInvalidEnum.Value().empty(),
          "repo.Enumerate folder with only invalid .bin files returns Success empty");

    Check(CountEntriesWithExtension(root, L".tmp") == 0, "zero .tmp files anywhere after all repository tests");
}

void TestFakeFileSystemRepository()
{
    FakeFileSystem fake;
    StrcCatalogRepository repo(fake);
    const std::filesystem::path p1 = std::filesystem::path("virtual") / "one.bin";
    const std::filesystem::path p2 = std::filesystem::path("virtual") / "two.bin";
    const std::filesystem::path badPath = std::filesystem::path("virtual") / "bad.bin";

    const Catalog cat1 = MakeSampleCatalog(CatalogOrigin::Procedural, "Fake One", 30000);
    const Catalog cat2 = MakeSampleCatalog(CatalogOrigin::Hyg, "Fake Two", 60000);
    const std::vector<std::byte> enc1 = StrcWriter::Encode(cat1).Value();
    const std::vector<std::byte> enc2 = StrcWriter::Encode(cat2).Value();
    fake.Files[p1] = enc1;
    fake.Files[p2] = enc2;
    fake.Files[badPath] = {std::byte{1}, std::byte{2}, std::byte{3}};

    const auto loaded = repo.Load(p1);
    Check(loaded.HasValue() && loaded.Value().Metadata() == cat1.Metadata(), "fake FS: Load decodes configured bytes");

    fake.ReadFails = true;
    const auto readErr = repo.Load(p1);
    Check(!readErr.HasValue() && readErr.Error().Code == ErrorCode::IoError &&
              readErr.Error().PlatformCode == std::optional<std::int64_t>(12345) &&
              readErr.Error().Path == p1,
          "fake FS: Load preserves FS ErrorCode/PlatformCode and supplies missing Path");
    fake.ReadFails = false;

    Check(repo.Save(p2, cat1, true).HasValue() && fake.WriteAtomicCalls == 1 && fake.LastOverwrite &&
              fake.LastWritePath == p2 && fake.LastWriteBytes == enc1,
          "fake FS: Save forwards encoded bytes and overwrite flag to WriteAtomic");

    fake.WriteFails = true;
    const auto writeErr = repo.Save(p1, cat1, false);
    Check(!writeErr.HasValue() && writeErr.Error().Code == ErrorCode::FileWriteFailed &&
              writeErr.Error().PlatformCode == std::optional<std::int64_t>(112),
          "fake FS: Save propagates WriteAtomic error code and platform code");
    const int writesBeforeInvalid = fake.WriteAtomicCalls;
    const auto invalidSave = repo.Save(p1, MakeSampleCatalog(CatalogOrigin::Hyg, std::string(80, 'n'), 1), false);
    Check(!invalidSave.HasValue() && invalidSave.Error().Code == ErrorCode::InvalidField &&
              fake.WriteAtomicCalls == writesBeforeInvalid,
          "fake FS: invalid catalog Save never calls WriteAtomic");
    fake.WriteFails = false;

    // Unsorted fake enumeration list -> repository sorts and skips bad candidates.
    fake.Files[p2] = enc2;
    fake.EnumeratePaths = {p2, badPath, p1};
    const auto enumerated = repo.Enumerate(std::filesystem::path("virtual"));
    Check(enumerated.HasValue() && enumerated.Value().size() == 2 &&
              enumerated.Value()[0].Path == p1 && enumerated.Value()[1].Path == p2 &&
              enumerated.Value()[0].Metadata.DisplayName == "Fake One" &&
              enumerated.Value()[1].Metadata.DisplayName == "Fake Two",
          "fake FS: Enumerate sorts entries by Path and skips codec-invalid candidates");

    fake.EnumerateFails = true;
    const auto enumErr = repo.Enumerate(std::filesystem::path("virtual"));
    Check(!enumErr.HasValue() && enumErr.Error().Code == ErrorCode::FileReadFailed,
          "fake FS: Enumerate propagates folder-level enumeration failure");
}

} // namespace

int main()
{
    const std::filesystem::path cwdBefore = std::filesystem::current_path();

    {
        TempWorkspace workspace;
        Check(workspace.ExistsInitially, "temporary workspace root created");
        const std::filesystem::path root = workspace.GetRoot();
        if (workspace.ExistsInitially)
        {
            TestFileSystemReal(root);
            TestRepositoryReal(root);
        }
        workspace.RemoveBestEffort();
        std::error_code ec;
        Check(!std::filesystem::exists(root, ec), "temporary workspace fully removed on disk");
    }

    TestFakeFileSystemRepository();

    Check(std::filesystem::current_path() == cwdBefore, "process current working directory unchanged");

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " StrcRepositoryTests checks failed\n";
        return 1;
    }

    std::cout << "StrcRepositoryTests: all " << Checks << " checks passed\n";
    return 0;
}
