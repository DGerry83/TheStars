#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <iostream>
#include <thread>

namespace
{
int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const char* label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "GeneratorCancellationTests failure: " << label << '\n';
    }
}

struct CancelFlagOnExit
{
    explicit CancelFlagOnExit(std::atomic<bool>* flag) : Flag(flag) {}
    ~CancelFlagOnExit()
    {
        Flag->store(true, std::memory_order_release);
        Flag->notify_all();
    }
    std::atomic<bool>* Flag;
};
}

int main()
{
    using namespace TheStars;

    GenerationRecipe recipe;
    recipe.Settings.Count = 8000;
    recipe.Settings.HeroCount = 128;

    const auto directOneArg = ProceduralCatalogGenerator::Generate(recipe);
    const auto explicitNullFlag = ProceduralCatalogGenerator::Generate(recipe, nullptr);
    std::atomic<bool> neverCancelled{false};
    const auto falseFlag = ProceduralCatalogGenerator::Generate(recipe, &neverCancelled);
    Check(directOneArg.HasValue() && explicitNullFlag.HasValue() && falseFlag.HasValue(),
          "uncancelled Generate variants succeed");
    if (directOneArg.HasValue() && explicitNullFlag.HasValue() && falseFlag.HasValue())
    {
        Check(directOneArg.Value() == explicitNullFlag.Value(),
              "default nullptr parameter preserves exact 1-arg catalog");
        Check(directOneArg.Value() == falseFlag.Value(),
              "false cancelFlag preserves exact deterministic catalog records and metadata");
    }

    const GenerationRecipe defaultRecipe;
    const auto defaultOneArg = ProceduralCatalogGenerator::Generate(defaultRecipe);
    const auto defaultTwoArgNull = ProceduralCatalogGenerator::Generate(defaultRecipe, nullptr);
    Check(defaultOneArg.HasValue() && defaultTwoArgNull.HasValue() &&
              defaultOneArg.Value() == defaultTwoArgNull.Value(),
          "default recipe 1-arg golden catalog identical to 2-arg nullptr");

    std::atomic<bool> preCancelled{true};
    const auto preCancelResult = ProceduralCatalogGenerator::Generate(recipe, &preCancelled);
    Check(preCancelResult.HasError() && preCancelResult.Error().Code == ErrorCode::Cancelled,
          "pre-cancelled flag yields ErrorCode::Cancelled with no partial catalog");
    if (preCancelResult.HasError())
    {
        Check(preCancelResult.Error().Message == "Generation cancelled." &&
                  preCancelResult.Error().Field.has_value() &&
                  *preCancelResult.Error().Field == "generation",
              "cancelled error carries deterministic message and field");
    }

    GenerationRecipe invalidRecipe = recipe;
    invalidRecipe.Settings.Count = 0;
    std::atomic<bool> cancelWithInvalid{true};
    const auto invalidResult = ProceduralCatalogGenerator::Generate(invalidRecipe, &cancelWithInvalid);
    Check(invalidResult.HasError() && invalidResult.Error().Code == ErrorCode::InvalidSettings,
          "recipe validation runs before cancellation and reports InvalidSettings");

    GenerationRecipe largeRecipe;
    largeRecipe.Settings.Count = 60000;
    largeRecipe.Settings.HeroCount = 256;
    const auto tBaselineStart = std::chrono::steady_clock::now();
    const auto baseline = ProceduralCatalogGenerator::Generate(largeRecipe);
    const auto tBaselineEnd = std::chrono::steady_clock::now();
    const double baselineMs = std::chrono::duration<double, std::milli>(tBaselineEnd - tBaselineStart).count();
    Check(baseline.HasValue() && baseline.Value().Size() == 60000,
          "uncancelled large baseline generation succeeds with full star count");

    std::atomic<bool> midFlag{false};
    auto future = std::async(std::launch::async, [&]() {
        return ProceduralCatalogGenerator::Generate(largeRecipe, &midFlag);
    });
    CancelFlagOnExit guard{&midFlag};

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto cancelStart = std::chrono::steady_clock::now();
    midFlag.store(true, std::memory_order_release);
    midFlag.notify_all();

    const auto waitStatus = future.wait_for(std::chrono::seconds(5));
    Check(waitStatus == std::future_status::ready, "in-flight generation finishes within 5s after cancel");
    double cancelLatencyMs = 0.0;
    if (waitStatus == std::future_status::ready)
    {
        const auto cancelledResult = future.get();
        const auto cancelEnd = std::chrono::steady_clock::now();
        cancelLatencyMs = std::chrono::duration<double, std::milli>(cancelEnd - cancelStart).count();
        Check(cancelledResult.HasError() &&
                  cancelledResult.Error().Code == ErrorCode::Cancelled &&
                  !cancelledResult.HasValue(),
              "in-flight generation returns Cancelled without partial catalog");
        Check(cancelLatencyMs < baselineMs,
              "mid-generation cancellation latency is below full baseline duration");
    }
    std::cout << "GeneratorCancellationTests baseline60kMs=" << baselineMs
              << " cancelLatencyMs=" << cancelLatencyMs << '\n';

    std::atomic<bool> laterFlag{false};
    auto secondFuture = std::async(std::launch::async, [&]() {
        return ProceduralCatalogGenerator::Generate(recipe, &laterFlag);
    });
    CancelFlagOnExit secondGuard{&laterFlag};
    const auto secondReady = secondFuture.wait_for(std::chrono::seconds(5));
    Check(secondReady == std::future_status::ready, "uncancelled second generation completes cleanly");
    if (secondReady == std::future_status::ready)
    {
        const auto secondResult = secondFuture.get();
        Check(secondResult.HasValue() && directOneArg.HasValue() &&
                  secondResult.Value() == directOneArg.Value(),
              "subsequent uncancelled generation after prior cancellation is unchanged and deterministic");
    }

    if (Failures != 0)
    {
        std::cerr << "GeneratorCancellationTests FAILED checks=" << Checks << " failures=" << Failures << '\n';
        return 1;
    }
    std::cout << "GeneratorCancellationTests passed: checks=" << Checks << '\n';
    return 0;
}
