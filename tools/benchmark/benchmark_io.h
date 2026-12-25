#pragma once

#include "Application/Persistence/IFileSystem.h"
#include "Application/Performance/BenchmarkRunner.h"
#include "TheStars/Core/Result.h"

#include <filesystem>
#include <string>

namespace TheStars::BenchmarkIo
{
inline constexpr const char* kReportJsonFileName = "benchmark_report.json";
inline constexpr const char* kSummaryCsvFileName = "benchmark_summary.csv";
inline constexpr const char* kReportMarkdownFileName = "benchmark_report.md";
inline constexpr const char* kEnvironmentJsonFileName = "environment.json";

std::string BuildReportJson(const BenchmarkReport& report);
std::string BuildSummaryCsv(const BenchmarkReport& report);
std::string BuildReportMarkdown(const BenchmarkReport& report);
std::string BuildEnvironmentJson(const BenchmarkReport& report);

// Writes the four report files atomically through IFileSystem::WriteAtomic.
// Checks all four destinations for overwrite refusal before writing any file.
Result<None> WriteBenchmarkReports(
    const IFileSystem& fileSystem,
    const std::filesystem::path& outputDir,
    bool overwrite,
    const BenchmarkReport& report);
} // namespace TheStars::BenchmarkIo
