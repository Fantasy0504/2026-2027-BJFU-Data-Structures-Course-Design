#include <cassert>

#define main stock_btree_search_main
#include "../基于B树的股票信息查找.cpp"
#undef main

struct TreeStats {
    int nodes = 0;
    int keys = 0;
    int leafDepth = 0;
    long long depthSum = 0;
};

static void InspectTree(const BTNode* node, const BTNode* parent, const string* lower, const string* upper,
                        int depth, TreeStats& stats, bool printInventory) {
    assert(node->parent == parent);
    assert(node->keynum >= 1 && node->keynum < m);
    ++stats.nodes;
    stats.keys += node->keynum;
    stats.depthSum += static_cast<long long>(node->keynum) * depth;

    const bool leaf = node->ptr[0] == nullptr;
    for (int i = 0; i <= node->keynum; ++i) {
        assert((node->ptr[i] == nullptr) == leaf);
    }
    for (int i = node->keynum + 1; i <= m; ++i) {
        assert(node->ptr[i] == nullptr && node->recptr[i] == nullptr);
    }
    for (int i = 1; i <= node->keynum; ++i) {
        const string& key = node->K[i];
        const stock* record = node->recptr[i];
        assert(record != nullptr && record->sname == key);
        assert(lower == nullptr || *lower < key);
        assert(upper == nullptr || key < *upper);
        assert(i == 1 || node->K[i - 1] < key);
        if (printInventory) {
            cout << record->stockcode << '\t' << key << '\t' << depth << '\t'
                 << i << '\t' << record->detail_count << '\n';
        }
    }

    if (leaf) {
        if (stats.leafDepth == 0) {
            stats.leafDepth = depth;
        }
        assert(stats.leafDepth == depth);
        return;
    }

    for (int i = 0; i <= node->keynum; ++i) {
        const string* childLower = i == 0 ? lower : &node->K[i];
        const string* childUpper = i == node->keynum ? upper : &node->K[i + 1];
        InspectTree(node->ptr[i], node, childLower, childUpper, depth + 1, stats, printInventory);
    }
}

static void InsertRecord(BTree& tree, stock& record) {
    const bool inserted = InsertBTree(tree, record.sname, &record);
    assert(inserted);
}

static void CheckHit(BTree tree, const stock& record) {
    const Result found = SearchBTree(tree, record.sname);
    assert(found.tag == 1 && found.pt != nullptr);
    assert(found.i >= 1 && found.i <= found.pt->keynum);
    assert(found.pt->recptr[found.i] == &record);
}

static void CheckSmallTrees() {
    BTree tree = nullptr;
    Result miss = SearchBTree(tree, "M");
    assert(miss.tag == 0 && miss.pt == nullptr && miss.i == 1);
    assert(GetASL(tree) == 0.0);

    stock entries[3];
    entries[0].sname = "M";
    entries[1].sname = "A";
    entries[2].sname = "Z";
    InsertRecord(tree, entries[0]);
    CheckHit(tree, entries[0]);
    assert(GetASL(tree) == 1.0);

    InsertRecord(tree, entries[1]);
    assert(tree->keynum == 2 && tree->K[1] == "A" && tree->K[2] == "M");
    assert(GetASL(tree) == 1.0);
    miss = SearchBTree(tree, "B");
    assert(miss.tag == 0 && miss.pt == tree && miss.i == 2);
    miss = SearchBTree(tree, "Z");
    assert(miss.tag == 0 && miss.pt == tree && miss.i == 3);

    InsertRecord(tree, entries[2]);
    assert(tree->keynum == 1 && tree->recptr[1] == &entries[0]);
    assert(tree->ptr[0]->recptr[1] == &entries[1]);
    assert(tree->ptr[1]->recptr[1] == &entries[2]);
    miss = SearchBTree(tree, "B");
    assert(miss.tag == 0 && miss.pt == tree->ptr[0] && miss.i == 2);
    miss = SearchBTree(tree, "Y");
    assert(miss.tag == 0 && miss.pt == tree->ptr[1] && miss.i == 1);
    assert(SearchBTree(tree, "m").tag == 0);

    stock duplicate;
    duplicate.sname = "M";
    const bool duplicateInserted = InsertBTree(tree, duplicate.sname, &duplicate);
    assert(!duplicateInserted);
    for (const stock& entry : entries) {
        CheckHit(tree, entry);
    }
    TreeStats stats;
    InspectTree(tree, nullptr, nullptr, nullptr, 1, stats, false);
    assert(stats.nodes == 3 && stats.keys == 3 && stats.leafDepth == 2 && stats.depthSum == 5);
    assert(GetASL(tree) == 5.0 / 3);
    FreeBTree(tree);
    assert(tree == nullptr && entries[0].sname == "M");
    FreeBTree(tree);
}

static void CheckCapacity() {
    BTree tree = nullptr;
    vector<stock> entries(MAXSIZE);
    for (size_t i = 0; i < entries.size(); ++i) {
        entries[i].sname = to_string(10000 + i);
        InsertRecord(tree, entries[i]);
    }
    TreeStats stats;
    InspectTree(tree, nullptr, nullptr, nullptr, 1, stats, false);
    assert(stats.keys == MAXSIZE && stats.leafDepth > 2);
    assert(GetASL(tree) == static_cast<double>(stats.depthSum) / MAXSIZE);
    for (const stock& entry : entries) {
        CheckHit(tree, entry);
    }
    FreeBTree(tree);
    assert(tree == nullptr);
}

int main(int argc, char* argv[]) {
    assert(argc == 3);
    CheckSmallTrees();
    CheckCapacity();

    SqList loaded;
    InitList(loaded);
    ReadFile(loaded, argv[1], argv[2]);
    assert(loaded.length == 12);
    BTree tree = nullptr;
    for (int pos = 1; pos <= loaded.length; ++pos) {
        InsertRecord(tree, loaded.elem[pos]);
    }
    for (int pos = 1; pos <= loaded.length; ++pos) {
        CheckHit(tree, loaded.elem[pos]);
    }
    TreeStats stats;
    InspectTree(tree, nullptr, nullptr, nullptr, 1, stats, true);
    assert(stats.nodes == 8 && stats.keys == 12 && stats.leafDepth == 3 && stats.depthSum == 31);
    assert(GetASL(tree) == 31.0 / 12);
    FreeBTree(tree);
    FreeList(loaded);
}
