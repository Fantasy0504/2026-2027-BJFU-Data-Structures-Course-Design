#include "qa.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <set>
#include <sstream>
#include <string_view>

namespace gui {
namespace {

namespace fs = std::filesystem;
using namespace std::string_view_literals;
using Milliseconds = std::chrono::milliseconds;

constexpr std::array configKeys{"LLM_BASE_URL", "LLM_API_KEY", "LLM_MODEL"};
using ConfigValues = std::array<std::string, configKeys.size()>;

std::string_view trim(std::string_view value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    return first == value.npos ? std::string_view{} : value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

bool consume(std::string_view& value, std::string_view prefix) {
    if (value.substr(0, prefix.size()) != prefix) return false;
    value.remove_prefix(prefix.size());
    return true;
}

bool endsWith(std::string_view value, std::string_view suffix) {
    return value.size() >= suffix.size() && value.substr(value.size() - suffix.size()) == suffix;
}

QaSettings validateConfiguration(const ConfigValues& values, Milliseconds timeout) {
    if (std::any_of(values.begin(), values.end(), [](const auto& value) { return trim(value).empty(); })) {
        return {QaConfigStatus::missing, timeout, {}};
    }
    const auto& key = values[1];
    if (!std::all_of(key.begin(), key.end(), [](unsigned char ch) { return ch >= '!' && ch <= '~'; }) ||
        values[0].find_first_of("\r\n\0", 0, 3) != std::string::npos ||
        values[2].find_first_of("\r\n\0", 0, 3) != std::string::npos) {
        return {QaConfigStatus::invalid, timeout, {}};
    }
    QaSettings settings{QaConfigStatus::ready, timeout, {}};
    for (std::size_t index = 0; index < configKeys.size(); ++index) {
        settings.environment.push_back(std::string(configKeys[index]) + '=' + values[index]);
    }
    for (const auto* name : {"https_proxy", "HTTPS_PROXY", "no_proxy", "NO_PROXY"}) {
        if (const auto* value = std::getenv(name); value && *value) {
            settings.environment.push_back(std::string(name) + '=' + value);
        }
    }
    return settings;
}

std::optional<std::string_view> assignmentValue(std::string_view value) {
    value = trim(value);
    if (value.empty()) return value;
    if (value.front() == '"' || value.front() == '\'') {
        const auto end = value.find(value.front(), 1);
        if (end == value.npos) return std::nullopt;
        const auto remainder = trim(value.substr(end + 1));
        if (!remainder.empty() && remainder.front() != '#') return std::nullopt;
        return value.substr(1, end - 1);
    }
    const auto end = value.find_first_of(" \t");
    if (end == value.npos) return value;
    const auto remainder = trim(value.substr(end));
    return remainder.front() == '#' ? std::optional{value.substr(0, end)} : std::nullopt;
}

QaSettings readConfigurationFile(const fs::path& path, Milliseconds timeout) {
    const QaSettings invalid{QaConfigStatus::invalid, timeout, {}};
    std::error_code error;
    const bool exists = fs::exists(path, error);
    if (!exists) return error ? invalid : QaSettings{QaConfigStatus::missing, timeout, {}};
    if (!fs::is_regular_file(path, error) || fs::file_size(path, error) > 32 * 1024 || error) return invalid;
    std::ifstream input(path, std::ios::binary);
    if (!input) return invalid;

    ConfigValues values;
    std::array<bool, configKeys.size()> assigned{};
    std::string line;
    bool first = true;
    while (std::getline(input, line)) {
        std::string_view row(line);
        if (first) consume(row, "\xef\xbb\xbf");
        first = false;
        row = trim(row);
        if (row.empty() || row.front() == '#') continue;
        if (consume(row, "export ") || consume(row, "export\t")) row = trim(row);
        const auto equal = row.find('=');
        if (equal == row.npos) continue;
        const auto name = trim(row.substr(0, equal));
        for (std::size_t index = 0; index < configKeys.size(); ++index) {
            if (name != configKeys[index]) continue;
            const auto value = assignmentValue(row.substr(equal + 1));
            if (!value || assigned[index]) return invalid;
            values[index] = *value;
            assigned[index] = true;
            break;
        }
    }
    if (input.bad() || !input.eof()) return invalid;
    return validateConfiguration(values, timeout);
}

struct ProviderIssue {
    std::string_view message;
    const char* code;
    int status;
};

constexpr std::string_view nativeConfigError = "请在环境变量中配置有效的 LLM_BASE_URL、LLM_API_KEY 和 LLM_MODEL";
constexpr std::array providerIssues{
    ProviderIssue{"模型网络请求失败", "QA_PROVIDER_NETWORK", 502},
    ProviderIssue{"模型请求超时", "QA_PROVIDER_TIMEOUT", 504},
    ProviderIssue{"模型鉴权失败，请检查 API Key 或服务权限（401/403）", "QA_PROVIDER_AUTH", 502},
    ProviderIssue{"模型服务限流（429）", "QA_PROVIDER_RATE_LIMIT", 429},
    ProviderIssue{"模型服务端错误（5xx）", "QA_PROVIDER_SERVER", 502},
    ProviderIssue{"模型接口返回异常 HTTP 状态", "QA_PROVIDER_HTTP", 502},
    ProviderIssue{"模型返回空响应", "QA_PROVIDER_RESPONSE", 502},
    ProviderIssue{"模型响应未通过 JSON 或证据校验", "QA_PROVIDER_RESPONSE", 502},
};
constexpr ProviderIssue unknownIssue{"模型调用失败", "QA_PROVIDER_FAILED", 502};

const ProviderIssue& providerIssue(std::string_view reason) {
    const auto issue = std::find_if(providerIssues.begin(), providerIssues.end(), [&](const auto& entry) {
        return entry.message == reason;
    });
    return issue == providerIssues.end() ? unknownIssue : *issue;
}

Json qaMetrics(const Execution& execution) {
    try {
        return checkedExecutionMetrics(Stage::stockQa, execution);
    } catch (const ApiError& error) {
        if (execution.status != ProcessStatus::failed) throw;
        std::istringstream diagnostics(execution.standardError);
        std::string line;
        while (std::getline(diagnostics, line)) {
            std::string_view row(line);
            if (consume(row, "模型语义分析失败（") && endsWith(row, "）")) {
                row.remove_suffix("）"sv.size());
                const auto& issue = providerIssue(row);
                throw ApiError(issue.status, issue.code, std::string(issue.message), error.metrics);
            }
            if (consume(row, "启动或运行失败（") && endsWith(row, "）")) {
                row.remove_suffix("）"sv.size());
                if (row == nativeConfigError) {
                    throw ApiError(503, "QA_CONFIG_INVALID", "第 21 关拒绝了后端模型配置，请检查地址、密钥与模型", error.metrics);
                }
            }
        }
        throw;
    }
}

[[noreturn]] void invalidOutput() { throw std::runtime_error("课程问答输出格式无效"); }

std::string_view take(std::string_view& row, std::string_view delimiter) {
    const auto split = row.find(delimiter);
    if (split == row.npos) invalidOutput();
    const auto value = row.substr(0, split);
    row.remove_prefix(split + delimiter.size());
    return value;
}

std::size_t integer(std::string_view value) {
    std::size_t result = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) invalidOutput();
    return result;
}

double milliseconds(std::string_view value) {
    const auto number = take(value, " ms");
    std::istringstream input{std::string(number)};
    input.imbue(std::locale::classic());
    double result = 0;
    if (!(input >> result) || !input.eof() || !value.empty() || !std::isfinite(result) || result < 0) invalidOutput();
    return result;
}

std::string_view evidenceId(std::string_view label) {
    if (label.empty() || label.front() != 'E' || integer(label.substr(1)) == 0) invalidOutput();
    return label;
}

struct Details {
    Json evidence = Json::array();
    Json stocks = Json::array();
    Json modelCalls = Json::array();
    std::optional<std::size_t> stockCount;
    std::optional<double> retrievalMs;
    std::set<std::string, std::less<>> citations;
};

void readEvidence(Details& details, std::string_view row) {
    const auto id = evidenceId(take(row, "] "));
    const auto head = take(row, " → ");
    const auto relation = take(row, " → ");
    const auto type = row.rfind("（");
    if (head.empty() || relation.empty() || type == row.npos || type == 0 || !endsWith(row, "）") ||
        !details.citations.emplace(id).second) invalidOutput();
    const auto tailType = row.substr(type + "（"sv.size(), row.size() - type - "（）"sv.size());
    details.evidence.push_back({{"id", id}, {"head", head}, {"relation", relation},
                                {"tail", row.substr(0, type)}, {"tailType", tailType}});
}

void readStockMatch(Details& details, std::string_view row) {
    const auto name = row.substr(0, row.find(" [E"));
    if (name.empty()) invalidOutput();
    row.remove_prefix(name.size());
    auto ids = Json::array();
    while (consume(row, " [")) {
        ids.push_back(evidenceId(take(row, "]")));
    }
    if (!row.empty()) invalidOutput();
    details.stocks.push_back({{"name", name}, {"evidenceIds", std::move(ids)}});
}

Details readDiagnostics(const std::string& output) {
    Details details;
    std::istringstream input(output);
    std::string line;
    while (std::getline(input, line)) {
        std::string_view row(line);
        if (consume(row, "[证据 ")) {
            readEvidence(details, row);
        } else if (consume(row, "[结果 R1] ")) {
            details.stockCount = integer(take(row, " 支股票及其检索依据"));
            details.citations.emplace("R1");
        } else if (details.stockCount && consume(row, "  ")) {
            readStockMatch(details, row);
        } else if (consume(row, "[检索耗时] ")) {
            details.retrievalMs = milliseconds(row);
        } else if (consume(row, "[模型调用耗时] ")) {
            const auto phase = take(row, " 第 ");
            const auto attempt = integer(take(row, " 次 "));
            if ((phase != "语义分析" && phase != "答案生成") || attempt == 0 || attempt > 2) invalidOutput();
            details.modelCalls.push_back({{"phase", phase == "语义分析" ? "analysis" : "generation"},
                                          {"attempt", attempt}, {"durationMs", milliseconds(row)}});
        }
    }
    if (details.stockCount && *details.stockCount != details.stocks.size()) invalidOutput();
    for (const auto& stock : details.stocks) {
        for (const auto& id : stock.at("evidenceIds")) {
            if (!details.citations.count(id.get_ref<const std::string&>())) invalidOutput();
        }
    }
    return details;
}

Json answerSentences(std::string_view text, const Details& details) {
    auto sentences = Json::array();
    while (!text.empty()) {
        const auto newline = text.find('\n');
        const auto line = text.substr(0, newline);
        const auto citation = line.rfind(" [");
        if (citation == line.npos || citation == 0 || !endsWith(line, "]")) invalidOutput();
        const auto id = line.substr(citation + 2, line.size() - citation - 3);
        if (!details.citations.count(id)) invalidOutput();
        sentences.push_back({{"text", line.substr(0, citation)}, {"citationId", id}});
        text = newline == text.npos ? std::string_view{} : text.substr(newline + 1);
    }
    if (sentences.empty()) invalidOutput();
    return sentences;
}

Json readAnswer(const Execution& execution) {
    auto details = readDiagnostics(execution.standardError);
    std::string_view text(execution.standardOutput);
    if (!endsWith(text, "\n")) invalidOutput();
    text.remove_suffix(1);
    const char* mode;
    Json warning = nullptr;
    auto sentences = Json::array();
    if (consume(text, "【模型生成】")) {
        mode = "model";
        sentences = answerSentences(text, details);
    } else if (consume(text, "【图谱保底｜")) {
        mode = "fallback";
        const auto& issue = providerIssue(take(text, "】"));
        warning = {{"code", issue.code}, {"message", issue.message}};
        sentences = answerSentences(text, details);
    } else if (text == "知识图谱中无相关内容") {
        mode = "no-content";
    } else {
        invalidOutput();
    }
    Json result = nullptr;
    if (details.stockCount) {
        result = {{"id", "R1"}, {"stockCount", *details.stockCount}, {"stocks", std::move(details.stocks)}};
    }
    return {{"mode", mode}, {"text", text}, {"sentences", std::move(sentences)}, {"warning", std::move(warning)},
            {"evidence", std::move(details.evidence)}, {"result", std::move(result)},
            {"timings", {{"retrievalMs", details.retrievalMs ? Json(*details.retrievalMs) : Json(nullptr)},
                         {"modelCalls", std::move(details.modelCalls)}}}};
}

}  // namespace

QaSettings loadQaSettings(const fs::path& repository, const fs::path& explicitFile, Milliseconds timeout) {
    if (!explicitFile.empty()) return readConfigurationFile(explicitFile, timeout);
    bool fromEnvironment = false;
    ConfigValues values;
    for (std::size_t index = 0; index < configKeys.size(); ++index) {
        if (const auto* value = std::getenv(configKeys[index])) {
            fromEnvironment = true;
            values[index] = value;
        }
    }
    if (fromEnvironment) return validateConfiguration(values, timeout);
    std::error_code error;
    const auto official = repository / ".env.deepseek";
    if (fs::exists(official, error)) return readConfigurationFile(official, timeout);
    if (error) return {QaConfigStatus::invalid, timeout, {}};
    return readConfigurationFile(repository / ".env", timeout);
}

const char* qaConfigStatusName(QaConfigStatus status) {
    switch (status) {
        case QaConfigStatus::ready: return "ready";
        case QaConfigStatus::invalid: return "invalid";
        case QaConfigStatus::missing: return "missing";
    }
    throw std::logic_error("Unknown QA configuration status");
}

Response runQa(const AlgorithmExecutor& executor, const QaSettings& settings, const fs::path& data,
               const fs::path& run, const std::string& question) {
    std::ofstream input(run / "input.txt", std::ios::binary);
    input << question << '\n';
    input.close();
    if (!input) throw std::runtime_error("无法写入问答输入");
    const auto execution = executor.run(Stage::stockQa, run, {"--data-dir", data.string(), "--debug"},
                                        settings.environment, settings.timeout);
    const auto metrics = qaMetrics(execution);
    try {
        auto answer = readAnswer(execution);
        (void) answer.dump();
        return success(std::move(answer), metrics);
    } catch (const std::exception&) {
        throw ApiError(502, "QA_OUTPUT_INVALID", "第 21 关问答输出未通过解析校验", metrics);
    }
}

}  // namespace gui
