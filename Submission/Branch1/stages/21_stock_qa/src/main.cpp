#include "qa.h"

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

struct Options {
    std::filesystem::path dataDirectory = "data";
    bool debug = false;
    bool help = false;
};

Options readOptions(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option(argv[i]);
        if (option == "--data-dir") {
            if (++i == argc || std::string_view(argv[i]).substr(0, 2) == "--") {
                throw std::invalid_argument("--data-dir 需要数据目录");
            }
            options.dataDirectory = argv[i];
        } else if (option == "--debug") {
            options.debug = true;
        } else if (option == "--help" || option == "-h") {
            options.help = true;
        } else {
            throw std::invalid_argument("命令行参数无效，请用 --help 查看用法");
        }
    }
    return options;
}

bool interactiveInput() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

bool print(const stockqa::Answer& answer) {
    using stockqa::AnswerMode;
    switch (answer.mode) {
        case AnswerMode::Model:
            std::cout << "【模型生成】" << answer.text << '\n';
            return true;
        case AnswerMode::Fallback:
            std::cout << "【图谱保底｜" << answer.detail << "】" << answer.text << '\n';
            return true;
        case AnswerMode::NoContent:
            std::cout << answer.text << '\n';
            return true;
        case AnswerMode::AnalysisError:
            std::cerr << "模型语义分析失败（" << answer.text << "）\n";
            return false;
        case AnswerMode::InvalidQuestion:
            std::cerr << answer.text << '\n';
            return false;
    }
    return false;
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        const auto options = readOptions(argc, argv);
        if (options.help) {
            std::cout << "用法 stock_qa [--data-dir 目录] [--debug]\n"
                         "默认从 data/ 读取 entity.txt 和 relation.txt。每行输入一个问题，输入 exit 退出。\n";
            return 0;
        }
        const auto graph = stockqa::ALGraph::load(options.dataDirectory);
        if (options.debug) {
            std::cerr << "[知识图谱] " << graph.vertexCount() << " 个实体，" << graph.stocks().size()
                      << " 支股票，" << graph.tripleCount() << " 条三元组，" << graph.arcCount() << " 条弧，"
                      << graph.entityTypeCount() << " 种实体类型，" << graph.relationTypeCount() << " 种关系类型\n";
        }
        stockqa::OpenAIClient client(stockqa::LLMConfig::fromEnvironment());
        const stockqa::StockQA qa(graph, client);
        const bool interactive = interactiveInput();
        bool hadError = false;
        std::string line;
        while (true) {
            if (interactive) {
                std::cerr << "股票问题（exit 退出）> ";
            }
            if (!std::getline(std::cin, line)) {
                break;
            }
            const auto question = stockqa::trim(line);
            if (question == "exit") {
                break;
            }
            if (!question.empty() && !print(qa.ask(question, options.debug ? &std::cerr : nullptr))) {
                hadError = true;
            }
        }
        if (std::cin.bad() || (std::cin.fail() && !std::cin.eof())) {
            throw std::runtime_error("读取控制台输入失败");
        }
        return hadError ? 2 : 0;
    } catch (const std::exception& error) {
        std::cerr << "启动或运行失败（" << error.what() << "）\n";
        return 1;
    }
}
