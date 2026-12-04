/**
 *
 * struct stockdetail {
 *     string date;
 *     double openprice = 0;
 *     double closeprice = 0;
 *     double highest = 0;
 *     double lowest = 0;
 *     double volume = 0;
 *     double turnover = 0;
 *     string changerate;
 *     string risefallrate;
 *     double risefallamount = 0;
 * };
 *
 * struct stock {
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
 * };
 *
 * struct SqList {
 *     stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * };
 */

/**
 * 按股票简称在顺序表中查找并删除该股票。
 *
 * @param L            股票顺序表（输出参数：删除后其余元素前移，length 减 1）
 * @param indusname    待删除股票的简称
 * @return 成功返回新分配的 stock*（其中 detail 是新拷贝，调用方需释放 detail 和对象本身）；失败返回 nullptr。
 */
stock* DeleteStock(SqList& L, string indusname) {

    if (L.elem == nullptr) {
        return nullptr;
    }

    int pos = 1;
    while (pos <= L.length && L.elem[pos].indusname != indusname) {
        ++pos;
    }
    if (pos > L.length) {
        return nullptr;
    }

    stock& target = L.elem[pos];
    auto deleted = make_unique<stock>(target);
    // 结构体复制会复制指针值。副本只接管自己分配的行情数组。
    deleted->detail = nullptr;
    deleted->detail_count = 0;
    if (target.detail_count > 0) {
        auto details = make_unique<stockdetail[]>(static_cast<size_t>(target.detail_count));
        for (size_t i = 0; i < static_cast<size_t>(target.detail_count); ++i) {
            details[i] = target.detail[i];
        }
        deleted->detail = details.release();
        deleted->detail_count = target.detail_count;
    }

    // 深拷贝完成后才修改原表。前移时显式移交裸指针的所有权。
    delete[] target.detail;
    target.detail = nullptr;
    target.detail_count = 0;
    for (int i = pos; i < L.length; ++i) {
        L.elem[i] = std::move(L.elem[i + 1]);
        L.elem[i + 1].detail = nullptr;
        L.elem[i + 1].detail_count = 0;
    }
    L.elem[L.length] = stock{};
    --L.length;
    return deleted.release();
}
