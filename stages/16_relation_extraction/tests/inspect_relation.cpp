#define main standalone_main
#include "../基于规则的股票信息关系抽取.cpp"
#undef main

#include <cassert>

void CheckRelations(
    std::string text,
    std::string first,
    std::string second,
    Relation* rules,
    int count,
    const std::string& expected
) {
    const char* filename = "inspect_result.txt";
    std::ofstream output(filename, std::ios::binary);
    assert(output);
    const bool found = RelationExtraction(text.data(), first.data(), second.data(), rules, count, output);
    assert(found == !expected.empty());
    output.close();
    assert(output);
    std::ifstream input(filename, std::ios::binary);
    assert(input);
    const std::string actual{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    assert(actual == expected);
}

int main() {
    assert(BF("ababa", "aba") == 0);
    assert(BF("abc", "abcd") == -1);
    assert(BF("", "字") == -1);
    assert(BF("", "") == 0);
    assert(BF("𠮷在上交所上市", "上交所") == 7);

    int positions[4] = {-1, -1, -1, -1};
    int count = -1;
    findAllMatches("aaaa", "aa", positions, count);
    assert(count == 3 && positions[0] == 0 && positions[1] == 1 && positions[2] == 2);
    assert(positions[3] == -1);
    findAllMatches("商甲甲甲", "甲甲", positions, count);
    assert(count == 2 && positions[0] == 3 && positions[1] == 6);
    findAllMatches("abcd", "bcde", positions, count);
    assert(count == 0);
    findAllMatches("商甲甲甲", "", positions, count);
    assert(count == 0);

    Relation custom[] = {
        {"跨过第一处", {"A乙再B"}},
        {"相邻", {"AB", "AB"}},
        {"超出有效组数", {"AB"}},
    };
    CheckRelations("甲乙再乙", "甲", "乙", custom, 2, "甲-相邻-乙\n甲-跨过第一处-乙\n");
    CheckRelations("甲乙再乙", "甲", "乙", custom, 1, "甲-跨过第一处-乙\n");
    CheckRelations("甲乙再乙", "甲", "乙", nullptr, 0, "");
    Relation full[] = {
        {"末条规则", {"Ax0B", "Ax1B", "Ax2B", "Ax3B", "Ax4B", "Ax5B", "Ax6B", "Ax7B", "Ax8B", "Ax9B"}},
    };
    CheckRelations("甲x9乙", "甲", "乙", full, 1, "甲-末条规则-乙\n");
    std::cout << "BF 字节下标、重叠位置、全部配对及规则组范围检查通过\n";
}
