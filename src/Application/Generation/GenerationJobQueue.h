#pragma once

#include "IGenerationExecutor.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

namespace TheStars
{
class CatalogPublisher;

enum class GenerationJobQueueStatus : std::uint32_t
{
    Idle = 0,
    Running = 1,
    Cancelled = 2,
    Failed = 3,
    ShutDown = 4
};

using GenerationCompletionListener =
    std::function<void(GenerationJobId, Result<std::shared_ptr<const Catalog>>)>;

class GenerationJobQueue final
{
public:
    GenerationJobQueue(IGenerationExecutor& executor, CatalogPublisher& publisher);
    ~GenerationJobQueue();

    GenerationJobQueue(const GenerationJobQueue&) = delete;
    GenerationJobQueue& operator=(const GenerationJobQueue&) = delete;
    GenerationJobQueue(GenerationJobQueue&&) = delete;
    GenerationJobQueue& operator=(GenerationJobQueue&&) = delete;

    Result<GenerationJobId> Submit(const GenerationRecipe& recipe);
    Result<GenerationJobId> SubmitNewestRequest(const GenerationRecipe& recipe)
    {
        return Submit(recipe);
    }
    Result<None> CancelCurrent();
    Result<None> Pump();
    Result<None> Drain()
    {
        return Pump();
    }
    void Shutdown() noexcept;
    void SetCompletionListener(GenerationCompletionListener listener);

    GenerationJobId LatestRequestId() const noexcept;
    GenerationJobId ActiveJobId() const noexcept;
    GenerationJobQueueStatus Status() const noexcept;
    bool IsShutdown() const noexcept;

private:
    IGenerationExecutor* Executor_ = nullptr;
    CatalogPublisher* Publisher_ = nullptr;
    mutable std::mutex Mutex_;
    GenerationJobId LatestRequestId_ = 0;
    bool CurrentActive_ = false;
    GenerationJobQueueStatus Status_ = GenerationJobQueueStatus::Idle;
    bool Shutdown_ = false;
    std::optional<GenerationCompletion> CurrentCompletion_;
    GenerationCompletionListener Listener_;
};
}
