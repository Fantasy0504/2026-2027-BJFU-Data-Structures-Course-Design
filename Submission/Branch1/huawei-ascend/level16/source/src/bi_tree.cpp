#include "bi_tree.hpp"
#include <climits>
#include <stdexcept>
using namespace std;

// 数组放在全局存储区，避免把大数组放入函数的局部栈中。

// TODO 1B: 定义保存子树和与前缀结果的两个全局数组。
SqBiTree B;
SqBiTree C;
// END TODO 1B

// SqBiTree 保留单笔成交记录类型，所有累计股数另外按相同下标以 64 位保存。
static long long sumVolumeB[MAXTSIZE];
static long long sumVolumeC[MAXTSIZE];

static void StoreVolume(trades &node, long long &sum, long long value)
{
    sum = value;
    // 单笔记录字段只能镜像可由 int 表示的累计值。
    node.volume_t = value <= INT_MAX ? static_cast<int>(value) : 0;
}

PrefixValue CpuSubtreeValue(int position)
{
    PrefixValue result = {sumVolumeB[position], B[position].turnover_t};
    return result;
}

PrefixValue CpuPrefixValue(int position)
{
    PrefixValue result = {sumVolumeC[position], C[position].turnover_t};
    return result;
}

// 叶子结点数补齐为不小于记录数的最小的 2 的幂。
int PaddedLeafCount(int recordCount)
{
    if (recordCount <= 0)
        throw runtime_error("record count must be positive");
    int leaves = 1;
    while (leaves < recordCount) {
        if (leaves > MAXTSIZE / 2)
            throw runtime_error("tree exceeds MAXTSIZE");

        // TODO 2A: 叶子结点数每次扩大为原来的两倍。
        leaves *= 2;
        // END TODO 2A

    }
    if (2LL * leaves - 1 > MAXTSIZE)
        throw runtime_error("tree exceeds MAXTSIZE");
    return leaves;
}

// 根据补齐后的叶子结点数计算树的最大高度。
int TreeHeight(int leaves)
{
    int height = 0;
    while (leaves > 1) {
        leaves = leaves / 2;
        height++;
    }
    return height;
}

// count 是当前层的结点数，j 是当前层从 1 开始的编号。
// 对应教材位置 (h,j) 的实际数组下标为 count+j-2。
int TreeIndex(int count, int j)
{
    return count + j - 2;
}

// 根据请求核数和当前层结点数确定实际参与计算的核数。
int ActiveCoreCount(int requested, int count)
{
    if (count < requested)
        return count;
    else
        return requested;
}

// A 为按成交顺序排列的真实记录；leaves 为补齐后的叶子结点数。
// 初始化 B、C 数组，并将成交记录按顺序存入对应的叶子结点位置。
void CreateBiTree(const vector<trades> &A, int leaves, int requested)
{
    if (leaves != PaddedLeafCount((int)A.size()))
        throw runtime_error("incorrect padded leaf count");
    // 先确定叶子结点的分块范围，再按范围初始化树的叶子结点。
    int cores = ActiveCoreCount(requested, leaves);
    if (cores <= 0 || leaves % cores != 0)
        throw runtime_error("invalid initial partition");
    int blockSize = leaves / cores;
    int nodes = 2 * leaves - 1;
    // 内部结点及补零叶子结点不代表新增成交，其他字段保持空值。
    for (int i = 0; i < nodes; i++) {
        B[i].trade_id = 0;
        B[i].stockcode = "";
        B[i].date = "";
        B[i].time = 0;
        B[i].volume_t = 0;
        B[i].price = 0;
        B[i].turnover_t = 0;
        C[i] = B[i];
    }
    // 这里由 CPU 按块准备输入；同一块的叶子结点在数组中连续存放。
    // NPU 运行时也按核编号分配连续范围。
    for (int core = 0; core < cores; core++) {
        int begin = core * blockSize;        // 当前块的输入起点，包含该位置
        int end = (core + 1) * blockSize;    // 当前块的输入终点，不包含该位置
        for (int i = begin; i < end; i++) {
            if (i < (int)A.size()) {

                // TODO 2B: 将第 i 条成交记录存入 B 的对应叶子结点。
                int position = leaves - 1 + i;
                B[position] = A[i];
                // END TODO 2B

                C[position] = A[i];
                C[position].volume_t = 0;
                C[position].turnover_t = 0;
            }
            // 超过真实记录数的位置已经初始化为零。
        }
    }
}

// 恢复输入叶子结点的两项数值，并清零内部结点与 C 中的累计值。
void ResetTreeValues(const vector<trades> &A, int leaves)
{
    int nodes = 2 * leaves - 1;
    for (int i = 0; i < nodes; i++) {
        B[i].volume_t = 0;
        B[i].turnover_t = 0;
        C[i].volume_t = 0;
        C[i].turnover_t = 0;
    }
    for (int i = 0; i < (int)A.size(); i++) {
        int position = leaves - 1 + i;
        B[position].volume_t = A[i].volume_t;
        B[position].turnover_t = A[i].turnover_t;
    }
}

// 正向遍历：B(h,j)=B(h-1,2*j-1)+B(h-1,2*j)。
void ForwardCpu(int leaves)
{
    for (int i = leaves - 1; i < 2 * leaves - 1; ++i)
        sumVolumeB[i] = B[i].volume_t;
    int height = TreeHeight(leaves);
    int count = leaves;
    for (int h = 1; h <= height; h++) {
        count = count / 2;
        for (int j = 1; j <= count; j++) {
            int current = TreeIndex(count, j);
            int left = TreeIndex(2 * count, 2 * j - 1);
            int right = TreeIndex(2 * count, 2 * j);
            StoreVolume(B[current], sumVolumeB[current], sumVolumeB[left] + sumVolumeB[right]);
            B[current].turnover_t = B[left].turnover_t + B[right].turnover_t;
        }
    }
}

// 反向遍历：先算根层，再按教材的三种情况逐层计算到叶子结点。
void BackwardCpu(int leaves)
{
    int height = TreeHeight(leaves);
    int count = 1;
    for (int h = height; h >= 0; h--) {
        for (int j = 1; j <= count; j++) {
            int current = TreeIndex(count, j);
            if (j == 1) {
                // 当前层第一个结点：C(h,1)=B(h,1)。
                StoreVolume(C[current], sumVolumeC[current], sumVolumeB[current]);
                C[current].turnover_t = B[current].turnover_t;
            } else if (j % 2 == 0) {
                // 右孩子：C(h,j)=C(h+1,j/2)。
                // parent 是当前右孩子的双亲结点的实际数组下标。
                int parent = TreeIndex(count / 2, j / 2);
                StoreVolume(C[current], sumVolumeC[current], sumVolumeC[parent]);
                C[current].turnover_t = C[parent].turnover_t;
            } else {
                // 其余左孩子：取前一棵双亲子树的累计值，加当前子树和。
                // C(h,j)=C(h+1,(j-1)/2)+B(h,j)。
                // previous 是上一层中当前双亲左侧紧邻结点的下标。
                int previous = TreeIndex(count / 2, (j - 1) / 2);
                StoreVolume(C[current], sumVolumeC[current], sumVolumeC[previous] + sumVolumeB[current]);
                C[current].turnover_t = C[previous].turnover_t + B[current].turnover_t;
            }
        }
        count = count * 2;
    }
}

// 按输入顺序收集 C 的叶子结点值，返回各位置的两项前缀和。
vector<PrefixValue> CollectPrefixes(int leaves)
{
    vector<PrefixValue> result(leaves);
    for (int i = 0; i < leaves; i++) {
        int position = leaves - 1 + i;
        result[i] = CpuPrefixValue(position);
    }
    return result;
}
