/**
 * typedef struct stockdetail{
 * 	string date;//日期
 * 	double openprice;//开盘价
 * 	double closeprice;//收盘价
 * 	double highest;//最高价
 * 	double lowest;//最低价
 * 	double volume;//成交量
 * 	double turnover;//成交额
 * 	string changerate;//换手率
 * 	string risefallrate;//涨跌幅
 * 	double risefallamount;//涨跌额
 * }stockdetail;
 *
 * typedef struct stock{
 * 	string stockcode;//股票代码
 * 	string indusname;//股票简称
 * 	string sname;//英文名
 * 	string briname;//行业编码
 * 	string pricate;//一级门类
 * 	string seccate;//二级门类
 * 	string listexchange;//上市交易所
 * 	string wholecompany;//公司全程
 * 	string launchdate;//上市日期
 * 	string provin;//省份
 * 	string city;//城市
 * 	string legalper;//法人
 * 	string addr;//地址
 * 	string url;//网址
 * 	string email;//邮箱
 * 	string callnum;//电话
 * 	string mainbus;//主营业务
 * 	string scopeofbus;//经营范围
 * 	stockdetail *detail;//定义一个stockdetail类型的数组用来存放该股票每一日的相关价格信息
 * 	int detail_count;//detail数组的长度
 * }stock;
 *
 * typedef struct LNode {
 *     stock data;                  // 股票信息
 *     struct LNode* next;         // 指向下一级结点
 * } LNode, *LinkList;
 */

/**
 * 链地址法的散列函数：根据股票英文名计算它落在哪个桶。
 *
 * 规则：把英文名第 i 个字符（i 从 0 开始）的 i² × ASCII 码累加，再对 397 取余。
 *
 * @param sname        股票英文名
 * @return 返回桶下标（0 ~ 396）。
 */
int Hash(string sname) {
    constexpr int modulus = 397;
    int address = 0;
    int index = 0;
    // 逐项取余，避免长名称使下标的平方或累加值溢出。
    for (char character : sname) {
        const int code = static_cast<unsigned char>(character);
        address = (address + code * index * index) % modulus;
        index = (index + 1) % modulus;
    }
    return address;
}

/**
 * 把股票 s 插入散列表 H 中 Hash(s.sname) 对应的桶链表。
 *
 * @param H            （输出参数）散列表，H[i] 是第 i 个桶的头结点
 * @param s            待插入的股票
 */
void ListInsert(LinkList* H, stock s) {
    LNode* head = H == nullptr ? nullptr : H[Hash(s.sname)];
    if (head == nullptr) {
        throw std::logic_error("散列表尚未初始化");
    }

    // 每个桶有哨兵头结点。尾插保留原始数据在桶内的相对顺序。
    LinkList* link = &head->next;
    while (*link != nullptr) {
        if ((*link)->data.sname == s.sname) {
            return;
        }
        link = &(*link)->next;
    }
    *link = new LNode{std::move(s), nullptr};
}

static const stock* FindChainedRecord(const LNode* head, const string& key) {
    const LNode* node = head == nullptr ? nullptr : head->next;
    for (; node != nullptr; node = node->next) {
        if (node->data.sname == key) {
            return &node->data;
        }
    }
    return nullptr;
}

/**
 * 先计算 key 的桶下标，再在这个桶的链表中查找英文名为 key 的股票。
 *
 * @param H            散列表，H[i] 是第 i 个桶的头结点
 * @param key          待查找的股票英文名
 * @return 找到返回该股票所在的桶下标；未找到返回 -1。
 */
int SearchHL(LinkList* H, string key) {
    if (H == nullptr) {
        return -1;
    }
    const int bucket = Hash(key);
    return FindChainedRecord(H[bucket], key) == nullptr ? -1 : bucket;
}

/**
 * 计算链地址法散列查找成功时的平均查找长度。
 *
 * 成功查找一个记录要比较的次数等于它在所在链中的位序（第 1 个比较 1 次，第 2 个比较 2 次，依此类推），
 * ASL 就是所有记录的比较次数之和除以记录总数。
 *
 * @param H            散列表，H[i] 是第 i 个桶的头结点
 * @param bucketCount  散列表的桶数
 * @return 返回 ASL；表中没有记录时返回 0。
 */
double GetASL(LinkList* H, int bucketCount) {
    if (H == nullptr || bucketCount <= 0) {
        return 0.0;
    }

    long long comparisons = 0;
    long long records = 0;
    for (int bucket = 0; bucket < bucketCount; ++bucket) {
        const LNode* head = H[bucket];
        const LNode* node = head == nullptr ? nullptr : head->next;
        long long position = 0;
        for (; node != nullptr; node = node->next) {
            ++position;
            comparisons += position;
        }
        records += position;
    }
    return records == 0 ? 0.0 : static_cast<double>(comparisons) / static_cast<double>(records);
}
