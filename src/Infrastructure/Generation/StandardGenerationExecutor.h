#pragma once

#include "Application/Generation/IGenerationExecutor.h"

#include <atomic>
#include <functional>
#include <memory>

namespace TheStars
{
using GenerationWorkFn = std::function<Result<Catalog>(const GenerationRecipe&, const std::atomic<bool>&)>;

class StandardGenerationExecutor final : public IGenerationExecutor
{
public:
    StandardGenerationExecutor();
    explicit StandardGenerationExecutor(GenerationWorkFn workFn);
    // Precondition: must be destroyed off the executor worker thread (destructor calls Shutdown, which joins the worker).
    ~StandardGenerationExecutor() override;

    StandardGenerationExecutor(const StandardGenerationExecutor&) = delete;
    StandardGenerationExecutor& operator=(const StandardGenerationExecutor&) = delete;
    StandardGenerationExecutor(StandardGenerationExecutor&&) = delete;
    StandardGenerationExecutor& operator=(StandardGenerationExecutor&&) = delete;

    // Accepted Start cancels running work cooperatively; rejected Start leaves prior running/pending cancellation untouched.
    Result<None> Start(
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        GenerationCompletionCallback completion) override;
    void Cancel(GenerationJobId jobId) noexcept override;
    // Precondition: must be called off the executor worker thread (joins Worker_; self-join guard returns without joining).
    void Shutdown() noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> Impl_;
};
}
