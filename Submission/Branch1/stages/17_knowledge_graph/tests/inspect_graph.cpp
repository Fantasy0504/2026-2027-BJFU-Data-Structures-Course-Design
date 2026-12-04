#define main standalone_main
#include "../基于邻接表的股票知识图谱构建.cpp"
#undef main

#include <cassert>
#include <iterator>

void Write(const char* filename, const char* text) {
    std::ofstream output(filename, std::ios::binary);
    output << text;
    output.close();
    assert(output);
}

std::string Serialize(ALGraph& graph) {
    std::ofstream output("inspect_output.txt", std::ios::binary);
    PrintGraph(graph, output);
    output.close();
    assert(output);
    std::ifstream input("inspect_output.txt", std::ios::binary);
    assert(input);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

int main(int argc, char* argv[]) {
    ALGraph graph;
    InitALGraph(graph);
    std::ofstream unused;

    if (argc == 2 && std::string_view(argv[1]) == "--course") {
        CreateAdjList(graph, "entity.txt");
        CreateUDG(graph, "relation.txt", unused);
        assert(graph.vexnum == 71 && graph.arcnum == 216);
        assert(LocateVex(graph, "样例星桥") == 0);
        assert(graph.vertices[0].entity == 0 && graph.vertices[0].firstarc != nullptr);
        assert(LocateVex(graph, "不存在") == -1);
        ClearArcs(graph);
        assert(graph.arcnum == 0);
        std::cout << "合成图谱的顶点数、弧数、实体查找和类型下标通过内部检查\n";
        return 0;
    }

    ArcNode sentinel{0, 0, nullptr};
    graph.vertices[0].firstarc = &sentinel;
    Write("inspect_entities.txt", "甲 股票简称\n乙 机构\n甲 行业大类\n空 城市\n");
    CreateAdjList(graph, "inspect_entities.txt");
    assert(graph.vexnum == 4 && graph.arcnum == 0);
    assert(LocateVex(graph, "甲") == 0 && LocateVex(graph, "不存在") == -1);
    assert(graph.vertices[2].entity == 4);
    for (int index = 0; index < graph.vexnum; ++index) {
        assert(graph.vertices[index].firstarc == nullptr);
    }

    Write("inspect_relations.txt", "甲 所属机构 乙\n乙 位于城市 甲\n甲 上市于 甲\n甲 所属机构 乙\n");
    CreateUDG(graph, "inspect_relations.txt", unused);
    assert(graph.arcnum == 8);
    assert(graph.vertices[0].firstarc->adjvex == 1 && graph.vertices[0].firstarc->relationship == 0);
    auto* head = graph.vertices[0].firstarc;
    const std::string expected = "甲 0 乙\n甲 1 甲\n甲 1 甲\n甲 6 乙\n甲 0 乙\n乙 0 甲\n乙 6 甲\n乙 0 甲\n";
    assert(Serialize(graph) == expected);
    assert(graph.vertices[0].firstarc == head);

    Write("inspect_bad_relations.txt", "甲 所属机构 乙\n甲 上市于 不存在\n");
    try {
        CreateUDG(graph, "inspect_bad_relations.txt", unused);
        assert(false);
    } catch (const std::runtime_error&) {
        assert(graph.arcnum == 8 && graph.vertices[0].firstarc == head);
        assert(Serialize(graph) == expected);
    }
    Write("inspect_bad_entities.txt", "甲 股票简称\n乙 未知类型\n");
    try {
        CreateAdjList(graph, "inspect_bad_entities.txt");
        assert(false);
    } catch (const std::runtime_error&) {
        assert(graph.vexnum == 4 && graph.arcnum == 8 && graph.vertices[0].firstarc == head);
    }

    CreateUDG(graph, "inspect_relations.txt", unused);
    assert(graph.arcnum == 8 && Serialize(graph) == expected);
    Write("inspect_empty.txt", "");
    CreateAdjList(graph, "inspect_empty.txt");
    assert(graph.vexnum == 0 && graph.arcnum == 0 && Serialize(graph).empty());
    std::cout << "空弧指针、首次同名查找、双向头插、自环、重边和重建回归通过\n";
}
