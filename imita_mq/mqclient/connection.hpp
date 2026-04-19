#ifndef __M_CONNECTION_H__
#define __M_CONNECTION_H__

#include "muduo/proto/dispatcher.h"
#include "muduo/proto/codec.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoopThread.h"
#include "muduo/base/CountDownLatch.h"

#include "channel.hpp"
#include "worker.hpp"

namespace xzqmq
{
    class Connection
    {

    public:
        using ptr = std::shared_ptr<Connection>;
        typedef std::shared_ptr<google::protobuf::Message> MessagePtr;

        Connection(const std::string &sip, int sport, const AsyncWorker::ptr &worker)
            : latch_(1),
              client_(worker->loopthread.startLoop(), muduo::net::InetAddress(sip, sport), "Client"),
              dispatcher_(std::bind(&Connection::onUnknownMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3)),
              codec_(std::make_shared<ProtobufCodec>(std::bind(&ProtobufDispatcher::onProtobufMessage, &dispatcher_, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3))),
              worker_(worker),
              channel_manager_(std::make_shared<ChannelManager>())
        {
            // 向dispatcher里注册函数
            dispatcher_.registerMessageCallback<xzqmq::basicCommonResponse>(std::bind(&Connection::commonResponse, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::basicConsumeResponse>(std::bind(&Connection::consumeResponse, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

            client_.setMessageCallback(std::bind(&ProtobufCodec::onMessage, codec_.get(), std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            client_.setConnectionCallback(std::bind(&Connection::onConnection, this, std::placeholders::_1));

            client_.connect();
            latch_.wait();
        }

        Channel::ptr openChannel()
        {
            Channel::ptr channel = channel_manager_->create(conn_, codec_);
            bool ret = channel->openChannel();
            if (ret == false)
            {
                DLOG("打开信道失败！");
                return Channel::ptr();
            }
            return channel;
        }

        void closeChannel(const Channel::ptr &channel)
        {
            channel->closeChannel();
            channel_manager_->remove(channel->cid());
        }

    private:
        void commonResponse(const muduo::net::TcpConnectionPtr &conn, const basicCommonResponsePtr &message, muduo::Timestamp)
        {
            // 1. 找到信道
            Channel::ptr channel = channel_manager_->get(message->cid());
            if (channel.get() == nullptr)
            {
                DLOG("未找到信道信息！");
                return;
            }
            // 2. 将得到的响应对象，添加到信道的基础响应hash_map中
            channel->putBasicResponse(message);
        }

        void consumeResponse(const muduo::net::TcpConnectionPtr &conn, const basicConsumeResponsePtr &message, muduo::Timestamp)
        {
            // 1. 找到信道
            Channel::ptr channel = channel_manager_->get(message->cid());
            if (channel.get() == nullptr)
            {
                DLOG("未找到信道信息！");
                return;
            }
            // 2. 封装异步任务（消息处理任务），抛入线程池
            worker_->pool.push([channel, message]()
                               { channel->consume(message); });
        }

        void onUnknownMessage(const muduo::net::TcpConnectionPtr &conn, const MessagePtr &message, muduo::Timestamp)
        {
            LOG_INFO << "onUnknownMessage: " << message->GetTypeName();
            conn->shutdown();
        }

        void onConnection(const muduo::net::TcpConnectionPtr &conn)
        {
            if (conn->connected())
            {
                latch_.countDown();
                conn_ = conn;
            }
            else
            {
                conn_.reset();
                //连接失败/断开时，如果此时还在 wait，也必须唤醒它，防止死锁
                if (latch_.getCount() > 0)
                {
                    latch_.countDown();
                }
            }
        }

    private:
        muduo::CountDownLatch latch_;       // 实现同步的
        muduo::net::TcpConnectionPtr conn_; // 客户端对应的连接
        muduo::net::TcpClient client_;      // 客户端
        ProtobufDispatcher dispatcher_;     // 请求分发器
        ProtobufCodecPtr codec_;            // 协议处理器

        AsyncWorker::ptr worker_;
        ChannelManager::ptr channel_manager_;
    };

}
#endif