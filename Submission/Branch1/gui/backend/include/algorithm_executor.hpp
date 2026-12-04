#pragma once

#include "algorithm_limits.hpp"

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gui {

enum class Stage {
    storage = 1,
    deletion = 2,
    modification = 3,
    sequentialSearch = 4,
    binarySearch = 5,
    bstSearch = 6,
    btreeSearch = 7,
    trieSearch = 8,
    openAddressing = 9,
    chaining = 10,
    insertionSort = 11,
    quickSort = 12,
    heapSort = 13,
    mergeSort = 14,
    sequentialReduction = 15,
    treePrefix = 16,
    entityRecognition = 17,
    relationExtraction = 18,
    graphConstruction = 19,
    stockRecommendation = 20,
    stockQa = 21,
};
enum class ProcessStatus { success, failed, timedOut, outputLimit };

struct Execution {
    ProcessStatus status = ProcessStatus::failed;
    int exitCode = -1;
    std::chrono::milliseconds elapsed{0};
    std::string standardOutput;
    std::string standardError;
};

class AlgorithmExecutor {
public:
    AlgorithmExecutor(std::filesystem::path launcher, std::filesystem::path binaries,
                      std::chrono::milliseconds timeout);

    // input.txt in the isolated directory also supplies the child's standard input.
    Execution run(Stage stage, const std::filesystem::path& directory,
                  const std::vector<std::string>& programArguments = {},
                  const std::vector<std::string>& extraEnvironment = {},
                  std::optional<std::chrono::milliseconds> timeout = std::nullopt) const;
    bool available(Stage stage) const;

private:
    std::filesystem::path launcher_;
    std::filesystem::path binaries_;
    std::chrono::milliseconds timeout_;
};

}  // namespace gui
