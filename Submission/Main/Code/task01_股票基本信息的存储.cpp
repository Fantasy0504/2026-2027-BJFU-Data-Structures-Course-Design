//Done
#include <bits/stdc++.h>
#define MAXSIZE 5000
using namespace std;

// ==================== 数据结构定义 ====================

// 股票每日价格信息
typedef struct stockdetail 
{
    string date;             // 日期
    double openprice;        // 开盘价
    double closeprice;       // 收盘价
    double highest;          // 最高价
    double lowest;           // 最低价
    double volume;           // 成交量
    double turnover;         // 成交额
    string changerate;       // 换手率
    string risefallrate;     // 涨跌幅
    double risefallamount;   // 涨跌额
}stockdetail;

// 股票基本信息
typedef struct stock 
{
    string stockcode;        // 股票代码
    string indusname;        // 股票简称
    string sname;            // 英文名
    string briname;          // 行业编码
    string pricate;          // 一级门类
    string seccate;          // 二级门类
    string listexchange;     // 上市交易所
    string wholecompany;     // 公司全称
    string launchdate;       // 上市日期
    string provin;           // 省份
    string city;             // 城市
    string legalper;         // 法人
    string addr;             // 地址
    string url;              // 网址
    string email;            // 邮箱
    string callnum;          // 电话
    string mainbus;          // 主营业务
    string scopeofbus;       // 经营范围
    stockdetail* detail = nullptr; // 每日价格信息数组
    int detail_count = 0;          // 每日价格记录数量
}stock;

// 顺序表
typedef struct SqList
{
    stock* elem = nullptr;  // 股票数组，elem[1] ~ elem[length] 为有效数据，elem[0] 不用
    int length = 0;         // 股票数量
}SqList;

// ==================== 函数声明 ====================

void InitList(SqList& L);
void ReadDetail(stock& s, string detailDir);
void ReadFile(SqList& L, string infoFilename, string detailDir);


/**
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
 *     stockdetail* detail = nullptr; // 每日价格信息数组
 *     int detail_count = 0;          // 每日价格记录数量
 * } stock;
 *
 * typedef struct {
 *     stock* elem = nullptr;  // 股票数组，elem[1] ~ elem[length] 为有效数据，elem[0] 不用
 *     int length = 0;         // 股票数量
 * } SqList;
 */

/**
 * 初始化顺序表：为 elem 分配数组并把 length 置 0。
 *
 * @param L            （输出参数）待初始化的顺序表
 */
void InitList(SqList& L) 
{
    L.elem = new stock[MAXSIZE + 1];//为什么+1,因为下标从1~length,多加的1是elem[0]
    L.length = 0;
}

/**
 * 读取单支股票的每日行情，填入 s.detail 和 s.detail_count。
 *
 * @param s            （输出参数）要填充的股票记录
 * @param detailDir    每日行情文件所在目录（detail）
 */

void ReadDetail(stock& s, string detailDir)
{
    string filename = detailDir + "/" + s.stockcode + ".txt";//字符串拼接获取文件名
    ifstream fin(filename);
    if (!fin.is_open())
    {
        cout << "detail文件打开失败" << endl;
        return;
    }
    string info;
    int count = 0;//非空detail的数量
    while (getline(fin,info))
    {
        if (!info.empty() && info.back() == '\r')//去掉行尾的回车
        {
            info.pop_back();
        }
        if (!info.empty())
        {
            count++;
        }
    }
    if (count == 0)//相当于都是空的detail,直接返回即可
    {
        fin.close();
        return;
    }
    s.detail = new stockdetail[count];//detail数组,下标从0开始
    fin.clear();//clear文件
    fin.seekg(0);//回到文件开头,重置状态
    // 第二遍：逐行读取行情
    int index = 0;
    while (getline(fin,info))
    {
        if (!info.empty() && info.back() == '\r')//去掉行尾的回车
        {
            info.pop_back();
        }
        if (info.empty())
        {
            continue;
        }
        for (int i = 0;i < info.size();i++)//遍历info,分号换成空格(因为要用stringstream读取)
        {
            if (info[i] == ';')
            {
                info[i] = ' ';
            }
        }
        stringstream ss(info);//stringstream分割字符串
        stockdetail d;
        if (ss >> d.date >> d.openprice >> d.closeprice >> d.highest >> d.lowest >> d.volume >> d.turnover >> d.changerate >> d.risefallrate >> d.risefallamount)
        {
            s.detail[index++] = d;//下标从0开始,存入s中
        }
    }
    s.detail_count = index;//同时保存一下s的大小
    fin.close();
}

/**
 * 从股票基本信息文件读取全部记录及每日行情，按顺序存入顺序表 L。
 *
 * @param L            （输出参数）保存结果的顺序表
 * @param infoFilename 股票基本信息文件名（stocks.txt）
 * @param detailDir    每日行情目录（detail）
 */

void ReadFile(SqList& L, string infoFilename, string detailDir)
{
    ifstream fin(infoFilename);
    if (!fin.is_open())
    {
        cout << "stock.txt打开失败" << endl;
        return;
    }
    string info;//某一行的信息
    stock s;
    while (getline(fin,info))//一行一行读取
    {
        if (!info.empty() && info.back() == '\r')//去掉行尾的回车
        {
            info.pop_back();
        }
        if (info == "#")//某一个股票信息读取完——读到#
        {
            if (!s.stockcode.empty() && L.length < MAXSIZE)//解释为什么是 < 不是 <= 因为最后一个股票(下标MAXSIZE)没有#
            {
                ReadDetail(s,detailDir);//读取股票的detail
                L.elem[++L.length] = s;//存入SqList,push_back操作,下标从1开始
            }
            // 准备读取下一支股票
            s = stock{};//调用stock构造函数,clear一下s
            continue;
        }
        // 找到字段名与字段内容之间的第一个冒号
        int pos = info.find(':');//找到:的位置
        if ((size_t)pos == string::npos) { continue;}//找不到冒号,就是有问题的数据,跳过即可
        string key = info.substr(0, pos);//提取:前面的内容
        string value = info.substr(pos + 1);//提取:后面的内容
        //根据key的情况,对s进行赋值
        if (key == "CODE")
        {
            s.stockcode = value;
        }
        else if (key == "股票简称")
        {
            s.indusname = value;
        }
        else if (key == "英文名")
        {
            s.sname = value;
        }
        else if (key == "机构名称")
        {
            s.wholecompany = value;
        }
        else if (key == "上市交易所")
        {
            s.listexchange = value;
        }
        else if (key == "行业编码")
        {
            s.briname = value;
        }
        else if (key == "行业大类")
        {
            s.pricate = value;
        }
        else if (key == "行业二级类")
        {
            s.seccate = value;
        }
        else if (key == "上市日期")
        {
            s.launchdate = value;
        }
        else if (key == "省份")
        {
            s.provin = value;
        }
        else if (key == "城市")
        {
            s.city = value;
        }
        else if (key == "法人")
        {
            s.legalper = value;
        }
        else if (key == "地址")
        {
            s.addr = value;
        }
        else if (key == "网址")
        {
            s.url = value;
        }
        else if (key == "邮箱")
        {
            s.email = value;
        }
        else if (key == "电话")
        {
            s.callnum = value;
        }
        else if (key == "主营业务")
        {
            s.mainbus = value;
        }
        else if (key == "经营范围")
        {
            s.scopeofbus = value;
        }
    }
    //如果最后一支股票后面没有#，循环结束后还要保存它
    if (!s.stockcode.empty() && L.length < MAXSIZE)
    {
        ReadDetail(s, detailDir);
        L.elem[++L.length] = s;
    }
    fin.close();
}

/**
 * 输出顺序表中第 pos 支股票的全部信息。价格、成交量等浮点数保留 3 位小数。
 *
 * @param L            股票顺序表
 * @param pos          股票位置（从 1 开始）
 * @param out          （输出参数）结果输出流
 */

void Print(const SqList& L, int pos, ostream& out)
{
    if (pos < 1 || pos > L.length) { return;}//位置超出范围,不输出
    //逐行输出股票基本信息
    out << "股票代码: " << L.elem[pos].stockcode << endl;
    out << "股票简称: " << L.elem[pos].indusname << endl;
    out << "英文名: " << L.elem[pos].sname << endl;
    out << "行业编码: " << L.elem[pos].briname << endl;
    out << "一级门类: " << L.elem[pos].pricate << endl;
    out << "二级门类: " << L.elem[pos].seccate << endl;
    out << "上市交易所: " << L.elem[pos].listexchange << endl;
    out << "公司全称: " << L.elem[pos].wholecompany << endl;
    out << "上市日期: " << L.elem[pos].launchdate << endl;
    out << "省份: " << L.elem[pos].provin << endl; 
    out << "城市: " << L.elem[pos].city << endl;
    out << "法人: " << L.elem[pos].legalper << endl;
    out << "地址: " << L.elem[pos].addr << endl;
    out << "网址: " << L.elem[pos].url << endl;
    out << "邮箱: " << L.elem[pos].email << endl;
    out << "电话: " << L.elem[pos].callnum << endl;
    out << "主营业务: " << L.elem[pos].mainbus << endl;
    out << "经营范围: " << L.elem[pos].scopeofbus << endl;
    for (int i = 0;i < L.elem[pos].detail_count;i++)
    {
        out << "日期: " << L.elem[pos].detail[i].date
            << fixed << setprecision(3)
            << " 开盘价: " << L.elem[pos].detail[i].openprice
            << " 收盘价: " << L.elem[pos].detail[i].closeprice
            << " 最高价: " << L.elem[pos].detail[i].highest
            << " 最低价: " << L.elem[pos].detail[i].lowest
            << " 成交量: " << L.elem[pos].detail[i].volume
            << " 成交额: " << L.elem[pos].detail[i].turnover
            << " 换手率: " << L.elem[pos].detail[i].changerate
            << " 涨跌幅: " << L.elem[pos].detail[i].risefallrate
            << " 涨跌额: " << L.elem[pos].detail[i].risefallamount << endl;
    }
}

// ==================== 释放顺序表 ====================

void FreeList(SqList& L) 
{
    if (L.elem == nullptr) 
    {
        L.length = 0;
        return;
    }
    // 释放每支股票的每日价格数组
    for (int i = 0; i < L.length; i++) 
    {
        delete[] L.elem[i].detail;
        L.elem[i].detail = nullptr;
        L.elem[i].detail_count = 0;
    }
    // 释放股票数组
    delete[] L.elem;
    L.elem = nullptr;
    L.length = 0;
}

// ==================== 文件输出股票信息 ====================

// out 为输出流，可传入任意 ofstream

// ==================== 主函数 ====================

int main() 
{
    SqList L;
    InitList(L);
    // 原始股票数据文件及详情目录
    string infoFilename = "stocks.txt";
    string detailDir = "detail";
    // 从文件读取查询位置
    ifstream fin("input.txt");
    int pos;
    if (!fin.is_open() || !(fin >> pos)) 
    {
        FreeList(L);
        return 1;
    }
    fin.close();
    // 读取股票数据
    ReadFile(L, infoFilename, detailDir);
    // 将查询结果写入文件
    ofstream fout("result.txt");
    if (!fout.is_open()) 
    {
        FreeList(L);
        return 1;
    }
    // 输出股票信息
    Print(L, pos, fout);
    fout.close();
    FreeList(L);
    return 0;
}

