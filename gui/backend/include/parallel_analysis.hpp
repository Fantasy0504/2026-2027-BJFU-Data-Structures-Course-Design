#pragma once

#include "api.hpp"

namespace gui {

Response runParallelAnalysis(const AlgorithmExecutor& executor, Stage stage, int tradeId,
                             const std::filesystem::path& trades, const std::filesystem::path& directory);
Json parallelEvidence(Stage stage);

}  // namespace gui
