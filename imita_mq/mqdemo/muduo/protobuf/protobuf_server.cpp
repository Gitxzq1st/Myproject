// #pragma once

#include "muduo/net/TcpServer.h"
#include "muduo/net/EventLoop.h"
#include "muduo/proto/codec.h"
#include "muduo/proto/dispatcher.h"
#include "muduo/base/Logging.h"
#include "request.pb.h"

#include <iostream>
#include <functional>
#include <unordered_map>

class Server
{

public:
    typedef std::shared_ptr<google::protobuf::Message> MessagePtr;
    typedef std::shared_ptr<xzq::TranslateRequest> TranslateRequestPtr;
    //typedef std::shared_ptr<xzq::TranslateResponse> TranslateResponsePtr;
    typedef std::shared_ptr<xzq::AddRequest> AddRequestPtr;
    //typedef std::shared_ptr<xzq::AddResponse> AddResponsePtr;

    Server(int port) : server_(&baseloop_, muduo::net::InetAddress("0.0.0.0", port), "Server", muduo::net::TcpServer::kReusePort),
                       dispatcher_(std::bind(&Server::onUnknownMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3)),
                       codec_(std::bind(&ProtobufDispatcher::onProtobufMessage, &dispatcher_, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3))
    {
        // 注册业务请求处理函数
        dispatcher_.registerMessageCallback<xzq::TranslateRequest>(std::bind(&Server::onTranslate, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        dispatcher_.registerMessageCallback<xzq::AddRequest>(std::bind(&Server::onAdd, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));

        server_.setMessageCallback(std::bind(&ProtobufCodec::onMessage, &codec_, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        server_.setConnectionCallback(std::bind(&Server::onConnection, this, std::placeholders::_1));
    }

    void start()
    {
        server_.start();
        baseloop_.loop();
    }

private:
    std::string translate(const std::string &str)
    {
        static std::unordered_map<std::string, std::string> dict_map = {
            {"hello", "你好"},
            {"Hello", "你好"},
            {"你好", "Hello"},
            {"吃了吗", "油泼面"}};
        auto it = dict_map.find(str);
        if (it == dict_map.end())
        {
            return "没听懂！！";
        }
        return it->second;
    }
    void onTranslate(const muduo::net::TcpConnectionPtr &conn, const TranslateRequestPtr &message, muduo::Timestamp)
    {
        // 1. 提取message中的有效消息，也就是需要翻译的内容
        std::string req_msg = message->msg();
        // 2. 进行翻译，得到结果
        std::string rsp_msg = translate(req_msg);
        // 3. 组织protobuf的响应
        xzq::TranslateResponse resp;
        resp.set_msg(rsp_msg);
        // 4. 发送响应
        codec_.send(conn, resp);
    }
    void onAdd(const muduo::net::TcpConnectionPtr &conn, const AddRequestPtr &message, muduo::Timestamp)
    {
        int num1 = message->num1();
        int num2 = message->num2();
        int result = num1 + num2;
        xzq::AddResponse resp;
        resp.set_result(result);
        codec_.send(conn, resp);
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
            LOG_INFO << "新连接建立成功！";
        }
        else
        {
            LOG_INFO << "连接即将关闭！";
        }
    }

private:
    muduo::net::EventLoop baseloop_; // 事件监听
    muduo::net::TcpServer server_;   // 服务器
    ProtobufDispatcher dispatcher_;  // 事件派发器 对应的事件提供对应的函数  因此要先注册
    ProtobufCodec codec_;            // 协议处理 提取数据
};


int main()
{
    Server server(8080);
    server.start();
    return 0;
}

