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
 * struct SqList {
 *     stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * };
 *
 * typedef struct {
 *     stock* stockPtr = nullptr;
 *     int detailIndex = -1;
 * } HeapRecord;
 *
 * typedef struct {
 *     HeapRecord* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * } HeapList;
 */

/**
 * 按行业编码和日期筛选股票，把符合条件的记录存入堆表 H。
 *
 * @param L            股票顺序表
 * @param H            （输出参数）存放筛选结果的堆表
 * @param targetInd    目标行业编码
 * @param targetDate   目标日期
 */
void FilterStocks(
    SqList& L,
    HeapList& H,
    const string& targetInd,
    const string& targetDate
) {
    H.length = 0;
    for (int i = 1; i <= L.length; ++i) {
        stock& record = L.elem[i];
        if (record.briname != targetInd) {
            continue;
        }
        for (int day = 0; day < record.detail_count; ++day) {
            if (record.detail[day].date == targetDate) {
                H.elem[++H.length] = {&record, day};
                break;
            }
        }
    }
}

static double SelectedVolume(const HeapRecord& record) {
    return record.stockPtr->detail[record.detailIndex].volume;
}

/**
 * 向下调整以 s 为根的子树，使其满足大根性质，并统计比较和移动次数。
 *
 * 比较左右子结点时成交量大的优先，成交量相同时取左子结点；
 * 当前记录与较大子结点的成交量相等时视为不小于，停止下沉。
 *
 * @param H            （输出参数）堆表
 * @param s            要调整的子树根下标
 * @param heapSize     当前堆的元素个数
 * @param kcn          （输出参数）比较次数
 * @param rmn          （输出参数）移动次数
 */
void HeapAdjust(
    HeapList& H,
    int s,
    int heapSize,
    int& kcn,
    int& rmn
) {
    if (s < 1 || s > heapSize) {
        return;
    }

    const HeapRecord pending = H.elem[s];
    ++rmn;
    const double volume = SelectedVolume(pending);
    while (s <= heapSize / 2) {
        int child = 2 * s;
        if (child < heapSize) {
            ++kcn;
            if (SelectedVolume(H.elem[child]) < SelectedVolume(H.elem[child + 1])) {
                ++child;
            }
        }
        ++kcn;
        if (volume >= SelectedVolume(H.elem[child])) {
            break;
        }
        H.elem[s] = H.elem[child];
        ++rmn;
        s = child;
    }
    H.elem[s] = pending;
    ++rmn;
}

/**
 * 把无序的堆表 H 建成大根堆，并统计比较和移动次数。
 *
 * @param H            （输出参数）待建堆的顺序表
 * @param kcn          （输出参数）比较次数
 * @param rmn          （输出参数）移动次数
 */
void CreatHeap(
    HeapList& H,
    int& kcn,
    int& rmn
) {
    for (int s = H.length / 2; s >= 1; --s) {
        HeapAdjust(H, s, H.length, kcn, rmn);
    }
}
