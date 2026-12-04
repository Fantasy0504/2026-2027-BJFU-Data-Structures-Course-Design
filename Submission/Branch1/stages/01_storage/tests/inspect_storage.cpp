// 在测试中调用模板接口，并为程序本身的 main 换一个名字。
#define main storage_program_main
#include "../股票基本信息的存储.cpp"
#undef main

#include <cassert>

int main() {
    SqList L;
    InitList(L);
    assert(L.elem != nullptr && L.length == 0);
    for (int i = 0; i <= MAXSIZE; ++i) {
        assert(L.elem[i].detail == nullptr && L.elem[i].detail_count == 0);
    }

    try {
        ReadFile(L, "stocks.txt", "detail");
        size_t total = 0;
        for (int i = 1; i <= L.length; ++i) {
            const stock& s = L.elem[i];
            assert(s.detail_count >= 0);
            assert((s.detail == nullptr) == (s.detail_count == 0));
            total += static_cast<size_t>(s.detail_count);
        }
        cout << L.length << '\t' << total << '\n';
        for (int i = 1; i <= L.length; ++i) {
            cout << L.elem[i].stockcode << '\t' << L.elem[i].detail_count << '\n';
        }
    } catch (const exception& error) {
        cerr << error.what() << '\n';
        FreeList(L);
        return 1;
    }

    FreeList(L);
    assert(L.elem == nullptr && L.length == 0);
    FreeList(L);
    assert(L.elem == nullptr && L.length == 0);
}
