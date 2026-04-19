#ifndef __M_ROUTE_H__
#define __M_ROUTE_H__
#include "../mqcommon/helper.hpp"
#include "../mqcommon/log.hpp"
#include "../mqcommon/msg.pb.h"
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
namespace xzqmq
{
    class Route
    {
    public:
        // 只需要判断是否具有非法字符即可  合法字符范围(a-z,A-Z,0-9, . , _ )
        static bool isLegalRoutingKey(const std::string &routing_key)
        {
            for (auto &ch : routing_key)
            {
                if ((ch >= 'a' && ch <= 'z') ||
                    (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') ||
                    (ch == '.' || ch == '_'))
                {
                    continue;
                }
                return false;
            }
            return true;
        }

        // 1.判断是否有非法字符 2.判断*和#是独立存在 3.#两边不能出现通配符了
        static bool isLegalBindingKey(const std::string &binding_key)
        {
            for (auto &ch : binding_key)
            {
                if ((ch >= 'a' && ch <= 'z') ||
                    (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') ||
                    (ch == '_' || ch == '.') ||
                    (ch == '*' || ch == '#'))
                {
                    continue;
                }
                return false;
            }

            std::vector<std::string> sub_words;
            StrHelper::split(binding_key, ".", sub_words);
            for (auto &word : sub_words)
            {
                if (word.size() > 1 && (word.find("#") != std::string::npos || word.find("*") != std::string::npos))
                {
                    return false;
                }
            }

            for (size_t i = 1; i < sub_words.size(); i++)
            {
                if (sub_words[i] == "#" && sub_words[i - 1] == "*")
                {
                    return false;
                }

                if (sub_words[i] == "#" && sub_words[i - 1] == "#")
                {
                    return false;
                }

                if (sub_words[i] == "*" && sub_words[i - 1] == "#")
                {
                    return false;
                }

                // 注意*前边可以是*，因为*代表的只是一个单词
                // if(sub_words[i] == "*" && sub_words[i-1] == "*")
                //{
                // return false;
                //}
            }
            return true;
        }

        static bool route(ExchangeType type, const std::string &routing_key, const std::string &binding_key)
        {
            if (type == ExchangeType::DIRECT)
            {
                return (routing_key == binding_key);
            }

            if (type == ExchangeType::FANOUT)
            {
                return true;
            }

            // 主题交换使用算法，需要判断
            // 1.将binding_key和routing_key进行字符串分割，得到各自的单词数组
            // 2.定义标记数据，长度为两个数组中较大那个，并初始化[0][0]位置为true，其他位为false
            // 3.如果binding_key以#为起始，将#位置对应行的第0列置为1
            // 4.使用routing_key中的每个单词与binding_key中的每个单词就行匹配
            //
            if (type == ExchangeType::TOPIC)
            {
                std::vector<std::string> bkey_sub_words, rkey_sub_words;
                int n_bkey = StrHelper::split(binding_key, ".", bkey_sub_words);
                int n_rkey = StrHelper::split(routing_key, ".", rkey_sub_words);

                std::vector<std::vector<bool>> dp(n_bkey + 1, std::vector<bool>(n_rkey + 1, false));
                dp[0][0] = true;

                if (!bkey_sub_words.empty() && bkey_sub_words[0] == "#")
                {
                    dp[1][0] = true;
                }

                for (int i = 1; i <= n_bkey; i++)
                {
                    for (int j = 1; j <= n_rkey; j++)
                    {
                        // 此时表示两个单词匹配成功，binding_key中的"*"可以匹配任意单词
                        if ((bkey_sub_words[i - 1] == rkey_sub_words[j - 1]) || (bkey_sub_words[i - 1] == "*"))
                        {
                            dp[i][j] = dp[i - 1][j - 1];
                        }
                        // 此时表示binding_key中存的是"#"，需要从左方，上方，左上方继承结果
                        else if (bkey_sub_words[i - 1] == "#")
                        {
                            dp[i][j] = dp[i - 1][j] | dp[i][j - 1] | dp[i - 1][j - 1];
                        }
                    }
                }
                return dp[n_bkey][n_rkey];
            }
            return false;
        }
    };
}

#endif
