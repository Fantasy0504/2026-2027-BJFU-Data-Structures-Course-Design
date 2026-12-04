#include <cstddef>
#include <fstream>
#include <string>
#include <vector>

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
