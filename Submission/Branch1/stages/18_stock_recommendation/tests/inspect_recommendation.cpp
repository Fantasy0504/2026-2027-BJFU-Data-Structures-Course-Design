#define main standalone_main
#include "../基于知识图谱的股票推荐.cpp"
#undef main

#include <cassert>
#include <iterator>

std::string Result(ALGraph& graph, const std::string& query) {
    std::ofstream output("inspect_result.txt", std::ios::binary);
    assert(output);
    SearchByEntity(graph, query, output);
    output.close();
    assert(output);
    std::ifstream input("inspect_result.txt", std::ios::binary);
    assert(input);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

int main() {
    ALGraph graph;
    InitALGraph(graph);
    const VNode vertices[] = {
        {6, "条件", nullptr}, {5, "条件", nullptr},
        {0, "甲", nullptr}, {0, "乙", nullptr}, {0, "丙", nullptr},
        {1, "桥", nullptr}, {7, "城市", nullptr}, {1, "总部", nullptr},
        {9, "业务甲", nullptr}, {9, "业务乙", nullptr}, {6, "孤立", nullptr},
    };
    graph.vexnum = static_cast<int>(std::size(vertices));
    for (int index = 0; index < graph.vexnum; ++index) {
        graph.vertices[index] = vertices[index];
    }

    ArcNode firstStock{2, 5, nullptr};
    ArcNode duplicate{2, 3, &firstStock};
    ArcNode bridge{5, 0, &duplicate};
    ArcNode secondStock{3, 5, &bridge};
    ArcNode otherStock{4, 5, nullptr};
    graph.vertices[0].firstarc = &secondStock;
    graph.vertices[1].firstarc = &otherStock;

    ArcNode businessA{8, 8, nullptr};
    ArcNode province{0, 5, &businessA};
    ArcNode city{6, 6, &province};
    ArcNode businessB{9, 8, &city};
    ArcNode company{7, 0, &businessB};
    graph.vertices[2].firstarc = &company;
    ArcNode secondProvince{0, 5, nullptr};
    graph.vertices[3].firstarc = &secondProvince;
    ArcNode thirdCompany{5, 0, nullptr};
    graph.vertices[4].firstarc = &thirdCompany;
    ArcNode viaBridge{4, 0, nullptr};
    graph.vertices[5].firstarc = &viaBridge;

    const std::string expected = "甲->主营业务为->业务乙\n甲->主营业务为->业务甲\n"
                                 "甲->位于城市->城市\n甲->位于省份->条件\n甲->所属机构->总部\n"
                                 "乙->位于省份->条件\n";
    assert(Result(graph, "条件") == expected);
    assert(Result(graph, "桥") == "丙->所属机构->桥\n");
    assert(Result(graph, "甲").empty());
    assert(Result(graph, "孤立").empty());
    assert(Result(graph, "不存在") == "Entity not found.\n");
    assert(Result(graph, "条件") == expected);
    assert(graph.vertices[0].firstarc == &secondStock && graph.vertices[2].firstarc == &company);
    std::cout << "首个同名实体、直接邻接、股票去重、属性顺序和重复查询通过\n";
}
