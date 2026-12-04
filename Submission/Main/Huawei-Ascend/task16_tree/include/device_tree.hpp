#ifndef STOCK_DEVICE_TREE_HPP
#define STOCK_DEVICE_TREE_HPP

// Device 只需要两项整数，不传送 trades 中的 string 对象。
// 每个逻辑结点对应一个数组条目，下标与 CPU 的 B、C 完全一致。
struct DeviceValue {
    int volume_t;          // 成交量或其累计值
    int reserved;          // 预留，保持后续 64 位整数的自然对齐
    long long turnover_t;  // 成交额或其累计值
    char padding[48];      // 不参与计算，使每个条目占用 64 字节
};

// 独立的 64 字节条目避免不同核写入同一条 Data Cache 缓存行。
#define DEVICE_VALUE_BYTES 64
#endif
