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
 */

/**
 * 在已按英文名升序排列的顺序表中折半查找 sname。
 *
 * @param L            已排序的股票顺序表
 * @param sname        待查找的股票英文名
 * @return 找到返回位序（从 1 开始）；未找到返回 -1。
 */
int BinarySearch(SqList& L, string sname) {
    int low = 1;
    int high = L.length;
    while (low <= high) {
        const int mid = low + (high - low) / 2;
        const int order = L.elem[mid].sname.compare(sname);
        if (order == 0) {
            return mid;
        }
        if (order < 0) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    return -1;
}

/**
 * 计算折半查找成功时的平均查找长度 ASL。
 *
 * @param L            已排序的股票顺序表
 * @return 返回 ASL。
 */
double GetASL(SqList& L) {
    if (L.length == 0) {
        return 0.0;
    }

    // 判定树只有最深一层可能未满，结点深度就是成功查找的比较次数。
    long long remaining = L.length;
    long long capacity = 1;
    long long totalComparisons = 0;
    int depth = 1;
    while (remaining > 0) {
        const long long nodes = std::min(remaining, capacity);
        totalComparisons += nodes * depth;
        remaining -= nodes;
        capacity *= 2;
        ++depth;
    }
    return static_cast<double>(totalComparisons) / L.length;
}

/**
 * 用冒泡排序按股票英文名把顺序表 L 升序排列。
 *
 * @param L    股票顺序表（输出参数：排序后按英文名升序）
 */
void BubbleSort(SqList& L) {
    for (int end = L.length; end > 1; --end) {
        bool swapped = false;
        for (int pos = 1; pos < end; ++pos) {
            if (L.elem[pos].sname > L.elem[pos + 1].sname) {
                std::swap(L.elem[pos], L.elem[pos + 1]);
                swapped = true;
            }
        }
        if (!swapped) {
            break;
        }
    }
}
