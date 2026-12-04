#pragma once

#include "graph.h"

#include <map>

#include <nlohmann/json_fwd.hpp>

namespace stockqa {

enum class Intent { Attributes, List, Count, Recommend, OutOfScope };

struct Filter {
    Relation relation;
    VertexId entity;
};

struct QueryPlan {
    Intent intent = Intent::OutOfScope;
    std::optional<VertexId> stock;
    std::vector<Relation> relations;
    std::vector<Filter> filters;
};

// 键按教师文件的顶点顺序排列。值为支持该股票匹配的三元组编号。
using StockMatches = std::map<VertexId, std::vector<EvidenceId>>;

struct SearchResult {
    std::vector<EvidenceId> attributes;
    StockMatches stocks;
    bool empty() const { return attributes.empty() && stocks.empty(); }
};

const std::string& planningPrompt();
std::optional<QueryPlan> parsePlan(std::string_view response, const ALGraph& graph, std::string_view question);
std::string_view intentName(Intent intent);
nlohmann::json planJson(const QueryPlan& plan, const ALGraph& graph);
SearchResult retrieve(const ALGraph& graph, const QueryPlan& plan);

}  // namespace stockqa
