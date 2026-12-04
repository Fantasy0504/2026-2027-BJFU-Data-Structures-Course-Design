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
 * typedef struct {
 *     stock* elem;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length;
 * } SqList;
 */

/**
 * 按简称找到股票，把它的公司全称改为 newcompany，并返回修改后的股票对象。
 *
 * @param L            股票顺序表（输出参数：对应记录的 wholecompany 会被修改）
 * @param indusname    待修改股票的简称
 * @param newcompany   修改后的公司全称
 * @return 成功返回一个 new 出来的 stock*；失败返回 nullptr。
 */
stock* ModifyStock(SqList& L, string indusname, string newcompany) {
   
    if (L.elem == nullptr) {
        return nullptr;
    }

    for (int i = 1; i <= L.length; ++i) {
        stock& s = L.elem[i];
        if (s.indusname != indusname) {
            continue;
        }

        // 副本拥有自己的基本信息，并借用表中的行情数组。
        auto modified = make_unique<stock>(s);
        modified->wholecompany = newcompany;
        // 副本准备完毕后更新原表，字符串交换不需要再分配内存。
        s.wholecompany.swap(newcompany);
        return modified.release();
    }
    return nullptr;
}
