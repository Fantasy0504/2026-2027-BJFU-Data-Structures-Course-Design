#include <cassert>

#define main stock_open_addressing_main
#include "../基于开放地址法的股票信息散列查找.cpp"
#undef main

static void CheckHash() {
    assert(Hash("") == 0);
    assert(Hash("A") == 0);
    assert(Hash("abc") == 97);
    assert(Hash("Demo Starbridge") == 377);
    assert(Hash("Demo Green Sail") == 285);

    constexpr long long length = 200000;
    constexpr long long sumOfSquares = (length - 1) * length * (2 * length - 1) / 6;
    const string longName(static_cast<size_t>(length), 'z');
    assert(Hash(longName) == (sumOfSquares * 'z') % 397);
}

static void CheckCollisions() {
    const HashTable uninitialized{};
    assert(SearchHash(uninitialized, "AdJ") == -1 && GetASL(uninitialized) == 0.0);
    auto slots = std::make_unique<stock[]>(m);
    HashTable table{slots.get(), 0};
    assert(SearchHash(table, "AdJ") == -1 && GetASL(table) == 0.0);

    const string names[] = {"AdJ", "BdJ", "CdJ", "DdJ", "EdJ"};
    for (int i = 0; i < 5; ++i) {
        stock record;
        record.sname = names[i];
        record.stockcode = to_string(i);
        assert(Hash(record.sname) == 396);
        const int probes = InsertHashRecord(table, record);
        assert(probes == i + 1);
        assert(SearchHash(table, record.sname) == (396 + i) % 400);
    }
    assert(table.length == 5 && GetASL(table) == 3.0);
    const HashProbe miss = ProbeHash(table, "FdJ");
    assert(!miss.found && miss.slot == 1 && miss.probes == 6);
    assert(SearchHash(table, "FdJ") == -1 && SearchHash(table, "adj") == -1);

    stock duplicate;
    duplicate.sname = "AdJ";
    duplicate.stockcode = "duplicate";
    HTInsert(table, duplicate);
    assert(table.length == 5 && table.key[396].stockcode == "0" && GetASL(table) == 3.0);

    stock emptyName;
    emptyName.stockcode = "empty-name";
    HTInsert(table, emptyName);
    assert(SearchHash(table, "") == 1 && GetASL(table) == 17.0 / 6);
}

static void CheckFullTable() {
    auto slots = std::make_unique<stock[]>(m);
    HashTable table{slots.get(), 0};
    int totalProbes = 0;
    for (int i = 0; i < m; ++i) {
        stock record;
        record.sname = "Full " + to_string(i);
        totalProbes += InsertHashRecord(table, record);
    }
    assert(table.length == m);
    const double asl = static_cast<double>(totalProbes) / m;
    assert(GetASL(table) == asl);
    const HashProbe miss = ProbeHash(table, "Outside");
    assert(!miss.found && miss.slot == -1 && miss.probes == m);
    assert(SearchHash(table, "Outside") == -1);

    stock duplicate;
    duplicate.sname = "Full 0";
    HTInsert(table, duplicate);
    assert(table.length == m && GetASL(table) == asl);

    stock extra;
    extra.sname = "Outside";
    bool rejected = false;
    try {
        HTInsert(table, extra);
    } catch (const overflow_error&) {
        rejected = true;
    }
    assert(rejected && table.length == m && GetASL(table) == asl);
    for (int i = 0; i < m; ++i) {
        assert(SearchHash(table, "Full " + to_string(i)) >= 0);
    }
}

int main(int argc, char* argv[]) {
    assert(argc == 3);
    CheckHash();
    CheckCollisions();
    CheckFullTable();

    SqList list;
    InitList(list);
    ReadFile(list, argv[1], argv[2]);
    assert(list.length == 12);
    auto slots = std::make_unique<stock[]>(m);
    HashTable table{slots.get(), 0};
    int totalProbes = 0;
    for (int i = 1; i <= list.length; ++i) {
        totalProbes += InsertHashRecord(table, list.elem[i]);
    }
    assert(table.length == 12 && totalProbes == 12 && GetASL(table) == 12.0 / 12);
    for (int i = 1; i <= list.length; ++i) {
        const stock& record = list.elem[i];
        const int slot = SearchHash(table, record.sname);
        assert(slot >= 0 && slot < m);
        const stock& matched = table.key[slot];
        assert(matched.stockcode == record.stockcode && matched.detail == record.detail);
        assert(matched.detail_count == record.detail_count);
        const HashProbe probe = ProbeHash(table, record.sname);
        assert(probe.found && probe.slot == slot);
        cout << matched.stockcode << '\t' << Hash(record.sname) << '\t' << slot << '\t'
             << probe.probes << '\t' << matched.detail_count << '\n';
    }
    slots.reset();
    FreeList(list);
}
