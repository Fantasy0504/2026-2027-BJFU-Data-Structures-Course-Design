
#include <bits/stdc++.h>
#define MAXSIZE 10000
using namespace std;

/*================ 数据结构定义 ================*/

typedef struct Relation
{
    string relation;    // 关系名称
    string rule[10];    // 规则数组
}Relation;

/*================ 学生函数声明 ================*/

// 字符串匹配函数
int BF(string t, string s);
//查找实体所有匹配位置
void findAllMatches(string t, string s, int positions[], int &count);
//关系抽取函数
bool RelationExtraction(char* text,char* entity1,char* entity2,Relation* r,int relationCount,ofstream& fout);

/**
 *
 * typedef struct {
 *     string relation;    // 关系名称
 *     string rule[10];    // 规则数组
 * } Relation;
 */

/**
 * 用 BF（朴素模式匹配）在主串 t 中查找模式串 s。
 *
 * @param t            主串
 * @param s            模式串
 * @return 找到返回起始下标；未找到返回 -1。
 */
int BF(string t, string s) 
{
    int i = 0;
    int j = 0;
    while (i < t.size() && j < s.size())
    {
        if (t[i] == s[j])//匹配成功,同时跑一个
        {
            i++;
            j++;
        }
        else//回溯
        {
            i = i - j + 1;
            j = 0;
        }
    }
    if (j == s.size()) { return i - s.size();}
    else { return -1;}
}

/**
 * 找出模式串 s 在主串 t 中出现的全部位置。
 *
 * @param t            主串
 * @param s            模式串
 * @param positions    （输出参数）存放所有匹配下标的数组
 * @param count        （输出参数）匹配个数，函数会写入
 */
void findAllMatches(string t, string s, int positions[], int &count) 
{
    int i = 0;
    int j = 0;
    while (i < t.size() && j < s.size())
    {
        if (t[i] == s[j])
        {
            i++;
            j++;
        }
        else
        {
            i = i - j + 1;
            j = 0;
        }
        if (j == s.size())//找到了
        {
            positions[count++] = i - j;//先存位置,然后回溯
            i = i - j + 1;
            j = 0;
        }
    }
}

/**
 * 判断两个实体之间是否存在规则表中定义的关系，并把三元组写入输出流 fout。
 *
 * 规则表共 relationCount 组，合法下标为 r[0] ~ r[relationCount-1]。
 * 同一对实体在文本中多次出现且都能匹配规则时，按出现顺序输出所有匹配的三元组。
 *
 * @param text          非结构化文本
 * @param entity1       实体 1
 * @param entity2       实体 2
 * @param r             关系规则表（平台已初始化）
 * @param relationCount 规则组数
 * @param fout          （输出参数）结果输出流，函数会写入三元组
 * @return 存在关系返回 true；否则返回 false。
 */
bool RelationExtraction(char* text,char* entity1,char* entity2,Relation* r,int relationCount,ofstream& fout) 
{
    string s = text;
    string name1 = entity1;
    string name2 = entity2;
    int positions1[MAXSIZE];
    int positions2[MAXSIZE];
    int count1 = 0;
    int count2 = 0;
    bool flag = false;//能不能找到
    findAllMatches(s,name1,positions1,count1);
    findAllMatches(s,name2,positions2,count2);
    for (int i = 0;i < count1;i++)//遍历positions1
    {
        int left = positions1[i] + name1.size();//计算middle字符串的左端点(闭区间)
        for (int j = 0;j < count2;j++)
        {
            int right = positions2[j];//计算middle字符串的右端点(开区间)
            if (right < left) {  continue;}//跳过不合法的left,right
            string middle = s.substr(left,right - left);//保存middle字符串
            string rule = "A" + middle + "B";
            for (int k = 0;k < relationCount;k++)//遍历Relation r
            {
                for (int l = 0;l < 10 && !r[k].rule[l].empty();l++)//在Relation r的rule字符数组找对应rule
                {
                    if (rule == r[k].rule[l])//如果找到相同的,输出即可
                    {
                        fout << name1 << " " << r[k].relation << " " << name2 << endl;
                        flag = true;
                    }
                }
            }
        }
    }
    return flag;
}


/*================ 关系初始化函数 ================*/

int InitRelation(Relation *r) 
{
    // 关系初始化函数
    // 初始化第一个关系
    r[0].relation = "属于行业大类";
    r[0].rule[0] = "A行业类别为B";
    r[0].rule[1] = "A属于B";
    r[0].rule[2] = "";
    // 初始化第二个关系
    r[1].relation = "所属机构";
    r[1].rule[0] = "A所属机构为B";
    r[1].rule[1] = "A的公司是B";
    r[1].rule[2] = "A隶属B";
    r[1].rule[3] = "";
    // 初始化第三个关系
    r[2].relation = "具有注册地址";
    r[2].rule[0] = "A位于B";
    r[2].rule[1] = "A坐落于B";
    r[2].rule[2] = "A总部在B";
    r[2].rule[3] = "";
    // 初始化第四个关系
    r[3].relation = "主营业务为";
    r[3].rule[0] = "A包括B";
    r[3].rule[1] = "A专注于B";
    r[3].rule[2] = "A主营业务为B";
    r[3].rule[3] = "";
    // 标记结束
    r[4].relation = "";
    return 4;
}


/*================ 主函数 ================*/

int main() 
{
    char entity1[100];
    char entity2[100];
    char text[MAXSIZE];
    Relation r[10];
    int relationCount = InitRelation(r);
    // 打开输入输出文件
    ifstream fin("input.txt");
    ofstream fout("result.txt");
    if (!fin.is_open() || !fout.is_open()) 
    {
        return 1;
    }
    // 从文本文件读取两个实体和待识别文本
    fin.getline(entity1, 100);
    fin.getline(entity2, 100);
    fin.getline(text, MAXSIZE);
    // 调用关系抽取函数
    if (!RelationExtraction(text, entity1, entity2, r, relationCount, fout)) fout << "实体之间不存在关系" << endl;
    fin.close();
    fout.close();
    return 0;
}
