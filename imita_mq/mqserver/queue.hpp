#ifndef __M_QUEUE_H__
#define __M_QUEUE_H__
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
    // 1.定义队列类
    struct MsgQueue
    {
        using ptr = std::shared_ptr<MsgQueue>;

        MsgQueue() {}
        MsgQueue(const std::string &mname, bool mdurable,
                 bool mexclusive, bool mauto_delete,
                 const google::protobuf::Map<std::string, std::string> &margs)
            : name(mname),
              durable(mdurable),
              exclusive(mexclusive),
              auto_delete(mauto_delete),
              args(margs) {}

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
            for (auto start = args.begin(); start != args.end(); start++)
            {
                result += start->first + "=" + start->second + "&";
            }
            if (!result.empty())
            {
                result.pop_back();
            }
            return result;
        }

        //(1)队列名称
        std::string name;
        //(2)持久化标志
        bool durable;
        //(3)是否独占
        bool exclusive;
        //(4)自动删除标志
        bool auto_delete;
        //(5)其他参数
        google::protobuf::Map<std::string, std::string> args;
    };

    using MsgQueueMap = std::unordered_map<std::string, MsgQueue::ptr>;
    // 2.定义队列数据持久化管理类
    class MsgQueueMapper
    {
    public:
        MsgQueueMapper(const std::string &dbfile)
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
            #define QUEUE_CREATE_TABLE "create table if not exists msgqueue_table\
            (name varchar(32) primary key,\
            durable int,\
            exclusive int,\
            auto_delete int,\
            args varchar(128));"
            bool ret = sql_helper_.exec(QUEUE_CREATE_TABLE, nullptr, nullptr);
            if (ret == false)
            {
                DLOG("创建队列数据库表失败！");
                abort(); // 异常直接退出程序
            }
        }

        // 删除表
        void removeTable()
        {
            #define DROP_QUEUE_TABLE "drop table if exists msgqueue_table;"
            bool ret = sql_helper_.exec(DROP_QUEUE_TABLE, nullptr, nullptr);
            if (ret == false)
            {
                DLOG("删除队列数据库表失败！");
                abort(); // 异常直接退出程序
            }
        }

        // 插入数据
        bool insert(MsgQueue::ptr &mqp)
        {
            // C语言风格
            //  #define INSERT_SQL "insert into exchange_table values('%s','%d','%d','%d',''%s)"
            //  char sql_str[4096] = {0};
            //  std::string args_str = mqp->getArgs();
            //  sprintf(sql_str,INSERT_SQL,mqp->name,mqp->type,mqp->durable,mqp->auto_delete,args_str.c_str());

            // C++
            std::stringstream ss;
            ss << "insert into msgqueue_table values(";
            ss << "'" << mqp->name << "',";
            ss << mqp->durable << ",";    
            ss << mqp->exclusive << ",";   
            ss << mqp->auto_delete << ","; 
            ss << "'" << mqp->getArgs() << "');";
            return sql_helper_.exec(ss.str(), nullptr, nullptr);
        }

        // 删除数据
        void remove(const std::string &name)
        {
            std::stringstream ss;
            ss << "delete from msgqueue_table where name=";
            ss << "'" << name << "';";
            sql_helper_.exec(ss.str(), nullptr, nullptr);
        }

        // 查询数据
        MsgQueueMap recovery()
        {
            MsgQueueMap result;
            std::stringstream ss;
            ss << "select name,durable,exclusive,auto_delete,args from msgqueue_table;";
            sql_helper_.exec(ss.str(), selectCallback, &result);
            return result;
        }

    private:
        static int selectCallback(void *arg, int numcol, char **row, char **fields)
        {
            MsgQueueMap *result = (MsgQueueMap *)arg;
            auto mqp = std::make_shared<MsgQueue>();
            mqp->name = row[0];
            mqp->durable = (bool)std::stoi(row[1]);
            mqp->exclusive = (bool)std::stoi(row[2]);
            mqp->auto_delete = (bool)std::stoi(row[3]);
            if (row[4])
            {
                mqp->setArgs(row[4]);
            }
            result->insert(std::make_pair(mqp->name, mqp));
            return 0;
        }

    private:
        SqliteHelper sql_helper_;
    };

    // 3.定义队列数据内存管理类
    class MsgQueueManager
    {
    public:
        using ptr = std::shared_ptr<MsgQueueManager>;
        MsgQueueManager(const std::string &dbfile)
            : mapper_(dbfile)
        {
            msgqueues_ = mapper_.recovery();
        }

        // 声明/创建队列
        bool declareMsgqueue(const std::string &name, bool durable,
                             bool exclusive, bool auto_delete,
                             const google::protobuf::Map<std::string, std::string> &args)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = msgqueues_.find(name);
            if (it != msgqueues_.end())
            {
                // 如果队列已经存在，直接返回，不重复新增
                return true;
            }
            MsgQueue::ptr mqp = std::make_shared<MsgQueue>(name, durable, exclusive, auto_delete, args);
            if (durable == true)
            {
                bool ret = mapper_.insert(mqp);
                if (ret == false)
                {
                    return false;
                }
            }
            msgqueues_.insert(std::make_pair(name, mqp));
            return true;
        }

        // 删除队列
        void deleteMsgqueue(const std::string &name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = msgqueues_.find(name);
            if (it == msgqueues_.end())
            {
                // 如果队列不存在，直接返回
                return;
            }

            // 先判断该队列数据是否持久化存储了，存储了再删除
            if (it->second->durable == true)
            {
                mapper_.remove(name);
            }
            msgqueues_.erase(name);
        }

        // 获取指定队列对象
        MsgQueue::ptr selectMsgqueue(const std::string &name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = msgqueues_.find(name);
            if (it == msgqueues_.end())
            {
                // 如果队列不存在，返回空指针
                return MsgQueue::ptr();
            }
            return it->second;
        }

        MsgQueueMap allMsgqueue()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return msgqueues_;
        }

        // 查询队列是否存在
        bool exists(const std::string &name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = msgqueues_.find(name);
            if (it == msgqueues_.end())
            {
                // 如果队列不存在，返回空指针
                return false;
            }
            return true;
        }
        // 清空队列
        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mapper_.removeTable();
            msgqueues_.clear();
        }

        size_t size()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return msgqueues_.size();
        }

    private:
        std::mutex mutex_;
        // 数据库表，存储在数据库中
        MsgQueueMapper mapper_;
        // Manange中存储的队列对象，存储在内存中
        MsgQueueMap msgqueues_;
    };
}
#endif

