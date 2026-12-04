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
 *     stock* key;              // 散列表存储数组
 *     int length;              // 已存储股票数量
 * } HashTable;
 */

/**
 * 散列函数：根据股票英文名计算它在散列表中的桶下标。
 *
 * 规则：把英文名第 i 个字符（i 从 0 开始）的 i² × ASCII 码累加，再对 397 取余。
 * 散列表表长 m = 400，除数取小于 400 的最大质数 397。
 *
 * @param sname        股票英文名
 * @return 返回散列地址（0 ~ 396）。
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

struct HashProbe {
    int slot;
    int probes;
    bool found;
};

static bool IsEmptyHashSlot(const stock& s) {
    return s.stockcode.empty() && s.sname.empty();
}

static HashProbe ProbeHash(const HashTable& HT, const string& key) {
    if (HT.key == nullptr) {
        return {-1, 0, false};
    }

    int slot = Hash(key);
    for (int probes = 1; probes <= m; ++probes) {
        const stock& entry = HT.key[slot];
        if (IsEmptyHashSlot(entry)) {
            return {slot, probes, false};
        }
        if (entry.sname == key) {
            return {slot, probes, true};
        }
        slot = (slot + 1) % m;
    }
    return {-1, m, false};
}

static int InsertHashRecord(HashTable& HT, stock s) {
    if (HT.key == nullptr) {
        throw std::logic_error("散列表尚未初始化");
    }
    if (IsEmptyHashSlot(s)) {
        throw std::invalid_argument("股票代码和英文名不能同时为空");
    }

    const HashProbe result = ProbeHash(HT, s.sname);
    if (result.found) {
        return 0;
    }
    if (result.slot < 0) {
        throw std::overflow_error("开放地址散列表已满");
    }

    HT.key[result.slot] = std::move(s);
    ++HT.length;
    return result.probes;
}

/**
 * 用线性探测法把股票 s 插入散列表。
 *
 * @param HT           （输出参数）散列表，函数会写入元素
 * @param s            待插入的股票
 */
void HTInsert(HashTable& HT, stock s) {
    InsertHashRecord(HT, std::move(s));
}

/**
 * 在散列表中用线性探测查找英文名为 key 的股票。
 *
 * @param HT           散列表
 * @param key          待查找的股票英文名
 * @return 找到返回散列表下标；未找到返回 -1。
 */
int SearchHash(HashTable HT, string key) {
    const HashProbe result = ProbeHash(HT, key);
    return result.found ? result.slot : -1;
}

/**
 * 计算开放地址法散列查找成功时的平均查找长度。
 *
 * 对散列表中每个已存储的股票，从它的散列地址开始用线性探测找到它所在的位置，
 * 统计探测次数；ASL 就是所有股票探测次数之和 / 股票总数。
 *
 * @param HT           散列表
 * @return 返回 ASL；表中没有股票时返回 0。
 */
double GetASL(HashTable HT) {
    if (HT.key == nullptr || HT.length == 0) {
        return 0.0;
    }

    int totalProbes = 0;
    for (int slot = 0; slot < m; ++slot) {
        const stock& entry = HT.key[slot];
        if (!IsEmptyHashSlot(entry)) {
            totalProbes += ProbeHash(HT, entry.sname).probes;
        }
    }
    return static_cast<double>(totalProbes) / HT.length;
}
