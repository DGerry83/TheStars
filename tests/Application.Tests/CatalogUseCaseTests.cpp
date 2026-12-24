#include "Application/Catalog/CatalogBrowser.h"
#include "Application/Catalog/CatalogIdentityFactory.h"
#include "Application/Catalog/CatalogLoader.h"
#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Catalog/CatalogSaver.h"
#include "Application/Catalog/ICatalogRepository.h"

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/StarRecord.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

static_assert(std::is_same_v<
              decltype(std::declval<const CatalogPublisher>().Snapshot()),
              std::shared_ptr<const Catalog>>);
static_assert(std::is_const_v<std::remove_reference_t<
                              decltype(*std::declval<const std::shared_ptr<const Catalog>&>())>>);
static_assert(!std::is_copy_constructible_v<CatalogPublisher>);
static_assert(!std::is_copy_assignable_v<CatalogPublisher>);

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

StarRecord MakeValidStar(std::uint64_t id, float temperatureOffset = 0.0F)
{
    StarRecord star;
    star.Id = SourceRecordId{CatalogOrigin::Procedural, id};
    star.DistancePc = 10.0F + temperatureOffset;
    star.SpectralType = SpectralType::G;
    star.Flags = StarFlags::None;
    star.Direction = Vector3{0.0F, 1.0F, 0.0F};
    star.ApparentMagnitude = 4.5F;
    star.Color = Color3{1.0F, 0.95F, 0.9F};
    star.TemperatureK = 5800.0F + temperatureOffset;
    return star;
}

Catalog MakeValidCatalog(int seed, std::size_t starCount, CatalogId id = {})
{
    CatalogMetadata metadata;
    metadata.DisplayName = "Catalog " + std::to_string(seed);
    metadata.Origin = CatalogOrigin::Procedural;
    metadata.GenerationSeed = seed;
    metadata.Rotation = EulerDegrees{1.0F, 2.0F, 3.0F};
    std::vector<StarRecord> stars;
    for (std::size_t i = 0; i < starCount; ++i)
    {
        stars.push_back(MakeValidStar(static_cast<std::uint64_t>(seed * 1000 + static_cast<int>(i) + 1)));
    }
    return Catalog{id, std::move(metadata), std::move(stars), 1};
}

Catalog MakeInvalidCatalog(int seed)
{
    Catalog catalog = MakeValidCatalog(seed, 2);
    std::vector<StarRecord> stars = catalog.Stars();
    stars[0].TemperatureK = -100.0F;
    stars[1].Direction = Vector3{0.0F, 0.0F, 0.5F};
    return Catalog{catalog.Id(), catalog.Metadata(), std::move(stars), catalog.RecipeVersion()};
}

struct SaveRecord
{
    std::filesystem::path Path;
    Catalog Value;
    bool Overwrite = false;
};

class FakeCatalogRepository final : public ICatalogRepository
{
public:
    Result<Catalog> Load(const std::filesystem::path& path) const override
    {
        LoadPaths.push_back(path);
        const std::string key = path.generic_string();
        auto errIt = LoadErrors.find(key);
        if (errIt != LoadErrors.end())
        {
            return Result<Catalog>::Failure(errIt->second);
        }
        auto it = Stored.find(key);
        if (it == Stored.end())
        {
            return Result<Catalog>::Failure(Error{ErrorCode::FileReadFailed, "Missing fake catalog", path});
        }
        return Result<Catalog>::Success(it->second);
    }

    Result<None> Save(
        const std::filesystem::path& path,
        const Catalog& catalog,
        bool overwrite) const override
    {
        SaveCalls.push_back(SaveRecord{path, catalog, overwrite});
        const std::string key = path.generic_string();
        auto errIt = SaveErrors.find(key);
        if (errIt != SaveErrors.end())
        {
            return Result<None>::Failure(errIt->second);
        }
        if (!overwrite && Stored.find(key) != Stored.end())
        {
            return Result<None>::Failure(
                Error{ErrorCode::FileWriteFailed, "Target exists in fake repository", path, "overwrite"});
        }
        Stored[key] = catalog;
        return Result<None>::Success();
    }

    Result<CatalogMetadata> ReadMetadata(const std::filesystem::path& path) const override
    {
        auto loaded = Load(path);
        if (!loaded.HasValue())
        {
            return Result<CatalogMetadata>::Failure(loaded.Error());
        }
        return Result<CatalogMetadata>::Success(loaded.Value().Metadata());
    }

    Result<std::vector<CatalogMetadataEntry>> Enumerate(
        const std::filesystem::path& folder) const override
    {
        EnumerateFolders.push_back(folder);
        const std::string key = folder.generic_string();
        auto errIt = EnumerateErrors.find(key);
        if (errIt != EnumerateErrors.end())
        {
            return Result<std::vector<CatalogMetadataEntry>>::Failure(errIt->second);
        }
        auto it = EntriesByFolder.find(key);
        if (it == EntriesByFolder.end())
        {
            return Result<std::vector<CatalogMetadataEntry>>::Success({});
        }
        return Result<std::vector<CatalogMetadataEntry>>::Success(it->second);
    }

    void Put(const std::filesystem::path& path, const Catalog& catalog)
    {
        Stored[path.generic_string()] = catalog;
    }

    mutable std::vector<std::filesystem::path> LoadPaths;
    mutable std::vector<SaveRecord> SaveCalls;
    mutable std::vector<std::filesystem::path> EnumerateFolders;

    mutable std::map<std::string, Catalog> Stored;
    std::map<std::string, Error> LoadErrors;
    std::map<std::string, Error> SaveErrors;
    std::map<std::string, std::vector<CatalogMetadataEntry>> EntriesByFolder;
    std::map<std::string, Error> EnumerateErrors;
};

bool IsNonzeroId(const CatalogId& id)
{
    return id.High != 0 && id.Low != 0;
}
} // namespace

int main()
{
    {
        CatalogIdentityFactory defaultFactory;
        CatalogIdentityFactory seededFactory{42};
        CatalogId previousDefault{};
        CatalogId previousSeeded{};
        for (int i = 0; i < 256; ++i)
        {
            const CatalogId a = defaultFactory.CreateId();
            const CatalogId b = seededFactory.CreateId();
            Check(IsNonzeroId(a), "Default factory returns both-nonzero High/Low");
            Check(IsNonzeroId(b), "Seeded factory returns both-nonzero High/Low");
            if (i > 0)
            {
                Check(!(a == previousDefault) && !(b == previousSeeded), "Factory IDs do not repeat across calls");
            }
            previousDefault = a;
            previousSeeded = b;
        }
        CatalogIdentityFactory independentA{55};
        CatalogIdentityFactory independentB{55};
        (void)independentA.CreateId();
        (void)independentA.CreateId();
        Check(independentB.CreateId() == CatalogIdentityFactory{55}.CreateId(),
              "Advancing one factory instance does not mutate another instance state");
        CatalogIdentityFactory repeatSeedA{99};
        CatalogIdentityFactory repeatSeedB{99};
        Check(repeatSeedA.CreateId() == repeatSeedB.CreateId(), "Same seed yields same factory sequence");
    }

    {
        CatalogPublisher publisher;
        Check(publisher.Snapshot() == nullptr, "Publisher initial Snapshot is nullptr (Empty state)");

        const Catalog first = MakeValidCatalog(1, 5);
        auto publishedFirst = publisher.Publish(first);
        Check(publishedFirst.HasValue(), "Publish valid catalog succeeds");
        Check(publishedFirst.Value() != nullptr, "Publish returns non-null snapshot");
        Check(publisher.Snapshot() == publishedFirst.Value(), "Snapshot returns published shared_ptr instance");
        Check(publishedFirst.Value()->Stars() == first.Stars() && publishedFirst.Value()->Metadata() == first.Metadata(),
              "Publish preserves catalog records and metadata");
        Check(IsNonzeroId(publishedFirst.Value()->Id()), "Publish assigns nonzero ID to unassigned catalog");
        Check(first.Id().High == 0 && first.Id().Low == 0, "Publish does not mutate input catalog ID");
        Check(publishedFirst.Value()->RecipeVersion() == std::optional<std::uint32_t>{1},
              "Publish preserves RecipeVersion");

        const Catalog preIdentified = MakeValidCatalog(2, 3, CatalogId{123456789ULL, 987654321ULL});
        auto publishedPre = publisher.Publish(preIdentified);
        Check(publishedPre.HasValue(), "Publish pre-identified catalog succeeds");
        Check(publishedPre.Value()->Id() == CatalogId{123456789ULL, 987654321ULL},
              "Publish preserves existing nonzero CatalogId");

        const Catalog emptyCatalog{CatalogId{}, CatalogMetadata{}, std::vector<StarRecord>{}, std::nullopt};
        Check(CatalogValidator::Validate(emptyCatalog).IsValid(), "Fixture empty catalog is valid");
        auto publishedEmpty = publisher.Publish(emptyCatalog);
        Check(publishedEmpty.HasValue(), "Publish empty catalog succeeds");
        Check(publishedEmpty.Value()->IsEmpty() && publishedEmpty.Value()->Size() == 0,
              "Published empty catalog has zero stars");
        Check(IsNonzeroId(publishedEmpty.Value()->Id()), "Empty catalog receives nonzero ID");
        Check(publishedEmpty.Value() != publishedPre.Value(), "Repeated publication replaces active snapshot pointer");
        Check(publishedPre.Value()->Size() == 3, "Previously held immutable snapshot remains unchanged");
    }

    {
        CatalogPublisher publisher;
        auto initial = publisher.Publish(MakeValidCatalog(10, 4));
        Check(initial.HasValue(), "Initial publish for validation failure test succeeds");

        const Catalog invalid = MakeInvalidCatalog(11);
        const Catalog invalidBefore = invalid;
        auto failedPublish = publisher.Publish(invalid);
        Check(failedPublish.HasValue() == false && failedPublish.HasError(), "Publish invalid catalog returns failure");
        Check(failedPublish.Error().Code == ErrorCode::ValidationFailed, "Publish validation failure code is ValidationFailed");
        Check(failedPublish.Error().Field.has_value(), "Publish validation failure preserves field");
        Check(invalid == invalidBefore, "Failed Publish leaves input catalog unmodified");
        Check(publisher.Snapshot() == initial.Value(), "Failed Publish preserves previous active snapshot pointer");

        const Catalog invalidMeta = [] {
            CatalogMetadata meta = MakeValidCatalog(12, 1).Metadata();
            meta.Rotation.X = 720.0F;
            meta.HeroCount = 5;
            return Catalog{CatalogId{}, meta, {MakeValidStar(1)}, std::nullopt};
        }();
        auto failedMeta = publisher.Publish(invalidMeta);
        Check(!failedMeta.HasValue() && failedMeta.Error().Code == ErrorCode::ValidationFailed,
              "Metadata validation failure returns ValidationFailed");
        Check(publisher.Snapshot() == initial.Value(), "Metadata validation failure preserves previous snapshot");
    }

    {
        const std::filesystem::path dir = std::filesystem::path("memory") / "catalogs";
        const std::filesystem::path pathA = dir / "alpha.bin";
        const std::filesystem::path pathB = dir / "beta.bin";
        FakeCatalogRepository repository;
        CatalogPublisher publisher;
        CatalogLoader loader(repository, publisher);
        CatalogSaver saver(repository);
        CatalogBrowser browser(repository);

        const Catalog catalogA = MakeValidCatalog(20, 6);
        repository.Put(pathA, catalogA);
        auto loadedA = loader.Load(pathA);
        Check(loadedA.HasValue(), "CatalogLoader.Load valid path succeeds");
        Check(publisher.Snapshot() == loadedA.Value(), "CatalogLoader publishes loaded snapshot as active");
        Check(IsNonzeroId(loadedA.Value()->Id()), "CatalogLoader assigns ID when repository catalog has none");
        Check(loadedA.Value()->Stars() == catalogA.Stars() && loadedA.Value()->Metadata() == catalogA.Metadata(),
              "CatalogLoader snapshot content matches repository catalog");
        Check(repository.LoadPaths.size() == 1 && repository.LoadPaths[0] == pathA, "Loader delegates read to repository");

        const Catalog preIdentified = MakeValidCatalog(21, 2, CatalogId{777ULL, 888ULL});
        const std::filesystem::path pathPre = dir / "pre.bin";
        repository.Put(pathPre, preIdentified);
        auto loadedPre = loader.Load(pathPre);
        Check(loadedPre.HasValue() && loadedPre.Value()->Id() == CatalogId{777ULL, 888ULL},
              "CatalogLoader preserves pre-assigned nonzero repository ID");

        const Catalog emptyLoaded{CatalogId{}, CatalogMetadata{}, std::vector<StarRecord>{}, std::nullopt};
        const std::filesystem::path pathEmpty = dir / "empty.bin";
        repository.Put(pathEmpty, emptyLoaded);
        auto loadedEmpty = loader.Load(pathEmpty);
        Check(loadedEmpty.HasValue() && loadedEmpty.Value()->IsEmpty() && IsNonzeroId(loadedEmpty.Value()->Id()),
              "CatalogLoader loads empty catalog and assigns nonzero ID");

        const Catalog beforeFailures = *publisher.Snapshot();
        const std::shared_ptr<const Catalog> snapshotBeforeFailures = publisher.Snapshot();

        const std::filesystem::path missingPath = dir / "missing.bin";
        const Error readError{ErrorCode::FileReadFailed, "Access denied or missing", missingPath, std::nullopt, std::nullopt, 32};
        repository.LoadErrors[missingPath.generic_string()] = readError;
        auto failedRepoLoad = loader.Load(missingPath);
        Check(!failedRepoLoad.HasValue() && failedRepoLoad.Error() == readError,
              "CatalogLoader propagates repository error unchanged");
        Check(publisher.Snapshot() == snapshotBeforeFailures, "Repository load failure preserves active snapshot");

        const std::filesystem::path invalidPath = dir / "invalid.bin";
        repository.Put(invalidPath, MakeInvalidCatalog(22));
        auto failedInvalidLoad = loader.Load(invalidPath);
        Check(!failedInvalidLoad.HasValue() && failedInvalidLoad.HasError(), "CatalogLoader rejects invalid catalog from repository");
        Check(failedInvalidLoad.Error().Code == ErrorCode::ValidationFailed, "Loader validation failure code is ValidationFailed");
        Check(failedInvalidLoad.Error().Path.has_value() && failedInvalidLoad.Error().Path.value() == invalidPath,
              "Loader validation failure carries requested path");
        Check(failedInvalidLoad.Error().Field.has_value() && failedInvalidLoad.Error().Field.value() == "stars[0].temperatureK",
              "Loader validation failure reports first invalid field");
        Check(publisher.Snapshot() == snapshotBeforeFailures && *publisher.Snapshot() == beforeFailures,
              "Loader validation failure leaves previous snapshot value and pointer unchanged");

        auto savedA = saver.Save(pathB, catalogA, false);
        Check(savedA.HasValue(), "CatalogSaver first save with overwrite=false succeeds");
        Check(repository.SaveCalls.size() == 1 && repository.SaveCalls.back().Overwrite == false &&
                  repository.SaveCalls.back().Path == pathB,
              "CatalogSaver forwards path and overwrite=false verbatim");
        auto savedDuplicate = saver.Save(pathB, MakeValidCatalog(99, 1), false);
        Check(!savedDuplicate.HasValue() && savedDuplicate.Error().Code == ErrorCode::FileWriteFailed &&
                  savedDuplicate.Error().Field == std::optional<std::string>{"overwrite"},
              "CatalogSaver overwrite=false failure propagates from repository");
        auto savedOverwrite = saver.Save(pathB, MakeValidCatalog(23, 3), true);
        Check(savedOverwrite.HasValue(), "CatalogSaver overwrite=true replaces existing entry");
        Check(repository.SaveCalls.size() == 3 && repository.SaveCalls.back().Overwrite == true,
              "CatalogSaver forwards overwrite=true verbatim");
        auto loadedSaved = loader.Load(pathB);
        Check(loadedSaved.HasValue() && loadedSaved.Value()->Metadata().GenerationSeed == 23,
              "Saved catalog is loadable through repository");

        const std::filesystem::path roPath = dir / "readonly.bin";
        const Error writeError{ErrorCode::FileWriteFailed, "Read-only target", roPath};
        repository.SaveErrors[roPath.generic_string()] = writeError;
        auto failedSave = saver.Save(roPath, catalogA, true);
        Check(!failedSave.HasValue() && failedSave.Error() == writeError,
              "CatalogSaver propagates repository save error unchanged");
        Check(publisher.Snapshot() == loadedSaved.Value(), "Save operations never mutate active snapshot");

        const std::filesystem::path browseDir = std::filesystem::path("memory") / "browse";
        const std::vector<CatalogMetadataEntry> unsorted = {
            CatalogMetadataEntry{browseDir / "zeta.bin", catalogA.Metadata()},
            CatalogMetadataEntry{browseDir / "alpha.bin", preIdentified.Metadata()},
            CatalogMetadataEntry{browseDir / "mid.bin", emptyLoaded.Metadata()},
        };
        repository.EntriesByFolder[browseDir.generic_string()] = unsorted;
        auto listed = browser.List(browseDir);
        Check(listed.HasValue() && listed.Value().size() == 3, "CatalogBrowser.List returns entries from repository");
        Check(listed.Value()[0].Path == browseDir / "alpha.bin" &&
                  listed.Value()[1].Path == browseDir / "mid.bin" &&
                  listed.Value()[2].Path == browseDir / "zeta.bin",
              "CatalogBrowser sorts unsorted repository entries by path");
        Check(listed.Value()[0].Metadata == preIdentified.Metadata() && listed.Value()[1].Metadata == emptyLoaded.Metadata(),
              "CatalogBrowser keeps metadata associated with its path after sorting");
        Check(repository.EnumerateFolders.size() == 1 && repository.EnumerateFolders[0] == browseDir,
              "CatalogBrowser delegates folder enumeration to repository");

        const std::filesystem::path emptyFolder = std::filesystem::path("memory") / "empty-folder";
        auto emptyList = browser.List(emptyFolder);
        Check(emptyList.HasValue() && emptyList.Value().empty(), "CatalogBrowser empty folder returns success empty list");

        const std::filesystem::path badFolder = std::filesystem::path("memory") / "missing-folder";
        const Error enumError{ErrorCode::FileReadFailed, "Folder missing", badFolder, std::nullopt, std::nullopt, 3};
        repository.EnumerateErrors[badFolder.generic_string()] = enumError;
        auto failedList = browser.List(badFolder);
        Check(!failedList.HasValue() && failedList.Error() == enumError,
              "CatalogBrowser propagates repository enumeration error unchanged");
        Check(publisher.Snapshot() == loadedSaved.Value(), "Browse and Save never change active catalog snapshot");
    }

    {
        CatalogPublisher publisher;
        const Catalog base = MakeValidCatalog(50, 50);
        auto initial = publisher.Publish(base);
        Check(initial.HasValue(), "Concurrency initial publish succeeds");

        std::atomic<bool> stop{false};
        std::atomic<int> readCount{0};
        std::vector<std::thread> readers;
        for (int r = 0; r < 4; ++r)
        {
            readers.emplace_back([&publisher, &stop, &readCount] {
                while (!stop.load(std::memory_order_relaxed))
                {
                    const std::shared_ptr<const Catalog> snap = publisher.Snapshot();
                    if (snap != nullptr && snap->Size() == static_cast<std::size_t>(snap->Metadata().GenerationSeed))
                    {
                        readCount.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            });
        }

        bool writersOk = true;
        for (int seed = 1; seed <= 200; ++seed)
        {
            auto result = publisher.Publish(MakeValidCatalog(seed, static_cast<std::size_t>(seed)));
            if (!result.HasValue())
            {
                writersOk = false;
            }
        }
        stop.store(true, std::memory_order_relaxed);
        for (std::thread& t : readers)
        {
            t.join();
        }
        Check(writersOk, "All repeated concurrent-safe publications succeed");
        Check(readCount.load(std::memory_order_relaxed) > 0, "Concurrent readers observed internally consistent snapshots");
        Check(publisher.Snapshot() != nullptr && publisher.Snapshot()->Metadata().GenerationSeed == 200,
              "Final snapshot after concurrent publication is latest valid snapshot");
    }

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " CatalogUseCaseTests checks failed\n";
        return 1;
    }

    std::cout << "CatalogUseCaseTests: all " << Checks << " checks passed\n";
    return 0;
}
