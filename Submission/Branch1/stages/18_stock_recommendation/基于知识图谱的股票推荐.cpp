#include <cstddef>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// 本地独立版的图结构和类型表。
constexpr int MVNum = 30000;

std::string Relationship[] = {
    "所属机构", "上市于", "具有行业编码", "属于行业大类", "属于行业二级类",
    "位于省份", "位于城市", "具有注册地址", "主营业务为",
};

std::string Entity[] = {
    "股票简称", "机构", "上市交易所", "行业编码", "行业大类",
    "行业二级类", "省份", "城市", "地址", "主营业务",
};

struct ArcNode {
    int adjvex;
    int relationship;
    ArcNode* nextarc;
};

struct VNode {
    int entity;
    std::string info;
    ArcNode* firstarc;
};

struct ALGraph {
    VNode vertices[MVNum];
    int vexnum;
    int arcnum;
};

void InitALGraph(ALGraph& G) {
    G.vexnum = 0;
    G.arcnum = 0;
}

// 从课程数据构建邻接表。
int LocateVex(ALGraph& G, std::string str) {
    for (int index = 0; index < G.vexnum; ++index) {
        if (G.vertices[index].info == str) {
            return index;
        }
    }
    return -1;
}

namespace {

constexpr std::string_view separators = " \t\r";

std::string_view Trim(std::string_view field) {
    const auto start = field.find_first_not_of(separators);
    if (start == std::string_view::npos) {
        return {};
    }
    return field.substr(start, field.find_last_not_of(separators) - start + 1);
}

template<std::size_t count>
int TypeIndex(const std::string (&names)[count], std::string_view name) {
    for (std::size_t index = 0; index < count; ++index) {
        if (std::string_view(names[index]) == name) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

template<typename HandleRow>
void ReadRows(const std::string& filename, HandleRow handleRow) {
    std::ifstream input(filename, std::ios::binary);
    if (!input) {
        throw std::runtime_error("无法打开输入文件 " + filename);
    }
    std::size_t number = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++number;
        std::string_view row(line);
        if (number == 1 && row.substr(0, 3) == "\xEF\xBB\xBF") {
            row.remove_prefix(3);
        }
        row = Trim(row);
        if (!row.empty()) {
            handleRow(row, number);
        }
    }
    if (input.bad() || !input.eof()) {
        throw std::runtime_error("读取输入文件 " + filename + " 失败");
    }
}

void ClearArcs(ALGraph& G) noexcept {
    for (int index = 0; index < G.vexnum; ++index) {
        auto& head = G.vertices[index].firstarc;
        while (head != nullptr) {
            auto* arc = head;
            head = arc->nextarc;
            delete arc;
        }
    }
    G.arcnum = 0;
}

struct Triple {
    int first;
    int relationship;
    int second;
};

Triple ResolveTriple(ALGraph& G, std::string_view row) {
    // 两端内容可以含空格，用已知的关系名及两个已有顶点确定分隔位置。
    auto split = row.find_first_of(separators);
    while (split != std::string_view::npos) {
        const auto label = row.find_first_not_of(separators, split);
        const auto end = row.find_first_of(separators, label);
        if (end == std::string_view::npos) {
            break;
        }
        const int relationship = TypeIndex(Relationship, row.substr(label, end - label));
        if (relationship >= 0) {
            const int first = LocateVex(G, std::string(Trim(row.substr(0, split))));
            const int second = LocateVex(G, std::string(Trim(row.substr(end))));
            if (first >= 0 && second >= 0) {
                return {first, relationship, second};
            }
        }
        split = end;
    }
    return {-1, -1, -1};
}

}  // namespace

void CreateAdjList(ALGraph& G, std::string filename) {
    std::vector<VNode> vertices;
    ReadRows(filename, [&](std::string_view row, std::size_t number) {
        const auto split = row.find_last_of(separators);
        if (split == std::string_view::npos) {
            throw std::runtime_error(filename + " 第 " + std::to_string(number) + " 行缺少实体类型");
        }
        const int entity = TypeIndex(Entity, row.substr(split + 1));
        if (entity < 0) {
            throw std::runtime_error(filename + " 第 " + std::to_string(number) + " 行实体类型无效");
        }
        if (vertices.size() >= static_cast<std::size_t>(MVNum)) {
            throw std::length_error(filename + " 超过顶点表容量 " + std::to_string(MVNum));
        }
        vertices.push_back({entity, std::string(Trim(row.substr(0, split))), nullptr});
    });

    ClearArcs(G);
    G.vexnum = static_cast<int>(vertices.size());
    for (int index = 0; index < G.vexnum; ++index) {
        G.vertices[index] = std::move(vertices[static_cast<std::size_t>(index)]);
    }
}

void CreateUDG(ALGraph& G, std::string filename, std::ofstream&) {
    std::vector<ArcNode*> heads(static_cast<std::size_t>(G.vexnum), nullptr);
    std::vector<std::unique_ptr<ArcNode>> arcs;
    const auto addArc = [&](int first, int second, int relationship) {
        auto& head = heads[static_cast<std::size_t>(first)];
        arcs.push_back(std::make_unique<ArcNode>(ArcNode{second, relationship, head}));
        head = arcs.back().get();
    };

    ReadRows(filename, [&](std::string_view row, std::size_t number) {
        const auto triple = ResolveTriple(G, row);
        if (triple.relationship < 0) {
            throw std::runtime_error(filename + " 第 " + std::to_string(number) + " 行三元组无效");
        }
        if (arcs.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) - 2) {
            throw std::length_error(filename + " 中的弧数超出范围");
        }
        addArc(triple.first, triple.second, triple.relationship);
        addArc(triple.second, triple.first, triple.relationship);
    });

    // 文件读取成功后再替换图中的弧链。
    ClearArcs(G);
    for (int index = 0; index < G.vexnum; ++index) {
        G.vertices[index].firstarc = heads[static_cast<std::size_t>(index)];
    }
    G.arcnum = static_cast<int>(arcs.size());
    for (auto& arc : arcs) {
        static_cast<void>(arc.release());
    }
}

// 平台提交片段的函数。
void SearchByEntity(ALGraph& G, const std::string& entityName, std::ofstream& fout) {
    const int source = LocateVex(G, entityName);
    if (source < 0) {
        fout << "Entity not found.\n";
        return;
    }

    constexpr int stockType = 0;
    std::vector<bool> recommended(static_cast<std::size_t>(G.vexnum), false);
    for (const auto* arc = G.vertices[source].firstarc; arc != nullptr; arc = arc->nextarc) {
        const int neighbor = arc->adjvex;
        if (G.vertices[neighbor].entity == stockType) {
            recommended[static_cast<std::size_t>(neighbor)] = true;
        }
    }

    // 按顶点表顺序输出股票，每类属性保留其在弧链中的顺序。
    constexpr int relationshipCount = 9;
    for (int index = 0; index < G.vexnum; ++index) {
        if (!recommended[static_cast<std::size_t>(index)]) {
            continue;
        }
        const auto& stock = G.vertices[index];
        for (int relationship = relationshipCount - 1; relationship >= 0; --relationship) {
            for (const auto* arc = stock.firstarc; arc != nullptr; arc = arc->nextarc) {
                if (arc->relationship == relationship) {
                    fout << stock.info << "->" << Relationship[relationship] << "->"
                         << G.vertices[arc->adjvex].info << '\n';
                }
            }
        }
    }
}

// 本地独立版文件入口。
int main() {
    try {
        std::ifstream input("input.txt", std::ios::binary);
        if (!input) {
            throw std::runtime_error("无法打开输入文件 input.txt");
        }
        std::string query;
        std::getline(input, query);
        if (input.bad() || (!input && !input.eof())) {
            throw std::runtime_error("读取输入文件 input.txt 失败");
        }
        if (query.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            query.erase(0, 3);
        }

        ALGraph G;
        InitALGraph(G);
        struct GraphCleanup {
            ALGraph& graph;
            ~GraphCleanup() { ClearArcs(graph); }
        } cleanup{G};

        CreateAdjList(G, "entity.txt");
        std::ofstream output;
        CreateUDG(G, "relation.txt", output);
        output.open("result.txt", std::ios::binary);
        if (!output) {
            throw std::runtime_error("无法打开输出文件 result.txt");
        }
        SearchByEntity(G, std::string(Trim(query)), output);
        output.close();
        if (!output) {
            throw std::runtime_error("写入 result.txt 失败");
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
