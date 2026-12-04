#include <cassert>

#define main stock_search_main
#include "../基于顺序查找的股票信息查找.cpp"
#undef main

int main(int argc, char* argv[]) {
    assert(argc == 3);

    SqList loaded;
    assert(SequentialSearch(loaded, "") == -1);
    assert(GetASL(loaded) == 0.0);
    InitList(loaded);
    ReadFile(loaded, argv[1], argv[2]);
    assert(loaded.length == 12);
    assert(GetASL(loaded) == 6.5);

    for (int pos = 1; pos <= loaded.length; ++pos) {
        const stock& entry = loaded.elem[pos];
        assert(SequentialSearch(loaded, entry.sname) == pos);
        cout << entry.stockcode << '\t' << entry.detail_count << '\n';
    }
    FreeList(loaded);

    stock entries[4];
    entries[0].sname = "Sentinel";
    entries[1].sname = "First Company";
    entries[2].sname = "Other Company";
    entries[3].sname = entries[1].sname;
    SqList fixture{entries, 1};

    assert(SequentialSearch(fixture, "First Company") == 1);
    assert(SequentialSearch(fixture, "Other Company") == -1);
    assert(GetASL(fixture) == 1.0);

    fixture.length = 2;
    assert(SequentialSearch(fixture, "Other Company") == 2);
    assert(GetASL(fixture) == 1.5);

    fixture.length = 3;
    assert(SequentialSearch(fixture, "First Company") == 1);
    assert(SequentialSearch(fixture, "Sentinel") == -1);
    assert(SequentialSearch(fixture, "first company") == -1);
    assert(SequentialSearch(fixture, "Other") == -1);
    assert(GetASL(fixture) == 2.0);
}
