#ifndef __M_HELPER_H__
#define __M_HELPER_H__

#include "log.hpp"
#include <iostream>
#include <sstream>
#include <fstream>
#include <string>
#include <memory>
#include <vector>
#include <cstdint>
#include <jsoncpp/json/json.h>
#include <mysql/mysql.h>
#include <websocketpp/server.hpp>
#include <websocketpp/config/asio_no_tls.hpp>

typedef websocketpp::server<websocketpp::config::asio> wsserver_t;

class mysql_helper
{
public:
    static MYSQL *mysql_create(const std::string &host,
                               const std::string &username,
                               const std::string &password,
                               const std::string &dbname,
                               uint16_t port = 3306)
    { 
        //1.初始化句柄
        MYSQL* mysql = mysql_init(NULL);
        if( mysql == NULL )
        {
            ELOG("mysql init failed!");
            return NULL;
        }

        //2.连接服务器
        if(mysql_real_connect(mysql,host.c_str(),username.c_str(),password.c_str(), dbname.c_str(), port, NULL,0) == NULL)
        {
            ELOG("connect mysql server failed : %s", mysql_error(mysql));
            mysql_close(mysql);
            return NULL;
        }

        //3.设置客户端字符集
        if(mysql_set_character_set(mysql,"utf8") != 0)
        {
            ELOG("set client character failed : %s", mysql_error(mysql));
            mysql_close(mysql);
            return NULL;
        }

        return mysql;
    }

    static bool mysql_exec(MYSQL* mysql,const std::string& sql)
    {
        int ret = mysql_query(mysql, sql.c_str());
        if (ret != 0) 
        {
            ELOG("%s\n", sql.c_str());
            ELOG("mysql query failed : %s\n", mysql_error(mysql));
            return false;
        }
        return true;
    }

    static void  mysql_destroy(MYSQL* mysql)
    {
        if(mysql != NULL)
        {
            mysql_close(mysql);
        }
        return;
    }
};

class json_helper
{
public:
    static bool serialize(const Json::Value& root,std::string& str)
    {
        Json::StreamWriterBuilder swb;
        std::unique_ptr<Json::StreamWriter>sw(swb.newStreamWriter());
        std::stringstream ss;
        int ret = sw->write(root, &ss);
        if(ret != 0)
        {
            ELOG("json serialize failed!");
            return false;
        }
        str = ss.str();
        return true;
    }

    static bool unserialize(const std::string& str,Json::Value& root)
    {
        Json::CharReaderBuilder crd;
        std::unique_ptr<Json::CharReader>cr(crd.newCharReader());
        std::string err;
        bool ret = cr->parse(str.c_str(),str.c_str() + str.size(),&root,&err);
        if(ret == false)
        {
            ELOG("json unserialize failed: %s", err.c_str());
            return false;
        }
        return true;
    }
};

class string_helper
{
public:
    static int split(const std::string& src,const std::string& sep,std::vector<std::string>& res)
    {
        size_t cur = 0,des = 0;
        while(cur < src.size())
        {
            des = src.find(sep,cur);
            if(des == std::string::npos)
            {
                res.push_back(src.substr(cur));
                break;
            }

            if(des == cur)
            {
                cur += sep.size();
                continue;
            }

            res.push_back(src.substr(cur,des - cur));
            cur = des + sep.size();
        }
        return res.size();

    }
};

//对HTML文件数据进行读取
class file_helper
{
public:
    static bool read(const std::string& filename,std::string& body)
    {
        //1.打开文件
        std::ifstream ifs(filename, std::ios::binary);
        if(ifs.is_open() == false)
        {
            ELOG("%s file open failed!!", filename.c_str());
            return false;
        }
        //2.获取文件大小
        size_t fsize = 0;
        ifs.seekg(0,std::ios::end);
        fsize = ifs.tellg();
        ifs.seekg(0,std::ios::beg);
        body.resize(fsize);
        //3.读取文件数据
        ifs.read(&body[0],fsize);
        if(ifs.good() == false)
        {
             ELOG("read %s file content failed!", filename.c_str());
            ifs.close();
            return false;
        }
        //4.关闭文件
        ifs.close();
        return true;
    }
};


#endif
