#include <cassert>

#define main stock_chaining_main
#include "../基于链地址法的股票信息散列查找.cpp"
#undef main

static void ConnectHeads(LNode (&heads)[m], LinkList (&buckets)[m]) {
    for (int i = 0; i < m; ++i) {
        buckets[i] = &heads[i];
    }
}

static void CheckHash() {
    assert(Hash("") == 0);
    assert(Hash("A") == 0);
    assert(Hash("abc") == 97);
    assert(Hash("Demo Starbridge") == 377);
    assert(Hash("Demo Green Sail") == 285);
    constexpr long long length = 200000;
    constexpr long long sumOfSquares = (length - 1) * length * (2 * length - 1) / 6;
    assert(Hash(string(static_cast<size_t>(length), 'z')) == (sumOfSquares * 'z') % 397);
}

static void CheckCollisions() {
    assert(SearchHL(nullptr, "AdJ") == -1 && GetASL(nullptr, m) == 0.0);
    LNode heads[m]{};
    LinkList buckets[m];
    ConnectHeads(heads, buckets);
    assert(SearchHL(buckets, "") == -1 && GetASL(buckets, m) == 0.0);

    const string names[] = {"AdJ", "BdJ", "CdJ", "DdJ"};
    for (int i = 0; i < 4; ++i) {
        stock record;
        record.sname = names[i];
        record.stockcode = to_string(i);
        assert(Hash(record.sname) == 396);
        ListInsert(buckets, record);
    }
    buckets[396]->data.sname = "EdJ";
    assert(SearchHL(buckets, "EdJ") == -1 && SearchHL(buckets, "adj") == -1);
    assert(SearchHL(buckets, "DdJ") == 396);
    const stock* matched = FindChainedRecord(buckets[396], "DdJ");
    assert(matched != nullptr && matched->stockcode == "3");
    assert(GetASL(buckets, 396) == 0.0 && GetASL(buckets, 397) == 2.5);

    stock duplicate;
    duplicate.sname = "AdJ";
    duplicate.stockcode = "duplicate";
    ListInsert(buckets, duplicate);
    const LNode* node = buckets[396]->next;
    for (int i = 0; i < 4; ++i) {
        assert(node != nullptr && node->data.sname == names[i] && node->data.stockcode == to_string(i));
        node = node->next;
    }
    assert(node == nullptr && GetASL(buckets, m) == 2.5);

    stock emptyName;
    emptyName.stockcode = "empty-name";
    ListInsert(buckets, emptyName);
    assert(SearchHL(buckets, "") == 0 && GetASL(buckets, m) == 11.0 / 5);
    ReleaseChains(buckets, m);
    assert(GetASL(buckets, m) == 0.0);
    ReleaseChains(buckets, m);
}

static void CheckLargeTable() {
    LNode heads[m]{};
    LinkList buckets[m];
    ConnectHeads(heads, buckets);
    for (int i = 0; i < MAXSIZE; ++i) {
        stock record;
        record.sname = "Market " + to_string(i);
        ListInsert(buckets, std::move(record));
    }
    int records = 0;
    long long comparisons = 0;
    for (const LNode& head : heads) {
        long long length = 0;
        for (const LNode* node = head.next; node != nullptr; node = node->next) {
            ++length;
            ++records;
        }
        comparisons += length * (length + 1) / 2;
    }
    assert(records == MAXSIZE && GetASL(buckets, m) == static_cast<double>(comparisons) / MAXSIZE);
    for (int i = 0; i < MAXSIZE; ++i) {
        const string name = "Market " + to_string(i);
        assert(SearchHL(buckets, name) == Hash(name));
    }
    ReleaseChains(buckets, m);
    assert(GetASL(buckets, m) == 0.0);
}

int main(int argc, char* argv[]) {
    assert(argc == 3);
    CheckHash();
    CheckCollisions();
    CheckLargeTable();

    SqList list;
    InitList(list);
    ReadFile(list, argv[1], argv[2]);
    assert(list.length == 12);
    LNode heads[m]{};
    LinkList buckets[m];
    ConnectHeads(heads, buckets);
    for (int i = 1; i <= list.length; ++i) {
        ListInsert(buckets, list.elem[i]);
    }
    for (int i = 1; i <= list.length; ++i) {
        const stock& entry = list.elem[i];
        const int bucket = SearchHL(buckets, entry.sname);
        assert(bucket == Hash(entry.sname));
        const stock* found = FindChainedRecord(buckets[bucket], entry.sname);
        assert(found != nullptr && found->stockcode == entry.stockcode);
        assert(found->detail == entry.detail && found->detail_count == entry.detail_count);
    }
    int records = 0;
    int comparisons = 0;
    int occupied = 0;
    int longest = 0;
    for (int bucket = 0; bucket < m; ++bucket) {
        int position = 0;
        for (const LNode* node = buckets[bucket]->next; node != nullptr; node = node->next) {
            ++position;
            ++records;
            comparisons += position;
            cout << node->data.stockcode << '\t' << bucket << '\t' << position << '\t' << node->data.detail_count << '\n';
        }
        if (position != 0) {
            ++occupied;
        }
        if (position > longest) {
            longest = position;
        }
    }
    assert(records == 12 && comparisons == 12 && occupied == 12 && longest == 1);
    assert(GetASL(buckets, m) == 12.0 / 12);
    ReleaseChains(buckets, m);
    FreeList(list);
}
