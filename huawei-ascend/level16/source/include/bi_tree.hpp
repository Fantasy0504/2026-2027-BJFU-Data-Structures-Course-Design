#ifndef STOCK_BI_TREE_HPP
#define STOCK_BI_TREE_HPP
#include "trades.hpp"
#include <vector>
using namespace std;

// 计算不小于真实记录数的最小的 2 的幂，并检查树的容量。
int PaddedLeafCount(int recordCount);
// 根据补齐后的叶子结点数计算树的最大高度。
int TreeHeight(int leaves);
// 将当前层的结点数和层内编号换算为树数组的实际下标。
int TreeIndex(int count, int j);
// 根据请求核数和当前层结点数确定实际参与计算的核数。
int ActiveCoreCount(int requested, int count);

// 建树时保存成交记录；重复计时前只恢复两项数值。
void CreateBiTree(const vector<trades> &A, int leaves, int requested = 1);
// 恢复输入叶子结点的两项数值，并清零内部结点与 C 中的累计值。
void ResetTreeValues(const vector<trades> &A, int leaves);
// 在 CPU 上逐层执行正向遍历，计算 B 中各结点的子树和。
void ForwardCpu(int leaves);
// 在 CPU 上逐层执行反向遍历，计算 C 中各结点的前缀结果。
void BackwardCpu(int leaves);
// 读出记录字段与 64 位累计成交量组合成的完整结点值。
PrefixValue CpuSubtreeValue(int position);
PrefixValue CpuPrefixValue(int position);
// 按输入顺序收集 C 的叶子结点值，返回各位置的两项前缀和。
vector<PrefixValue> CollectPrefixes(int leaves);
#endif
