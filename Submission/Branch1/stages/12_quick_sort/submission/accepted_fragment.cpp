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
 * 筛选出指定城市、指定日期有交易记录的股票，结果存入排序表 SL。
 *
 * @param L            股票顺序表
 * @param SL           （输出参数）存放筛选结果的排序表
 * @param targetCity   指定城市
 * @param targetDate   指定日期
 */
void FilterStocksByCityAndDate(
    SqList& L,
    SortList& SL,
    const string& targetCity,
    const string& targetDate
) {
    SL.length = 0;
    for (int i = 1; i <= L.length; ++i) {
        stock& record = L.elem[i];
        if (record.city != targetCity) {
            continue;
        }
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
 * 快速排序的划分：以 low 为枢轴，把比枢轴小的放左边、大的放右边，并统计比较和移动次数。
 *
 * 按教材写法：先把枢轴记录暂存到 SL.elem[0]（计 1 次移动），每次填坑赋值计 1 次
 * （low == high 时的自赋值也计），最后把 SL.elem[0] 放回 low 位置再计 1 次。
 *
 * @param SL           （输出参数）待划分的排序表
 * @param low          区间左端
 * @param high         区间右端
 * @param kcn          （输出参数）比较次数，函数会累加
 * @param rmn          （输出参数）移动次数，函数会累加
 * @return 返回枢轴最终所在的位置。
 */
int Partition(
    SortList& SL,
    int low,
    int high,
    int& kcn,
    int& rmn
) {
    SL.elem[0] = SL.elem[low];
    ++rmn;
    const double pivot = SelectedVolume(SL.elem[0]);
    while (low < high) {
        while (low < high) {
            ++kcn;
            if (SelectedVolume(SL.elem[high]) < pivot) {
                break;
            }
            --high;
        }
        // 指针相遇时，填坑的自赋值同样计入移动次数。
        SL.elem[low] = SL.elem[high];
        ++rmn;
        while (low < high) {
            ++kcn;
            if (SelectedVolume(SL.elem[low]) > pivot) {
                break;
            }
            ++low;
        }
        SL.elem[high] = SL.elem[low];
        ++rmn;
    }
    SL.elem[low] = SL.elem[0];
    ++rmn;
    return low;
}

static void QuickSortRange(SortList& SL, int low, int high, int& kcn, int& rmn) {
    if (low >= high) {
        return;
    }
    const int pivot = Partition(SL, low, high, kcn, rmn);
    QuickSortRange(SL, low, pivot - 1, kcn, rmn);
    QuickSortRange(SL, pivot + 1, high, kcn, rmn);
}

/**
 * 快速排序：按成交量把排序表 SL 升序排列，并统计比较和移动次数。
 *
 * 以子表第一个记录为枢轴，先调用 Partition 完成一趟划分，再对枢轴左右两个子表递归排序。
 *
 * @param SL           （输出参数）待排序的排序表
 * @param kcn          （输出参数）比较次数
 * @param rmn          （输出参数）移动次数
 */
void QuickSort(
    SortList& SL,
    int& kcn,
    int& rmn
) {
    QuickSortRange(SL, 1, SL.length, kcn, rmn);
}
