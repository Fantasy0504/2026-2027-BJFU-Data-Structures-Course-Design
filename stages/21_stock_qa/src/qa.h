#pragma once

#include "graph.h"
#include "llm_client.h"

namespace stockqa {

inline constexpr std::string_view NoContentText = "知识图谱中无相关内容";

enum class AnswerMode { Model, Fallback, NoContent, AnalysisError, InvalidQuestion };

struct Answer {
    AnswerMode mode;
    std::string text;
    std::string detail;
};

class StockQA {
public:
    StockQA(const ALGraph& graph, LLMClient& client) : graph_(graph), client_(client) {}
    Answer ask(std::string_view question, std::ostream* debug = nullptr) const;

private:
    const ALGraph& graph_;
    LLMClient& client_;
};

}  // namespace stockqa
