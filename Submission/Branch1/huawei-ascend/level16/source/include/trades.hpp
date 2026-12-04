#ifndef STOCK_TRADES_HPP
#define STOCK_TRADES_HPP
#include <string>
using namespace std;

// 股票交易记录：成交价与成交额均保存为放大 10000 倍后的整数。
typedef struct trades {
    int trade_id;          // 交易编号
    string stockcode;      // 股票代码
    string date;           // 交易日期
    long long time;        // 当天零点起累计的纳秒数
    int volume_t;          // 成交量，单位为股
    int price;             // 成交价，单位为 0.0001 美元/股
    long long turnover_t;  // 成交额，单位为 0.0001 美元
} trades;

#define MAX_RECORDS 3000000  // 数据文件最多读取的记录数
#define MAXTSIZE 300000      // 一棵二叉树数组最多存放的结点数
#define MAX_CORE_NUM 32      // 本实验允许启动的最多计算核数

// 二叉树的顺序存储：0 号单元存放根结点。

// TODO 1A: 根据 trades 定义二叉树的顺序存储类型。
typedef trades SqBiTree[MAXTSIZE];
// END TODO 1A

// 实际的全局数组在 bi_tree.cpp 中定义，此处给出声明。
extern SqBiTree B;
extern SqBiTree C;

// 每笔成交的股数是 int，累计股数和累计成交额均使用 64 位。
struct PrefixValue {
    long long volume_t;
    long long turnover_t;
};
#endif
