#ifndef STOCK_SEQ_LIST_HPP
#define STOCK_SEQ_LIST_HPP
#include "trades.hpp"
using namespace std;

const int MAXSIZE = 3000000;  // 顺序表的最大容量

// 初始化空表、按原顺序构建表，以及销毁表。
bool InitList_Sq(SqList &L);
bool CreateList_Sq(SqList &L, const trades records[], int n);
void DestroyList_Sq(SqList &L);
// 辅助操作：插入使用从 1 开始的位序，查找失败返回 0。
bool ListInsert_Sq(SqList &L, int i, trades e);
int LocateTrade_Sq(const SqList &L, int tradeId);
#endif
