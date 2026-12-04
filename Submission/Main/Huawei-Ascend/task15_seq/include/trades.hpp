#ifndef STOCK_TRADES_HPP
#define STOCK_TRADES_HPP
#include <string>
using namespace std;

// 一条记录对应一笔成交，价格和成交额均保存为放大后的整数。
typedef struct trades {
    int trade_id;          // 交易编号
    string stockcode;      // 股票代码
    string date;           // 交易日期
    long long time;        // 交易时间：当天零点起的纳秒数
    int volume_t;          // 成交量：股
    int price;             // 成交价：0.0001 美元/股
    long long turnover_t;  // 成交额：0.0001 美元
} trades;

typedef struct {

    // TODO 1A：定义存储空间基地址 elem 和当前表长 length 两个成员。
    trades *elem;//顺序表的数据空间
    int length;//当前记录数
    // END TODO 1A
} SqList;

// NPU 输入只保留计算需要的两列整数，两个数组下标一一对应。
typedef struct {
    long long *volume;     // 提取的成交量，提升为 64 位整数
    long long *turnover;   // 提取的成交额
    int length;
} NumericInput;

// CPU 与 NPU 使用相同的两项求和结果。
typedef struct {
    long long volume;      // 成交量合计
    long long turnover;    // 成交额合计
} SumResult;

// 每核写入四个 64 位整数，共 32 字节。
// 前两项为局部合计，后两项为区间起点与终点，供正确性检查使用。
enum { PARTIAL_STRIDE = 4, MAX_CORE_NUM = 32 };
#endif
