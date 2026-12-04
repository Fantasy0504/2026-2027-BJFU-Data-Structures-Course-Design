/**
 *
 * typedef struct stockdetail {
 *     string date;             // 交易日期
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
 * struct SqList {
 *     stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * };
 *
 * struct SortRecord {
 *     stock* stockPtr = nullptr;
 *     int detailIndex = -1;
 * };
 *
 * struct SortList {
 *     SortRecord* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * };
 */

/**
 * 筛选出指定日期有交易记录的股票，结果存入排序表 SL。
 *
 * @param L            股票顺序表
 * @param SL           （输出参数）存放筛选结果的排序表
 * @param targetDate   指定日期
 */
void FilterStocksByDate(
    SqList& L,
    SortList& SL,
    const string& targetDate
) {
    SL.length = 0;
    for (int i = 1; i <= L.length; ++i) {
        stock& record = L.elem[i];
        for (int day = 0; day < record.detail_count; ++day) {
            if (record.detail[day].date == targetDate) {
                SL.elem[++SL.length] = {&record, day};
                break;
            }
        }
    }
}

static double SelectedVolume(const SortRecord& record) {
    return record.stockPtr->detail[record.detailIndex].volume;
}

/**
 * 对 SL 按成交量从小到大做直接插入排序，并统计比较和移动次数。
 *
 * @param SL           （输出参数）待排序的排序表，排序后被就地修改
 * @param kcn          （输出参数）关键字比较次数，函数会累加
 * @param rmn          （输出参数）记录移动次数，函数会累加
 */
void InsertSort(
    SortList& SL,
    int& kcn,
    int& rmn
) {
    for (int i = 2; i <= SL.length; ++i) {
        // 每轮都暂存并回填，右移的每条记录也计一次移动。
        const SortRecord pending = SL.elem[i];
        ++rmn;
        const double volume = SelectedVolume(pending);
        int j = i - 1;
        for (; j >= 1; --j) {
            ++kcn;
            if (volume >= SelectedVolume(SL.elem[j])) {
                break;
            }
            SL.elem[j + 1] = SL.elem[j];
            ++rmn;
        }
        SL.elem[j + 1] = pending;
        ++rmn;
    }
}
