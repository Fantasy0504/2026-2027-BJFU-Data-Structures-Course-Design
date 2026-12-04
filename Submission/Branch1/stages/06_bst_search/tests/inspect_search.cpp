#include <cassert>

#define main stock_bst_search_main
#include "../基于二叉排序树的股票信息查找.cpp"
#undef main

static void CheckSmallTrees() {
    BSTree tree = nullptr;
    assert(SearchBST(tree, "M") == nullptr);
    assert(GetASL(tree, 0) == 0.0);
    assert(CountBSTNodes(tree) == 0);

    stockdetail quotes[1]{};
    quotes[0].date = "20251022";
    stock root;
    root.sname = "M";
    root.stockcode = "first-m";
    root.detail = quotes;
    root.detail_count = 1;
    InsertBST(tree, root);
    assert(SearchBST(tree, "M") == tree);
    assert(GetASL(tree, 1) == 1.0);

    root.stockcode = "second-m";
    InsertBST(tree, root);
    assert(tree->data.stockcode == "first-m");
    assert(CountBSTNodes(tree) == 1);

    for (const char* key : {"A", "C", "Z", "Y", "X"}) {
        stock entry;
        entry.sname = key;
        InsertBST(tree, std::move(entry));
    }
    assert(CountBSTNodes(tree) == 6);
    assert(tree->lchild->data.sname == "A");
    assert(SearchBST(tree, "C") == tree->lchild->rchild);
    assert(tree->rchild->data.sname == "Z");
    assert(SearchBST(tree, "X") == tree->rchild->lchild->lchild);
    assert(SearchBST(tree, "m") == nullptr);
    assert(SearchBST(tree, "B") == nullptr);
    assert(GetASL(tree, 6) == 2.5);
    assert(GetASL(tree, 0) == 0.0);
    assert(tree->data.detail == quotes && tree->data.detail_count == 1);
    FreeBSTree(tree);
    assert(tree == nullptr && quotes[0].date == "20251022");
    FreeBSTree(tree);
}

static void CheckSkewedTree() {
    BSTree tree = nullptr;
    stock entry;
    for (int i = 0; i < MAXSIZE; ++i) {
        entry.sname = to_string(10000 + i);
        InsertBST(tree, entry);
    }
    const string last = to_string(10000 + MAXSIZE - 1);
    const BSTNode* leaf = SearchBST(tree, last);
    assert(leaf != nullptr && leaf->data.sname == last);
    assert(SearchBST(tree, to_string(10000 + MAXSIZE)) == nullptr);
    assert(CountBSTNodes(tree) == MAXSIZE);
    assert(GetASL(tree, MAXSIZE) == (MAXSIZE + 1) / 2.0);
    FreeBSTree(tree);
    assert(tree == nullptr);
}

static void PrintTreeInventory(const BSTNode* node, int depth) {
    if (node == nullptr) {
        return;
    }
    cout << node->data.stockcode << '\t' << node->data.sname << '\t'
         << depth << '\t' << node->data.detail_count << '\n';
    PrintTreeInventory(node->lchild, depth + 1);
    PrintTreeInventory(node->rchild, depth + 1);
}

int main(int argc, char* argv[]) {
    assert(argc == 3);
    CheckSmallTrees();
    CheckSkewedTree();

    SqList loaded;
    InitList(loaded);
    ReadFile(loaded, argv[1], argv[2]);
    assert(loaded.length == 12);
    BSTree tree = nullptr;
    for (int pos = 1; pos <= loaded.length; ++pos) {
        InsertBST(tree, loaded.elem[pos]);
    }
    assert(CountBSTNodes(tree) == loaded.length);
    assert(tree->data.stockcode == loaded.elem[1].stockcode);
    assert(GetASL(tree, loaded.length) == 40.0 / 12);
    for (int pos = 1; pos <= loaded.length; ++pos) {
        const stock& entry = loaded.elem[pos];
        const BSTNode* node = SearchBST(tree, entry.sname);
        assert(node != nullptr && node->data.stockcode == entry.stockcode);
        assert(node->data.detail == entry.detail && node->data.detail_count == entry.detail_count);
    }
    PrintTreeInventory(tree, 1);
    FreeBSTree(tree);
    FreeList(loaded);
}
