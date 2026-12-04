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
 * typedef struct DailyVolume {
 *     string date;             // 交易日期
 *     double volume;           // 当日行业总成交量
 * } DailyVolume;
 *
 * typedef struct {
 *     stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * } SqList;
 *
 * typedef struct {
 *     DailyVolume* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * } SqListDailyVolume;
 */

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

constexpr int maxDailyVolumes = 5000;

/**
 * 把 DL[left..mid] 和 DL[mid+1..right] 两个有序子表归并成一个有序表，并统计比较和移动次数。
 *
 * @param DL           （输出参数）存放待归并数据的顺序表，归并后该区间有序
 * @param tempArray    临时数组，用于辅助归并
 * @param left         左子表起始下标
 * @param mid          左子表结束下标
 * @param right        右子表结束下标
 * @param kcn          （输出参数）比较次数
 * @param rmn          （输出参数）移动次数
 */
void Merge(
    SqListDailyVolume& DL,
    DailyVolume* tempArray,
    int left,
    int mid,
    int right,
    int& kcn,
    int& rmn
) {
    int i = left;
    int j = mid + 1;
    int dest = left;
    while (i <= mid && j <= right) {
        ++kcn;
        if (DL.elem[i].volume <= DL.elem[j].volume) {
            tempArray[dest++] = DL.elem[i++];
        } else {
            tempArray[dest++] = DL.elem[j++];
        }
    }
    while (i <= mid) {
        tempArray[dest++] = DL.elem[i++];
    }
    while (j <= right) {
        tempArray[dest++] = DL.elem[j++];
    }
    // 每轮归并按写入临时数组的记录数累计 RMN。
    rmn += right - left + 1;
    for (int index = left; index <= right; ++index) {
        DL.elem[index] = tempArray[index];
    }
}

/**
 * 对 DL[left..right] 递归进行归并排序（按成交量升序）。
 *
 * @param DL           （输出参数）待排序的顺序表
 * @param tempArray    临时数组
 * @param left         区间左端
 * @param right        区间右端
 * @param kcn          （输出参数）比较次数
 * @param rmn          （输出参数）移动次数
 */
void MergeSort(
    SqListDailyVolume& DL,
    DailyVolume* tempArray,
    int left,
    int right,
    int& kcn,
    int& rmn
) {
    if (left >= right) {
        return;
    }
    const int mid = left + (right - left) / 2;
    MergeSort(DL, tempArray, left, mid, kcn, rmn);
    MergeSort(DL, tempArray, mid + 1, right, kcn, rmn);
    Merge(DL, tempArray, left, mid, right, kcn, rmn);
}

/**
 * 汇总指定行业所有股票的每日成交量，按日期累加后按成交量升序排序，结果写入 DL。
 *
 * @param L            股票顺序表
 * @param DL           （输出参数）汇总并排序后的日期-成交量表
 * @param briname      行业编码
 * @param kcn          （输出参数）比较次数
 * @param rmn          （输出参数）移动次数
 */
void industryDailyVolume(
    SqList& L,
    SqListDailyVolume& DL,
    string briname,
    int& kcn,
    int& rmn
) {
    DL.length = 0;
    unordered_map<string, int> datePositions;
    for (int i = 1; i <= L.length; ++i) {
        const stock& record = L.elem[i];
        if (record.briname != briname) {
            continue;
        }
        for (int day = 0; day < record.detail_count; ++day) {
            const stockdetail& detail = record.detail[day];
            const auto insertion = datePositions.emplace(detail.date, DL.length + 1);
            if (insertion.second) {
                if (DL.length == maxDailyVolumes) {
                    throw length_error("日期数超过顺序表容量 " + to_string(maxDailyVolumes));
                }
                DL.elem[++DL.length] = {detail.date, 0.0};
            }
            double& volume = DL.elem[insertion.first->second].volume;
            volume += detail.volume;
            if (!isfinite(volume)) {
                throw overflow_error("行业成交量汇总超出范围 " + detail.date);
            }
        }
    }
    if (DL.length > 1) {
        vector<DailyVolume> tempArray(static_cast<size_t>(DL.length) + 1);
        MergeSort(DL, tempArray.data(), 1, DL.length, kcn, rmn);
    }
}
