#ifndef __M_CONNECTION_H__
#define __M_CONNECTION_H__

#include "channel.hpp"
namespace xzqmq
{

    class Connection
    {
    public:
        using ptr = std::shared_ptr<Connection>;
        Connection(const muduo::net::TcpConnectionPtr &conn,
                   const ProtobufCodecPtr &codec,
                   const ConsumerManager::ptr &cmp,
                   const VirtualHost::ptr &host,
                   const threadpool::ptr &pool) : conn_(conn),
                                                  codec_(codec),
                                                  cmp_(cmp),
                                                  host_(host),
                                                  pool_(pool),
                                                  channels_(std::make_shared<ChannelManager>()) {}

        void openChannel(const openChannelRequestPtr &req)
        {
            // 1. 判断信道ID是否重复,创建信道
            bool ret = channels_->openChannel(req->cid(), conn_, codec_, cmp_, host_, pool_);
            if (ret == false)
            {
                DLOG("创建信道的时候，信道ID重复了");
                return basicResponse(false, req->rid(), req->cid());
            }
            DLOG("%s 信道创建成功！", req->cid().c_str());
            // 3. 给客户端进行回复
            return basicResponse(true, req->rid(), req->cid());
        }

        void closeChannel(const closeChannelRequestPtr &req)
        {
            channels_->closeChannel(req->cid());
            return basicResponse(true, req->rid(), req->cid());
        }

        Channel::ptr getChannel(const std::string &cid)
        {
            return channels_->getChannel(cid);
        }

        

    private:
        void basicResponse(bool ok, const std::string &rid, const std::string &cid)
        {
            basicCommonResponse resp;
            resp.set_rid(rid);
            resp.set_cid(cid);
            resp.set_ok(ok);
            codec_->send(conn_, resp);
        }

    private:
        muduo::net::TcpConnectionPtr conn_; // 连接管理的句柄
        ProtobufCodecPtr codec_;            // 协议处理的句柄  自己定义的智能指针
        ConsumerManager::ptr cmp_;          // 消费者管理句柄
        VirtualHost::ptr host_;             // 虚拟机管理句柄
        threadpool::ptr pool_;              // 线程池操作句柄
        ChannelManager::ptr channels_;      // 信道管理的句柄
    };

    class ConnectionManager
    {
    public:
        using ptr = std::shared_ptr<ConnectionManager>;
        ConnectionManager() {}
        void newConnection(const muduo::net::TcpConnectionPtr &conn,
                           const ProtobufCodecPtr &codec,
                           const ConsumerManager::ptr &cmp,
                           const VirtualHost::ptr &host,
                           const threadpool::ptr &pool)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = conns_.find(conn);
            if (it != conns_.end())
            {
                return;
            }
            Connection::ptr self_conn = std::make_shared<Connection>(conn, codec, cmp, host, pool);
            conns_.insert(std::make_pair(conn, self_conn));
        }
        void delConnection(const muduo::net::TcpConnectionPtr &conn)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            conns_.erase(conn);
        }
        Connection::ptr getConnection(const muduo::net::TcpConnectionPtr &conn)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = conns_.find(conn);
            if (it == conns_.end())
            {
                return Connection::ptr();
            }
            return it->second;
        }

    private:
        std::mutex mutex_;
        std::unordered_map<muduo::net::TcpConnectionPtr, Connection::ptr> conns_;
    };
}

#endif