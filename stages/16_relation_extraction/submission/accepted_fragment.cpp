#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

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
