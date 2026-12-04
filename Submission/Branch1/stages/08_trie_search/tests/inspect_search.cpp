#include <cassert>

#define main stock_trie_search_main
#include "../基于字典树的股票信息查找.cpp"
#undef main

static vector<const stock*> FindMatches(TNode* root, const string& prefix) {
    vector<const stock*> matches;
    CollectStocks(SearchPrefixNode(root, prefix), matches);
    return matches;
}

static size_t CountNodes(const TNode* node) {
    size_t count = 1;
    for (const TNode* child : node->child) {
        if (child != nullptr) {
            count += CountNodes(child);
        }
    }
    return count;
}

static void CheckSmallTrees() {
    SqList empty;
    TNode* root = BuildTree(empty);
    assert(root != nullptr && CountNodes(root) == 1);
    assert(SearchPrefixNode(root, "") == root);
    assert(FindMatches(root, "").empty() && GetASL(empty) == 0.0);
    assert(SearchPrefixNode(nullptr, "A") == nullptr);
    ReleaseTrieNodes(root);

    stock entries[7];
    entries[0].sname = "Sentinel";
    entries[1].sname = "AB-9";
    entries[2].sname = "AB";
    entries[3].sname = "AB 0";
    entries[4].sname = "ab";
    entries[5].sname = "AB";
    entries[6].sname = string(1, static_cast<char>(127));
    SqList list{entries, 6};
    root = BuildTree(list);
    const TNode* prefixOnly = SearchPrefixNode(root, "A");
    assert(prefixOnly != nullptr && prefixOnly->herbPtr == nullptr);
    assert(FindMatches(root, "AB") == (vector<const stock*>{&entries[2], &entries[3], &entries[1]}));
    assert(FindMatches(root, "AB ") == vector<const stock*>{&entries[3]});
    assert(FindMatches(root, "ab") == vector<const stock*>{&entries[4]});
    assert(FindMatches(root, "") ==
           (vector<const stock*>{&entries[2], &entries[3], &entries[1], &entries[4], &entries[6]}));
    assert(FindMatches(root, "Ab").empty() && FindMatches(root, "Sentinel").empty());
    assert(SearchPrefixNode(root, string(1, static_cast<char>(128))) == nullptr);
    assert(GetASL(list) == 15.0 / 6);
    ReleaseTrieNodes(root);

    entries[6].sname = "partial-" + string(1, static_cast<char>(255));
    bool rejected = false;
    try {
        ReleaseTrieNodes(BuildTree(list));
    } catch (const invalid_argument&) {
        rejected = true;
    }
    assert(rejected && entries[1].sname == "AB-9");
}

static void CheckCapacity() {
    vector<stock> records(MAXSIZE + 1);
    for (int pos = 1; pos <= MAXSIZE; ++pos) {
        records[static_cast<size_t>(pos)].sname = "Market " + to_string(9999 + pos);
    }
    SqList list{records.data(), MAXSIZE};
    TNode* root = BuildTree(list);
    const vector<const stock*> matches = FindMatches(root, "Market ");
    assert(matches.size() == static_cast<size_t>(MAXSIZE));
    for (size_t i = 0; i < matches.size(); ++i) {
        assert(matches[i] == &records[i + 1]);
    }
    assert(GetASL(list) == 12.0);
    ReleaseTrieNodes(root);
}

int main(int argc, char* argv[]) {
    assert(argc == 3);
    CheckSmallTrees();
    CheckCapacity();

    SqList list;
    InitList(list);
    ReadFile(list, argv[1], argv[2]);
    assert(list.length == 12);
    TNode* root = BuildTree(list);
    assert(CountNodes(root) == 108);
    assert(GetASL(list) == 172.0 / 12);
    for (int pos = 1; pos <= list.length; ++pos) {
        const stock& record = list.elem[pos];
        const TNode* terminal = SearchPrefixNode(root, record.sname);
        assert(terminal != nullptr && terminal->herbPtr == &record);
    }
    const vector<const stock*> matches = FindMatches(root, "");
    assert(matches.size() == 12);
    for (const stock* record : matches) {
        cout << record->stockcode << '\t' << record->sname << '\t'
             << record->sname.size() << '\t' << record->detail_count << '\n';
    }
    ReleaseTrieNodes(root);
    FreeList(list);
}
