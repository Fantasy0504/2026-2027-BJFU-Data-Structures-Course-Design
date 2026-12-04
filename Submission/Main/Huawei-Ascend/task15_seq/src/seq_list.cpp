#include "seq_list.hpp"
using namespace std;

// 初始化时申请连续存储空间，当前有效元素数从 0 开始。
bool InitList_Sq(SqList &L)
{
    if (L.elem != 0) return false;

    // TODO 2A：申请 MAXSIZE 条成交记录的空间，并将表长置为 0。
    L.elem = new trades[MAXSIZE];//申请顺序表空间
    L.length = 0;
    // END TODO 2A

    return true;
}

bool CreateList_Sq(SqList &L, const trades records[], int n)
{
    // 构建操作以已初始化的空表为起点，容量与参数检查已经给出。
    if (L.elem == 0 || L.length != 0 || n < 0 || n > MAXSIZE) return false;
    if (n > 0 && records == 0) return false;

    // TODO 2B：用一个 for 循环依次存入各条成交记录，并更新表长。
    for (int i = 0;i < n;i++)
    {
        L.elem[i] = records[i];//按原顺序复制
        L.length++;
    }
    // END TODO 2B
    
    return true;
}

// new[] 对应 delete[]，释放后重置指针与表长。
void DestroyList_Sq(SqList &L)
{
    delete [] L.elem;
    L.elem = 0;
    L.length = 0;
}

bool ListInsert_Sq(SqList &L, int i, trades e)
{
    if (i < 1 || i > L.length + 1) return false;
    if (L.length >= MAXSIZE) return false;
    // 辅助插入操作已经提供；第 i 个位置对应数组下标 i-1。
    // 从后向前移动元素，避免覆盖尚未移动的记录。
    for (int j = L.length - 1; j >= i - 1; j--)
        L.elem[j + 1] = L.elem[j];
    L.elem[i - 1] = e;
    ++L.length;
    return true;
}

// 顺序查找：找到时返回逻辑位序，未找到返回 0。
int LocateTrade_Sq(const SqList &L, int tradeId)
{
    for (int i = 0; i < L.length; ++i)
        if (L.elem[i].trade_id == tradeId) return i + 1;
    return 0;
}
