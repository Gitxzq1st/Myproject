#ifndef __M_CONSUMER_H__
#define __M_CONSUMER_H__
#include "../mqcommon/helper.hpp"
#include "../mqcommon/log.hpp"
#include "../mqcommon/msg.pb.h"

#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <vector>
#include <string>
#include <unordered_map>

namespace xzqmq
{
    // 回调函数包括消费者消费的队列，消费者消费的信息的属性和内容
    // 调用这个消费者的 Callback（回调函数）。服务端该怎么把消息给这个消费者呢

    // 在 MQ 中，当队列里有消息了，且通过 choose() 挑中了某一个“消费者”后，服务端该怎么把消息给这个消费者呢？
    // 答案就是调用这个消费者的 Callback（回调函数）。
    // 这个回调函数通常是在网络通信层（信道 Channel）创建消费者时绑定的。当你的路由代码把消息丢进队列后，底层的工作线程就会触发这个回调。
    // const std::string (队列名)：告诉底层，这条消息是从哪个队列里取出来的。
    // const BasicProperties *bp (属性)：消息的元数据（如 routing_key，持久化标志等）。
    // const std::string (消息体)：真正的数据内容。
    // 底层网络模块一旦拿到这三个参数，就会把它们打包成 TCP 数据包，通过 Socket 发送给真实的客户端。
    using ConsumerCallback = std::function<void(const std::string &, const BasicProperties *bp, const std::string &)>;
    // using ConsumerCallback = std::function<void(const std::string, const BasicProperties *bp, const std::string)>;
    struct Consumer
    {
        using ptr = std::shared_ptr<Consumer>;
        std::string tag;
        std::string qname;
        bool auto_ack = false;
        ConsumerCallback callback;

        Consumer()
        {
            DLOG("new Consumer: %p", this);
        }

        Consumer(const std::string &ctag, const std::string &queue_name, bool ack_flg, const ConsumerCallback &cb)
            : tag(ctag), qname(queue_name), auto_ack(ack_flg), callback(cb)
        {
            DLOG("new Consumer: %p", this);
        }

        ~Consumer()
        {
            DLOG("del Consumer: %p", this);
        }
    };

    // 以队列为单元对消费者进行管理
    class QueueConsumer
    {
    public:
        using ptr = std::shared_ptr<QueueConsumer>;

        QueueConsumer(const std::string &qname)
            : qname_(qname), rr_seq_(0)
        {
        }

        // 新建获取消费者
        Consumer::ptr create(const std::string &ctag, const std::string &queue_name, bool ack_flg, const ConsumerCallback &cb)
        {
            // 1.加锁
            std::unique_lock<std::mutex> lock(mutex_);
            // 2.判断消费者是否重复，不重复则新增
            for (auto &consumer : consumers_)
            {
                if (consumer->tag == ctag)
                {
                    return Consumer::ptr();
                }
            }
            auto consumer = std::make_shared<Consumer>(ctag, queue_name, ack_flg, cb);
            // 3.将新创建的消费者加入到该队列中
            consumers_.push_back(consumer);

            return consumer;
        }

        // 队列移除消费者
        void remove(const std::string &ctag)
        {
            // 1.加锁
            std::unique_lock<std::mutex> lock(mutex_);
            // 2.判断消费者是否存在
            for (auto it = consumers_.begin(); it != consumers_.end(); it++)
            {
                if ((*it)->tag == ctag)
                {
                    consumers_.erase(it);
                    return;
                }
            }
            return;
        }

        // 队列获取消费者：RR轮转获取
        Consumer::ptr choose()
        {
            // 1. 加锁
            std::unique_lock<std::mutex> lock(mutex_);
            // 2.判断消费者队列是否为空
            if (consumers_.size() == 0)
            {
                return Consumer::ptr();
            }
            // 3.不为空获取当前轮转到的下标
            int pos = rr_seq_ % consumers_.size();
            rr_seq_++;
            // 3. 获取对象，返回
            return consumers_[pos];
        }

        bool empty()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (consumers_.size() == 0)
            {
                return true;
            }
            return false;
        }

        bool exists(const std::string &ctag)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            for (auto it = consumers_.begin(); it != consumers_.end(); it++)
            {
                if ((*it)->tag == ctag)
                {
                    return true;
                }
            }
            return false;
        }

        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            consumers_.clear();
            rr_seq_ = 0;
        }

    private:
        std::string qname_;
        std::mutex mutex_;
        std::vector<Consumer::ptr> consumers_;
        uint64_t rr_seq_;
    };

    class ConsumerManager
    {
    public:
        using ptr = std::shared_ptr<ConsumerManager>;
        ConsumerManager() {}

        // 初始化
        void initQueueConsumer(const std::string &qname)
        {
            // 1. 加锁
            std::unique_lock<std::mutex> lock(mutex_);
            // 2. 重复判断 已经存在则直接返回
            auto it = qconsumers_.find(qname);
            if (it != qconsumers_.end())
            {
                return;
            }
            // 3. 新增
            auto qconsumers = std::make_shared<QueueConsumer>(qname);
            qconsumers_.insert(std::make_pair(qname, qconsumers));
        }

        // 删除指定消费者队列
        void destroyQueueConsumer(const std::string &qname)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            qconsumers_.erase(qname);
        }

        // 向指定队列新增消费者
        Consumer::ptr create(const std::string &ctag, const std::string &queue_name, bool ack_flag, const ConsumerCallback &cb)
        {
            // 减小锁粒度  提高并发效率
            QueueConsumer::ptr qcp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = qconsumers_.find(queue_name);
                if (it == qconsumers_.end())
                {
                    DLOG("没有找到队列 %s 的消费者管理句柄！", queue_name.c_str());
                    return Consumer::ptr();
                }
                qcp = it->second;
            }
            return qcp->create(ctag, queue_name, ack_flag, cb);
        }

        // 从指定队列移除消费者
        void remove(const std::string &ctag, const std::string &queue_name)
        {
            QueueConsumer::ptr qcp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = qconsumers_.find(queue_name);
                if (it == qconsumers_.end())
                {
                    DLOG("没有找到队列 %s 的消费者管理句柄！", queue_name.c_str());
                    return;
                }
                qcp = it->second;
            }
            return qcp->remove(ctag);
        }

        // 从指定队列选择消费者
        Consumer::ptr choose(const std::string &queue_name)
        {
            QueueConsumer::ptr qcp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = qconsumers_.find(queue_name);
                if (it == qconsumers_.end())
                {
                    DLOG("没有找到队列 %s 的消费者管理句柄！", queue_name.c_str());
                    return Consumer::ptr();
                }
                qcp = it->second;
            }
            return qcp->choose();
        }

        // 判断指定消费者队列是否为空
        bool empty(const std::string &queue_name)
        {
            QueueConsumer::ptr qcp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = qconsumers_.find(queue_name);
                if (it == qconsumers_.end())
                {
                    DLOG("没有找到队列 %s 的消费者管理句柄！", queue_name.c_str());
                    return false;
                }
                qcp = it->second;
            }
            return qcp->empty();
        }

        // 判断指定消费者队列中某个消费者是否存在
        bool exists(const std::string &ctag, const std::string &queue_name)
        {
            QueueConsumer::ptr qcp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = qconsumers_.find(queue_name);
                if (it == qconsumers_.end())
                {
                    DLOG("没有找到队列 %s 的消费者管理句柄！", queue_name.c_str());
                    return false;
                }
                qcp = it->second;
            }
            return qcp->exists(ctag);
        }

        // 清空所有消费者队列
        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            qconsumers_.clear();
        }

    private:
        std::mutex mutex_;
        std::unordered_map<std::string, QueueConsumer::ptr> qconsumers_;
    };

}

#endif
