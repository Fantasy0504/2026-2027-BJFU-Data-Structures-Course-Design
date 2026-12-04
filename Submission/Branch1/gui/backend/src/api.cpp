#include "api.hpp"

#include "data.hpp"
#include "parallel_analysis.hpp"
#include "qa.hpp"

#include <charconv>
#include <limits>
#include <map>
#include <string_view>
#include <vector>

namespace gui {
namespace {

using Params = std::map<std::string, std::string>;

ApiError invalid(std::string reason) {
    return {400, "INVALID_PARAMETER", std::move(reason)};
}

Response wrongMethod(std::string allowed) {
    auto result = failure(405, "METHOD_NOT_ALLOWED", "此接口不支持该 HTTP 方法");
    result.allow = std::move(allowed);
    return result;
}

int hexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

std::string decode(std::string_view encoded, bool query, bool allowTab = false) {
    std::string result;
    result.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        char ch = encoded[i];
        if (ch == '%') {
            if (i + 2 >= encoded.size() || hexDigit(encoded[i + 1]) < 0 || hexDigit(encoded[i + 2]) < 0) {
                throw invalid("URL 编码无效");
            }
            ch = static_cast<char>(hexDigit(encoded[i + 1]) * 16 + hexDigit(encoded[i + 2]));
            i += 2;
        } else if (ch == '+' && query) {
            ch = ' ';
        }
        result.push_back(ch);
    }
    if (!validText(result, allowTab)) {
        throw invalid("参数含有无效控制字符");
    }
    try {
        (void) Json(result).dump();
    } catch (const Json::exception&) {
        throw invalid("参数必须为有效 UTF-8");
    }
    return result;
}

Params parameters(std::string_view query, std::string_view keyAllowingTab = {}) {
    Params result;
    while (!query.empty()) {
        const auto ampersand = query.find('&');
        const auto pair = query.substr(0, ampersand);
        const auto equals = pair.find('=');
        if (equals == std::string_view::npos) {
            throw invalid("查询参数需要键和值");
        }
        auto key = decode(pair.substr(0, equals), true);
        auto value = decode(pair.substr(equals + 1), true, key == keyAllowingTab);
        if (key.empty() || value.size() > 512 || !result.emplace(std::move(key), std::move(value)).second) {
            throw invalid("查询参数无效或重复");
        }
        query = ampersand == std::string_view::npos ? std::string_view{} : query.substr(ampersand + 1);
    }
    return result;
}

std::string get(const Params& params, const char* key) {
    const auto found = params.find(key);
    return found == params.end() ? std::string{} : found->second;
}

std::size_t positive(std::string_view input, std::size_t maximum) {
    std::size_t value = 0;
    const auto end = input.data() + input.size();
    const auto parsed = std::from_chars(input.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || value < 1 || value > maximum) {
        throw invalid("请输入有效的正整数");
    }
    return value;
}

Pagination pages(const Params& query, std::size_t defaultSize, std::size_t maxSize) {
    const auto page = query.find("page");
    const auto size = query.find("pageSize");
    return {page == query.end() ? 1 : positive(page->second, 1000000),
            size == query.end() ? defaultSize : positive(size->second, maxSize)};
}

std::optional<std::size_t> graphIndex(const Params& params, const char* key, std::size_t maximum) {
    const auto entry = params.find(key);
    if (entry == params.end()) return std::nullopt;
    const auto& text = entry->second;
    std::size_t value = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || value > maximum) {
        throw invalid(std::string(key) + " 必须为有效的非负整数");
    }
    return value;
}

std::string singleLine(const Json& body, const char* key, std::size_t limit) {
    const auto field = body.find(key);
    if (!body.is_object() || field == body.end() || !field->is_string()) {
        throw invalid("请求体需要字符串字段 " + std::string(key));
    }
    const auto& line = field->get_ref<const std::string&>();
    if (line.size() > limit || !validText(line, true)) {
        throw invalid(std::string(key) + " 需要填写一行文本，且内容不能过长");
    }
    return line;
}

std::string tradingToken(const Params& params, const char* key, const char* label, bool required) {
    const auto value = params.find(key);
    if (required) {
        if (value == params.end() || !validTradingToken(value->second)) {
            throw invalid("请填写完整" + std::string(label) + "，使用单个值");
        }
        return value->second;
    }
    if (value != params.end()) {
        throw invalid(std::string(label) + "仅适用于对应关卡");
    }
    return {};
}

TradingFilter tradingFilter(const Params& params, Stage stage) {
    const bool daily = stage == Stage::mergeSort;
    auto date = get(params, "date");
    if (daily) {
        if (params.count("date") != 0) {
            throw invalid("第 14 关按行业汇总所有交易日");
        }
    } else {
        if (date.size() == 8) {
            date.insert(6, 1, '-');
            date.insert(4, 1, '-');
        }
        if (!validDate(date)) {
            throw invalid("请输入有效的交易日期，格式为 YYYY-MM-DD 或 YYYYMMDD");
        }
    }
    return {std::move(date), tradingToken(params, "city", "城市", stage == Stage::quickSort),
            tradingToken(params, "industryCode", "行业编码", stage == Stage::heapSort || daily)};
}

Stage parallelStage(const Params& params) {
    const auto number = positive(get(params, "stage"), static_cast<std::size_t>(Stage::treePrefix));
    if (number < static_cast<std::size_t>(Stage::sequentialReduction)) {
        throw invalid("请选择第 15 或 16 关的并行计算实验");
    }
    return static_cast<Stage>(number);
}

int tradeIdentifier(std::string_view value) {
    if (!value.empty() && value.front() == '+') {
        value.remove_prefix(1);
        if (value.empty() || value.front() == '-') {
            throw invalid("交易编号须为 32 位有符号整数");
        }
    }
    int id = 0;
    const auto end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, id);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw invalid("交易编号须为 32 位有符号整数");
    }
    return id;
}

std::vector<std::string_view> segments(std::string_view path) {
    std::vector<std::string_view> result;
    if (!path.empty() && path.front() == '/') {
        path.remove_prefix(1);
        while (!path.empty()) {
            const auto slash = path.find('/');
            result.push_back(path.substr(0, slash));
            path = slash == std::string_view::npos ? std::string_view{} : path.substr(slash + 1);
        }
    }
    return result;
}

}  // namespace

Response success(Json data, Json metrics) {
    return {200, {{"success", true}, {"data", std::move(data)}, {"error", nullptr},
                  {"metrics", std::move(metrics)}}, {}};
}

Response failure(int status, std::string code, std::string message, Json metrics) {
    return {status, {{"success", false}, {"data", nullptr},
                     {"error", {{"code", std::move(code)}, {"message", std::move(message)}}},
                     {"metrics", std::move(metrics)}}, {}};
}

Json checkedExecutionMetrics(Stage stage, const Execution& execution) {
    const Json metrics{{"stage", static_cast<int>(stage)}, {"durationMs", execution.elapsed.count()},
                       {"exitCode", execution.exitCode}};
    switch (execution.status) {
        case ProcessStatus::success:
            return metrics;
        case ProcessStatus::timedOut:
            throw ApiError(504, "ALGORITHM_TIMEOUT", "课程算法超过执行时限", metrics);
        case ProcessStatus::outputLimit:
            throw ApiError(502, "ALGORITHM_OUTPUT_LIMIT", "课程算法输出超过大小限制", metrics);
        case ProcessStatus::failed:
            if (execution.standardError.find("无法打开行情文件") != std::string::npos) {
                throw ApiError(503, "DATA_UNAVAILABLE", "课程算法所需的行情文件缺失或无法读取", metrics);
            }
            if (execution.standardError.find("cannot open trades.txt:") != std::string::npos ||
                execution.standardError.find("cannot open data file:") != std::string::npos) {
                throw ApiError(503, "DATA_UNAVAILABLE", "课程逐笔成交文件缺失或无法读取", metrics);
            }
            if (execution.standardError.find("turnover exceeds 64-bit range") != std::string::npos) {
                throw ApiError(422, "TURNOVER_OUT_OF_RANGE", "累计成交额超出课程程序的 64 位范围", metrics);
            }
            throw ApiError(502, "ALGORITHM_FAILED", "课程算法执行失败", metrics);
    }
    throw std::logic_error("未知的算法执行状态");
}

Api::Api(std::filesystem::path data, std::filesystem::path work, AlgorithmExecutor executor, QaSettings qa)
    : data_(std::make_unique<StockStore>(std::move(data), std::move(work), std::move(executor), std::move(qa))) {}

Api::~Api() = default;

Response Api::handle(const Request& request) const {
    try {
        const auto& method = request.method;
        const auto& path = request.path;
        if (path == "/api/health") {
            return method == "GET" ? success({{"status", "ok"}}) : wrongMethod("GET");
        }
        if (path == "/api/system/info") {
            return method == "GET" ? success(data_->info()) : wrongMethod("GET");
        }
        if (path == "/api/system/modules") {
            return method == "GET" ? success(data_->modules()) : wrongMethod("GET");
        }
        if (path == "/api/system/reset-data") {
            return method == "POST" ? success(data_->reset()) : wrongMethod("POST");
        }
        if (path == "/api/search") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query, "q");
            const auto number = get(query, "stage");
            if (number.empty()) throw invalid("请选择第 4–10 关的查找算法");
            const auto stage = static_cast<Stage>(positive(number, static_cast<std::size_t>(Stage::chaining)));
            const auto name = query.find("q");
            if (name == query.end()) throw invalid("请求必须包含查询参数 q");
            return data_->search(stage, name->second, pages(query, 20, 100));
        }
        if (path == "/api/trading/options") {
            return method == "GET" ? success(data_->tradingOptions()) : wrongMethod("GET");
        }
        if (path == "/api/trading") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query);
            const auto number = positive(get(query, "stage"), static_cast<std::size_t>(Stage::mergeSort));
            if (number < static_cast<std::size_t>(Stage::insertionSort)) {
                throw invalid("请选择第 11～14 关的交易统计算法");
            }
            const auto stage = static_cast<Stage>(number);
            return data_->trading(stage, tradingFilter(query, stage), pages(query, 20, 100));
        }
        if (path == "/api/parallel/evidence") {
            if (method != "GET") return wrongMethod("GET");
            return success(parallelEvidence(parallelStage(parameters(request.query))));
        }
        if (path == "/api/parallel") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query);
            return data_->parallel(parallelStage(query), tradeIdentifier(get(query, "tradeId")));
        }
        if (path == "/api/qa/status") {
            return method == "GET" ? success(data_->qaStatus()) : wrongMethod("GET");
        }
        if (path == "/api/qa") {
            if (method != "POST") return wrongMethod("POST");
            const auto body = Json::parse(request.body, nullptr, false);
            const auto question = singleLine(body, "question", 4096);
            const auto first = question.find_first_not_of(" \t");
            if (first == std::string::npos ||
                std::string_view(question).substr(first, question.find_last_not_of(" \t") - first + 1) == "exit") {
                throw invalid("请输入一个股票问题");
            }
            return data_->ask(question);
        }
        if (path == "/api/graph/recognize" || path == "/api/graph/extract") {
            if (method != "POST") return wrongMethod("POST");
            const auto body = Json::parse(request.body, nullptr, false);
            if (path == "/api/graph/recognize") {
                return data_->graphText(Stage::entityRecognition, {singleLine(body, "rule", 512),
                                                                  singleLine(body, "text", 7000)});
            }
            return data_->graphText(Stage::relationExtraction, {singleLine(body, "first", 512),
                                                                singleLine(body, "second", 512),
                                                                singleLine(body, "text", 7000)});
        }
        if (path == "/api/graph/entities") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query, "q");
            return success(data_->graphEntities(get(query, "q"), pages(query, 12, 50)));
        }
        if (path == "/api/graph/neighbors") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query, "entity");
            const auto id = graphIndex(query, "id", 1000000);
            if (id.has_value() == (query.count("entity") != 0)) {
                throw invalid("请提供实体名称 entity 或实体编号 id 中的一项");
            }
            return data_->graphNeighbors({get(query, "entity"), id, graphIndex(query, "relation", 8)},
                                         pages(query, 12, 50));
        }
        if (path == "/api/graph/recommendations") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query, "entity");
            if (!query.count("entity")) throw invalid("请求必须包含完整实体名称 entity");
            return data_->graphRecommendations(get(query, "entity"), pages(query, 12, 50));
        }
        if (path == "/api/stocks") {
            if (method != "GET") return wrongMethod("GET");
            const auto query = parameters(request.query);
            return success(data_->list({get(query, "q"), get(query, "city"), get(query, "industry"),
                                        get(query, "exchange")}, pages(query, 20, 100)));
        }

        const auto parts = segments(path);
        if ((parts.size() == 3 || parts.size() == 4) && parts[0] == "api" && parts[1] == "stocks") {
            if (parts.size() == 4 && parts[2] == "position") {
                if (method != "GET") return wrongMethod("GET");
                const auto pos = positive(parts[3], static_cast<std::size_t>(std::numeric_limits<int>::max()));
                return data_->position(pos, pages(parameters(request.query), 500, 500));
            }
            const auto code = decode(parts[2], false);
            if (!validStockCode(code)) {
                throw invalid("股票代码格式无效");
            }
            if (parts.size() == 4 && parts[3] == "history") {
                if (method != "GET") return wrongMethod("GET");
                const auto query = parameters(request.query);
                const HistoryRange dates{get(query, "from"), get(query, "to")};
                if ((!dates.from.empty() && !validDate(dates.from)) || (!dates.to.empty() && !validDate(dates.to)) ||
                    (!dates.from.empty() && !dates.to.empty() && dates.from > dates.to)) {
                    throw invalid("日期范围无效，请使用 YYYY-MM-DD 格式");
                }
                return success(data_->history(code, dates, pages(query, 500, 500)));
            }
            if (parts.size() == 3) {
                if (method == "GET") return success(data_->get(code));
                if (method == "DELETE") return data_->erase(code);
                if (method == "PATCH") {
                    const auto body = Json::parse(request.body, nullptr, false);
                    if (!body.is_object() || !body.contains("companyName") || !body.at("companyName").is_string()) {
                        throw invalid("请求体需要字符串字段 companyName");
                    }
                    const auto name = body.at("companyName").get<std::string>();
                    if (name.size() > 512 || !validText(name)) {
                        throw invalid("公司全称过长或含有无效控制字符");
                    }
                    return data_->rename(code, name);
                }
                return wrongMethod("GET, PATCH, DELETE");
            }
        }
        return failure(404, "NOT_FOUND", "API 路径不存在");
    } catch (const ApiError& error) {
        return failure(error.status, error.code, error.what(), error.metrics);
    } catch (const std::exception&) {
        return failure(500, "INTERNAL_ERROR", "后端无法完成此请求");
    }
}

}  // namespace gui
