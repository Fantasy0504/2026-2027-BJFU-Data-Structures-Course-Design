#pragma once

#include "data.hpp"

namespace gui {

Json listGraphEntities(const std::filesystem::path& data, const std::string& query, Pagination page);
Response runGraphText(const AlgorithmExecutor& executor, Stage stage, const std::filesystem::path& run,
                      const std::vector<std::string>& lines);
Response queryGraph(const AlgorithmExecutor& executor, const std::filesystem::path& data,
                    const std::filesystem::path& run, const GraphSelection& selection, Pagination page);
Response recommendGraphStocks(const AlgorithmExecutor& executor, const std::filesystem::path& data,
                              const std::filesystem::path& run, const std::string& entity, Pagination page);

}  // namespace gui
