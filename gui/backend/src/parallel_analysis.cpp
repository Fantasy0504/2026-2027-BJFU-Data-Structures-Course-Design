#include "parallel_analysis.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string_view>

namespace gui {
namespace {

namespace fs = std::filesystem;
using CsvRow = std::map<std::string, std::string>;

constexpr int warmup = 2;
constexpr int repeat = 10;
constexpr const char* benchmarkCsv = "huawei-ascend/results/benchmark.csv";
constexpr std::array<std::string_view, 8> archivedCases{{
    "course_example", "first_trade", "equal_after_first", "below_vwap",
    "uneven_partitions", "largest_stock_day", "notebook_default", "notebook_performance",
}};

// Both course CSV formats use unquoted fields. Parse by heading so each phase
// keeps its own schema and timing values.
std::vector<std::string> csvFields(std::string_view line) {
    if (line.find('"') != std::string_view::npos) {
        throw std::runtime_error("Unsupported quoted CSV field");
    }
    std::vector<std::string> fields;
    while (true) {
        const auto comma = line.find(',');
        fields.emplace_back(line.substr(0, comma));
        if (comma == std::string_view::npos) {
            return fields;
        }
        line.remove_prefix(comma + 1);
    }
}

std::vector<CsvRow> readCsv(const fs::path& path) {
    if (!fs::is_regular_file(path) || fs::file_size(path) > artifactLimit) {
        throw std::runtime_error("Invalid experiment CSV file");
    }
    std::ifstream input(path);
    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("Missing experiment CSV header");
    }
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const auto headings = csvFields(line);
    if (std::set<std::string>(headings.begin(), headings.end()).size() != headings.size()) {
        throw std::runtime_error("Duplicate experiment CSV headings");
    }
    std::vector<CsvRow> rows;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto fields = csvFields(line);
        if (fields.size() != headings.size()) {
            throw std::runtime_error("Invalid experiment CSV row");
        }
        CsvRow row;
        for (std::size_t column = 0; column < fields.size(); ++column) {
            row.emplace(headings[column], fields[column]);
        }
        rows.push_back(std::move(row));
    }
    if (input.bad()) {
        throw std::runtime_error("Unable to read experiment CSV");
    }
    return rows;
}

CsvRow readSingleResult(const fs::path& path) {
    auto rows = readCsv(path);
    if (rows.size() != 1) {
        throw std::runtime_error("Expected one experiment result");
    }
    return std::move(rows.front());
}

std::int64_t naturalNumber(std::string_view text) {
    std::int64_t value = 0;
    const auto end = text.data() + text.size();
    const auto number = std::from_chars(text.data(), end, value);
    if (number.ec != std::errc{} || number.ptr != end || value < 0) {
        throw std::runtime_error("Invalid integer in experiment result");
    }
    return value;
}

double nonnegativeNumber(const std::string& text) {
    std::size_t used = 0;
    const auto value = std::stod(text, &used);
    if (used != text.size() || !std::isfinite(value) || value < 0) {
        throw std::runtime_error("Invalid numeric experiment value");
    }
    return value;
}

std::string turnoverUsd(std::string raw) {
    if (raw.size() < 5) raw.insert(0, 5 - raw.size(), '0');
    raw.insert(raw.size() - 4, 1, '.');
    return raw;
}

Json tradeResult(const CsvRow& row, Stage stage, int tradeId, const char* implementation) {
    const auto& decision = row.at("decision");
    if (row.at("implementation") != implementation || row.at("status") != "PASS" ||
        naturalNumber(row.at("trade_id")) != tradeId || (decision != "投资成功" && decision != "投资失败") ||
        naturalNumber(row.at("volume_sum")) == 0 || naturalNumber(row.at("turnover_sum")) == 0) {
        throw std::runtime_error("Invalid native transaction result");
    }
    const auto inputTrades = naturalNumber(row.at("n"));
    if (inputTrades == 0) throw std::runtime_error("Empty transaction prefix");
    auto prefixTrades = inputTrades;
    Json paddedLeaves = nullptr;
    if (stage == Stage::treePrefix) {
        const auto target = naturalNumber(row.at("target_position"));
        const auto leaves = naturalNumber(row.at("padded_leaves"));
        if (target >= inputTrades || leaves < inputTrades || (leaves & (leaves - 1)) != 0) {
            throw std::runtime_error("Invalid padded tree result");
        }
        prefixTrades = target + 1;
        paddedLeaves = leaves;
    }
    (void) nonnegativeNumber(row.at("vwap"));
    return {{"volumeShares", row.at("volume_sum")}, {"turnoverRaw", row.at("turnover_sum")},
            {"turnoverUsd", turnoverUsd(row.at("turnover_sum"))}, {"vwapUsd", row.at("vwap")},
            {"decision", decision}, {"prefixTrades", prefixTrades}, {"inputTrades", inputTrades},
            {"paddedLeaves", std::move(paddedLeaves)}};
}

Json cpuTimings(const std::string& diagnostics) {
    constexpr std::string_view readPrefix = "[PHASES_US] read=";
    constexpr std::string_view filterLabel = " filter=";
    constexpr std::string_view serialPrefix = "[CPU_SERIAL_US] avg=";
    Json timing{{"warmup", warmup}, {"repeat", repeat}, {"computeAverageUs", nullptr}, {"serialAverageUs", nullptr}};
    std::istringstream input(diagnostics);
    std::string line;
    while (std::getline(input, line)) {
        if (line.compare(0, readPrefix.size(), readPrefix) == 0) {
            const auto filter = line.find(filterLabel, readPrefix.size());
            if (filter == std::string::npos) {
                throw std::runtime_error("Missing trade filtering timing");
            }
            timing["readUs"] = nonnegativeNumber(line.substr(readPrefix.size(), filter - readPrefix.size()));
            timing["filterUs"] = nonnegativeNumber(line.substr(filter + filterLabel.size()));
        } else if (line.compare(0, serialPrefix.size(), serialPrefix) == 0) {
            timing["serialAverageUs"] = nonnegativeNumber(line.substr(serialPrefix.size()));
        }
    }
    if (!timing.contains("readUs")) {
        throw std::runtime_error("Missing trade data loading timing");
    }
    return timing;
}

Json archivedResult(Stage stage, const CsvRow& benchmark, const fs::path& repo) {
    const auto level = static_cast<int>(stage);
    const auto candidate = naturalNumber(benchmark.at("trade_id"));
    if (candidate == 0 || candidate > std::numeric_limits<int>::max()) {
        throw std::runtime_error("Invalid archived trade identifier");
    }
    const auto id = static_cast<int>(candidate);
    const auto& example = benchmark.at("case");
    const auto outputPath = "huawei-ascend/level" + std::to_string(level) + "/logs/cases/" + example + "_npu.csv";
    const auto native = readSingleResult(repo / outputPath);
    const bool tree = stage == Stage::treePrefix;
    auto result = tradeResult(native, stage, id, tree ? "npu_tree" : "npu");
    const auto kernelWall = nonnegativeNumber(benchmark.at("npu_kernel_wall_avg_us"));
    if (native.at("decision") != benchmark.at("npu_decision") ||
        native.at("n") != benchmark.at("n") || native.at("volume_sum") != benchmark.at("volume_sum") ||
        native.at("turnover_sum") != benchmark.at("turnover_sum") || native.at("vwap") != benchmark.at("vwap") ||
        (tree && native.at("padded_leaves") != benchmark.at("padded_leaves")) ||
        nonnegativeNumber(native.at("avg_us")) != kernelWall) {
        throw std::runtime_error("Archived benchmark and device result disagree");
    }
    const auto& profile = benchmark.at("npu_profile_kernel_sum_us");
    const auto profileKernelUs = profile.empty() || profile == "未测量" ? Json(nullptr) : Json(nonnegativeNumber(profile));
    return {{"tradeId", id}, {"case", example}, {"result", std::move(result)},
            {"cores", {{"requested", naturalNumber(benchmark.at("requested_cores"))},
                       {"used", naturalNumber(native.at("cores"))},
                       {"active", naturalNumber(native.at(tree ? "cores" : "active_cores"))}}},
            {"timings", {{"warmup", naturalNumber(benchmark.at("warmup"))}, {"repeat", naturalNumber(benchmark.at("repeat"))},
                         {"kernelWallAverageUs", kernelWall}, {"processUs", nonnegativeNumber(benchmark.at("npu_process_us"))},
                         {"readUs", nonnegativeNumber(benchmark.at("npu_read_us"))},
                         {"filterUs", nonnegativeNumber(benchmark.at("npu_filter_us"))},
                         {"hostToDeviceUs", nonnegativeNumber(benchmark.at("npu_h2d_us"))},
                         {"deviceToHostAverageUs", nonnegativeNumber(benchmark.at("npu_d2h_avg_us"))},
                         {"profileKernelUs", profileKernelUs}}},
            {"source", {{"environment", benchmark.at("environment")}, {"benchmarkCsv", benchmarkCsv},
                        {"deviceCsv", outputPath}}}};
}

}  // namespace

Response runParallelAnalysis(const AlgorithmExecutor& executor, Stage stage, int tradeId,
                             const fs::path& trades, const fs::path& directory) {
    std::ofstream input(directory / "input.txt");
    input << tradeId << '\n';
    input.close();
    if (!input) {
        throw ApiError(500, "WRITE_FAILED", "无法准备交易编号");
    }
    const auto execution = executor.run(stage, directory, {
        "--data", trades.string(), "--csv", "result.csv", "--diagnostic",
        "--warmup", std::to_string(warmup), "--repeat", std::to_string(repeat),
    });
    const auto metrics = checkedExecutionMetrics(stage, execution);
    try {
        auto timing = cpuTimings(execution.standardError);
        auto decision = execution.standardOutput;
        if (!decision.empty() && decision.back() == '\n') decision.pop_back();
        if (!decision.empty() && decision.back() == '\r') decision.pop_back();
        const bool found = decision != "查找失败";
        const auto csv = directory / "result.csv";
        Json result = nullptr;
        if (found) {
            const auto row = readSingleResult(csv);
            const bool tree = stage == Stage::treePrefix;
            result = tradeResult(row, stage, tradeId, tree ? "cpu_tree" : "cpu");
            if (decision != row.at("decision") || (tree && timing.at("serialAverageUs").is_null())) {
                throw std::runtime_error("CPU decision or timing mismatch");
            }
            timing["computeAverageUs"] = nonnegativeNumber(row.at("avg_us"));
        } else if (fs::exists(csv)) {
            throw std::runtime_error("A missing trade unexpectedly produced a CSV result");
        }
        return success({{"stage", static_cast<int>(stage)}, {"mode", "local-cpu"}, {"tradeId", tradeId},
                        {"found", found}, {"result", std::move(result)}, {"timings", std::move(timing)}}, metrics);
    } catch (const std::exception&) {
        throw ApiError(502, "ALGORITHM_FAILED", "课程并行计算输出未通过校验", metrics);
    }
}

Json parallelEvidence(Stage stage) {
    try {
        const fs::path repo = GUI_REPO_ROOT;
        auto items = Json::array();
        std::set<int> seen;
        const auto archive = repo / benchmarkCsv;
        if (!fs::exists(archive)) {
            return {{"stage", static_cast<int>(stage)}, {"mode", "archived-npu"}, {"items", std::move(items)}};
        }
        for (const auto& row : readCsv(archive)) {
            const auto& example = row.at("case");
            if (naturalNumber(row.at("level")) != static_cast<int>(stage) ||
                std::find(archivedCases.begin(), archivedCases.end(), example) == archivedCases.end()) {
                continue;
            }
            auto item = archivedResult(stage, row, repo);
            if (!seen.insert(item.at("tradeId").get<int>()).second) {
                throw std::runtime_error("Duplicate archived trade");
            }
            items.push_back(std::move(item));
        }
        if (items.empty()) throw std::runtime_error("Missing official archived cases");
        return {{"stage", static_cast<int>(stage)}, {"mode", "archived-npu"}, {"items", std::move(items)}};
    } catch (const std::exception&) {
        throw ApiError(503, "EVIDENCE_UNAVAILABLE", "昇腾实机验收归档缺失或无法校验");
    }
}

}  // namespace gui
