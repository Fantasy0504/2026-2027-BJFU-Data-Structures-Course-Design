/**
 *
 * typedef struct stockdetail {
 *     string date;             // 日期
 *     double openprice;        // 开盘价
 *     double closeprice;       // 收盘价
 *     double highest;          // 最高价
 *     double lowest;           // 最低价
 *     double volume;           // 成交量
 *     double turnover;         // 成交额
 *     string changerate;       // 换手率
 *     string risefallrate;     // 涨跌幅
 *     double risefallamount;   // 涨跌额
 * } stockdetail;
 *
 * typedef struct stock {
 *     string stockcode;        // 股票代码
 *     string indusname;        // 股票简称
 *     string sname;            // 英文名
 *     string briname;          // 行业编码
 *     string pricate;          // 一级门类
 *     string seccate;          // 二级门类
 *     string listexchange;     // 上市交易所
 *     string wholecompany;     // 公司全称
 *     string launchdate;       // 上市日期
 *     string provin;           // 省份
 *     string city;             // 城市
 *     string legalper;         // 法人
 *     string addr;             // 地址
 *     string url;              // 网址
 *     string email;            // 邮箱
 *     string callnum;          // 电话
 *     string mainbus;          // 主营业务
 *     string scopeofbus;       // 经营范围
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
 * typedef struct TNode {
 *     // 指向以当前路径为完整英文名称的股票
 *     stock* herbPtr;
 * 
 *     // 按字符的 ASCII 码（0~127）索引
 *     struct TNode* child[128];
 * } TNode, *TrieTree;
 */

static void ReleaseTrieNodes(TNode* root) noexcept {
    if (root == nullptr) {
        return;
    }
    for (TNode* child : root->child) {
        if (child != nullptr) {
            ReleaseTrieNodes(child);
        }
    }
    delete root;
}

/**
 * 根据顺序表 L 中所有股票的英文名构建字典树，每个结点保存一个字符。
 * 每个字符都按它的 ASCII 码作为 child 数组的下标。
 *
 * @param L            股票顺序表
 * @return 返回字典树的根结点指针。
 */
TNode* BuildTree(SqList& L) {
    std::unique_ptr<TNode, decltype(&ReleaseTrieNodes)> root(new TNode{}, &ReleaseTrieNodes);
    for (int pos = 1; pos <= L.length; ++pos) {
        stock& record = L.elem[pos];
        TNode* node = root.get();
        for (char character : record.sname) {
            const unsigned char index = static_cast<unsigned char>(character);
            if (index >= 128) {
                throw std::invalid_argument("股票英文名包含非 ASCII 字符");
            }
            if (node->child[index] == nullptr) {
                node->child[index] = new TNode{};
            }
            node = node->child[index];
        }
        // 终止结点借用顺序表中的记录，同名时保留首次插入的记录。
        if (node->herbPtr == nullptr) {
            node->herbPtr = &record;
        }
    }
    return root.release();
}

/**
 * 在字典树中查找英文前缀 prefix 对应的结点。
 * 每个字符同样按 ASCII 码取 child 下标。
 *
 * @param root         字典树根结点
 * @param prefix       待查找的英文前缀
 * @return 找到返回该前缀对应的结点指针；不存在返回 nullptr。
 */
TNode* SearchPrefixNode(TNode* root, string prefix) {
    for (char character : prefix) {
        const unsigned char index = static_cast<unsigned char>(character);
        if (root == nullptr || index >= 128) {
            return nullptr;
        }
        root = root->child[index];
    }
    return root;
}

/**
 * 计算字典树成功查找的平均查找长度（所有英文名长度之和 / 股票数）。
 *
 * @param L            股票顺序表
 * @return 返回 ASL。
 */
double GetASL(SqList& L) {
    if (L.length == 0) {
        return 0.0;
    }
    size_t totalLength = 0;
    for (int pos = 1; pos <= L.length; ++pos) {
        totalLength += L.elem[pos].sname.size();
    }
    return static_cast<double>(totalLength) / L.length;
}
