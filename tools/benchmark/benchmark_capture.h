#pragma once

#include "Application/Persistence/IFileSystem.h"
#include "Application/Performance/BenchmarkRunner.h"
#include "TheStars/Core/Result.h"

#include <filesystem>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace TheStars
{
class D3D11Renderer;

// Tool-only post-timing pixel readback for TheStarsBenchmark (--custom --capture-dir).
// Renders each scenario onto a cleared caller RTV of the benchmark format and writes raw RGBA8 files
// plus capture_index.json into captureDir via IFileSystem::WriteAtomic. Not a production hook.
Result<None> CaptureBenchmarkPixels(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    D3D11Renderer* renderer,
    const IFileSystem& fileSystem,
    const std::filesystem::path& captureDir,
    bool overwrite,
    double maxEventWaitMs,
    const std::vector<BenchmarkScenario>& scenarios);
}
