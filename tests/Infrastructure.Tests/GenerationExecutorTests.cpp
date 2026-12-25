#include "Infrastructure/Generation/StandardGenerationExecutor.h"

#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Generation/GenerationJobQueue.h"

#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

static_assert(!std::is_copy_constructible_v<StandardGenerationExecutor>);
static_assert(!std::is_move_constructible_v<StandardGenerationExecutor>);
static_assert(!std::is_copy_constructible_v<GenerationJobQueue>);
static_assert(!std::is_move_constructible_v<GenerationJobQueue>);

constexpr auto kTimeout = std::chrono::milliseconds(5000);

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
            std::cerr << "GenerationExecutorTests failure: " << label << '\n';
        }
    }
}

Catalog MakeTagCatalog(int tag)
{
    StarRecord a{};
    a.Id = SourceRecordId{CatalogOrigin::Procedural, static_cast<std::uint64_t>(tag) * 10ULL + 1ULL};
    a.Direction = Vector3{1.0F, 0.0F, 0.0F};
    a.TemperatureK = 6100.0F;
    a.ApparentMagnitude = 1.5F;
    a.Color = Color3{0.9F, 0.95F, 1.0F};

    CatalogMetadata meta{};
    meta.DisplayName = "Tag-" + std::to_string(tag);
    meta.Origin = CatalogOrigin::Procedural;
    meta.GenerationSeed = tag;
    meta.HeroCount = 0;
    return Catalog(CatalogId{}, meta, std::vector<StarRecord>{a});
}

GenerationRecipe RecipeWithSeed(int seed)
{
    GenerationRecipe recipe;
    recipe.Settings.Seed = seed;
    recipe.Settings.Count = 1000;
    recipe.Settings.HeroCount = 16;
    return recipe;
}

Error CancelledError()
{
    return Error{ErrorCode::Cancelled, "Generation cancelled.", std::nullopt, std::string("generation")};
}

struct CompletionTracker
{
    std::mutex Mutex;
    std::condition_variable Cv;
    std::map<GenerationJobId, int> Counts;
    std::map<GenerationJobId, std::thread::id> Threads;
    std::map<GenerationJobId, Result<Catalog>> Outcomes;
    int Total = 0;

    void Record(GenerationCompletion completion)
    {
        {
            std::lock_guard<std::mutex> lock(Mutex);
            ++Counts[completion.JobId];
            Threads[completion.JobId] = std::this_thread::get_id();
            Outcomes.insert_or_assign(completion.JobId, std::move(completion.Outcome));
            ++Total;
        }
        Cv.notify_all();
    }

    bool WaitTotalAtLeast(int target)
    {
        std::unique_lock<std::mutex> lock(Mutex);
        return Cv.wait_for(lock, kTimeout, [&] { return Total >= target; });
    }

    int CountFor(GenerationJobId id)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto it = Counts.find(id);
        return it == Counts.end() ? 0 : it->second;
    }

    int TotalCount()
    {
        std::lock_guard<std::mutex> lock(Mutex);
        return Total;
    }
};

struct StartGate
{
    std::mutex Mutex;
    std::condition_variable Cv;
    int Started = 0;

    void NotifyStarted()
    {
        {
            std::lock_guard<std::mutex> lock(Mutex);
            ++Started;
        }
        Cv.notify_all();
    }

    bool WaitStarted(int target)
    {
        std::unique_lock<std::mutex> lock(Mutex);
        return Cv.wait_for(lock, kTimeout, [&] { return Started >= target; });
    }
};

struct AtomicBoolReleaseOnExit
{
    std::atomic<bool>* Flag;
    ~AtomicBoolReleaseOnExit()
    {
        Flag->store(true, std::memory_order_release);
        Flag->notify_all();
    }
};

void WaitCancelFlagTrue(const std::atomic<bool>& flag) noexcept
{
    while (!flag.load(std::memory_order_acquire))
    {
        flag.wait(false, std::memory_order_acquire);
    }
}

bool PumpUntilInactive(GenerationJobQueue& queue)
{
    const auto deadline = std::chrono::steady_clock::now() + kTimeout;
    while (std::chrono::steady_clock::now() < deadline)
    {
        const Result<None> pumpResult = queue.Pump();
        if (queue.Status() == GenerationJobQueueStatus::Failed ||
            queue.Status() == GenerationJobQueueStatus::Cancelled)
        {
            return true;
        }
        if (!pumpResult.HasValue() || queue.ActiveJobId() == 0)
        {
            return true;
        }
        std::this_thread::yield();
    }
    queue.Pump();
    return queue.ActiveJobId() == 0;
}
}

int main()
{
    const std::thread::id mainThread = std::this_thread::get_id();

    {
        std::thread::id workThread;
        std::atomic<bool> ran{false};
        CompletionTracker tracker;
        {
            StandardGenerationExecutor executor([&](const GenerationRecipe&, const std::atomic<bool>&) -> Result<Catalog> {
                workThread = std::this_thread::get_id();
                ran.store(true);
                return Result<Catalog>::Success(MakeTagCatalog(1));
            });

            const auto start = executor.Start(1, RecipeWithSeed(1), [&](GenerationCompletion c) {
                tracker.Record(std::move(c));
            });
            Check(start.HasValue(), "executor Start accepted on idle");
            Check(tracker.WaitTotalAtLeast(1), "off-thread completion arrived before 5s timeout");
            executor.Shutdown();
            executor.Shutdown();
        }
        Check(ran.load() && workThread != mainThread, "work executed off caller thread");
        Check(tracker.TotalCount() == 1 && tracker.Threads.at(1) == workThread && tracker.Threads.at(1) != mainThread,
              "completion ran once on worker thread");
        Check(tracker.Outcomes.at(1).HasValue(), "executor completion carries Success Result");

        StandardGenerationExecutor postShut([&](const GenerationRecipe&, const std::atomic<bool>&) {
            return Result<Catalog>::Success(MakeTagCatalog(2));
        });
        postShut.Shutdown();
        const auto after = postShut.Start(2, RecipeWithSeed(2), [](GenerationCompletion) {});
        Check(!after.HasValue() && after.Error().Field.has_value() && *after.Error().Field == "shutdown",
              "Start after Shutdown rejected with shutdown field");
    }

    {
        StartGate gate;
        std::map<int, std::atomic<int>> workRuns;
        for (int s : {1101, 1102, 1103, 1104})
        {
            workRuns[s] = 0;
        }
        std::atomic<bool> releaseJob1{false};
        CompletionTracker tracker;
        const std::atomic<bool>* job1Flag = nullptr;

        {
            AtomicBoolReleaseOnExit releaseOnExit{&releaseJob1};
            StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>& flag) -> Result<Catalog> {
                const int seed = recipe.Settings.Seed;
                workRuns[seed].fetch_add(1);
                if (seed == 1101)
                {
                    job1Flag = &flag;
                    gate.NotifyStarted();
                    while (!releaseJob1.load(std::memory_order_acquire))
                    {
                        releaseJob1.wait(false, std::memory_order_acquire);
                    }
                    if (flag.load(std::memory_order_acquire))
                    {
                        return Result<Catalog>::Failure(CancelledError());
                    }
                    return Result<Catalog>::Success(MakeTagCatalog(seed));
                }
                return Result<Catalog>::Success(MakeTagCatalog(seed));
            });

            Check(executor.Start(101, RecipeWithSeed(1101), [&](GenerationCompletion c) {
                tracker.Record(std::move(c));
            }).HasValue(), "running job 101 started");
            Check(gate.WaitStarted(1) && job1Flag != nullptr, "job 101 work entered before timeout");

            const auto dupRunning = executor.Start(101, RecipeWithSeed(1101), [](GenerationCompletion) {});
            const auto zero = executor.Start(0, RecipeWithSeed(1104), [](GenerationCompletion) {});
            const auto emptyCb = executor.Start(109, RecipeWithSeed(1104), GenerationCompletionCallback{});
            Check(!dupRunning.HasValue() && dupRunning.Error().Field.has_value() && *dupRunning.Error().Field == "jobId",
                  "duplicate running jobId Start rejected");
            Check(!zero.HasValue() && zero.Error().Field.has_value() && *zero.Error().Field == "jobId",
                  "zero jobId Start rejected");
            Check(!emptyCb.HasValue() && emptyCb.Error().Field.has_value() && *emptyCb.Error().Field == "completion",
                  "empty completion callback Start rejected");
            Check(job1Flag->load(std::memory_order_acquire) == false && tracker.TotalCount() == 0,
                  "rejected Starts while job 101 running left its cancel flag false and completion count zero");

            Check(executor.Start(102, RecipeWithSeed(1102), [&](GenerationCompletion c) {
                tracker.Record(std::move(c));
            }).HasValue(), "pending job 102 accepted");
            Check(job1Flag->load(std::memory_order_acquire) &&
                      !releaseJob1.load(std::memory_order_acquire) && workRuns[1102].load() == 0,
                  "accepted Start(102) set running job 101 cancel flag before external release while job 102 not yet run");

            const auto dupPending = executor.Start(102, RecipeWithSeed(1102), [](GenerationCompletion) {});
            const auto postCancelRejected = executor.Start(0, RecipeWithSeed(1104), [](GenerationCompletion) {});
            Check(!dupPending.HasValue() && dupPending.Error().Field.has_value() && *dupPending.Error().Field == "jobId" &&
                      !postCancelRejected.HasValue() && workRuns[1102].load() == 0,
                  "rejected duplicate of pending jobId and zero-id Start did not run or disturb work");

            Check(executor.Start(103, RecipeWithSeed(1103), [&](GenerationCompletion c) {
                tracker.Record(std::move(c));
            }).HasValue(), "newest pending job 103 accepted over pending 102");

            releaseJob1.store(true, std::memory_order_release);
            releaseJob1.notify_all();
            const bool reachedTwo = tracker.WaitTotalAtLeast(2);
            executor.Shutdown();

            Check(reachedTwo, "job 101 and newest pending job 103 completed before timeout after external release");
            Check(workRuns[1101].load() == 1 && workRuns[1102].load() == 0 && workRuns[1103].load() == 1,
                  "only job 1101 and newest pending 1103 ran work; displaced pending 1102 ran zero times");
            Check(tracker.CountFor(101) == 1 && tracker.CountFor(102) == 0 && tracker.CountFor(103) == 1 &&
                      tracker.TotalCount() == 2,
                  "started jobs completed once and displaced unstarted completed zero times");
            Check(tracker.CountFor(101) == 1 && tracker.Outcomes.at(101).HasError() &&
                      tracker.Outcomes.at(101).Error().Code == ErrorCode::Cancelled,
                  "superseded running job outcome uses ErrorCode::Cancelled");
            Check(tracker.CountFor(103) == 1 && tracker.Outcomes.at(103).HasValue(), "newest pending job outcome is Success");
            Check(tracker.CountFor(101) == 1 && tracker.CountFor(103) == 1 &&
                      tracker.Threads.at(101) == tracker.Threads.at(103) && tracker.Threads.at(101) != mainThread,
                  "all completions delivered on single worker thread");
        }
    }

    {
        StartGate gate;
        CompletionTracker tracker;
        std::atomic<bool> jobAExited{false};
        std::atomic<bool> jobBStartedAfterAExited{false};

        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>& flag) -> Result<Catalog> {
            if (recipe.Settings.Seed == 5001)
            {
                gate.NotifyStarted();
                WaitCancelFlagTrue(flag);
                jobAExited.store(true, std::memory_order_release);
                return Result<Catalog>::Failure(CancelledError());
            }
            jobBStartedAfterAExited.store(jobAExited.load(std::memory_order_acquire), std::memory_order_release);
            return Result<Catalog>::Success(MakeTagCatalog(recipe.Settings.Seed));
        });

        Check(executor.Start(501, RecipeWithSeed(5001), [&](GenerationCompletion c) { tracker.Record(std::move(c)); }).HasValue(),
              "flag-only supersede blocker job 501 started");
        Check(gate.WaitStarted(1), "flag-only supersede blocker running before superseding Start");
        const auto t0 = std::chrono::steady_clock::now();
        Check(executor.Start(502, RecipeWithSeed(5002), [&](GenerationCompletion c) { tracker.Record(std::move(c)); }).HasValue(),
              "flag-only superseding Start 502 accepted");
        const bool bothDone = tracker.WaitTotalAtLeast(2);
        executor.Shutdown();
        const double wakeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

        Check(bothDone, "accepted Start alone woke flag-only blocker and completed both jobs before 5s timeout (no external release)");
        Check(tracker.CountFor(501) == 1 && tracker.Outcomes.at(501).HasError() &&
                  tracker.Outcomes.at(501).Error().Code == ErrorCode::Cancelled,
              "flag-only blocker observed Start-set flag and completed Cancelled once");
        Check(tracker.CountFor(502) == 1 && tracker.Outcomes.at(502).HasValue() && jobBStartedAfterAExited.load(),
              "newest job ran once and only after superseded running job finished");
        std::cout << "acceptedStartSupersedeWakeMs=" << wakeMs << '\n';
    }

    {
        StartGate gate;
        std::atomic<int> workRunsB{0};
        CompletionTracker tracker;

        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>& flag) -> Result<Catalog> {
            if (recipe.Settings.Seed == 2101)
            {
                gate.NotifyStarted();
                WaitCancelFlagTrue(flag);
                return Result<Catalog>::Failure(CancelledError());
            }
            workRunsB.fetch_add(1);
            return Result<Catalog>::Success(MakeTagCatalog(recipe.Settings.Seed));
        });

        executor.Start(201, RecipeWithSeed(2101), [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
        Check(gate.WaitStarted(1), "blocker job 201 started");
        executor.Start(202, RecipeWithSeed(2102), [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
        executor.Cancel(202);
        executor.Cancel(201);
        Check(tracker.WaitTotalAtLeast(2), "pending-cancelled and running jobs both completed");
        executor.Shutdown();

        Check(workRunsB.load() == 0 && tracker.CountFor(202) == 1 &&
                  tracker.Outcomes.at(202).HasError() && tracker.Outcomes.at(202).Error().Code == ErrorCode::Cancelled,
              "pending job cancelled before pop skips workFn and completes Cancelled exactly once");
        Check(tracker.CountFor(201) == 1 && tracker.Outcomes.at(201).HasError(),
              "running blocker job completed Cancelled once");
    }

    {
        StartGate gate;
        std::atomic<bool> finishedBeforeJoin{false};
        CompletionTracker tracker;
        {
            StandardGenerationExecutor executor([&](const GenerationRecipe&, const std::atomic<bool>& flag) -> Result<Catalog> {
                gate.NotifyStarted();
                WaitCancelFlagTrue(flag);
                finishedBeforeJoin.store(flag.load());
                return Result<Catalog>::Failure(CancelledError());
            });
            executor.Start(301, RecipeWithSeed(1), [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
            Check(gate.WaitStarted(1), "shutdown-during-block job started");
            executor.Shutdown();
            Check(finishedBeforeJoin.load() && tracker.TotalCount() == 1,
                  "Shutdown released blocker via cancel flag and joined before returning");
        }
        Check(tracker.TotalCount() == 1, "no callback after Shutdown or destructor");
        (void)gate;
    }

    {
        StartGate gate;
        std::atomic<int> calls{0};
        {
            StandardGenerationExecutor executor([&](const GenerationRecipe&, const std::atomic<bool>& flag) -> Result<Catalog> {
                gate.NotifyStarted();
                WaitCancelFlagTrue(flag);
                calls.fetch_add(1);
                return Result<Catalog>::Failure(CancelledError());
            });
            executor.Start(401, RecipeWithSeed(2), [](GenerationCompletion) {});
            Check(gate.WaitStarted(1), "destructor-join job started");
        }
        Check(calls.load() == 1, "destructor without explicit Shutdown joined worker and stopped blocker");
    }

    {
        CompletionTracker tracker;
        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>&) -> Result<Catalog> {
            const int seed = recipe.Settings.Seed;
            if (seed == 1) return Result<Catalog>::Failure(Error{ErrorCode::GenerationFailed, "injected failure", std::nullopt, std::string("customField")});
            if (seed == 2) throw std::runtime_error("injected throw");
            return Result<Catalog>::Success(MakeTagCatalog(seed));
        });
        executor.Start(1, RecipeWithSeed(1), [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
        Check(tracker.WaitTotalAtLeast(1), "job 1 failure completed");
        executor.Start(2, RecipeWithSeed(2), [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
        Check(tracker.WaitTotalAtLeast(2), "job 2 throw contained and completed");
        executor.Start(3, RecipeWithSeed(3), [&](GenerationCompletion c) {
            tracker.Record(std::move(c));
            throw std::runtime_error("callback throw");
        });
        Check(tracker.WaitTotalAtLeast(3), "job 3 recorded before throwing callback");
        executor.Start(4, RecipeWithSeed(4), [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
        Check(tracker.WaitTotalAtLeast(4), "worker survived throwing callback and completed job 4");
        executor.Shutdown();

        Check(tracker.CountFor(1) == 1 && tracker.Outcomes.at(1).HasError() &&
                  tracker.Outcomes.at(1).Error().Message == "injected failure" &&
                  tracker.Outcomes.at(1).Error().Field.has_value() &&
                  *tracker.Outcomes.at(1).Error().Field == "customField",
              "work failure propagated verbatim with Error");
        Check(tracker.CountFor(2) == 1 && tracker.Outcomes.at(2).HasError() &&
                  tracker.Outcomes.at(2).Error().Code == ErrorCode::GenerationFailed,
              "thrown work exception contained as GenerationFailed");
        Check(tracker.CountFor(3) == 1 && tracker.CountFor(4) == 1 && tracker.Outcomes.at(4).HasValue(),
              "throwing callback invoked at most once and next job succeeded");
    }

    {
        GenerationRecipe recipe;
        recipe.Settings.Count = 5000;
        recipe.Settings.HeroCount = 64;
        recipe.Settings.Seed = 4242;
        const auto direct = ProceduralCatalogGenerator::Generate(recipe);
        Check(direct.HasValue(), "direct reference generation succeeded");

        StandardGenerationExecutor executor;
        CatalogPublisher publisher;
        GenerationJobQueue queue(executor, publisher);
        const auto id = queue.SubmitNewestRequest(recipe);
        Check(id.HasValue() && id.Value() == 1, "real queue SubmitNewestRequest returned ID 1");
        Check(PumpUntilInactive(queue), "real queue drained real executor within timeout");
        const auto snap = publisher.Snapshot();
        Check(snap != nullptr && direct.HasValue() && snap->Stars() == direct.Value().Stars() &&
                  snap->Metadata() == direct.Value().Metadata(),
              "default executor ProceduralCatalogGenerator output records/metadata exact parity with direct Generate");
        queue.Shutdown();
    }

    {
        StartGate gate;
        std::atomic<bool> releaseJob1{false};
        AtomicBoolReleaseOnExit releaseOnExit{&releaseJob1};

        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>&) -> Result<Catalog> {
            if (recipe.Settings.Seed == 100)
            {
                gate.NotifyStarted();
                while (!releaseJob1.load(std::memory_order_acquire))
                {
                    releaseJob1.wait(false, std::memory_order_acquire);
                }
                return Result<Catalog>::Success(MakeTagCatalog(100));
            }
            if (recipe.Settings.Seed == 200)
            {
                return Result<Catalog>::Success(MakeTagCatalog(200));
            }
            return Result<Catalog>::Success(MakeTagCatalog(300));
        });

        CatalogPublisher publisher;
        GenerationJobQueue queue(executor, publisher);
        std::vector<int> publishedSeeds;
        queue.SetCompletionListener([&](GenerationJobId, Result<std::shared_ptr<const Catalog>> r) {
            if (r.HasValue()) publishedSeeds.push_back(r.Value()->Metadata().GenerationSeed);
        });

        const auto j1 = queue.Submit(RecipeWithSeed(100));
        Check(j1.HasValue() && gate.WaitStarted(1), "overlap job 1 started on worker");
        const auto j2 = queue.Submit(RecipeWithSeed(200));
        const auto j3 = queue.Submit(RecipeWithSeed(300));
        Check(j2.HasValue() && j3.HasValue() && j3.Value() > j2.Value() && j2.Value() > j1.Value(),
              "overlap monotonic IDs assigned in submit order");

        releaseJob1.store(true, std::memory_order_release);
        releaseJob1.notify_all();
        const bool drained = PumpUntilInactive(queue);
        Check(drained, "overlap real executor+queue drained to inactive");
        queue.Shutdown();
        executor.Shutdown();

        const auto snap = publisher.Snapshot();
        bool sawOnlyFinal = (snap != nullptr && snap->Metadata().GenerationSeed == 300);
        for (int seed : publishedSeeds)
        {
            if (seed != 300) sawOnlyFinal = false;
        }
        Check(sawOnlyFinal && queue.LatestRequestId() == j3.Value(),
              "late stale job-100 and superseded job-200 never published; only newest job 300 published");
    }

    {
        StandardGenerationExecutor defaultExec;
        CompletionTracker tracker;
        GenerationRecipe huge;
        huge.Settings.Count = 500000;
        huge.Settings.HeroCount = 1024;
        const auto t0 = std::chrono::steady_clock::now();
        defaultExec.Start(777, huge, [&](GenerationCompletion c) { tracker.Record(std::move(c)); });
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        defaultExec.Cancel(777);
        Check(tracker.WaitTotalAtLeast(1), "default executor real generator cancelled job completed before timeout");
        defaultExec.Shutdown();
        const auto t1 = std::chrono::steady_clock::now();
        const double totalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        Check(tracker.CountFor(777) == 1 && tracker.Outcomes.at(777).HasError() &&
                  tracker.Outcomes.at(777).Error().Code == ErrorCode::Cancelled,
              "default executor propagates real generator Cancelled result with no partial catalog");
        std::cout << "defaultExecutorLargeCancelRoundTripMs=" << totalMs << '\n';
    }

    {
        StartGate gate;
        CompletionTracker tracker;
        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>& flag) -> Result<Catalog> {
            if (recipe.Settings.Seed == 900001)
            {
                gate.NotifyStarted();
            }
            return ProceduralCatalogGenerator::Generate(recipe, &flag);
        });

        GenerationRecipe big;
        big.Settings.Count = 500000;
        big.Settings.HeroCount = 1024;
        big.Settings.Seed = 900001;
        GenerationRecipe newest = RecipeWithSeed(900002);

        Check(executor.Start(8801, big, [&](GenerationCompletion c) { tracker.Record(std::move(c)); }).HasValue(),
              "real-generator supersede big job 8801 accepted");
        Check(gate.WaitStarted(1), "real-generator big job 8801 entered Generate work before supersede");
        const auto t0 = std::chrono::steady_clock::now();
        Check(executor.Start(8802, newest, [&](GenerationCompletion c) { tracker.Record(std::move(c)); }).HasValue(),
              "real-generator superseding Start 8802 accepted while 500k job running");
        const bool bothDone = tracker.WaitTotalAtLeast(2);
        const double supersedeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        executor.Shutdown();

        Check(bothDone, "real-generator 500k running job cancelled by accepted Start and newest completed before 5s");
        Check(tracker.CountFor(8801) == 1 && tracker.Outcomes.at(8801).HasError() &&
                  tracker.Outcomes.at(8801).Error().Code == ErrorCode::Cancelled,
              "superseded real-generator 500k job returned Cancelled (not full catalog)");
        Check(tracker.CountFor(8802) == 1 && tracker.Outcomes.at(8802).HasValue() &&
                  tracker.Outcomes.at(8802).Value().Size() == 1000,
              "newest small real-generator job completed Success with 1000 stars");
        std::cout << "realGenerator500kStartSupersedeMs=" << supersedeMs << '\n';
    }

    if (Failures != 0)
    {
        std::cerr << "GenerationExecutorTests FAILED checks=" << Checks << " failures=" << Failures << '\n';
        return 1;
    }
    std::cout << "GenerationExecutorTests passed: checks=" << Checks << '\n';
    return 0;
}
