#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generation/IGenerationExecutor.h"

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"

#include <cstdint>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <type_traits>
#include <thread>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

static_assert(!std::is_copy_constructible_v<GenerationJobQueue>);
static_assert(!std::is_copy_assignable_v<GenerationJobQueue>);
static_assert(!std::is_move_constructible_v<GenerationJobQueue>);
static_assert(!std::is_move_assignable_v<GenerationJobQueue>);

int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const char* label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        if (Failures <= 50)
        {
            std::cerr << "GenerationJobTests failure: " << label << '\n';
        }
    }
}

Catalog MakeValidCatalog(std::uint64_t tag, const char* name)
{
    StarRecord a{};
    a.Id = SourceRecordId{CatalogOrigin::Procedural, tag * 10ULL + 1ULL};
    a.Direction = Vector3{1.0F, 0.0F, 0.0F};
    a.TemperatureK = 6000.0F;
    a.ApparentMagnitude = 1.0F;
    a.Color = Color3{1.0F, 0.9F, 0.8F};

    StarRecord b{};
    b.Id = SourceRecordId{CatalogOrigin::Procedural, tag * 10ULL + 2ULL};
    b.Direction = Vector3{0.0F, 1.0F, 0.0F};
    b.TemperatureK = 7000.0F;
    b.ApparentMagnitude = 2.0F;
    b.Color = Color3{0.8F, 0.9F, 1.0F};

    CatalogMetadata meta{};
    meta.DisplayName = name;
    meta.Origin = CatalogOrigin::Procedural;
    meta.ReadOnly = false;
    meta.HeroCount = 0;
    meta.GenerationSeed = static_cast<int>(tag);
    return Catalog(CatalogId{}, meta, std::vector<StarRecord>{a, b}, std::optional<std::uint32_t>{1});
}

Catalog MakeInvalidCatalog()
{
    StarRecord badStar{};
    badStar.Id = SourceRecordId{CatalogOrigin::Procedural, 99999ULL};
    badStar.Direction = Vector3{1.0F, 0.0F, 0.0F};
    badStar.TemperatureK = 0.0F;
    badStar.ApparentMagnitude = 1.0F;
    CatalogMetadata meta{};
    meta.DisplayName = "Invalid";
    meta.Origin = CatalogOrigin::Procedural;
    meta.HeroCount = 0;
    return Catalog(CatalogId{}, meta, std::vector<StarRecord>{badStar});
}

GenerationRecipe MakeRecipe(int seed)
{
    GenerationRecipe recipe;
    recipe.Settings.Seed = seed;
    recipe.Settings.Count = 1000;
    recipe.Settings.HeroCount = 16;
    return recipe;
}

Error MakeCancelledTestError()
{
    return Error{ErrorCode::Cancelled, "Generation cancelled.", std::nullopt, std::string("generation")};
}

class FakeExecutor final : public IGenerationExecutor
{
public:
    struct Entry
    {
        GenerationJobId JobId;
        GenerationRecipe Recipe;
        GenerationCompletionCallback Callback;
    };

    Result<None> Start(
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        GenerationCompletionCallback completion) override
    {
        GenerationCompletionCallback syncCallback;
        Result<Catalog> syncOutcome = Result<Catalog>::Success(MakeValidCatalog(77, "SyncCatalog"));
        bool invokeSync = false;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (NextStartFailure.has_value())
            {
                const Error error = *NextStartFailure;
                NextStartFailure.reset();
                return Result<None>::Failure(error);
            }
            if (ShutDownFlag)
            {
                return Result<None>::Failure(Error{
                    ErrorCode::InvalidInput, "fake executor shut down", std::nullopt, std::string("shutdown")});
            }
            Entries_.push_back(Entry{jobId, recipe, std::move(completion)});
            ++StartCount_;
            if (SyncInvokeOnStart)
            {
                invokeSync = true;
                syncCallback = Entries_.back().Callback;
                if (SyncCatalog.has_value())
                {
                    syncOutcome = Result<Catalog>::Success(*SyncCatalog);
                }
            }
        }
        if (invokeSync && syncCallback)
        {
            syncCallback(GenerationCompletion{jobId, recipe, std::move(syncOutcome)});
        }
        return Result<None>::Success();
    }

    void Cancel(GenerationJobId jobId) noexcept override
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        CancelledIds_.push_back(jobId);
    }

    void Shutdown() noexcept override
    {
        GenerationCompletionCallback duringCallback;
        GenerationRecipe duringRecipe;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            ++ShutdownCount_;
            ShutDownFlag = true;
            if (InvokeDuringShutdown && !Entries_.empty())
            {
                duringCallback = Entries_.front().Callback;
                duringRecipe = Entries_.front().Recipe;
            }
            Entries_.clear();
        }
        if (duringCallback)
        {
            duringCallback(GenerationCompletion{
                0, duringRecipe, Result<Catalog>::Success(MakeValidCatalog(888, "DuringShutdown"))});
        }
    }

    GenerationCompletionCallback CallbackCopyForSlot(std::size_t slot) const
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        if (slot >= Entries_.size())
        {
            return GenerationCompletionCallback{};
        }
        return Entries_[slot].Callback;
    }

    void InvokeSlotWith(std::size_t slot, GenerationJobId payloadJobId, Result<Catalog> outcome) const
    {
        GenerationCompletionCallback cb;
        GenerationRecipe recipe;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (slot >= Entries_.size()) return;
            cb = Entries_[slot].Callback;
            recipe = Entries_[slot].Recipe;
        }
        if (cb)
        {
            cb(GenerationCompletion{payloadJobId, recipe, std::move(outcome)});
        }
    }

    std::size_t EntryCount() const { std::lock_guard<std::mutex> lock(Mutex_); return Entries_.size(); }
    std::size_t StartCount() const { std::lock_guard<std::mutex> lock(Mutex_); return StartCount_; }
    std::size_t CancelCount() const { std::lock_guard<std::mutex> lock(Mutex_); return CancelledIds_.size(); }
    std::size_t ShutdownCount() const { std::lock_guard<std::mutex> lock(Mutex_); return ShutdownCount_; }
    GenerationJobId FirstCancelledId() const { std::lock_guard<std::mutex> lock(Mutex_); return CancelledIds_.empty() ? 0 : CancelledIds_.front(); }

    std::optional<Error> NextStartFailure;
    bool SyncInvokeOnStart = false;
    std::optional<Catalog> SyncCatalog;
    bool InvokeDuringShutdown = false;

private:
    mutable std::mutex Mutex_;
    std::vector<Entry> Entries_;
    std::vector<GenerationJobId> CancelledIds_;
    std::size_t StartCount_ = 0;
    std::size_t ShutdownCount_ = 0;
    bool ShutDownFlag = false;
};
}

int main()
{
    const std::thread::id mainThread = std::this_thread::get_id();

    {
        FakeExecutor fake;
        CatalogPublisher publisher;
        publisher.Publish(MakeValidCatalog(900, "Baseline"));
        const auto baseline = publisher.Snapshot();

        GenerationJobQueue queue(fake, publisher);
        Check(queue.LatestRequestId() == 0 && queue.ActiveJobId() == 0 &&
                  queue.Status() == GenerationJobQueueStatus::Idle && !queue.IsShutdown(),
              "initial queue state clean");

        GenerationRecipe invalid = MakeRecipe(10);
        invalid.Settings.Count = 0;
        const auto badSubmit = queue.Submit(invalid);
        Check(!badSubmit.HasValue() && badSubmit.Error().Code == ErrorCode::InvalidSettings &&
                  badSubmit.Error().Field.has_value() && *badSubmit.Error().Field == "generation.count",
              "invalid recipe rejected synchronously with InvalidSettings");
        Check(queue.LatestRequestId() == 0 && fake.StartCount() == 0 &&
                  publisher.Snapshot() == baseline, "rejected invalid submit consumes no ID and touches nothing");

        const auto r1 = queue.Submit(MakeRecipe(11));
        Check(r1.HasValue() && r1.Value() == 1 && queue.LatestRequestId() == 1 &&
                  queue.ActiveJobId() == 1 && queue.Status() == GenerationJobQueueStatus::Running,
              "first accepted submission assigned nonzero ID 1 and Running");
        Check(publisher.Snapshot() == baseline, "no publication before owner Pump");

        const auto badSubmit2 = queue.Submit(invalid);
        Check(!badSubmit2.HasValue() && queue.LatestRequestId() == 1 && fake.StartCount() == 1,
              "second rejected submission leaves active ID and Start count unchanged");
        const auto r2 = queue.SubmitNewestRequest(MakeRecipe(12));
        Check(r2.HasValue() && r2.Value() == 2 && queue.ActiveJobId() == 2,
              "accepted submission after rejection gets consecutive ID 2 without gap");
        queue.Shutdown();
    }

    {
        FakeExecutor fake;
        fake.NextStartFailure = Error{ErrorCode::IoError, "simulated Start failure"};
        CatalogPublisher publisher;
        publisher.Publish(MakeValidCatalog(901, "Baseline2"));
        GenerationJobQueue queue(fake, publisher);

        const auto failed = queue.Submit(MakeRecipe(21));
        Check(!failed.HasValue() && failed.Error().Code == ErrorCode::IoError &&
                  failed.Error().Message == "simulated Start failure" &&
                  queue.LatestRequestId() == 0 && queue.ActiveJobId() == 0 &&
                  queue.Status() == GenerationJobQueueStatus::Idle && fake.EntryCount() == 0,
              "failed executor Start consumes no ID and leaves clean queue state");
        const auto okAfter = queue.Submit(MakeRecipe(22));
        Check(okAfter.HasValue() && okAfter.Value() == 1,
              "ID after failed executor Start is still 1 without gap");

        fake.NextStartFailure = Error{ErrorCode::IoError, "second simulated Start failure"};
        const auto failedSecond = queue.Submit(MakeRecipe(23));
        Check(!failedSecond.HasValue() && queue.LatestRequestId() == 1 &&
                  queue.ActiveJobId() == 1 && queue.Status() == GenerationJobQueueStatus::Running,
              "failed subsequent Start restores prior active job ID and Running status");
        queue.Shutdown();
    }

    {
        FakeExecutor fake;
        fake.SyncInvokeOnStart = true;
        fake.SyncCatalog = MakeValidCatalog(77, "SyncCatalog");
        CatalogPublisher publisher;
        GenerationJobQueue queue(fake, publisher);
        std::vector<std::thread::id> listenerThreads;
        queue.SetCompletionListener([&](GenerationJobId, Result<std::shared_ptr<const Catalog>> r) {
            listenerThreads.push_back(std::this_thread::get_id());
            Check(r.HasValue(), "sync callback listener got success result");
        });

        const auto id = queue.Submit(MakeRecipe(31));
        Check(id.HasValue() && id.Value() == 1, "sync-Start submit accepted ID 1");
        Check(queue.Pump().HasValue() && publisher.Snapshot() != nullptr &&
                  publisher.Snapshot()->Metadata().GenerationSeed == 77,
              "synchronous callback inside executor Start is captured and published on Pump");
        Check(listenerThreads.size() == 1 && listenerThreads[0] == mainThread,
              "sync callback listener invoked once on owner thread");
        queue.Shutdown();
    }

    {
        FakeExecutor fake;
        CatalogPublisher publisher;
        publisher.Publish(MakeValidCatalog(950, "Baseline3"));
        const auto baseline = publisher.Snapshot();
        GenerationJobQueue queue(fake, publisher);

        std::size_t listenerCalls = 0;
        std::vector<std::thread::id> listenerThreads;
        std::vector<std::uint64_t> publishedTags;
        queue.SetCompletionListener([&](GenerationJobId, Result<std::shared_ptr<const Catalog>> r) {
            ++listenerCalls;
            listenerThreads.push_back(std::this_thread::get_id());
            if (r.HasValue()) publishedTags.push_back(r.Value()->Metadata().GenerationSeed);
        });

        const auto id = queue.Submit(MakeRecipe(41)).Value();
        std::thread workerInvoker([&] {
            fake.InvokeSlotWith(0, id, Result<Catalog>::Success(MakeValidCatalog(42, "FromWorkerCallback")));
        });
        workerInvoker.join();

        Check(publisher.Snapshot() == baseline && listenerCalls == 0 &&
                  queue.ActiveJobId() == id && queue.Status() == GenerationJobQueueStatus::Running,
              "worker-thread callback only records; no publication or listener on worker thread");
        Check(queue.Pump().HasValue() && publisher.Snapshot() != baseline &&
                  publisher.Snapshot()->Metadata().GenerationSeed == 42 &&
                  listenerCalls == 1 && listenerThreads[0] == mainThread &&
                  queue.Status() == GenerationJobQueueStatus::Idle && queue.ActiveJobId() == 0,
              "owner Pump publishes and delivers listener on owner thread");

        queue.Shutdown();
    }

    {
        FakeExecutor fake;
        CatalogPublisher publisher;
        publisher.Publish(MakeValidCatalog(960, "Baseline4"));
        const auto baseline = publisher.Snapshot();
        GenerationJobQueue queue(fake, publisher);

        std::size_t listenerCalls = 0;
        std::uint64_t publishedSeed = 0;
        queue.SetCompletionListener([&](GenerationJobId, Result<std::shared_ptr<const Catalog>> r) {
            ++listenerCalls;
            if (r.HasValue()) publishedSeed = static_cast<std::uint64_t>(r.Value()->Metadata().GenerationSeed);
        });

        const auto id1 = queue.Submit(MakeRecipe(50)).Value();
        const auto id2 = queue.Submit(MakeRecipe(51)).Value();
        Check(id1 == 1 && id2 == 2 && queue.ActiveJobId() == id2, "newest submit supersedes current request");

        fake.InvokeSlotWith(0, id1, Result<Catalog>::Success(MakeValidCatalog(1001, "StaleOld")));
        fake.InvokeSlotWith(1, 9999, Result<Catalog>::Success(MakeValidCatalog(1002, "UnknownFuture")));
        fake.InvokeSlotWith(1, 0, Result<Catalog>::Success(MakeValidCatalog(1003, "UnknownZero")));
        Check(publisher.Snapshot() == baseline, "stale and unknown completions never publish");

        fake.InvokeSlotWith(1, id2, Result<Catalog>::Success(MakeValidCatalog(2001, "CurrentFirst")));
        fake.InvokeSlotWith(0, id1, Result<Catalog>::Success(MakeValidCatalog(2002, "LateStale")));
        fake.InvokeSlotWith(1, 8888, Result<Catalog>::Success(MakeValidCatalog(2003, "LateUnknown")));
        fake.InvokeSlotWith(1, id2, Result<Catalog>::Success(MakeValidCatalog(2004, "DuplicateSecond")));

        Check(queue.Pump().HasValue() && publisher.Snapshot()->Metadata().GenerationSeed == 2001 &&
                  listenerCalls == 1,
              "at most one current completion stored; stale/unknown/duplicate on receipt never displace first current");

        fake.InvokeSlotWith(1, id2, Result<Catalog>::Success(MakeValidCatalog(2005, "PostHandledDuplicate")));
        Check(queue.Drain().HasValue() && publisher.Snapshot()->Metadata().GenerationSeed == 2001 &&
                  listenerCalls == 1,
              "duplicate completion after handled current job dropped and Drain alias works");

        queue.Shutdown();
    }

    {
        FakeExecutor fake;
        CatalogPublisher publisher;
        publisher.Publish(MakeValidCatalog(970, "Baseline5"));
        const auto baseline = publisher.Snapshot();
        GenerationJobQueue queue(fake, publisher);

        std::size_t listenerCalls = 0;
        std::optional<Error> listenerError;
        queue.SetCompletionListener([&](GenerationJobId, Result<std::shared_ptr<const Catalog>> r) {
            ++listenerCalls;
            if (r.HasError()) listenerError = r.Error();
        });

        const auto id = queue.Submit(MakeRecipe(61)).Value();
        Check(queue.CancelCurrent().HasValue() && queue.ActiveJobId() == 0 &&
                  queue.Status() == GenerationJobQueueStatus::Cancelled &&
                  fake.CancelCount() == 1 && fake.FirstCancelledId() == id,
              "CancelCurrent cancels exact active ID and updates state");
        fake.InvokeSlotWith(0, id, Result<Catalog>::Success(MakeValidCatalog(3001, "LateAfterCancel")));
        Check(queue.Pump().HasValue() && publisher.Snapshot() == baseline && listenerCalls == 0,
              "late completion after CancelCurrent dropped without publishing or listener");

        Check(queue.CancelCurrent().HasValue() && fake.CancelCount() == 1,
              "repeated CancelCurrent idempotent quiet success");

        const auto nextId = queue.Submit(MakeRecipe(62)).Value();
        Check(nextId == id + 1, "IDs never reused after cancellation");
        fake.InvokeSlotWith(1, nextId, Result<Catalog>::Failure(MakeCancelledTestError()));
        Check(queue.Pump().HasValue(), "worker Cancelled outcome Pump returns quiet Success");
        Check(queue.ActiveJobId() == 0 && queue.Status() == GenerationJobQueueStatus::Cancelled &&
                  publisher.Snapshot() == baseline && listenerCalls == 1 &&
                  listenerError.has_value() && listenerError->Code == ErrorCode::Cancelled,
              "worker Cancelled outcome not published and delivers Cancelled to listener once on owner thread");

        const auto failId = queue.Submit(MakeRecipe(63)).Value();
        Check(failId == nextId + 1, "ID increments monotonically");
        fake.InvokeSlotWith(2, failId, Result<Catalog>::Failure(Error{
            ErrorCode::GenerationFailed, "injected worker failure", std::nullopt, std::string("generation.seed")}));
        const auto failPump = queue.Pump();
        Check(failPump.HasError() && failPump.Error().Code == ErrorCode::GenerationFailed &&
                  failPump.Error().Message == "injected worker failure" &&
                  failPump.Error().Field.has_value() && *failPump.Error().Field == "generation.seed" &&
                  publisher.Snapshot() == baseline && queue.Status() == GenerationJobQueueStatus::Failed &&
                  listenerCalls == 2 && listenerError.has_value() &&
                  listenerError->Message == "injected worker failure",
              "newest failure returns actionable error and preserves prior publisher snapshot");

        const auto invalidGenId = queue.Submit(MakeRecipe(64)).Value();
        fake.InvokeSlotWith(3, invalidGenId, Result<Catalog>::Success(MakeInvalidCatalog()));
        const auto invalidPublish = queue.Pump();
        Check(invalidPublish.HasError() && invalidPublish.Error().Code == ErrorCode::ValidationFailed &&
                  publisher.Snapshot() == baseline,
              "invalid catalog outcome fails CatalogPublisher validation on Pump and preserves prior snapshot");

        queue.Shutdown();
    }

    {
        FakeExecutor fake;
        fake.InvokeDuringShutdown = true;
        CatalogPublisher publisher;
        publisher.Publish(MakeValidCatalog(980, "Baseline6"));
        const auto baseline = publisher.Snapshot();

        GenerationCompletionCallback savedCallback;
        {
            GenerationJobQueue queue(fake, publisher);
            Check(queue.Submit(MakeRecipe(71)).HasValue(), "submit before shutdown accepted");
            savedCallback = fake.CallbackCopyForSlot(0);
            queue.Shutdown();
            queue.Shutdown();
            Check(queue.IsShutdown() && queue.Status() == GenerationJobQueueStatus::ShutDown &&
                      queue.ActiveJobId() == 0 && fake.ShutdownCount() == 1 && fake.EntryCount() == 0,
                  "Shutdown idempotent, calls executor Shutdown once and drops stored completions");

            const auto postSubmit = queue.Submit(MakeRecipe(72));
            Check(!postSubmit.HasValue() && postSubmit.Error().Code == ErrorCode::InvalidInput &&
                      postSubmit.Error().Field.has_value() && *postSubmit.Error().Field == "shutdown" &&
                      fake.StartCount() == 1,
                  "Submit after Shutdown rejected without calling executor Start");
            Check(queue.CancelCurrent().HasValue() && queue.Pump().HasValue() &&
                      publisher.Snapshot() == baseline,
                  "post-shutdown CancelCurrent/Pump quiet and publisher preserved");
        }
        Check(fake.ShutdownCount() == 1, "destructor after explicit Shutdown does not re-shutdown executor");
        if (savedCallback)
        {
            savedCallback(GenerationCompletion{1, MakeRecipe(71), Result<Catalog>::Success(MakeValidCatalog(77, "AfterDtor"))});
        }
        Check(publisher.Snapshot() == baseline, "saved callback invoked after shutdown is dropped safely");

        FakeExecutor fake2;
        CatalogPublisher publisher2;
        publisher2.Publish(MakeValidCatalog(981, "Baseline7"));
        {
            GenerationJobQueue queue2(fake2, publisher2);
            queue2.Submit(MakeRecipe(80));
        }
        Check(fake2.ShutdownCount() == 1, "queue destructor calls Shutdown and joins via executor contract");
    }

    if (Failures != 0)
    {
        std::cerr << "GenerationJobTests FAILED checks=" << Checks << " failures=" << Failures << '\n';
        return 1;
    }
    std::cout << "GenerationJobTests passed: checks=" << Checks << '\n';
    return 0;
}
