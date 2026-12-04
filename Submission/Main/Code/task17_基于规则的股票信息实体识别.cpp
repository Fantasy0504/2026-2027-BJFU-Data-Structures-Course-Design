#include <bits/stdc++.h>
#define MAXSIZE 10000
using namespace std;

/*================ 学生函数声明 ================*/

// 基于BF算法将输入的模式串与文本进行匹配
int BF(const char* S, const char* T, int pos);
//实体识别函数
bool EntityRecognition(const char* S, const char* T, ofstream& fout);


/**
 * 从主串 S 的 pos 位置开始，用 BF（朴素模式匹配）查找模式串 T。
 *
 * @param S            主串（非结构化文本）
 * @param T            模式串（规则中的字面文字）
 * @param pos          开始匹配的位置
 * @return 匹配成功返回起始下标；失败返回 -1。
 */
int BF(const char* S, const char* T, int pos)
{
    int i = pos;
    int j = 0;
    int s = strlen(S);
    int t = strlen(T);
    while (i < s && j < t)
    {
        if (S[i] == T[j])//匹配成功,i,j同时往下走一格
        {
            i++;
            j++;
        }
        else//匹配失败,回溯
        {
            i = i - j + 1;//i - j是开始匹配的位置,+1是从下一个位置开始
            j = 0;//模式串指针重置
        }
    }
    if (j == t) { return i - t;}//匹配成功,返回匹配的位置
    else { return -1;}//找不到
}

/**
 * 按规则 T 从文本 S 中识别出所有实体，并把实体逐行写入输出流 fout。
 *
 * @param S            非结构化文本
 * @param T            规则串，'*' 表示一个汉字的通配符
 * @param fout         （输出参数）结果输出流，函数会写入匹配到的实体
 * @return 匹配到至少一个实体返回 true；否则返回 false（由主函数输出「无匹配」）。
 */
bool EntityRecognition(const char* S, const char* T, ofstream& fout)
{
    int s = strlen(S);
    int t = strlen(T);
    int front = 0;//前面*的个数
    while (front < t && T[front] == '*') { front++;}//T[front]是中间字符串第一个字符
    int len = 0;//第一段文字的长度
    while (front + len < t && T[front + len] != '*') { len++;}
    if (len == 0) { return false;}//规则里没有文字
    string word = string(T).substr(front,len);//提取中间的文字
    bool flag = false;//是否成功识别实体
    int pos = BF(S,word.c_str(),0);//在S里面找一下第一个word
    while (pos != -1)
    {
        int i = pos - front * 3;//规则在主串中的起点,一个汉字占3个字节
        int j = 0;//规则的指针
        bool match = (i >= 0);//这一处是否匹配成功
        string entity = "";//正在拼的实体
        string result = "";//这一处匹配到的所有实体
        while (match && j < t)
        {
            if (T[j] == '*')//*匹配一个汉字
            {
                if (i + 3 > s) { match = false; break;}//越界找不到,break
                entity += string(S + i,3);//取三个字节(一个汉字)
                i += 3;//跳过一个汉字
                j++;//规则跳过一格
                if (j == t || T[j] != '*')//一段*结束,得到一个实体
                {
                    result += entity + "\n";
                    entity = "";
                }
            }
            else//文字要逐个字节对上
            {
                if (i >= s || S[i] != T[j]) { match = false; break;}
                i++;
                j++;
            }
        }
        if (match)
        {
            fout << result;
            flag = true;
        }
        pos = BF(S,word.c_str(),pos + 1);
    }
    return flag;
}


int main() 
{
    char keyword[100];
    char text[10000];
    ifstream fin("input.txt");
    ofstream fout("result.txt");
    if (!fin.is_open() || !fout.is_open()) { return 1;}
    // 从文本文件读取包含空格的内容
    fin.getline(keyword, 100);
    fin.getline(text, 10000);
    int k1 = strlen(keyword);
    if (k1 > 0 && keyword[k1 - 1] == '\r') { keyword[k1 - 1] = '\0';}//去掉Windows换行留下的\r
    int k2 = strlen(text);
    if (k2 > 0 && text[k2 - 1] == '\r') { text[k2 - 1] = '\0';}
    if (!EntityRecognition(text, keyword, fout)) fout << "无匹配" << endl;
    fin.close();
    fout.close();
    return 0;
}
