#include <cassert>
#include <unordered_map>

#define main stock_binary_search_main
#include "../基于折半查找的股票信息查找.cpp"
#undef main

static int SearchDepthSum(int low, int high, int depth) {
    if (low > high) {
        return 0;
    }
    const int mid = (low + high) / 2;
    return depth + SearchDepthSum(low, mid - 1, depth + 1)
                 + SearchDepthSum(mid + 1, high, depth + 1);
}

static void CheckSmallTables() {
    SqList empty;
    BubbleSort(empty);
    assert(BinarySearch(empty, "Alpha") == -1);
    assert(GetASL(empty) == 0.0);

    stock entries[5];
    entries[0].sname = "Sentinel";
    entries[1].sname = "Zulu";
    entries[2].sname = "Echo";
    entries[2].stockcode = "first-echo";
    entries[3].sname = "Alpha";
    entries[4].sname = "Echo";
    entries[4].stockcode = "second-echo";
    SqList fixture{entries, 1};

    BubbleSort(fixture);
    assert(BinarySearch(fixture, "Zulu") == 1);
    assert(BinarySearch(fixture, "Alpha") == -1);
    assert(GetASL(fixture) == 1.0);

    fixture.length = 4;
    BubbleSort(fixture);
    assert(entries[0].sname == "Sentinel");
    assert(entries[1].sname == "Alpha");
    assert(entries[2].sname == "Echo" && entries[2].stockcode == "first-echo");
    assert(entries[3].sname == "Echo" && entries[3].stockcode == "second-echo");
    assert(entries[4].sname == "Zulu");
    assert(BinarySearch(fixture, "Echo") == 2);
    assert(BinarySearch(fixture, "Sentinel") == -1);
    assert(BinarySearch(fixture, "echo") == -1);
    assert(GetASL(fixture) == 2.0);
}

static void CheckASL() {
    SqList table;
    InitList(table);
    for (int length = 1; length <= 512; ++length) {
        table.length = length;
        assert(GetASL(table) == static_cast<double>(SearchDepthSum(1, length, 1)) / length);
    }
    table.length = MAXSIZE;
    assert(GetASL(table) == static_cast<double>(SearchDepthSum(1, MAXSIZE, 1)) / MAXSIZE);
    FreeList(table);
}

int main(int argc, char* argv[]) {
    assert(argc == 3);
    CheckSmallTables();
    CheckASL();

    SqList loaded;
    InitList(loaded);
    ReadFile(loaded, argv[1], argv[2]);
    assert(loaded.length == 12);
    unordered_map<string, pair<const stockdetail*, int>> inventory;
    for (int pos = 1; pos <= loaded.length; ++pos) {
        const stock& entry = loaded.elem[pos];
        inventory.try_emplace(entry.stockcode, entry.detail, entry.detail_count);
    }
    assert(inventory.size() == static_cast<size_t>(loaded.length));

    BubbleSort(loaded);
    assert(SearchDepthSum(1, loaded.length, 1) == 37);
    assert(GetASL(loaded) == 37.0 / 12);
    for (int pos = 1; pos <= loaded.length; ++pos) {
        const stock& entry = loaded.elem[pos];
        const auto [detail, count] = inventory.at(entry.stockcode);
        assert(entry.detail == detail && entry.detail_count == count);
        assert(BinarySearch(loaded, entry.sname) == pos);
        cout << entry.stockcode << '\t' << entry.sname << '\t' << entry.detail_count << '\n';
    }
    FreeList(loaded);
}
