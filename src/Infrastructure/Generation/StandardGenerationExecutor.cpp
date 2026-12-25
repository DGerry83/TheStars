#include "StandardGenerationExecutor.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include <condition_variable>
#include <exception>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace TheStars
{
namespace
{
Error MakeExecutorInputError(const char* field, const char* message)
{
    return Error{ErrorCode::InvalidInput, message, std::nullopt, std::string(field)};
}

Error MakeCancelledWorkError()
{
    return Error{ErrorCode::Cancelled, "Generation cancelled.", std::nullopt, std::string("generation")};
}

GenerationWorkFn MakeDefaultWorkFn()
{
    return [](const GenerationRecipe& recipe, const std::atomic<bool>& cancelFlag) -> Result<Catalog>
    {
        return ProceduralCatalogGenerator::Generate(recipe, &cancelFlag);
    };
}
}

struct StandardGenerationExecutor::Impl
{
    struct PendingJob
    {
        GenerationJobId JobId = 0;
        GenerationRecipe Recipe{};
        GenerationCompletionCallback Completion;
        std::shared_ptr<std::atomic<bool>> CancelFlag;
    };

    explicit Impl(GenerationWorkFn workFn)
        : Work_(workFn ? std::move(workFn) : MakeDefaultWorkFn())
    {
        Worker_ = std::thread([this] { RunLoop(); });
    }

    ~Impl()
    {
        ShutdownWorker();
    }

    Result<None> Start(
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        GenerationCompletionCallback completion)
    {
        if (jobId == 0)
        {
            return Result<None>::Failure(MakeExecutorInputError("jobId", "GenerationJobId must be nonzero"));
        }
        if (!completion)
        {
            return Result<None>::Failure(MakeExecutorInputError("completion", "Completion callback must not be empty"));
        }

        PendingJob newPending{jobId, recipe, std::move(completion), std::make_shared<std::atomic<bool>>(false)};
        std::shared_ptr<std::atomic<bool>> supersededRunningFlag;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (ShutdownRequested_ || Joined_)
            {
                return Result<None>::Failure(MakeExecutorInputError("shutdown", "StandardGenerationExecutor is shut down"));
            }
            if (RunningJobId_ == jobId || (Pending_.has_value() && Pending_->JobId == jobId))
            {
                return Result<None>::Failure(MakeExecutorInputError("jobId", "GenerationJobId already active in executor"));
            }
            Pending_ = std::move(newPending);
            if (RunningJobId_ != 0 && RunningCancelFlag_)
            {
                supersededRunningFlag = RunningCancelFlag_;
            }
        }
        if (supersededRunningFlag)
        {
            supersededRunningFlag->store(true, std::memory_order_release);
            supersededRunningFlag->notify_all();
        }
        Cv_.notify_all();
        return Result<None>::Success();
    }

    void Cancel(GenerationJobId jobId) noexcept
    {
        if (jobId == 0)
        {
            return;
        }
        try
        {
            std::shared_ptr<std::atomic<bool>> runningFlag;
            std::shared_ptr<std::atomic<bool>> pendingFlag;
            {
                std::lock_guard<std::mutex> lock(Mutex_);
                if (RunningJobId_ == jobId)
                {
                    runningFlag = RunningCancelFlag_;
                }
                if (Pending_.has_value() && Pending_->JobId == jobId)
                {
                    pendingFlag = Pending_->CancelFlag;
                }
            }
            if (runningFlag)
            {
                runningFlag->store(true, std::memory_order_release);
                runningFlag->notify_all();
            }
            if (pendingFlag)
            {
                pendingFlag->store(true, std::memory_order_release);
                pendingFlag->notify_all();
            }
            Cv_.notify_all();
        }
        catch (...)
        {
        }
    }

    void ShutdownWorker() noexcept
    {
        try
        {
            std::lock_guard<std::mutex> shutdownGuard(ShutdownMutex_);
            {
                std::lock_guard<std::mutex> lock(Mutex_);
                if (Joined_)
                {
                    return;
                }
                ShutdownRequested_ = true;
            }

            std::shared_ptr<std::atomic<bool>> runningFlag;
            std::shared_ptr<std::atomic<bool>> pendingFlag;
            {
                std::lock_guard<std::mutex> lock(Mutex_);
                runningFlag = RunningCancelFlag_;
                if (Pending_.has_value())
                {
                    pendingFlag = Pending_->CancelFlag;
                    Pending_->CancelFlag->store(true, std::memory_order_release);
                }
            }
            if (runningFlag)
            {
                runningFlag->store(true, std::memory_order_release);
                runningFlag->notify_all();
            }
            if (pendingFlag)
            {
                pendingFlag->notify_all();
            }
            Cv_.notify_all();

            if (Worker_.joinable())
            {
                if (Worker_.get_id() == std::this_thread::get_id())
                {
                    return;
                }
                Worker_.join();
            }

            {
                std::lock_guard<std::mutex> lock(Mutex_);
                Joined_ = true;
                Pending_.reset();
                RunningJobId_ = 0;
                RunningCancelFlag_.reset();
            }
        }
        catch (...)
        {
        }
    }

    void RunLoop() noexcept
    {
        while (true)
        {
            std::optional<PendingJob> localJob;
            {
                std::unique_lock<std::mutex> lock(Mutex_);
                Cv_.wait(lock, [this] { return ShutdownRequested_ || Pending_.has_value(); });
                if (ShutdownRequested_)
                {
                    Pending_.reset();
                    return;
                }
                localJob = std::move(Pending_);
                Pending_.reset();
                RunningJobId_ = localJob->JobId;
                RunningCancelFlag_ = localJob->CancelFlag;
            }

            Result<Catalog> outcome = Result<Catalog>::Failure(MakeCancelledWorkError());
            try
            {
                if (localJob->CancelFlag->load(std::memory_order_acquire))
                {
                    outcome = Result<Catalog>::Failure(MakeCancelledWorkError());
                }
                else
                {
                    outcome = Work_(localJob->Recipe, *localJob->CancelFlag);
                }
            }
            catch (const std::exception& ex)
            {
                outcome = Result<Catalog>::Failure(Error{
                    ErrorCode::GenerationFailed,
                    std::string("Generation work threw an exception: ") + ex.what(),
                    std::nullopt,
                    std::string("generation")});
            }
            catch (...)
            {
                outcome = Result<Catalog>::Failure(Error{
                    ErrorCode::GenerationFailed,
                    "Generation work threw an unknown exception.",
                    std::nullopt,
                    std::string("generation")});
            }

            {
                std::lock_guard<std::mutex> lock(Mutex_);
                RunningJobId_ = 0;
                RunningCancelFlag_.reset();
            }

            try
            {
                GenerationCompletionCallback callback = std::move(localJob->Completion);
                callback(GenerationCompletion{
                    localJob->JobId,
                    std::move(localJob->Recipe),
                    std::move(outcome)});
            }
            catch (...)
            {
            }
        }
    }

    GenerationWorkFn Work_;
    std::mutex Mutex_;
    std::mutex ShutdownMutex_;
    std::condition_variable Cv_;
    std::optional<PendingJob> Pending_;
    GenerationJobId RunningJobId_ = 0;
    std::shared_ptr<std::atomic<bool>> RunningCancelFlag_;
    bool ShutdownRequested_ = false;
    bool Joined_ = false;
    std::thread Worker_;
};

StandardGenerationExecutor::StandardGenerationExecutor()
    : Impl_(std::make_unique<Impl>(GenerationWorkFn{}))
{
}

StandardGenerationExecutor::StandardGenerationExecutor(GenerationWorkFn workFn)
    : Impl_(std::make_unique<Impl>(std::move(workFn)))
{
}

StandardGenerationExecutor::~StandardGenerationExecutor()
{
    Shutdown();
}

Result<None> StandardGenerationExecutor::Start(
    GenerationJobId jobId,
    const GenerationRecipe& recipe,
    GenerationCompletionCallback completion)
{
    return Impl_->Start(jobId, recipe, std::move(completion));
}

void StandardGenerationExecutor::Cancel(GenerationJobId jobId) noexcept
{
    Impl_->Cancel(jobId);
}

void StandardGenerationExecutor::Shutdown() noexcept
{
    Impl_->ShutdownWorker();
}
}
