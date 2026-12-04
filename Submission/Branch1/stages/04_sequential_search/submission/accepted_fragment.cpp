/**
 *
 * typedef struct stockdetail {
 *     string date;             // 日期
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
 * struct SqList{
 *     stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;
 * } ;
 */

/**
 * 在顺序表中从头到尾顺序查找英文名为 sname 的股票。
 *
 * @param L            股票顺序表
 * @param sname        待查找的股票英文名
 * @return 找到返回该股票在表中的位序（从 1 开始）；未找到返回 -1。
 */
int SequentialSearch(SqList& L, string sname) {
    for (int pos = 1; pos <= L.length; ++pos) {
        if (L.elem[pos].sname == sname) {
            return pos;
        }
    }
    return -1;
}

/**
 * 计算等概率情况下顺序查找成功的平均查找长度 ASL。
 *
 * @param L            股票顺序表
 * @return 返回 ASL = (1+2+...+n)/n。
 */
double GetASL(SqList& L) {
    // 等概率查找时，第 i 项比较 i 次，取 1 到 n 的算术平均值。
    return L.length == 0 ? 0.0 : (static_cast<double>(L.length) + 1.0) / 2.0;
}
