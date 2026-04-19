#include <cstddef>
#include<iostream>
#include<cstring>
#include <ostream>
#include <string>
#include <sys/select.h>
#include<vector>

size_t split(const std::string &str,const std::string &sep,std::vector<std::string> &result)
{
    size_t cur= 0,des = 0;
    while(cur < str.size())
    {
        des = str.find(sep,cur);
        if(des == std::string::npos)
        {
            //从cur到结尾都没有分隔符了
            result.push_back(str.substr(cur));
            return result.size();
        }
        //存在相连的符号的情况，也要处理
        if(cur == des){
            cur = des + sep.size();
            continue;
        }
        result.push_back(str.substr(cur,des - cur));
        cur = des + sep.size();
    }

    return result.size();
}

int main()
{
    std::string str = "xzq***is*DA_shuai***bi";
    std::vector<std::string> array;
    split(str,"*",array);
    for(auto& s : array)
    {
        std::cout<<s<<std::endl;
    }
    return 0;

}
