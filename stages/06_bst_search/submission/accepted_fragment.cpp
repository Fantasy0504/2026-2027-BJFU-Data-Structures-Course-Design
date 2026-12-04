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
 * typedef struct BSTNode {
 *     stock data;
 *     struct BSTNode* lchild;
 *     struct BSTNode* rchild;
 * } BSTNode, *BSTree;
 */

/**
 * 按股票的英文名把记录 e 插入二叉排序树（按 sname 比较，更小走左、更大走右）。
 *
 * @param T            （输出参数）树的根指针，插入后可能改变
 * @param e            待插入的股票记录
 */
void InsertBST(BSTree& T, stock e) {
    BSTNode** link = &T;
    while (*link != nullptr) {
        BSTNode* node = *link;
        const int order = e.sname.compare(node->data.sname);
        if (order == 0) {
            return;
        }
        link = order < 0 ? &node->lchild : &node->rchild;
    }
    // 结点保存基本信息，行情数组由原顺序表持有。
    *link = new BSTNode{std::move(e), nullptr, nullptr};
}

/**
 * 在二叉排序树中查找英文名为 sname 的股票。
 *
 * @param T            树的根指针
 * @param sname        待查找的股票英文名
 * @return 找到返回对应结点指针；未找到返回 nullptr。
 */
BSTNode* SearchBST(BSTree& T, string sname) {
    BSTNode* node = T;
    while (node != nullptr) {
        const int order = sname.compare(node->data.sname);
        if (order == 0) {
            return node;
        }
        node = order < 0 ? node->lchild : node->rchild;
    }
    return nullptr;
}

static long long SumSearchDepths(const BSTNode* node, int depth) {
    if (node == nullptr) {
        return 0;
    }
    return depth + SumSearchDepths(node->lchild, depth + 1)
                 + SumSearchDepths(node->rchild, depth + 1);
}

/**
 * 计算二叉排序树成功查找的平均查找长度。
 *
 * 某个结点的查找长度等于它所在的层数（根结点为 1），ASL 就是所有结点查找长度的平均值。
 *
 * @param T            树的根指针
 * @param count        树中结点总数
 * @return 返回 ASL = 各结点查找长度之和 / count。
 */
double GetASL(BSTree& T, int count) {
    if (T == nullptr || count <= 0) {
        return 0.0;
    }
    return static_cast<double>(SumSearchDepths(T, 1)) / count;
}
