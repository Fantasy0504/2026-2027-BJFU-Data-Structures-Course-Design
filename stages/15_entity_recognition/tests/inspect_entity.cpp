#define main standalone_main
#include "../基于规则的股票信息实体识别.cpp"
#undef main

#include <cassert>

int main() {
    assert(BF("ababa", "aba", 0) == 0);
    assert(BF("ababa", "aba", 1) == 2);
    assert(BF("ababa", "aba", 3) == -1);
    assert(BF("ababa", "ababab", 0) == -1);
    assert(BF("ababa", "a", 5) == -1);
    assert(BF("ababa", "a", -1) == -1);
    assert(BF("ababa", "", 5) == 5);
    assert(BF("ababa", "", 6) == -1);
    assert(BF("", "字", 0) == -1);
    assert(BF("新东方新东方", "东方", 0) == 3);
    assert(BF("新东方新东方", "东方", 4) == 12);
    assert(BF("𠮷在上交所上市", "在", 0) == 4);
    std::cout << "BF 起始位置、重叠匹配、字节下标和边界检查通过\n";
}
