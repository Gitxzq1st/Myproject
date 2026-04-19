#ifndef __M_HOST_H__
#define __M_HOST_H__
#include "exchange.hpp"
#include "queue.hpp"
#include "binding.hpp"
#include "message.hpp"
#include <memory>
#include <string>
#include <unordered_map>

namespace xzqmq
{
    class VirtualHost
    {
    public:
        using ptr = std::shared_ptr<VirtualHost>;

        VirtualHost(const std::string &host_name, const std::string &basedir, const std::string &dbfile)
            : host_name_(host_name),
              emp_(std::make_shared<ExchangeManager>(dbfile)),
              mqmp_(std::make_shared<MsgQueueManager>(dbfile)),
              bmp_(std::make_shared<BindingManager>(dbfile)),
              mmp_(std::make_shared<MessageManager>(basedir))
        {
            // 文件中队列消息的恢复
            MsgQueueMap mqm = mqmp_->allMsgqueue();
            for (auto &q : mqm)
            {
                mmp_->initQueueMessage(q.first);
            }
        }

        // 1 交换机
        //-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
        //
        //(1)初始化交换机
        bool declareExchange(const std::string &ename, ExchangeType type, bool durable, bool auto_delete, const google::protobuf::Map<std::string, std::string> &args)
        {
            return emp_->declareExchange(ename, type, durable, auto_delete, args);
        }
        //(2)删除指定交换机
        void deleteExchange(const std::string &ename)
        {
            // 删除交换机时，也要把该交换机对应的绑定关系也删除
            bmp_->removeExchangeBindings(ename);
            emp_->deleteExchange(ename);
        }

        //(3)判断指定交换机是否存在
        bool existsExchange(const std::string &ename)
        {
            return emp_->exists(ename);
        }

        Exchange::ptr selectExchange(const std::string &ename)
        {
            return emp_->selectExchange(ename);
        }

        // 2 队列
        //-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
        //
        // 处理队列的时候不能忘了消息也是以队列为单元进行存储的，也就是队列消息与队列是绑定的
        // 也就是说创建队列的时候，对应的队列文件也要创建
        // 删除队列的时候，对应的队列文件也要删除
        //
        //(1)初始化队列
        bool declareQueue(const std::string &qname, bool durable, bool exclusive, bool auto_delete, const google::protobuf::Map<std::string, std::string> args)
        {
            mmp_->initQueueMessage(qname);
            return mqmp_->declareMsgqueue(qname, durable, exclusive, auto_delete, args);
        }

        //(2)删除指定队列
        void deleteQueue(const std::string &qname)
        {
            mmp_->destroyQueueMessage(qname);
            bmp_->removeMsgQueueBindings(qname);
            mqmp_->deleteMsgqueue(qname);
        }

        //(3)判断指定队列是否存在
        bool existsMsgQueue(const std::string &qname)
        {
            return mqmp_->exists(qname);
        }

        //(4)获取所有的队列
        MsgQueueMap allQueues()
        {
            return mqmp_->allMsgqueue();
        }

        // 3 绑定信息
        //-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
        //
        //(1)绑定指定的交换机与队列
        bool bind(const std::string ename, const std::string qname, const std::string &key)
        {
            Exchange::ptr ep = emp_->selectExchange(ename);
            if (ep.get() == nullptr)
            {
                DLOG("进行队列绑定失败，交换机%s不存在！", ename.c_str());
                return false;
            }
            MsgQueue::ptr mqp = mqmp_->selectMsgqueue(qname);
            if (mqp.get() == nullptr)
            {
                DLOG("进行队列绑定失败，队列%s不存在！", qname.c_str());
                return false;
            }
            // 只有队列和交换机都是持久化的，绑定关系才是持久化的
            return bmp_->bind(ename, qname, key, ep->durable && mqp->durable);
        }

        //(2将指定的交换机和队列解绑)
        void unBind(const std::string ename, const std::string qname)
        {
            return bmp_->unBind(ename, qname);
        }

        //(3)获取指定交换机的所有绑定信息
        // using MsgQueueBindingMap = std::unordered_map<std::string, Binding::ptr>;
        // using BindingMap = std::unordered_map<std::string, MsgQueueBindingMap>;
        MsgQueueBindingMap exchangeBindings(const std::string &ename)
        {
            return bmp_->getExchangeBindings(ename);
        }

        //(4)判断指定绑定信息是否存在
        bool existsBinding(const std::string &ename, const std::string &qname)
        {
            return bmp_->exists(ename, qname);
        }

        // 4.队列消息
        //-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
        //
        //(1)生产者产生了数据，插入到指定队列中  insert
        bool basicPublish(const std::string &qname, BasicProperties *bp, const std::string &body)
        {
            MsgQueue::ptr mqp = mqmp_->selectMsgqueue(qname);
            if (mqp.get() == nullptr)
            {
                DLOG("发布消息失败，队列%s不存在！", qname.c_str());
                return false;
            }
            return mmp_->insert(qname, bp, body, mqp->durable);
        }

        //(2)消费者消费数据
        MessagePtr basicConsumer(const std::string &qname)
        {
            return mmp_->front(qname);
        }

        //(3)确认数据被收到后清理残留数据
        void basicAck(const std::string &qname, const std::string &msg_id)
        {
            return mmp_->ack(qname, msg_id);
        }

        // 5.虚拟机操作
        //-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
        void clear()
        {
            bmp_->clear();
            emp_->clear();
            mmp_->clear();
            mqmp_->clear();
        }

    private:
        std::string host_name_;
        ExchangeManager::ptr emp_;
        MsgQueueManager::ptr mqmp_;
        BindingManager::ptr bmp_;
        MessageManager::ptr mmp_;
    };
}
#endif
