#pragma once

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Result.h"

#include <cstdint>
#include <functional>

namespace TheStars
{
using GenerationJobId = std::uint64_t;

struct GenerationCompletion
{
    GenerationJobId JobId = 0;
    GenerationRecipe Recipe{};
    Result<Catalog> Outcome = Result<Catalog>::Failure(
        Error{ErrorCode::InvalidInput, "Generation job has no result", std::nullopt, std::string("job")});
};

using GenerationCompletionCallback = std::function<void(GenerationCompletion)>;

class IGenerationExecutor
{
public:
    IGenerationExecutor() = default;
    virtual ~IGenerationExecutor() = default;

    IGenerationExecutor(const IGenerationExecutor&) = delete;
    IGenerationExecutor& operator=(const IGenerationExecutor&) = delete;
    IGenerationExecutor(IGenerationExecutor&&) = delete;
    IGenerationExecutor& operator=(IGenerationExecutor&&) = delete;

    // On failure no completion callback is delivered for jobId and prior accepted work (including running cancellation state) is untouched.
    // On success, supersedes unstarted pending work and cooperatively cancels (flag + notify) any currently running job.
    virtual Result<None> Start(
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        GenerationCompletionCallback completion) = 0;

    virtual void Cancel(GenerationJobId jobId) noexcept = 0;

    // Idempotent: joins worker lifetime; no callback is running or invoked after return.
    // Precondition: caller must not be the executor's worker thread (self-join is forbidden).
    virtual void Shutdown() noexcept = 0;
};
}
