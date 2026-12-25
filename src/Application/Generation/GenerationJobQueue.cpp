#include "GenerationJobQueue.h"

#include "Application/Catalog/CatalogPublisher.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettingsValidator.h"

#include <limits>
#include <utility>

namespace TheStars
{
GenerationJobQueue::GenerationJobQueue(IGenerationExecutor& executor, CatalogPublisher& publisher)
    : Executor_(&executor), Publisher_(&publisher)
{
}

GenerationJobQueue::~GenerationJobQueue()
{
    Shutdown();
}

Result<GenerationJobId> GenerationJobQueue::Submit(const GenerationRecipe& recipe)
{
    const ValidationReport validation = GenerationSettingsValidator::Validate(recipe);
    if (validation.HasErrors())
    {
        return Result<GenerationJobId>::Failure(validation.Errors.front());
    }

    GenerationJobId candidateId = 0;
    GenerationJobId priorLatestId = 0;
    bool priorActive = false;
    GenerationJobQueueStatus priorStatus = GenerationJobQueueStatus::Idle;
    std::optional<GenerationCompletion> priorStored;
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        if (Shutdown_)
        {
            return Result<GenerationJobId>::Failure(
                Error{ErrorCode::InvalidInput, "GenerationJobQueue is shut down", std::nullopt, std::string("shutdown")});
        }
        if (LatestRequestId_ == std::numeric_limits<GenerationJobId>::max())
        {
            return Result<GenerationJobId>::Failure(
                Error{ErrorCode::InvalidInput, "GenerationJobId overflow guard reached", std::nullopt, std::string("jobId")});
        }

        candidateId = LatestRequestId_ + 1;
        priorLatestId = LatestRequestId_;
        priorActive = CurrentActive_;
        priorStatus = Status_;
        priorStored = std::move(CurrentCompletion_);
        LatestRequestId_ = candidateId;
        CurrentActive_ = true;
        Status_ = GenerationJobQueueStatus::Running;
        CurrentCompletion_.reset();
    }

    GenerationCompletionCallback callback = [this](GenerationCompletion completion)
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        if (Shutdown_ || !CurrentActive_ || completion.JobId != LatestRequestId_ || CurrentCompletion_.has_value())
        {
            return;
        }
        CurrentCompletion_ = std::move(completion);
    };

    const Result<None> startResult = Executor_->Start(candidateId, recipe, std::move(callback));
    if (!startResult.HasValue())
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        LatestRequestId_ = priorLatestId;
        CurrentActive_ = priorActive;
        Status_ = priorStatus;
        if (!CurrentCompletion_.has_value())
        {
            CurrentCompletion_ = std::move(priorStored);
        }
        return Result<GenerationJobId>::Failure(startResult.Error());
    }

    return Result<GenerationJobId>::Success(candidateId);
}

Result<None> GenerationJobQueue::CancelCurrent()
{
    GenerationJobId cancelId = 0;
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        if (CurrentActive_ && !Shutdown_)
        {
            cancelId = LatestRequestId_;
            CurrentActive_ = false;
            Status_ = GenerationJobQueueStatus::Cancelled;
        }
        CurrentCompletion_.reset();
    }
    if (cancelId != 0)
    {
        Executor_->Cancel(cancelId);
    }
    return Result<None>::Success();
}

Result<None> GenerationJobQueue::Pump()
{
    std::optional<GenerationCompletion> selected;
    GenerationCompletionListener listener;
    bool processCurrent = false;
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        selected = std::move(CurrentCompletion_);
        CurrentCompletion_.reset();
        processCurrent = selected.has_value() && CurrentActive_ &&
                         selected->JobId == LatestRequestId_ && !Shutdown_;
        listener = Listener_;
    }

    if (!selected.has_value())
    {
        return Result<None>::Success();
    }
    if (!processCurrent)
    {
        return Result<None>::Success();
    }

    const GenerationJobId jobId = selected->JobId;
    if (selected->Outcome.HasError())
    {
        const Error error = selected->Outcome.Error();
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            CurrentActive_ = false;
            Status_ = error.Code == ErrorCode::Cancelled
                ? GenerationJobQueueStatus::Cancelled
                : GenerationJobQueueStatus::Failed;
        }
        if (listener)
        {
            listener(jobId, Result<std::shared_ptr<const Catalog>>::Failure(error));
        }
        if (error.Code == ErrorCode::Cancelled)
        {
            return Result<None>::Success();
        }
        return Result<None>::Failure(error);
    }

    auto publishResult = Publisher_->Publish(selected->Outcome.Value());
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        CurrentActive_ = false;
        Status_ = publishResult.HasValue() ? GenerationJobQueueStatus::Idle : GenerationJobQueueStatus::Failed;
    }
    if (listener)
    {
        listener(jobId, publishResult);
    }
    if (!publishResult.HasValue())
    {
        return Result<None>::Failure(publishResult.Error());
    }
    return Result<None>::Success();
}

void GenerationJobQueue::Shutdown() noexcept
{
    try
    {
        GenerationJobId activeId = 0;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (Shutdown_)
            {
                return;
            }
            if (CurrentActive_)
            {
                activeId = LatestRequestId_;
            }
            Shutdown_ = true;
            CurrentActive_ = false;
            Status_ = GenerationJobQueueStatus::ShutDown;
            CurrentCompletion_.reset();
        }

        if (activeId != 0)
        {
            Executor_->Cancel(activeId);
        }
        Executor_->Shutdown();

        std::lock_guard<std::mutex> lock(Mutex_);
        CurrentCompletion_.reset();
    }
    catch (...)
    {
    }
}

void GenerationJobQueue::SetCompletionListener(GenerationCompletionListener listener)
{
    std::lock_guard<std::mutex> lock(Mutex_);
    Listener_ = std::move(listener);
}

GenerationJobId GenerationJobQueue::LatestRequestId() const noexcept
{
    std::lock_guard<std::mutex> lock(Mutex_);
    return LatestRequestId_;
}

GenerationJobId GenerationJobQueue::ActiveJobId() const noexcept
{
    std::lock_guard<std::mutex> lock(Mutex_);
    return CurrentActive_ ? LatestRequestId_ : 0;
}

GenerationJobQueueStatus GenerationJobQueue::Status() const noexcept
{
    std::lock_guard<std::mutex> lock(Mutex_);
    return Status_;
}

bool GenerationJobQueue::IsShutdown() const noexcept
{
    std::lock_guard<std::mutex> lock(Mutex_);
    return Shutdown_;
}
}
