#include "graph.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace stockqa {
namespace {

constexpr std::string_view Separators = " \t\r";

template<typename ReadRow>
void readRows(std::istream& input, std::string_view filename, ReadRow readRow) {
    std::string line;
    for (std::size_t number = 1; std::getline(input, line); ++number) {
        std::string_view row(line);
        if (number == 1 && row.substr(0, 3) == "\xEF\xBB\xBF") {
            row.remove_prefix(3);
        }
        row = trim(row);
        if (!row.empty()) {
            readRow(row, number);
        }
    }
    if (input.bad() || !input.eof()) {
        throw std::runtime_error("读取 " + std::string(filename) + " 失败");
    }
}

std::runtime_error rowError(std::string_view filename, std::size_t number, std::string_view reason) {
    return std::runtime_error(std::string(filename) + " 第 " + std::to_string(number) + " 行"
                              + std::string(reason));
}

bool endsWith(std::string_view name, std::string_view suffix) {
    return name.size() > suffix.size() && name.substr(name.size() - suffix.size()) == suffix;
}

std::string lowerAscii(std::string_view input) {
    std::string result(input);
    for (auto& ch : result) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return result;
}

std::vector<std::string> alternateNames(std::string_view name, EntityType type) {
    if (type == EntityType::Exchange) {
        constexpr std::string_view groups[][3] = {
            {"上交所", "上海证券交易所", "沪交所"},
            {"深交所", "深圳证券交易所", "深圳交易所"},
            {"北交所", "北京证券交易所", "北京交易所"},
        };
        for (const auto& group : groups) {
            if (std::find(std::begin(group), std::end(group), name) != std::end(group)) {
                return {std::string(group[0]), std::string(group[1]), std::string(group[2])};
            }
        }
    }
    if (type == EntityType::City) {
        return {endsWith(name, "市") ? std::string(name.substr(0, name.size() - std::string_view("市").size()))
                                   : std::string(name) + "市"};
    }
    if (type == EntityType::Province) {
        constexpr std::string_view regions[][2] = {
            {"北京", "北京市"}, {"上海", "上海市"}, {"天津", "天津市"}, {"重庆", "重庆市"},
            {"内蒙古", "内蒙古自治区"}, {"广西", "广西壮族自治区"}, {"西藏", "西藏自治区"},
            {"宁夏", "宁夏回族自治区"}, {"新疆", "新疆维吾尔自治区"},
        };
        for (const auto& region : regions) {
            if (name == region[0] || name == region[1]) {
                return {std::string(region[name == region[0] ? 1 : 0])};
            }
        }
        return {endsWith(name, "省") ? std::string(name.substr(0, name.size() - std::string_view("省").size()))
                                   : std::string(name) + "省"};
    }
    if (type == EntityType::IndustryCode) {
        return {lowerAscii(name)};
    }
    return {};
}

bool asciiWord(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')
        || (ch >= '0' && ch <= '9') || ch == '_';
}

bool containsName(std::string_view question, std::string_view name) {
    for (auto pos = question.find(name); pos != std::string_view::npos;
         pos = question.find(name, pos + 1)) {
        const auto end = pos + name.size();
        if ((pos == 0 || !asciiWord(name.front()) || !asciiWord(question[pos - 1]))
            && (end == question.size() || !asciiWord(name.back()) || !asciiWord(question[end]))) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::string_view trim(std::string_view text) {
    constexpr std::string_view space = " \t\r\n";
    const auto first = text.find_first_not_of(space);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}

std::optional<Relation> relationNamed(std::string_view name) {
    for (std::size_t i = 0; i < Relations.size(); ++i) {
        if (Relations[i].name == name) {
            return static_cast<Relation>(i);
        }
    }
    return std::nullopt;
}

ALGraph::ALGraph(std::istream& entities, std::istream& triples) {
    readRows(entities, "entity.txt", [&](std::string_view row, std::size_t number) {
        const auto split = row.find_last_of(Separators);
        if (split == std::string_view::npos) {
            throw rowError("entity.txt", number, "缺少实体类型");
        }
        const auto kind = std::find(EntityNames.begin(), EntityNames.end(), row.substr(split + 1));
        if (kind == EntityNames.end()) {
            throw rowError("entity.txt", number, "的实体类型无效");
        }
        const auto type = static_cast<std::size_t>(kind - EntityNames.begin());
        const auto id = vertices_.size();
        const auto name = trim(row.substr(0, split));
        if (!index_[type].emplace(name, id).second) {
            throw rowError("entity.txt", number, "包含重复的实体名称和类型");
        }
        const auto entity = static_cast<EntityType>(type);
        vertices_.push_back({entity, std::string(name)});
        if (entity == EntityType::Stock) {
            stocks_.push_back(id);
        }
        for (const auto& alias : alternateNames(name, entity)) {
            if (alias != name || entity == EntityType::IndustryCode) {
                const auto [entry, inserted] = aliases_[type].try_emplace(alias, id);
                if (!inserted) {
                    entry->second.reset();
                }
            }
        }
    });

    readRows(triples, "relation.txt", [&](std::string_view row, std::size_t number) {
        const auto triple = resolveTriple(row, number);
        const auto id = tripleCount() + 1;
        addArc(triple.head, triple.tail, triple.relationship, id);
        addArc(triple.tail, triple.head, triple.relationship, id);
        usedRelations_[static_cast<std::size_t>(triple.relationship)] = true;
    });
}

ALGraph ALGraph::load(const std::filesystem::path& directory) {
    const auto entityPath = directory / "entity.txt";
    const auto relationPath = directory / "relation.txt";
    std::ifstream entities(entityPath, std::ios::binary);
    if (!entities) {
        throw std::runtime_error("无法打开 " + entityPath.string());
    }
    std::ifstream triples(relationPath, std::ios::binary);
    if (!triples) {
        throw std::runtime_error("无法打开 " + relationPath.string());
    }
    return ALGraph(entities, triples);
}

std::optional<VertexId> ALGraph::findExact(std::string_view name, EntityType type) const {
    const auto& table = index_.at(static_cast<std::size_t>(type));
    const auto entry = table.find(std::string(name));
    return entry == table.end() ? std::nullopt : std::optional<VertexId>(entry->second);
}

std::optional<VertexId> ALGraph::resolve(std::string_view name, EntityType type) const {
    name = trim(name);
    if (const auto exact = findExact(name, type)) {
        return exact;
    }
    const auto& table = aliases_.at(static_cast<std::size_t>(type));
    const auto key = type == EntityType::IndustryCode ? lowerAscii(name) : std::string(name);
    const auto entry = table.find(key);
    return entry == table.end() ? std::nullopt : entry->second;
}

bool ALGraph::mentioned(VertexId id, std::string_view question) const {
    const auto& node = vertex(id);
    if (node.entity == EntityType::IndustryCode) {
        return containsName(lowerAscii(question), lowerAscii(node.info));
    }
    if (containsName(question, node.info)) {
        return true;
    }
    for (const auto& alias : alternateNames(node.info, node.entity)) {
        if (containsName(question, alias) && resolve(alias, node.entity) == id) {
            return true;
        }
    }
    return false;
}

Triple ALGraph::resolveTriple(std::string_view row, std::size_t number) const {
    // 两端实体可以包含空格。仅接受能按关系定位两个正确类型端点的分隔位置。
    std::optional<Triple> triple;
    auto split = row.find_first_of(Separators);
    while (split != std::string_view::npos) {
        const auto label = row.find_first_not_of(Separators, split);
        const auto end = row.find_first_of(Separators, label);
        if (end == std::string_view::npos) {
            break;
        }
        if (const auto relation = relationNamed(row.substr(label, end - label))) {
            const auto head = findExact(trim(row.substr(0, split)), EntityType::Stock);
            const auto tail = findExact(trim(row.substr(end)), describe(*relation).tailType);
            if (head && tail) {
                if (triple) {
                    throw rowError("relation.txt", number, "的三元组有多个合法分隔位置");
                }
                triple = Triple{*head, *relation, *tail};
            }
        }
        split = end;
    }
    if (!triple) {
        throw rowError("relation.txt", number, "的三元组无效，需检查关系与头尾实体类型");
    }
    return *triple;
}

void ALGraph::addArc(VertexId first, VertexId second, Relation relation, EvidenceId id) {
    auto& head = vertices_.at(first).firstarc;
    arcs_.push_back({second, relation, id, head});
    head = &arcs_.back();
}

Triple ALGraph::evidence(EvidenceId id) const {
    if (id == 0 || id > tripleCount()) {
        throw std::out_of_range("无效的图谱证据编号");
    }
    const auto& forward = arcs_[2 * (id - 1)];
    const auto& reverse = arcs_[2 * (id - 1) + 1];
    return {reverse.adjvex, forward.relationship, forward.adjvex};
}

std::size_t ALGraph::entityTypeCount() const {
    return static_cast<std::size_t>(std::count_if(index_.begin(), index_.end(),
                                                [](const auto& table) { return !table.empty(); }));
}

std::size_t ALGraph::relationTypeCount() const {
    return static_cast<std::size_t>(std::count(usedRelations_.begin(), usedRelations_.end(), true));
}

}  // namespace stockqa
