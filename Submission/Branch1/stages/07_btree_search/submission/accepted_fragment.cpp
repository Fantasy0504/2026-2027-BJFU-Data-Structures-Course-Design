/**
 *
 * typedef struct stockdetail {
 *     string date;
 *     double openprice;
 *     double closeprice;
 *     double highest;
 *     double lowest;
 *     double volume;
 *     double turnover;
 *     string changerate;
 *     string risefallrate;
 *     double risefallamount;
 * } stockdetail;
 *
 * typedef struct stock {
 *     string stockcode;
 *     string indusname;
 *     string sname;
 *     string briname;
 *     string pricate;
 *     string seccate;
 *     string listexchange;
 *     string wholecompany;
 *     string launchdate;
 *     string provin;
 *     string city;
 *     string legalper;
 *     string addr;
 *     string url;
 *     string email;
 *     string callnum;
 *     string mainbus;
 *     string scopeofbus;
 * 
 *     stockdetail* detail = nullptr;
 *     int detail_count = 0;
 * } stock;
 *
 * typedef struct {
 *     stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * } SqList;
 *
 * typedef struct BTNode {
 *     int keynum;                 // 关键字个数（1 ≤ keynum ≤ m-1）
 *     struct BTNode* parent;      // 双亲指针
 *     string K[m + 1];            // K[1..keynum] 有效
 *     struct BTNode* ptr[m + 1];  // ptr[0..keynum] 有效
 *     stock* recptr[m + 1];       // recptr[1..keynum] 有效，与 K 一一对应
 * } BTNode, *BTree;
 *
 * typedef struct {
 *     BTNode* pt;                 // 成功：关键字所在结点；失败：应插入的叶结点
 *     int i;                      // 成功：1~pt->keynum（关键字序号）；失败：1~pt->keynum+1（插入位置）
 *     int tag;                    // 1 查找成功，0 查找失败
 * } Result;
 */

/**
 * 在 3 阶 B 树中查找关键字 key。
 *
 * @param T            B 树根指针
 * @param key          待查找的股票英文名（关键字）
 * @return 返回 Result：
 *         tag=1：查找成功，pt 为关键字所在结点，i 为该关键字在结点中的序号（1 ~ pt->keynum）；
 *         tag=0：查找失败，pt 为查找结束时的叶结点，i 为应插入的位置（1 ~ pt->keynum + 1）。
 */
Result SearchBTree(BTree T, string key) {
    Result miss{nullptr, 1, 0};
    while (T != nullptr) {
        int pos = 1;
        for (; pos <= T->keynum; ++pos) {
            const int order = key.compare(T->K[pos]);
            if (order == 0) {
                return {T, pos, 1};
            }
            if (order < 0) {
                break;
            }
        }
        miss = {T, pos, 0};
        T = T->ptr[pos - 1];
    }
    return miss;
}

static void PlaceBTreeKey(BTNode* node, int pos, string& key, stock* rec, BTNode* rightChild) noexcept {
    for (int i = node->keynum; i >= pos; --i) {
        node->K[i + 1] = std::move(node->K[i]);
        node->recptr[i + 1] = node->recptr[i];
        node->ptr[i + 1] = node->ptr[i];
    }
    node->K[pos] = std::move(key);
    node->recptr[pos] = rec;
    node->ptr[pos] = rightChild;
    if (rightChild != nullptr) {
        rightChild->parent = node;
    }
    ++node->keynum;
}

static void SplitBTreeNode(BTNode* left, BTNode* right, string& key, stock*& rec) noexcept {
    const int mid = (m + 1) / 2;
    right->parent = left->parent;
    right->keynum = left->keynum - mid;
    for (int i = 1; i <= right->keynum; ++i) {
        right->K[i] = std::move(left->K[mid + i]);
        right->recptr[i] = std::exchange(left->recptr[mid + i], nullptr);
    }
    for (int i = 0; i <= right->keynum; ++i) {
        BTNode* child = std::exchange(left->ptr[mid + i], nullptr);
        right->ptr[i] = child;
        if (child != nullptr) {
            child->parent = right;
        }
    }
    key = std::move(left->K[mid]);
    rec = std::exchange(left->recptr[mid], nullptr);
    left->keynum = mid - 1;
}

/**
 * 把关键字 key 及其对应的股票记录 rec 插入 3 阶 B 树，必要时分裂结点。
 *
 * @param T            （输出参数）B 树根指针，根分裂时会改变
 * @param key          待插入的关键字（股票英文名）
 * @param rec          该关键字对应的股票记录指针
 * @return 插入成功返回 true；关键字已存在返回 false。
 */
bool InsertBTree(BTree& T, string key, stock* rec) {
    const Result result = SearchBTree(T, key);
    if (result.tag == 1) {
        return false;
    }

    // 修改树之前准备好分裂所需的右兄弟结点和新根。
    std::vector<std::unique_ptr<BTNode>> spares;
    BTNode* ancestor = result.pt;
    while (ancestor != nullptr && ancestor->keynum == m - 1) {
        spares.push_back(std::make_unique<BTNode>());
        ancestor = ancestor->parent;
    }
    if (ancestor == nullptr) {
        spares.push_back(std::make_unique<BTNode>());
    }

    BTNode* node = result.pt;
    int pos = result.i;
    BTNode* rightChild = nullptr;
    size_t nextSpare = 0;
    while (node != nullptr) {
        PlaceBTreeKey(node, pos, key, rec, rightChild);
        if (node->keynum < m) {
            return true;
        }

        rightChild = spares[nextSpare++].release();
        SplitBTreeNode(node, rightChild, key, rec);
        BTNode* leftChild = node;
        node = node->parent;
        if (node != nullptr) {
            pos = 1;
            while (pos <= node->keynum && node->ptr[pos - 1] != leftChild) {
                ++pos;
            }
        }
    }

    BTNode* root = spares[nextSpare].release();
    root->ptr[0] = T;
    if (T != nullptr) {
        T->parent = root;
    }
    PlaceBTreeKey(root, 1, key, rec, rightChild);
    T = root;
    return true;
}

static void AccumulateBTreeDepths(const BTNode* node, int depth, long long& sum, int& keys) {
    if (node == nullptr) {
        return;
    }
    sum += static_cast<long long>(node->keynum) * depth;
    keys += node->keynum;
    for (int i = 0; i <= node->keynum; ++i) {
        AccumulateBTreeDepths(node->ptr[i], depth + 1, sum, keys);
    }
}

/**
 * 计算 B 树成功查找的平均查找长度。
 *
 * @param T            B 树根指针
 * @return 返回 ASL。
 */
double GetASL(BTree T) {
    long long sum = 0;
    int keys = 0;
    AccumulateBTreeDepths(T, 1, sum, keys);
    return keys == 0 ? 0.0 : static_cast<double>(sum) / keys;
}
