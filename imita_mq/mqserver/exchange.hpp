#ifndef __M_EXCHANGE_H__
#define __M_EXCHANGE_H__
#include "../mqcommon/log.hpp"
#include "../mqcommon/helper.hpp"
#include "../mqcommon/msg.pb.h"
#include <google/protobuf/map.h>
#include <iostream>
#include <unordered_map>
#include <mutex>
#include <memory>

namespace xzqmq
{
    // 1.定义交换机类
    struct Exchange
    {
        using ptr = std::shared_ptr<Exchange>;

        Exchange() {}
        Exchange(const std::string &ename,
                 ExchangeType etype,
                 bool edurable,
                 bool eauto_delete,
                 const google::protobuf::Map<std::string, std::string> &eargs) : name(ename), type(etype), durable(edurable),
                                                                        auto_delete(eauto_delete), args(eargs) {}

        // 解析str_args字符串，将内容存储到成员中
        // key=val&key=val&key=val.....
        void setArgs(const std::string &str_args)
        {
            std::vector<std::string> sub_args;
            StrHelper::split(str_args, "&", sub_args);
            for (auto &str : sub_args)
            {
                size_t pos = str.find("=");
                std::string key = str.substr(0, pos);
                std::string val = str.substr(pos + 1);
                args[key] = val;
            }
        }

        // 将ars内容进行序列化，返回一个字符串
        std::string getArgs()
        {
            std::string result;
            for (auto start = args.begin(); start != args.end();start++)
            {
                result += start->first + "=" + start->second + "&";
            }
            if (!result.empty()) { result.pop_back(); }
            return result;
        }

        //(1)交换机名称
        std::string name;
        //(2)交换机类型
        ExchangeType type;
        //(3)持久化标志
        bool durable;
        //(4)自动删除标志
        bool auto_delete;
        // 5. 其他参数
        google::protobuf::Map<std::string, std::string> args;
    };


    using ExchangeMap = std::unordered_map<std::string, Exchange::ptr>;
    // 2.定义交换机数据持久化管理类
    class ExchangeMapper
    {
    public:
        ExchangeMapper(const std::string &dbfile)
            : sql_helper_(dbfile)
        {
            std::string path = FileHelper::parentDirectory(dbfile);
            FileHelper::createDirectory(path);
            assert(sql_helper_.open());
            createTable();
        }

        // 创建表
        void createTable()
        {
            #define EXCHANGE_CREATE_TABLE "create table if not exists exchange_table\
            (name varchar(32) primary key,\
            type int,\
            durable int ,\
            auto_delete int,\
            args varchar(128));"
            bool ret = sql_helper_.exec(EXCHANGE_CREATE_TABLE, nullptr, nullptr);
            if (ret == false)
            {
                DLOG("创建交换机数据库表失败！");
                abort(); // 异常直接退出程序
            }
        }

        // 删除表
        void removeTable()
        {
            #define DROP_EXCHANGE_TABLE "drop table if exists exchange_table;"
            bool ret = sql_helper_.exec(DROP_EXCHANGE_TABLE, nullptr, nullptr);
            if (ret == false)
            {
                DLOG("删除交换机数据库表失败！");
                abort(); // 异常直接退出程序
            }
        }

        // 插入数据
        bool insert(Exchange::ptr &exp)
        {
            // C语言风格
            //  #define INSERT_SQL "insert into exchange_table values('%s','%d','%d','%d',''%s)"
            //  char sql_str[4096] = {0};
            //  std::string args_str = exp->getArgs();
            //  sprintf(sql_str,INSERT_SQL,exp->name,exp->type,exp->durable,exp->auto_delete,args_str.c_str());

            // C++
            std::stringstream ss;
            ss << "insert into exchange_table values(";
            ss << "'" << exp->name << "',";
            ss << exp->type << ",";
            ss << exp->durable << ",";
            ss << exp->auto_delete << ",";
            ss << "'" << exp->getArgs() << "');" ;
            return sql_helper_.exec(ss.str(), nullptr, nullptr);
        }

        // 删除数据
        void remove(const std::string &name)
        {
            std::stringstream ss;
            ss << "delete from exchange_table where name=";
            ss << "'" << name << "';";
            sql_helper_.exec(ss.str(), nullptr, nullptr);
        }

        // Exchange::ptr getOne(const std::string &name);

    
        // 查询数据
        ExchangeMap recovery()
        {
            ExchangeMap result;
            std::stringstream ss;
            ss << "select name,type,durable,auto_delete,args from exchange_table;";
            sql_helper_.exec(ss.str(), selectCallback, &result);
            return result;
        }

    private:
        static int selectCallback(void *arg, int numcol, char **row, char **fields)
        {
            ExchangeMap *result = (ExchangeMap *)arg;
            auto exp = std::make_shared<Exchange>();
            exp->name = row[0];
            exp->type = (xzqmq::ExchangeType)std::stoi(row[1]);
            exp->durable = (bool)std::stoi(row[2]);
            exp->auto_delete = (bool)std::stoi(row[3]);
            if (row[4])
            {
                exp->setArgs(row[4]);
            }
            result->insert(std::make_pair(exp->name, exp));
            return 0;
        }

    private:
        SqliteHelper sql_helper_;
    };

    // 3.定义交换机数据内存管理类
    class ExchangeManager
    {
    public:
        using ptr = std::shared_ptr<ExchangeManager>;
        ExchangeManager(const std::string &dbfile)
            : mapper_(dbfile)
        {
            exchanges_ = mapper_.recovery();
        }

        // 声明交换机
        bool declareExchange(const std::string &name, ExchangeType type,
                             bool durable, bool auto_delete,
                             const google::protobuf::Map<std::string, std::string> &args)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = exchanges_.find(name);
            if (it != exchanges_.end())
            {
                // 如果交换机已经存在，直接返回，不重复新增
                return true;
            }
            auto exp = std::make_shared<Exchange>(name, type, durable,auto_delete, args);
            if (durable == true)
            {
                bool ret = mapper_.insert(exp);
                if (ret == false) 
                {
                    return false;
                }
            }
            exchanges_.insert(std::make_pair(name, exp));
            return true;
        }

        // 删除交换机
        void deleteExchange(const std::string &name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = exchanges_.find(name);
            if (it == exchanges_.end())
            {
                // 如果交换机不存在，直接返回
                return;
            }

            // 先判断该交换机数据是否持久化存储了，存储了再删除
            if (it->second->durable == true)
            {
                mapper_.remove(name);
            }
            exchanges_.erase(name);
        }

        // 获取指定交换机对象
        Exchange::ptr selectExchange(const std::string &name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = exchanges_.find(name);
            if (it == exchanges_.end())
            {
                // 如果交换机不存在，返回空指针
                return Exchange::ptr();
            }
            return it->second;
        }

        // 查询交换机是否存在
        bool exists(const std::string &name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = exchanges_.find(name);
            if (it == exchanges_.end())
            {
                // 如果交换机不存在，返回空指针
                return false;
            }
            return true;
        }
        // 清空交换机
        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mapper_.removeTable();
            exchanges_.clear();
        }

        size_t size()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return exchanges_.size();
        }

    private:
        std::mutex mutex_;
        // 数据库表，存储在数据库中
        ExchangeMapper mapper_;
        // Manange中存储的交换机对象，存储在内存中
        ExchangeMap exchanges_;
    };
}
#endif

