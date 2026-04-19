#ifndef __M_CHANNEL_H__
#define __M_CHANNEL_H__
#include "muduo/net/TcpConnection.h"
#include "muduo/proto/codec.h"
#include "muduo/proto/dispatcher.h"
#include "../mqcommon/log.hpp"
#include "../mqcommon/helper.hpp"
#include "../mqcommon/msg.pb.h"
#include "../mqcommon/proto.pb.h"
#include "consumer.hpp"
#include <iostream>
#include <mutex>
#include <condition_variable>
#include <unordered_map>

namespace xzqmq
{

    typedef std::shared_ptr<google::protobuf::Message> MessagePtr;
    using ProtobufCodecPtr = std::shared_ptr<ProtobufCodec>;
    using basicConsumeResponsePtr = std::shared_ptr<basicConsumeResponse>;
    using basicCommonResponsePtr = std::shared_ptr<basicCommonResponse>;
    class Channel
    {
    public:
        using ptr = std::shared_ptr<Channel>;
        Channel(const muduo::net::TcpConnectionPtr &conn, const ProtobufCodecPtr &codec) 
        : channel_id_(UUIDHelper::uuid()), conn_(conn), codec_(codec) 
        {}

        ~Channel() 
        { 
        }

        std::string cid() 
        { 
            return channel_id_; 
        }

        //1。打开信道
        bool openChannel()
        {
            std::string rid = UUIDHelper::uuid();
            openChannelRequest req;
            req.set_rid(rid);
            req.set_cid(channel_id_);
            codec_->send(conn_, req);
            basicCommonResponsePtr resp = waitResponse(rid);
            return resp->ok();
        }

        //2.关闭信道
        void closeChannel()
        {
            std::string rid = UUIDHelper::uuid();
            closeChannelRequest req;
            req.set_rid(rid);
            req.set_cid(channel_id_);
            codec_->send(conn_, req);
            waitResponse(rid);
            return;
        }

        //3.声明交换机
        bool declareExchange(
            const std::string &name, 
            ExchangeType type,
            bool durable, 
            bool auto_delete,
            google::protobuf::Map<std::string, std::string> &args)
        {
            // 构造一个声明虚拟机的请求对象，
            declareExchangeRequest req;
            std::string rid = UUIDHelper::uuid();

            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_exchange_name(name);
            req.set_exchange_type(type);
            req.set_durable(durable);
            req.set_auto_delete(auto_delete);
            req.mutable_args()->swap(args);

            // 然后向服务器发送请求
            codec_->send(conn_, req);
            // 等待服务器的响应
            basicCommonResponsePtr resp = waitResponse(rid);
            // 返回
            return resp->ok();
        }

        //4.删除交换机
        void deleteExchange(const std::string &name)
        {
            deleteExchangeRequest req;
            std::string rid = UUIDHelper::uuid();

            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_exchange_name(name);

            codec_->send(conn_, req);
            waitResponse(rid);
            return;
        }

        //5.声明队列
        bool declareQueue(
            const std::string &qname,
            bool qdurable,
            bool qexclusive,
            bool qauto_delete,
            google::protobuf::Map<std::string, std::string> &qargs)
        {
            declareQueueRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_queue_name(qname);
            req.set_durable(qdurable);
            req.set_auto_delete(qauto_delete);
            req.set_exclusive(qexclusive);
            req.mutable_args()->swap(qargs);

            codec_->send(conn_, req);
            basicCommonResponsePtr resp = waitResponse(rid);
            return resp->ok();
        }

        //6.删除队列
        void deleteQueue(const std::string &qname)
        {
            deleteQueueRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_queue_name(qname);

            codec_->send(conn_, req);
            waitResponse(rid);
            return;
        }

        //7.队列的绑定
        bool queueBind(
            const std::string &ename,
            const std::string &qname,
            const std::string &key)
        {
            queueBindRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_exchange_name(ename);
            req.set_queue_name(qname);
            req.set_binding_key(key);

            codec_->send(conn_, req);
            basicCommonResponsePtr resp = waitResponse(rid);
            return resp->ok();
        }

        //8.队列的解绑
        void queueUnBind(const std::string &ename, const std::string &qname)
        {
            queueUnBindRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_exchange_name(ename);
            req.set_queue_name(qname);

            codec_->send(conn_, req);
            waitResponse(rid);
            return;
        }


        //9.信息的发布
        void basicPublish(
            const std::string &ename,
            const BasicProperties *bp,
            const std::string &body)
        {
            basicPublishRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_body(body);
            req.set_exchange_name(ename);

            if (bp != nullptr)
            {
                req.mutable_properties()->set_id(bp->id());
                req.mutable_properties()->set_delivery_mode(bp->delivery_mode());
                req.mutable_properties()->set_routing_key(bp->routing_key());
            }
            codec_->send(conn_, req);
            waitResponse(rid);
            return;
        }

        //10.信息确认
        void basicAck(const std::string &msgid)
        {
            if (consumer_.get() == nullptr)
            {
                DLOG("消息确认时，找不到消费者信息！");
                return;
            }

            basicAckRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_queue_name(consumer_->qname);
            req.set_message_id(msgid);

            codec_->send(conn_, req);
            waitResponse(rid);
            return;
        }

        //11.取消订阅
        void basicCancel()
        {
            if (consumer_.get() == nullptr)
            {
                return;
            }
            basicCancelRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_queue_name(consumer_->qname);
            req.set_consumer_tag(consumer_->tag);

            codec_->send(conn_, req);
            waitResponse(rid);
            consumer_.reset();
            return;
        }

        //12.订阅
        bool basicConsume(
            const std::string &consumer_tag,
            const std::string &queue_name,
            bool auto_ack,
            const ConsumerCallback &cb)
        {
            if (consumer_.get() != nullptr)
            {
                DLOG("当前信道已订阅其他队列消息！");
                return false;
            }

            basicConsumeRequest req;
            std::string rid = UUIDHelper::uuid();
            
            req.set_rid(rid);
            req.set_cid(channel_id_);
            req.set_queue_name(queue_name);
            req.set_consumer_tag(consumer_tag);
            req.set_auto_ack(auto_ack);
            codec_->send(conn_, req);
            
            basicCommonResponsePtr resp = waitResponse(rid);
            if (resp->ok() == false)
            {
                DLOG("添加订阅失败！");
                return false;
            }
            consumer_ = std::make_shared<Consumer>(consumer_tag, queue_name, auto_ack, cb);
            return true;
        }

    public:
        // 连接收到基础响应后，向hash_map中添加响应
        void putBasicResponse(const basicCommonResponsePtr &resp)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            basic_resp_.insert(std::make_pair(resp->rid(), resp));
            cond_.notify_all();
        }

        // 连接收到消息推送后，需要通过信道找到对应的消费者对象，通过回调函数进行消息处理
        void consume(const basicConsumeResponsePtr &resp)
        {
            if (consumer_.get() == nullptr)
            {
                DLOG("消息处理时，未找到订阅者信息！");
                return;
            }
            if (consumer_->tag != resp->consumer_tag())
            {
                DLOG("收到的推送消息中的消费者标识，与当前信道消费者标识不一致！");
                return;
            }
            consumer_->callback(resp->consumer_tag(), resp->mutable_properties(), resp->body());
        }

    private:
        basicCommonResponsePtr waitResponse(const std::string &rid)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cond_.wait(lock, [&rid, this]()
                       { return basic_resp_.find(rid) != basic_resp_.end(); });
            // while(condition()) cond_.wait();
            basicCommonResponsePtr basic_resp = basic_resp_[rid];
            basic_resp_.erase(rid);
            return basic_resp;
        }

    private:
        std::string channel_id_;
        muduo::net::TcpConnectionPtr conn_;
        ProtobufCodecPtr codec_;
        Consumer::ptr consumer_;
        std::mutex mutex_;
        std::condition_variable cond_;
        std::unordered_map<std::string, basicCommonResponsePtr> basic_resp_;
    };

    class ChannelManager
    {
    public:
        using ptr = std::shared_ptr<ChannelManager>;
        ChannelManager() {}

        Channel::ptr create(const muduo::net::TcpConnectionPtr &conn,
                            const ProtobufCodecPtr &codec)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto channel = std::make_shared<Channel>(conn, codec);
            channels_.insert(std::make_pair(channel->cid(), channel));
            return channel;
        }

        void remove(const std::string &cid)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            channels_.erase(cid);
        }

        Channel::ptr get(const std::string &cid)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = channels_.find(cid);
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