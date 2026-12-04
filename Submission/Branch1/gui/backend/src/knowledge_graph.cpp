#include "knowledge_graph.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <string_view>

namespace gui {
namespace {

namespace fs = std::filesystem;
using namespace std::string_view_literals;

constexpr std::array relationNames{
    "所属机构"sv, "上市于"sv, "具有行业编码"sv, "属于行业大类"sv, "属于行业二级类"sv,
    "位于省份"sv, "位于城市"sv, "具有注册地址"sv, "主营业务为"sv,
};
constexpr std::array entityTypes{
    "股票简称"sv, "机构"sv, "上市交易所"sv, "行业编码"sv, "行业大类"sv,
    "行业二级类"sv, "省份"sv, "城市"sv, "地址"sv, "主营业务"sv,
};
constexpr auto separators = " \t\r"sv;

std::string_view trim(std::string_view value) {
    const auto first = value.find_first_not_of(separators);
    return first == value.npos ? std::string_view{} : value.substr(first, value.find_last_not_of(separators) - first + 1);
}

std::string_view withoutBom(std::string_view value) {
    return value.substr(0, 3) == "\xef\xbb\xbf"sv ? value.substr(3) : value;
}

std::ifstream openGraphData(const fs::path& path) {
    std::error_code error;
    const bool regular = fs::is_regular_file(path, error);
    std::ifstream input;
    if (regular && fs::file_size(path, error) <= artifactLimit && !error) {
        input.open(path, std::ios::binary);
    }
    if (!input.is_open()) {
        throw ApiError(503, "DATA_UNAVAILABLE", "课程图谱文件 " + path.filename().string() + " 缺失、无法读取或过大");
    }
    return input;
}

struct Catalog {
    struct Vertex {
        std::string name;
        std::string type;
    };
    std::vector<Vertex> vertices;
    std::map<std::string, std::size_t, std::less<>> firstByName;

    std::optional<std::size_t> find(std::string_view name) const {
        const auto entry = firstByName.find(name);
        return entry == firstByName.end() ? std::nullopt : std::optional{entry->second};
    }

    Json vertex(std::size_t id) const {
        return {{"id", id}, {"name", vertices.at(id).name}, {"type", vertices.at(id).type}};
    }
};

Catalog readCatalog(const fs::path& path) {
    auto input = openGraphData(path);
    Catalog catalog;
    std::string line;
    bool firstLine = true;
    while (std::getline(input, line)) {
        const auto row = trim(firstLine ? withoutBom(line) : std::string_view(line));
        firstLine = false;
        if (row.empty()) continue;
        const auto split = row.find_last_of(separators);
        if (split == row.npos) {
            throw ApiError(503, "DATA_UNAVAILABLE", "课程实体文件 entity.txt 缺少实体类型");
        }
        const auto type = row.substr(split + 1);
        if (std::find(entityTypes.begin(), entityTypes.end(), type) == entityTypes.end()) {
            throw ApiError(503, "DATA_UNAVAILABLE", "课程实体文件 entity.txt 格式无效");
        }
        std::string name(trim(row.substr(0, split)));
        try {
            (void) Json(name).dump();
        } catch (const Json::exception&) {
            throw ApiError(503, "DATA_UNAVAILABLE", "课程实体文件 entity.txt 不是有效的 UTF-8");
        }
        catalog.firstByName.try_emplace(name, catalog.vertices.size());
        catalog.vertices.push_back({std::move(name), std::string(type)});
    }
    if (input.bad() || !input.eof()) {
        throw ApiError(503, "DATA_UNAVAILABLE", "无法读取课程实体文件 entity.txt");
    }
    return catalog;
}

void linkGraphData(const fs::path& data, const fs::path& run) {
    for (const auto* name : {"entity.txt", "relation.txt"}) {
        const auto source = data / name;
        (void) openGraphData(source);
        fs::create_symlink(source, run / name);
    }
}

Json execute(const AlgorithmExecutor& executor, Stage stage, const fs::path& run,
             const std::vector<std::string>& lines) {
    std::ofstream input(run / "input.txt", std::ios::binary);
    for (const auto& line : lines) {
        input << line << '\n';
    }
    input.close();
    if (!input) throw std::runtime_error("无法写入图谱实验输入");
    return checkedExecutionMetrics(stage, executor.run(stage, run));
}

template <typename Decode>
Response readResult(const fs::path& run, const Json& metrics, Decode decode) {
    try {
        const auto path = run / "result.txt";
        if (!fs::is_regular_file(fs::symlink_status(path)) || fs::file_size(path) > artifactLimit) {
            throw std::runtime_error("图谱实验结果文件无效");
        }
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("无法读取图谱实验结果");
        auto data = decode(input);
        if (input.bad()) throw std::runtime_error("读取图谱实验结果失败");
        (void) data.dump();
        return success(std::move(data), metrics);
    } catch (const ApiError&) {
        throw;
    } catch (const std::exception&) {
        throw ApiError(502, "ALGORITHM_FAILED", "课程图谱实验输出未通过校验", metrics);
    }
}

struct Arc {
    std::size_t from;
    std::size_t to;
    std::size_t relation;
};

using Delimiters = std::array<std::string, relationNames.size()>;

Delimiters arcDelimiters(bool numeric) {
    Delimiters result;
    for (std::size_t id = 0; id < result.size(); ++id) {
        result[id] = numeric ? " " + std::to_string(id) + " "
                             : "->" + std::string(relationNames[id]) + "->";
    }
    return result;
}

Arc decodeArc(std::string_view line, const Catalog& catalog, const Delimiters& delimiters) {
    std::optional<Arc> arc;
    for (std::size_t id = 0; id < delimiters.size(); ++id) {
        const auto& delimiter = delimiters[id];
        for (auto split = line.find(delimiter); split != line.npos; split = line.find(delimiter, split + 1)) {
            const auto from = catalog.find(line.substr(0, split));
            const auto to = catalog.find(line.substr(split + delimiter.size()));
            if (from && to) {
                if (arc) throw std::runtime_error("弧线端点无法唯一解析");
                arc = Arc{*from, *to, id};
            }
        }
    }
    if (!arc) throw std::runtime_error("弧线记录无效");
    return *arc;
}

Json relation(std::size_t id) {
    return {{"id", id}, {"name", relationNames.at(id)}};
}

Json describeArc(const Catalog& catalog, const Arc& arc) {
    return {{"from", catalog.vertex(arc.from)}, {"to", catalog.vertex(arc.to)}, {"relation", relation(arc.relation)}};
}

bool onPage(std::size_t index, Pagination page) {
    return index >= page.offset() && index - page.offset() < page.pageSize;
}

Json pageResult(Json data, Json items, std::size_t total, Pagination page) {
    data["items"] = std::move(items);
    data["total"] = total;
    data["page"] = page.page;
    data["pageSize"] = page.pageSize;
    return data;
}

}  // namespace

Json listGraphEntities(const fs::path& data, const std::string& query, Pagination page) {
    const auto catalog = readCatalog(data / "entity.txt");
    auto items = Json::array();
    auto relations = Json::array();
    std::size_t total = 0;
    for (std::size_t id = 0; id < catalog.vertices.size(); ++id) {
        if (catalog.vertices[id].name.find(query) == std::string::npos) continue;
        if (onPage(total++, page)) {
            items.push_back(catalog.vertex(id));
        }
    }
    for (std::size_t id = 0; id < relationNames.size(); ++id) {
        relations.push_back(relation(id));
    }
    return pageResult({{"query", query}, {"vertexCount", catalog.vertices.size()}, {"relations", std::move(relations)}},
                      std::move(items), total, page);
}

Response runGraphText(const AlgorithmExecutor& executor, Stage stage, const fs::path& run,
                      const std::vector<std::string>& lines) {
    const auto metrics = execute(executor, stage, run, lines);
    return readResult(run, metrics, [&](std::istream& input) {
        const bool recognizing = stage == Stage::entityRecognition;
        const auto noMatch = recognizing ? "无匹配"sv : "实体之间不存在关系"sv;
        std::string line;
        if (!std::getline(input, line)) throw std::runtime_error("实体实验缺少结果");
        auto items = Json::array();
        if (line == noMatch && input.peek() == std::char_traits<char>::eof()) {
            return Json{{"items", std::move(items)}, {"total", 0}, {"nativeMessage", line}};
        }
        if (recognizing) {
            do {
                if (line.empty()) throw std::runtime_error("实体识别结果为空行");
                items.push_back(line);
            } while (std::getline(input, line));
        } else {
            const std::string first(withoutBom(lines.at(0)));
            const auto& second = lines.at(1);
            const auto prefix = first + '-';
            const auto suffix = '-' + second;
            do {
                const std::string_view row(line);
                if (row.size() <= prefix.size() + suffix.size() || row.substr(0, prefix.size()) != prefix ||
                    row.substr(row.size() - suffix.size()) != suffix) {
                    throw std::runtime_error("关系抽取结果的实体不一致");
                }
                const auto label = row.substr(prefix.size(), row.size() - prefix.size() - suffix.size());
                items.push_back({{"first", first}, {"relation", label}, {"second", second}});
            } while (std::getline(input, line));
        }
        const auto total = items.size();
        return Json{{"items", std::move(items)}, {"total", total}, {"nativeMessage", nullptr}};
    });
}

Response queryGraph(const AlgorithmExecutor& executor, const fs::path& data, const fs::path& run,
                    const GraphSelection& selection, Pagination page) {
    linkGraphData(data, run);
    const auto metrics = execute(executor, Stage::graphConstruction, run, {});
    return readResult(run, metrics, [&](std::istream& input) {
        const auto catalog = readCatalog(run / "entity.txt");
        auto center = selection.id ? selection.id : catalog.find(selection.entity);
        if (center && *center >= catalog.vertices.size()) center.reset();
        const auto delimiters = arcDelimiters(true);
        std::size_t directedArcCount = 0;
        std::size_t total = 0;
        auto items = Json::array();
        std::string line;
        while (std::getline(input, line)) {
            const auto arc = decodeArc(line, catalog, delimiters);
            ++directedArcCount;
            if (center != arc.from || (selection.relation && arc.relation != *selection.relation)) continue;
            if (onPage(total++, page)) {
                items.push_back(describeArc(catalog, arc));
            }
        }
        return pageResult({{"center", center ? catalog.vertex(*center) : Json(nullptr)},
                           {"vertexCount", catalog.vertices.size()}, {"directedArcCount", directedArcCount}},
                          std::move(items), total, page);
    });
}

Response recommendGraphStocks(const AlgorithmExecutor& executor, const fs::path& data, const fs::path& run,
                              const std::string& entity, Pagination page) {
    linkGraphData(data, run);
    const auto metrics = execute(executor, Stage::stockRecommendation, run, {entity});
    return readResult(run, metrics, [&](std::istream& input) {
        const auto catalog = readCatalog(run / "entity.txt");
        const auto source = catalog.find(trim(withoutBom(entity)));
        auto items = Json::array();
        std::string line;
        if (!source) {
            if (!std::getline(input, line) || line != "Entity not found." || input.peek() != std::char_traits<char>::eof()) {
                throw std::runtime_error("课程推荐程序未返回未找到实体提示");
            }
            return pageResult({{"entity", nullptr}, {"nativeMessage", line}}, std::move(items), 0, page);
        }

        const auto delimiters = arcDelimiters(false);
        std::vector<std::vector<Arc>> groups;
        while (std::getline(input, line)) {
            const auto arc = decodeArc(line, catalog, delimiters);
            if (catalog.vertices[arc.from].type != entityTypes.front()) {
                throw std::runtime_error("推荐结果含有非股票实体");
            }
            if (groups.empty() || groups.back().front().from != arc.from) {
                groups.emplace_back();
            }
            groups.back().push_back(arc);
        }
        for (std::size_t index = 0; index < groups.size(); ++index) {
            const auto& arcs = groups[index];
            if (!onPage(index, page)) continue;
            auto evidence = Json::array();
            auto attributes = Json::array();
            for (const auto& arc : arcs) {
                auto item = describeArc(catalog, arc);
                if (arc.to == *source) evidence.push_back(item);
                attributes.push_back(std::move(item));
            }
            if (evidence.empty()) throw std::runtime_error("推荐结果缺少连接查询实体的关系");
            items.push_back({{"stock", catalog.vertex(arcs.front().from)}, {"evidence", std::move(evidence)},
                             {"attributes", std::move(attributes)}});
        }
        return pageResult({{"entity", catalog.vertex(*source)}, {"nativeMessage", nullptr}},
                          std::move(items), groups.size(), page);
    });
}

}  // namespace gui
