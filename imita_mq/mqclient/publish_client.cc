// #include"connection.hpp"

// int main()
// {
//     //1. 实例化异步工作线程对象
//     xzqmq::AsyncWorker::ptr awp = std::make_shared<xzqmq::AsyncWorker>();
//     //2. 实例化连接对象
//     xzqmq::Connection::ptr conn = std::make_shared<xzqmq::Connection>("127.0.0.1",8080,awp);
//     //3.创建信道
//     xzqmq::Channel::ptr channel = conn->openChannel();
//     //4.通过信道提供的服务完成所需
//     //4.1 声明一个交换机exchange1, 交换机类型为模式
//     google::protobuf::Map<std::string, std::string> tmp_map;
//     channel->declareExchange("exchange1", xzqmq::ExchangeType::TOPIC,true, false, tmp_map);
//     //4.2 声明一个队列queue1
//     channel->declareQueue("queue1", true, false, false, tmp_map);
//     //4.3. 声明一个队列queue2
//     channel->declareQueue("queue2", true, false, false, tmp_map);
//     //4.3. 绑定queue1-exchange1，且binding_key设置为queue1
//     channel->queueBind("exchange1", "queue1", "queue1");
//     //4.4. 绑定queue2-exchange1，且binding_key设置为news.music.#
//     channel->queueBind("exchange1", "queue2", "news.music.#");

//     //5. 循环向交换机发布消息
//     for (int i = 0; i < 10; i++) 
//     {
//         xzqmq::BasicProperties bp;
//         bp.set_id(xzqmq::UUIDHelper::uuid());
//         bp.set_delivery_mode(xzqmq::DeliveryMode::DURABLE);
//         bp.set_routing_key("news.music.pop");
//         channel->basicPublish("exchange1", &bp, "Hello World-" + std::to_string(i));
//         //channel->basicPublish("exchange1", nullptr, "Hello World-" + std::to_string(i));
//     }

//      xzqmq::BasicProperties bp;
//     bp.set_id(xzqmq::UUIDHelper::uuid());
//     bp.set_delivery_mode(xzqmq::DeliveryMode::DURABLE);
//     bp.set_routing_key("news.music.sport");
//     channel->basicPublish("exchange1", &bp, "Hello xzq");

    
//     bp.set_routing_key("news.sport");
//     channel->basicPublish("exchange1", &bp, "James or Stphen?");

//     //6. 关闭信道
//     conn->closeChannel(channel);

//     return 0;
// }


#include "connection.hpp"
#include "worker.hpp"
#include <iostream>
#include <unistd.h> // for sleep

using namespace xzqmq;

int main()
{
    // 1. 启动后台异步引擎 (网络监听与业务线程池)
    AsyncWorker::ptr worker = std::make_shared<AsyncWorker>();

    // 2. 实例化 Connection，建立到底层 Broker(服务端) 的物理 TCP 连接
    // 假设服务端运行在本机 8085 端口 (请根据你的 Server 真实端口修改)
    Connection::ptr conn = std::make_shared<Connection>("127.0.0.1", 8080, worker);

    // 3. 打开一个逻辑信道 Channel
    Channel::ptr channel = conn->openChannel();
    if (channel.get() == nullptr)
    {
        std::cout << "打开信道失败，程序退出！" << std::endl;
        return -1;
    }

    // 4. 资源准备 (声明交换机、队列，并进行绑定)
    // 采用 Direct 模式进行精准路由匹配
    google::protobuf::Map<std::string, std::string> args;
    channel->declareExchange("exchange_test", ExchangeType::DIRECT, true, false, args);
    channel->declareQueue("queue_test", true, false, false, args);
    channel->queueBind("exchange_test", "queue_test", "routing_key_test");

    std::cout << "准备工作完成，开始发布消息..." << std::endl;

    // 5. 模拟业务，循环发布 10 条消息
    for (int i = 0; i < 10; i++)
    {
        // 5.1 组装消息属性
        BasicProperties bp;
        bp.set_id(UUIDHelper::uuid());
        bp.set_delivery_mode(DeliveryMode::DURABLE); // 持久化消息
        bp.set_routing_key("routing_key_test");      // 路由键

        // 5.2 组装消息体
        std::string body = "Hello MQ, this is message No." + std::to_string(i + 1);

        // 5.3 通过信道发布
        channel->basicPublish("exchange_test", &bp, body);
        std::cout << "[Producer] 成功发送: " << body << std::endl;

        sleep(1); // 睡1秒，方便观察消费者的实时接收情况
    }

    // 6. 优雅退出
    conn->closeChannel(channel);
    std::cout << "消息发送完毕，客户端退出。" << std::endl;

    return 0;
}