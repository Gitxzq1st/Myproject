#ifndef __M_BROKER_H__
#define __M_BROKER_H__

#include "muduo/proto/codec.h"
#include "muduo/proto/dispatcher.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpServer.h"

#include "../mqcommon/threadpool.hpp"
#include "../mqcommon/msg.pb.h"
#include "../mqcommon/proto.pb.h"
#include "../mqcommon/log.hpp"
#include "connection.hpp"
#include "consumer.hpp"
#include "host.hpp"

namespace xzqmq
{
    #define DBFILE "/meta.db"
    #define HOSTNAME "MyVirtualHost"
    class Server
    {
    public:
        typedef std::shared_ptr<google::protobuf::Message> MessagePtr;

        Server(int port, const std::string &basedir) : server_(&baseloop_, muduo::net::InetAddress("0.0.0.0", port), "Server", muduo::net::TcpServer::kReusePort),
                           dispatcher_(std::bind(&Server::onUnknownMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3)),
                           conn_mng_(std::make_shared<ConnectionManager>()),
                           codec_(std::make_shared<ProtobufCodec>(std::bind(&ProtobufDispatcher::onProtobufMessage, &dispatcher_, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3))),
                           cnsm_mng_(std::make_shared<ConsumerManager>()),
                           host_(std::make_shared<VirtualHost>(HOSTNAME, basedir, basedir + DBFILE)),
                           pool_(std::make_shared<threadpool>())
        {
            // 针对历史消息中的所有队列，别忘了，初始化队列的消费者管理结构
            MsgQueueMap qm = host_->allQueues();
            for (auto &q : qm)
            {
                cnsm_mng_->initQueueConsumer(q.first);
            }

            // 注册业务请求处理函数
            dispatcher_.registerMessageCallback<xzqmq::openChannelRequest>(
                std::bind(&Server::onOpenChannel, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::closeChannelRequest>(
                std::bind(&Server::onCloseChannel, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::declareExchangeRequest>(
                std::bind(&Server::onDeclareExchange, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::deleteExchangeRequest>(
                std::bind(&Server::onDeleteExchange, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::declareQueueRequest>(
                std::bind(&Server::onDeclareQueue, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::deleteQueueRequest>(
                std::bind(&Server::onDeleteQueue, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::queueBindRequest>(
                std::bind(&Server::onQueueBind, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::queueUnBindRequest>(
                std::bind(&Server::onQueueUnBind, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::basicPublishRequest>(
                std::bind(&Server::onBasicPublish, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::basicAckRequest>(
                std::bind(&Server::onBasicAck, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::basicConsumeRequest>(
                std::bind(&Server::onBasicConsume, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            dispatcher_.registerMessageCallback<xzqmq::basicCancelRequest>(
                std::bind(&Server::onBasicCancel, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

            server_.setMessageCallback(std::bind(&ProtobufCodec::onMessage, codec_.get(), std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            server_.setConnectionCallback(std::bind(&Server::onConnection, this, std::placeholders::_1));
        }

        void start()
        {
            server_.start();
            baseloop_.loop();
        }

    private:
        // 1.打开信道
        void onOpenChannel(const muduo::net::TcpConnectionPtr &conn, const openChannelRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("打开信道时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            return mconn->openChannel(message);
        }
        // 2.关闭信道
        void onCloseChannel(const muduo::net::TcpConnectionPtr &conn, const closeChannelRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("关闭信道时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            return mconn->closeChannel(message);
        }
        // 3.声明交换机
        void onDeclareExchange(const muduo::net::TcpConnectionPtr &conn, const declareExchangeRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("声明交换机时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("声明交换机时，没有找到信道！");
                return;
            }
            return cp->declareExchange(message);
        }
        // 4.删除交换机
        void onDeleteExchange(const muduo::net::TcpConnectionPtr &conn, const deleteExchangeRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("删除交换机时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("删除交换机时，没有找到信道！");
                return;
            }
            return cp->deleteExchange(message);
        }
        // 5.声明队列
        void onDeclareQueue(const muduo::net::TcpConnectionPtr &conn, const declareQueueRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("声明队列时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("声明队列时，没有找到信道！");
                return;
            }
            return cp->declareQueue(message);
        }
        // 6.删除队列
        void onDeleteQueue(const muduo::net::TcpConnectionPtr &conn, const deleteQueueRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("删除队列时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("删除队列时，没有找到信道！");
                return;
            }
            return cp->deleteQueue(message);
        }
        // 7.绑定队列
        void onQueueBind(const muduo::net::TcpConnectionPtr &conn, const queueBindRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("绑定队列时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("绑定队列时，没有找到信道！");
                return;
            }
            return cp->queueBind(message);
        }
        // 8.解绑队列
        void onQueueUnBind(const muduo::net::TcpConnectionPtr &conn, const queueUnBindRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("解绑队列时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("解绑队列时，没有找到信道！");
                return;
            }
            return cp->queueUnBind(message);
        }
        // 9.bascipublish
        void onBasicPublish(const muduo::net::TcpConnectionPtr &conn, const basicPublishRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("发布消息时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("发布消息时，没有找到信道！");
                return;
            }
            return cp->basicPublish(message);
        }
        // 10.basicack
        void onBasicAck(const muduo::net::TcpConnectionPtr &conn, const basicAckRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("确认消息时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("确认消息时，没有找到信道！");
                return;
            }
            return cp->basicAck(message);
        }
        // 11.basicConsume
        void onBasicConsume(const muduo::net::TcpConnectionPtr &conn, const basicConsumeRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("队列消息订阅时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("队列消息订阅时，没有找到信道！");
                return;
            }
            return cp->basicConsumer(message);
        }
        // 12.cancelConsume
        void onBasicCancel(const muduo::net::TcpConnectionPtr &conn, const basicCancelRequestPtr &message, muduo::Timestamp)
        {
            Connection::ptr mconn = conn_mng_->getConnection(conn);
            if (mconn.get() == nullptr)
            {
                DLOG("取消订阅队列消息时，没有找到Tcpconn连接对应的Connection对象！");
                conn->shutdown();
                return;
            }
            Channel::ptr cp = mconn->getChannel(message->cid());
            if (cp.get() == nullptr)
            {
                DLOG("取消订阅队列消息时，没有找到信道！");
                return;
            }
            return cp->basicCancel(message);
        }

        // 13.消息的推送
        // 14.通用回复
        void onUnknownMessage(const muduo::net::TcpConnectionPtr &conn, const MessagePtr &message, muduo::Timestamp)
        {
            LOG_INFO << "onUnknownMessage: " << message->GetTypeName();
            conn->shutdown();
        }

        void onConnection(const muduo::net::TcpConnectionPtr &conn)
        {
            if (conn->connected())
            {
                conn_mng_->newConnection(conn, codec_, cnsm_mng_, host_, pool_);
            }
            else
            {
                conn_mng_->delConnection(conn);
            }
        }

    private:
        muduo::net::EventLoop baseloop_;  // 事件监听
        muduo::net::TcpServer server_;    // 服务器
        ProtobufDispatcher dispatcher_;   // 事件派发器 对应的事件提供对应的函数  因此要先注册
        ConnectionManager::ptr conn_mng_; // 连接管理句柄
        ProtobufCodecPtr codec_;          // 协议处理的句柄  自己定义的智能指针
        ConsumerManager::ptr cnsm_mng_;   // 消费者管理句柄
        VirtualHost::ptr host_;           // 虚拟机管理句柄
        threadpool::ptr pool_;            // 线程池操作句柄
    };
}

#endif