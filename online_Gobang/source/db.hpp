#ifndef __M_DB_H__
#define __M_DB_H__
#include "helper.hpp"
#include "log.hpp"
#include <cstdint>
#include <cstdio>
#include <jsoncpp/json/value.h>
#include <mutex>
#include <cassert>
#include <string>

class user_table
{
private:
    MYSQL *mysql_;
    std::mutex mutex_;

public:
    user_table(const std::string &host, const std::string &username, const std::string &password,
               const std::string &dbname, uint16_t port = 3306)
    {
        mysql_ = mysql_helper::mysql_create(host, username, password, dbname, port);
        assert(mysql_ != NULL);
    }

    ~user_table()
    {
        mysql_helper::mysql_destroy(mysql_);
        mysql_ = NULL;
    }

public:

    // 新增用户
    bool insert(Json::Value &user)
    {
        #define INSERT_USER "insert user values(null,'%s',SHA2('%s', 256),1000,0,0);"
        // 先判断用户是否已经存在
        char sql[4096] = {0};
        sprintf(sql, INSERT_USER, user["username"].asCString(), user["password"].asCString());
        std::unique_lock<std::mutex> lock(mutex_);
        bool ret = mysql_helper::mysql_exec(mysql_, sql);
        if (ret == false)
        {
            DLOG("insert user info failed!\n");
            return false;
        }
        return true;
    }

    // 登录验证，并返回详细的用户信息
    bool login(Json::Value &user)
    {
        if (user["password"].isNull() || user["username"].isNull())
        {
            DLOG("INPUT PASSWORD OR USERNAME");
            return false;
        }
        // 以用户名和密码共同作为查询过滤条件，查询到数据则表示用户名密码一致，没有信息则用户名密码错误
        #define LOGIN_USER "select id, score, total_count, win_count from user where username='%s' and password=SHA2('%s', 256);"
        char sql[4096] = {0};
        sprintf(sql, LOGIN_USER, user["username"].asCString(), user["password"].asCString());
        MYSQL_RES *res = NULL;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            bool ret = mysql_helper::mysql_exec(mysql_, sql);
            if (ret == false)
            {
                DLOG("user login failed!!\n");
                return false;
            }
            
            res = mysql_store_result(mysql_);
            if (res == NULL)
            {
                DLOG("have no login user info!!");
                return false;
            }
        }
        int row_num = mysql_num_rows(res);
        if (row_num != 1)
        {
            DLOG("the user information queried is not unique!!");
            return false;
        }
        MYSQL_ROW row = mysql_fetch_row(res);
        user["id"] = (Json::UInt64)std::stoull(row[0]);
        user["score"] = (Json::UInt64)std::stoull(row[1]);
        user["total_count"] = std::stoi(row[2]);
        user["win_count"] = std::stoi(row[3]);
        mysql_free_result(res);
        return true;
    }

    // 通过用户名获取用户信息
    bool select_by_name(const std::string &name, Json::Value &user)
    {
        #define USER_BY_NAME "select id, score, total_count, win_count from user where username='%s';"
        char sql[4096] = {0};
        sprintf(sql, USER_BY_NAME, name.c_str());
        MYSQL_RES *res = NULL;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            bool ret = mysql_helper::mysql_exec(mysql_, sql);
            // 不存在该用户
            if (ret == false)
            {
                DLOG("get user by name failed!!\n");
                return false;
            }
            // 用户没信息
            res = mysql_store_result(mysql_);
            if (res == NULL)
            {
                DLOG("have no user info!!");
                return false;
            }
        }
        int row_num = mysql_num_rows(res);
        if (row_num != 1)
        {
            DLOG("the user information queried is not unique!!");
            return false;
        }
        MYSQL_ROW row = mysql_fetch_row(res);
        user["id"] = (Json::UInt64)std::stoull(row[0]);
        user["username"] = name;
        user["score"] = (Json::UInt64)std::stoull(row[1]);
        user["total_count"] = std::stoi(row[2]);
        user["win_count"] = std::stoi(row[3]);
        mysql_free_result(res);
        return true;
    }

    // 通过id获取用户信息
    bool select_by_id(uint64_t id, Json::Value &user)
    {
        #define USER_BY_ID "select username, score, total_count, win_count from user where id=%llu;"
        char sql[4096] = {0};
        sprintf(sql, USER_BY_ID, (unsigned long long)id);
        MYSQL_RES *res = NULL;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            bool ret = mysql_helper::mysql_exec(mysql_, sql);
            if (ret == false)
            {
                DLOG("get user by id failed!!\n");
                return false;
            }
            res = mysql_store_result(mysql_);
            if (res == NULL)
            {
                DLOG("have no user info!!");
                return false;
            }
        }
        int row_num = mysql_num_rows(res);
        if (row_num != 1)
        {
            DLOG("the user information queried is not unique!!");
            return false;
        }
        MYSQL_ROW row = mysql_fetch_row(res);
        user["id"] = (Json::UInt64)id;
        user["username"] = row[0];
        user["score"] = (Json::UInt64)std::stoull(row[1]);
        user["total_count"] = std::stoi(row[2]);
        user["win_count"] = std::stoi(row[3]);
        mysql_free_result(res);
        return true;
    }

    // 胜利时天梯分数增加30分，战斗场次增加1，胜利场次增加1
    bool win(uint64_t id)
    {
        #define USER_WIN "update user set score=score+30, total_count=total_count+1, win_count=win_count+1 where id=%llu;"
        char sql[4096] = {0};
        sprintf(sql, USER_WIN, (unsigned long long)id);
        std::unique_lock<std::mutex> lock(mutex_);
        bool ret = mysql_helper::mysql_exec(mysql_, sql);
        if (ret == false)
        {
            DLOG("update win user info failed!!\n");
            return false;
        }
        return true;
    }

    // 失败时天梯分数减少30，战斗场次增加1，其他不变
    bool lose(uint64_t id)
    {
       // 将 lose 函数的宏定义改为：
        #define USER_LOSE "update user set score=GREATEST(0, score-30), total_count=total_count+1 where id=%llu;"
        char sql[4096] = {0};
        sprintf(sql, USER_LOSE, (unsigned long long)id);
        std::unique_lock<std::mutex> lock(mutex_);
        bool ret = mysql_helper::mysql_exec(mysql_, sql);
        if (ret == false)
        {
            DLOG("update lose user info failed!!\n");
            return false;
        }
        return true;
    }
};

#endif
