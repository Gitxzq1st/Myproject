#ifndef __M_CHANNEL_H__
#define __M_CHANNEL_H__
#include "muduo/net/TcpConnection.h"
#include "muduo/proto/codec.h"
#include "muduo/proto/dispatcher.h"

#include "../mqcommon/proto.pb.h"
#include "../mqcommon/log.hpp"
#include "../mqcommon/helper.hpp"
#include "../mqcommon/msg.pb.h"
#include "../mqcommon/threadpool.hpp"
#include "host.hpp"
#include "consumer.hpp"
#include "route.hpp"

namespace xzqmq
{
    using ProtobufCodecPtr = std::shared_ptr<ProtobufCodec>;
    using openChannelRequestPtr = std::shared_ptr<openChannelRequest>;
    using closeChannelRequestPtr = std::shared_ptr<closeChannelRequest>;
    using declareExchangeRequestPtr = std::shared_ptr<declareExchangeRequest>;
    using deleteExchangeRequestPtr = std::shared_ptr<deleteExchangeRequest>;
    using declareQueueRequestPtr = std::shared_ptr<declareQueueRequest>;
    using deleteQueueRequestPtr = std::shared_ptr<deleteQueueRequest>;
    using queueBindRequestPtr = std::shared_ptr<queueBindRequest>;
    using queueUnBindRequestPtr = std::shared_ptr<queueUnBindRequest>;
    using basicPublishRequestPtr = std::shared_ptr<basicPublishRequest>;
    using basicAckRequestPtr = std::shared_ptr<basicAckRequest>;
    using basicConsumeRequestPtr = std::shared_ptr<basicConsumeRequest>;
    using basicCancelRequestPtr = std::shared_ptr<basicCancelRequest>;
    using basicConsumeResponsePtr = std::shared_ptr<basicConsumeResponse>;
    using basicCommonResponsePtr = std::shared_ptr<basicCommonResponse>;

    class Channel
    {
    public:
        using ptr = std::shared_ptr<Channel>;

        Channel(const std::string &id, const muduo::net::TcpConnectionPtr &conn,
                const ProtobufCodecPtr &codec, const ConsumerManager::ptr &cmp,
                const VirtualHost::ptr &host, const threadpool::ptr &pool)
            : channel_id_(id),
              conn_(conn),
              codec_(codec),
              cmp_(cmp),
              host_(host),
              pool_(pool)
        {
            DLOG("new Channel: %p", this);
        }

        ~Channel()
        {
            if (consumer_.get() != nullptr)
            {
                cmp_->remove(consumer_->tag, consumer_->qname);
            }
            DLOG("del Channel: %p", this);
        }

        // 交换机的声明与删除
        void declareExchange(const declareExchangeRequestPtr &req)
        {
            bool ret = host_->declareExchange(req->exchange_name(),
                                              req->exchange_type(), req->durable(),
                                              req->auto_delete(), req->args());
            return basicResponse(ret, req->rid(), req->cid());
        }
        void deleteExchange(const deleteExchangeRequestPtr &req)
        {
            host_->deleteExchange(req->exchange_name());
            return basicResponse(true, req->rid(), req->cid());
        }

        // 队列的声明与删除
        void declareQueue(const declareQueueRequestPtr &req)
        {
            bool ret = host_->declareQueue(req->queue_name(),
                                           req->durable(), req->exclusive(),
                                           req->auto_delete(), req->args());
            if (ret == false)
            {
                return basicResponse(false, req->rid(), req->cid());
            }
            cmp_->initQueueConsumer(req->queue_name()); // 初始化队列的消费者管理句柄
            return basicResponse(true, req->rid(), req->cid());
        }

        void deleteQueue(const deleteQueueRequestPtr &req)
        {
            cmp_->destroyQueueConsumer(req->queue_name());
            host_->deleteQueue(req->queue_name());
            return basicResponse(true, req->rid(), req->cid());
        }

        // 队列的绑定与解除绑定
        void queueBind(const queueBindRequestPtr &req)
        {
            bool ret = host_->bind(req->exchange_name(), req->queue_name(), req->binding_key());
            return basicResponse(ret, req->rid(), req->cid());
        }
        void queueUnBind(const queueUnBindRequestPtr &req)
        {
            host_->unBind(req->exchange_name(), req->queue_name());
            return basicResponse(true, req->rid(), req->cid());
        }

        //===========================================================================
        // 消息的发布
        // 该队列对应的用户生产了消息，引发了消息被推送给订阅了该队列的消费者消费的过程
        void basicPublish(const basicPublishRequestPtr &req)
        {
            // 1.获取交换机信息
            auto ep = host_->selectExchange(req->exchange_name());
            if (ep.get() == nullptr)
            {
                return basicResponse(false, req->rid(), req->cid());
            }
            // 2.路由匹配决定消息发送到哪些队列中
            MsgQueueBindingMap mqbm = host_->exchangeBindings(req->exchange_name());
            // 2.1 routing_key消息的获取
            // 该消息的properties可能为空，我们还需要判断
            // protobuf向我们提供了丰富的获取结构对象的接口
            BasicProperties *properties = nullptr;
            std::string routing_key;
            if (req->has_properties())
            {
                properties = req->mutable_properties();
                routing_key = properties->routing_key();
            }
            // std::unordered<exchange_name,MsgQueueBindingMap>
            // MsgQueueBindingMap std::unordered<queue_name,Binding>
            for (auto &binding : mqbm)
            {
                // 2.2路由匹配判断
                if (Route::route(ep->type, routing_key, binding.second->binding_key))
                {
                    // 3.将消息添加到队列中 basicpublish
                    host_->basicPublish(binding.first, properties, req->body());
                    // 4.向线程池中添加一个消息消费任务，向指定队列的订阅者推送消息
                    auto task = std::bind(&Channel::consume, this, binding.first);
                    pool_->push(task);
                }
            }
            return basicResponse(true, req->rid(), req->cid());
        }

        void basicAck(const basicAckRequestPtr &req)
        {
            host_->basicAck(req->queue_name(), req->message_id());
            return basicResponse(true, req->rid(), req->cid());
        }

        // 该队列对应的用户订阅了其他队列，成为了消费者的过程
        void basicConsumer(const basicConsumeRequestPtr &req)
        {
            // 1.判断队列是否存在
            bool ret = host_->existsMsgQueue(req->queue_name());
            if (ret == false)
            {
                return basicResponse(false, req->rid(), req->cid());
            }
            // 2.创建队列的消费者
            // 先要构建一个自己的回调函数  应对未来被推送消息时的处理
            auto cb = std::bind(&Channel::callback, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
            // 到这里我们就成指定队列的消费者了
            // 我们以后就能通过自己设置的回调函数获取新消息了
            consumer_ = cmp_->create(req->consumer_tag(), req->queue_name(), req->auto_ack(), cb);

            if (consumer_.get() == nullptr)
            {
                DLOG("订阅失败：消费者 Tag 重复！");
                return basicResponse(false, req->rid(), req->cid());
            }

            return basicResponse(true, req->rid(), req->cid());
        }

        void basicCancel(const basicCancelRequestPtr &req)
        {
            cmp_->remove(req->consumer_tag(), req->queue_name());
            return basicResponse(true, req->rid(), req->cid());
        }

    private:
        void callback(const std::string &tag, const BasicProperties *bp, const std::string &body)
        {
            // 针对参数组织出推送消息请求，将消息推送给channel对应的客户端
            basicConsumeResponse resp;
            resp.set_cid(channel_id_);
            resp.set_body(body);
            resp.set_consumer_tag(tag);
            if (bp)
            {
                resp.mutable_properties()->set_id(bp->id());
                resp.mutable_properties()->set_delivery_mode(bp->delivery_mode());
                resp.mutable_properties()->set_routing_key(bp->routing_key());
            }
            codec_->send(conn_, resp);
        }

        void consume(const std::string &qname)
        {
            // 指定队列消费消息
            // 1. 先判断有没有消费者，没有就直接退出，不要去动消息
            if (cmp_->empty(qname))
            {
                return;
            }
            // 2.有消费者再从队列中取出消息
            auto mp = host_->basicConsumer(qname);
            if (mp.get() == nullptr)
            {
                DLOG("执行消费任务失败，%s 队列没有消息！\n", qname.c_str());
                return;
            }
            // 3.从队列订阅者中取出一个订阅者，也就是消费者
            Consumer::ptr cp = cmp_->choose(qname);
            if (cp.get() == nullptr)
            {
                DLOG("执行消费任务失败，%s 队列没有消费者！\n", qname.c_str());
                return;
            }
            // 3.调用订阅者对应的消息处理函数，实现消息的推送
            cp->callback(cp->tag, mp->mutable_payload()->mutable_properties(), mp->payload().body());
            // 4.判断该订阅者是否是自动确认，如果是，不需要等待，直接删除消息，否则要确认收到消息后才能删除
            if (cp->auto_ack)
            {
                host_->basicAck(qname, mp->payload().properties().id());
            }
        }

        void basicResponse(bool ok, const std::string &rid, const std::string &cid)
        {
            basicCommonResponse resp;
            resp.set_rid(rid);
            resp.set_cid(cid);
            resp.set_ok(ok);
            codec_->send(conn_, resp);
        }

    private:
        std::string channel_id_;            // 信道名称
        Consumer::ptr consumer_;            // 拥有信道的消费者
        muduo::net::TcpConnectionPtr conn_; // 连接管理的句柄
        ProtobufCodecPtr codec_;            // 协议处理的句柄  自己定义的智能指针
        ConsumerManager::ptr cmp_;          // 消费者管理句柄
        VirtualHost::ptr host_;             // 虚拟机管理句柄
        threadpool::ptr pool_;              // 线程池操作句柄
    };

    class ChannelManager
    {
    public:
        using ptr = std::shared_ptr<ChannelManager>;
        ChannelManager() {}

        bool openChannel(const std::string &id,
                         const muduo::net::TcpConnectionPtr &conn,
                         const ProtobufCodecPtr &codec,
                         const ConsumerManager::ptr &cmp,
                         const VirtualHost::ptr &host,
                         const threadpool::ptr &pool)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = channels_.find(id);
            if (it != channels_.end())
            {
                DLOG("信道：%s 已经存在!", id.c_str());
                return false;
            }
            auto channel = std::make_shared<Channel>(id, conn, codec, cmp, host, pool);
            channels_.insert(std::make_pair(id, channel));
            return true;
        }
        void closeChannel(const std::string &id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            channels_.erase(id);
        }
        Channel::ptr getChannel(const std::string &id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = channels_.find(id);
            if (it == channels_.end())
            {
                return Channel::ptr();
            }
            return it->second;
        }

    private:
        std::mutex mutex_;
        std::unordered_map<std::string, Channel::ptr> channels_;
    };

}

#endif
