#ifndef __M_BINDING_H__
#define __M_BINDING_H__
#include "../mqcommon/log.hpp"
#include "../mqcommon/helper.hpp"
#include "../mqcommon/msg.pb.h"
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <mutex>
#include <memory>
#include <utility>

namespace xzqmq
{
    // 1.绑定信息数据模型类
    struct Binding
    {
        using ptr = std::shared_ptr<Binding>;

        // 无参构造函数
        Binding() {}
        // 带参构造函数
        Binding(const std::string &ename, const std::string &qname, const std::string &key) : exchange_name(ename),
                                                                                              msgqueue_name(qname),
                                                                                              binding_key(key) {}

        // 交换机名称
        std::string exchange_name;
        // 消息队列名称
        std::string msgqueue_name;
        // 匹配规则名称
        std::string binding_key;
    };

    using MsgQueueBindingMap = std::unordered_map<std::string, Binding::ptr>;
    using BindingMap = std::unordered_map<std::string, MsgQueueBindingMap>;
    class BindingMapper
    {
    public:
        
        BindingMapper(const std::string &dbfile) : sql_helper_(dbfile)
        {
            std::string path = FileHelper::parentDirectory(dbfile);
            FileHelper::createDirectory(path);
            sql_helper_.open();
            createTable();
        }

        // 创建绑定信息数据库表
        void createTable()
        {
            // create table if not exists binding_table(exchange_name varchar(32),mgsqueue_name varchar(32),binding_key varchar(128))
            std::stringstream sql;
            sql << "create table if not exists binding_table(";
            sql << "exchange_name varchar(32),";
            sql << "msgqueue_name varchar(32),";
            sql << "binding_key varchar(128));";
            assert(sql_helper_.exec(sql.str(), nullptr, nullptr));
        }

        // 删除绑定信息数据库表
        void removeTable()
        {
            // drop table if  exists binding_table
            std::stringstream sql;
            sql << "drop table if exists binding_table;";
            assert(sql_helper_.exec(sql.str(), nullptr, nullptr));
        }

        // 插入绑定信息
        bool insert(Binding::ptr &binding)
        {
            // insert into binding_table values('exchange1', 'msgqueue1', 'news.music.#');
            std::stringstream sql;
            sql << "insert into binding_table values(";
            sql << "'" << binding->exchange_name << "', ";
            sql << "'" << binding->msgqueue_name << "', ";
            sql << "'" << binding->binding_key << "');";
            return sql_helper_.exec(sql.str(), nullptr, nullptr);
        }

        // 删除指定的绑定信息
        void remove(const std::string &ename, const std::string &qname)
        {
            // delete from binding_table where exchange_name='' and msgqueue_name='';
            std::stringstream sql;
            sql << "delete from binding_table where ";
            sql << "exchange_name='" << ename << "' and ";
            sql << "msgqueue_name='" << qname << "';";
            sql_helper_.exec(sql.str(), nullptr, nullptr);
        }

        // 删除指定交换机的所有绑定信息
        void removeExchangeBindings(const std::string &ename)
        {
            // delete from binding_table where exchange_name='';
            std::stringstream sql;
            sql << "delete from binding_table where ";
            sql << "exchange_name='" << ename << "';";
            sql_helper_.exec(sql.str(), nullptr, nullptr);
        }

        // 删除指定队列的所有绑定信息 一个队列不就能绑定一个交换机吗，有点鸡肋了
        void removeMsgQueueBindings(const std::string &qname)
        {
            // delete from binding_table where msgqueue_name='';
            std::stringstream sql;
            sql << "delete from binding_table where ";
            sql << "msgqueue_name='" << qname << "';";
            sql_helper_.exec(sql.str(), nullptr, nullptr);
        }

        // 查询所有的绑定信息
        BindingMap recovery()
        {
            BindingMap result;
            // select exchange_name, msgqueue_name, binding_key from binding_table;
            std::string sql = "select exchange_name, msgqueue_name, binding_key from binding_table;";
            sql_helper_.exec(sql, selectCallback, &result);
            return result;
        }

    private:
        static int selectCallback(void *arg, int numcol, char **row, char **fields)
        {
            BindingMap *result = (BindingMap *)arg;
            Binding::ptr bp = std::make_shared<Binding>(row[0], row[1], row[2]);
            // 为了防止 交换机相关的绑定信息已经存在，因此不能直接创建队列映射，进行添加，这样会覆盖历史数据
            // 因此得先获取交换机对应的映射对象，往里边添加数据
            // 但是，若这时候没有交换机对应的映射信息，因此这里的获取要使用引用（会保证不存在则自动创建）
            MsgQueueBindingMap &qmap = (*result)[bp->exchange_name];
            qmap.insert(std::make_pair(bp->msgqueue_name, bp));
            return 0;
        }

    private:
        // 数据库操作句柄
        SqliteHelper sql_helper_;
    };

    class BindingManager
    {
    public:
        using ptr = std::shared_ptr<BindingManager>;

        BindingManager(const std::string &dbfile) : mapper_(dbfile)
        {
            bindings_ = mapper_.recovery();
        }

    public:
        bool bind(const std::string &ename, const std::string &qname, const std::string &key, bool durable)
        {
            // 加锁，构造一个队列的绑定信息对象， 添加映射关系
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = bindings_.find(ename);
            if (it != bindings_.end() && it->second.find(qname) != it->second.end())
            {
                return true;
            }
            // 绑定信息是否需要持久化,要求交换机数据是持久化的，以及队列数据也是持久化的。
            Binding::ptr bp = std::make_shared<Binding>(ename, qname, key);
            if (durable)
            {
                bool ret = mapper_.insert(bp);
                if (ret == false)
                    return false;
            }
            auto &qbmap = bindings_[ename];
            qbmap.insert(std::make_pair(qname, bp));
            return true;
        }

        void unBind(const std::string &ename, const std::string &qname)
        {
            // 加锁
            std::unique_lock<std::mutex> lock(mutex_);
            auto eit = bindings_.find(ename);
            if (eit == bindings_.end())
            {
                return;
            } // 没有交换机相关的绑定信息
            auto qit = eit->second.find(qname);
            if (qit == eit->second.end())
            {
                return;
            } // 交换机没有队列相关的绑定信息
            mapper_.remove(ename, qname);
            bindings_[ename].erase(qname);
        }

        void removeExchangeBindings(const std::string &ename)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mapper_.removeExchangeBindings(ename);
            bindings_.erase(ename);
        }

        void removeMsgQueueBindings(const std::string &qname)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mapper_.removeMsgQueueBindings(qname);
            for (auto start = bindings_.begin(); start != bindings_.end(); start++)
            {
                start->second.erase(qname);
            }
        }

        MsgQueueBindingMap getExchangeBindings(const std::string &ename)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto eit = bindings_.find(ename);
            if (eit == bindings_.end())
            {
                return MsgQueueBindingMap();
            }
            return eit->second;
        }

        Binding::ptr getBinding(const std::string &ename, const std::string &qname)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto eit = bindings_.find(ename);
            if (eit == bindings_.end())
            {
                return Binding::ptr();
            } // 没有交换机相关的绑定信息
            auto qit = eit->second.find(qname);
            if (qit == eit->second.end())
            {
                return Binding::ptr();
            } // 交换机没有队列相关的绑定信息
            return qit->second;
        }

        bool exists(const std::string &ename, const std::string &qname)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto eit = bindings_.find(ename);
            if (eit == bindings_.end())
            {
                return false;
            } // 没有交换机相关的绑定信息
            auto qit = eit->second.find(qname);
            if (qit == eit->second.end())
            {
                return false;
            } // 交换机没有队列相关的绑定信息
            return true;
        }

        size_t size()
        {
            size_t total_size = 0;
            std::unique_lock<std::mutex> lock(mutex_);
            for (auto start = bindings_.begin(); start != bindings_.end(); start++)
            {
                total_size += start->second.size();
            }
            return total_size;
        }

        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mapper_.removeTable();
            bindings_.clear();
        }

    private:
        std::mutex mutex_;
        BindingMapper mapper_;
        BindingMap bindings_;
    };
}
#endif

