#include "../include/muduo/net/TcpClient.h"
#include "../include/muduo/net/EventLoopThread.h"
#include "../include/muduo/net/TcpConnection.h"
#include "../include/muduo/base/CountDownLatch.h"
#include <iostream>
#include <functional>

class TranslateClient
{
public:
    // TranslateClient() : client_(&baseloop_, muduo::net::InetAddress("127.0.0.1", 8080), "TranslateClient")
    // {
    //     client_.setConnectionCallback(std::bind(&TranslateClient::onConnection, this, std::placeholders::_1));
    //     client_.setMessageCallback(std::bind(&TranslateClient::onMessage, this, std::placeholders::_1,std::placeholders::_2,std::placeholders::_3));
    // }

    TranslateClient(const std::string &sip, int sport)
        : client_(loopThread_.startLoop(), muduo::net::InetAddress(sip, sport), "TranslateClient"), latch_(1)
    {
        client_.setConnectionCallback(std::bind(&TranslateClient::onConnection, this, std::placeholders::_1));
        client_.setMessageCallback(std::bind(&TranslateClient::onMessage, this, std::placeholders::_1,std::placeholders::_2,std::placeholders::_3));

    }

    void connect()
    {
        client_.connect();
        // 此时要阻塞了，直到连接建立成功
        latch_.wait();
    }

    bool send(const std::string &msg)
    {
        if (conn_->connected())
        {
            conn_->send(msg); 
            return true;
        }
        return false;
    }

    void onConnection(const muduo::net::TcpConnectionPtr &conn)
    {
        if (conn->connected())
        {
            latch_.countDown(); // 连接成功了唤醒阻塞
            //此时conn_才被赋值，之前一直是空指针
            conn_ = conn;
        }
        else
        {
            conn_.reset();
        }
    }

    void onMessage(const muduo::net::TcpConnectionPtr &conn, muduo::net::Buffer* buf, muduo::Timestamp)
    {
         std::cout << "翻译结果：" << buf->retrieveAllAsString() << std::endl;
    }

private:
    // loopThread_一定要在client_上边，因为client_初始化时需要用的loopThread
    muduo::net::EventLoopThread loopThread_;
    muduo::net::TcpClient client_;
    muduo::net::TcpConnectionPtr conn_;
    muduo::CountDownLatch latch_;
};

int main()
{
    TranslateClient client("127.0.0.1", 8080);
    client.connect();

    while(1) {
        std::string buf;
        std::cin >> buf;
        client.send(buf);
    }
    return 0;
}




// #include "include/muduo/net/TcpClient.h"
// #include "include/muduo/net/EventLoopThread.h"
// #include "include/muduo/net/TcpConnection.h" 
// #include "include/muduo/base/CountDownLatch.h"
// #include <iostream>
// #include <functional>


// class TranslateClient {
//     public:
//         TranslateClient(const std::string &sip, int sport):_latch(1),
//             _client(_loopthread.startLoop(), muduo::net::InetAddress(sip, sport), "TranslateClient"){
            
//             _client.setConnectionCallback(std::bind(&TranslateClient::onConnection, this, std::placeholders::_1));
//             _client.setMessageCallback(std::bind(&TranslateClient::onMessage, this, std::placeholders::_1,
//                 std::placeholders::_2, std::placeholders::_3));
//         }
//         //连接服务器---需要阻塞等待连接建立成功之后再返回
//         void connect() {
//             _client.connect();
//             _latch.wait();//阻塞等待，直到连接建立成功
//         }
//         bool send(const std::string &msg) {
//             if (_conn->connected()) {//连接状态正常，再发送，否则就返回false
//                 _conn->send(msg);
//                 return true;
//             }
//             return false;
//         }   
//     private:
//         //连接建立成功时候的回调函数，连接建立成功后，唤醒上边的阻塞
//         void onConnection(const muduo::net::TcpConnectionPtr&conn){
//             if (conn->connected()) {
//                 _latch.countDown();//唤醒主线程中的阻塞
//                 _conn = conn;
//             }else {
//                 //连接关闭时的操作
//                 _conn.reset();
//             }
//         }
//         //收到消息时候的回调函数
//         void onMessage(const muduo::net::TcpConnectionPtr& conn, muduo::net::Buffer* buf, muduo::Timestamp) {
//             std::cout << "翻译结果：" << buf->retrieveAllAsString() << std::endl;
//         }
//     private:
//         muduo::CountDownLatch _latch;
//         muduo::net::EventLoopThread _loopthread;
//         muduo::net::TcpClient _client;
//         muduo::net::TcpConnectionPtr _conn;
// };

// int main()
// {
//     TranslateClient client("127.0.0.1", 8085);
//     client.connect();

//     while(1) {
//         std::string buf;
//         std::cin >> buf;
//         client.send(buf);
//     }
//     return 0;
// }