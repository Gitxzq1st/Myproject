#include "muduo/proto/dispatcher.h"
#include "muduo/proto/codec.h"
#include "muduo/base/Logging.h"
#include "muduo/base/Mutex.h"
#include "muduo/net/EventLoop.h"
#include "muduo/net/TcpClient.h"
#include "muduo/net/EventLoopThread.h"
#include "muduo/base/CountDownLatch.h"

#include "request.pb.h"
#include <iostream>

class Client
{

public:
    typedef std::shared_ptr<google::protobuf::Message> MessagePtr;
    typedef std::shared_ptr<xzq::TranslateResponse> TranslateResponsePtr;
    typedef std::shared_ptr<xzq::AddResponse> AddResponsePtr;

    Client(const std::string &sip, int sport) : latch_(1),
                                                client_(loopthread_.startLoop(), muduo::net::InetAddress(sip, sport), "Client"),
                                                dispatcher_(std::bind(&Client::onUnknownMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3)),
                                                codec_(std::bind(&ProtobufDispatcher::onProtobufMessage, &dispatcher_, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3))

    {
        // 向dispatcher里注册函数
        dispatcher_.registerMessageCallback<xzq::TranslateResponse>(std::bind(&Client::onTranslate, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        dispatcher_.registerMessageCallback<xzq::AddResponse>(std::bind(&Client::onAdd, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

        //
        client_.setMessageCallback(std::bind(&ProtobufCodec::onMessage, &codec_, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        client_.setConnectionCallback(std::bind(&Client::onConnection, this, std::placeholders::_1));
    }

    void Translate(const std::string &msg)
    {
        xzq::TranslateRequest req;
        req.set_msg(msg);
        send(&req);
    }
    void Add(int num1, int num2)
    {
        xzq::AddRequest req;
        req.set_num1(num1);
        req.set_num2(num2);
        send(&req);
    }

    void connect()
    {
        client_.connect();
        latch_.wait();
    }

private:
    bool send(const google::protobuf::Message *message)
    {
        if (conn_->connected())
        { // 连接状态正常，再发送，否则就返回false
            codec_.send(conn_, *message);
            return true;
        }
        return false;
    }

    void onTranslate(const muduo::net::TcpConnectionPtr &conn, const TranslateResponsePtr &message, muduo::Timestamp)
    {
        std::cout << "翻译结果：" << message->msg() << std::endl;
    }

    void onAdd(const muduo::net::TcpConnectionPtr &conn, const AddResponsePtr &message, muduo::Timestamp)
    {
        std::cout << "加法结果：" << message->result() << std::endl;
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
        }
    }

private:
    muduo::CountDownLatch latch_;
    muduo::net::EventLoopThread loopthread_;
    muduo::net::TcpClient client_;
    muduo::net::TcpConnectionPtr conn_;
    ProtobufDispatcher dispatcher_;
    ProtobufCodec codec_;
};

int main() 
{
    Client client("127.0.0.1", 8080);
    client.connect();

    client.Translate("hello");
    client.Add(11, 22);

    sleep(1);
    return 0;
}


