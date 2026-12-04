#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// 本地独立版的关系表结构。
struct Relation {
    std::string relation;
    std::string rule[10];
};

// 平台提交片段的函数。
namespace {

constexpr auto noMatch = std::string_view::npos;
constexpr auto maxIndex = static_cast<std::size_t>(std::numeric_limits<int>::max());

std::size_t FindLiteralBF(std::string_view text, std::string_view literal, std::size_t pos) {
    if (literal.size() > text.size()) {
        return noMatch;
    }
    const std::size_t last = text.size() - literal.size();
    for (std::size_t start = pos; start <= last; ++start) {
        std::size_t matched = 0;
        while (matched < literal.size() && text[start + matched] == literal[matched]) {
            ++matched;
        }
        if (matched == literal.size()) {
            return start;
        }
    }
    return noMatch;
}

std::vector<std::size_t> FindAllPositions(std::string_view text, std::string_view literal) {
    std::vector<std::size_t> positions;
    if (literal.empty()) {
        return positions;
    }
    for (auto hit = FindLiteralBF(text, literal, 0); hit != noMatch;
         hit = FindLiteralBF(text, literal, hit + 1)) {
        // 从匹配起点的下一字节继续，保留重叠出现的位置。
        positions.push_back(hit);
    }
    return positions;
}

}  // namespace

int BF(std::string t, std::string s) {
    const auto hit = FindLiteralBF(t, s, 0);
    return hit == noMatch || hit > maxIndex ? -1 : static_cast<int>(hit);
}

void findAllMatches(std::string t, std::string s, int positions[], int& count) {
    count = 0;
    for (const auto hit : FindAllPositions(t, s)) {
        if (hit > maxIndex || count == std::numeric_limits<int>::max()) {
            break;
        }
        positions[count++] = static_cast<int>(hit);
    }
}

bool RelationExtraction(
    char* text,
    char* entity1,
    char* entity2,
    Relation* r,
    int relationCount,
    std::ofstream& fout
) {
    const std::string_view source(text);
    const std::string_view first(entity1);
    const std::string_view second(entity2);
    const auto firstPositions = FindAllPositions(source, first);
    const auto secondPositions = FindAllPositions(source, second);

    bool found = false;
    for (const auto firstPos : firstPositions) {
        const auto firstEnd = firstPos + first.size();
        // 实体 2 的起点至少等于实体 1 的结束位置。
        auto secondPos = std::lower_bound(secondPositions.begin(), secondPositions.end(), firstEnd);
        for (; secondPos != secondPositions.end(); ++secondPos) {
            const auto between = source.substr(firstEnd, *secondPos - firstEnd);
            for (int group = 0; group < relationCount; ++group) {
                for (std::string_view rule : r[group].rule) {
                    if (rule.empty()) {
                        break;
                    }
                    if (rule.size() >= 2 && rule.front() == 'A' && rule.back() == 'B'
                        && rule.substr(1, rule.size() - 2) == between) {
                        fout << first << '-' << r[group].relation << '-' << second << '\n';
                        found = true;
                        break;
                    }
                }
            }
        }
    }
    return found;
}

// 本地独立版文件入口。
int main() {
    std::ifstream input("input.txt", std::ios::binary);
    if (!input) {
        std::cerr << "无法打开输入文件 input.txt\n";
        return 1;
    }
    std::string first, second, text;
    if (!std::getline(input, first) || !std::getline(input, second) || !std::getline(input, text)) {
        std::cerr << "input.txt 应包含两个实体和待匹配文本三行\n";
        return 1;
    }
    if (first.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        first.erase(0, 3);
    }
    for (std::string* line : {&first, &second, &text}) {
        if (!line->empty() && line->back() == '\r') {
            line->pop_back();
        }
    }

    Relation relations[] = {
        {"属于行业大类", {"A行业类别为B", "A属于B"}},
        {"所属机构", {"A所属机构为B", "A的公司是B", "A隶属B"}},
        {"具有注册地址", {"A位于B", "A坐落于B", "A总部在B"}},
        {"主营业务为", {"A包括B", "A专注于B", "A主营业务为B"}},
    };
    std::ofstream output("result.txt", std::ios::binary);
    if (!output) {
        std::cerr << "无法打开输出文件 result.txt\n";
        return 1;
    }
    if (!RelationExtraction(text.data(), first.data(), second.data(), relations,
                            static_cast<int>(std::size(relations)), output)) {
        output << "实体之间不存在关系\n";
    }
    output.close();
    if (!output) {
        std::cerr << "写入 result.txt 失败\n";
        return 1;
    }
    return 0;
}
