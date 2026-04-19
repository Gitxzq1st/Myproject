// #include "connection.hpp"

// void cb(xzqmq::Channel::ptr &channel, const std::string consumer_tag,
//         const xzqmq::BasicProperties *bp, const std::string &body)
// {
//     std::cout << consumer_tag << "消费了消息：" << body << std::endl;
//     channel->basicAck(bp->id());
// }
// int main(int argc, char *argv[])
// {
//     if (argc != 2)
//     {
//         std::cout << "usage: ./consume_client queue1\n";
//         return -1;
//     }
//     // 1. 实例化异步工作线程对象
//     xzqmq::AsyncWorker::ptr awp = std::make_shared<xzqmq::AsyncWorker>();
//     // 2. 实例化连接对象
//     xzqmq::Connection::ptr conn = std::make_shared<xzqmq::Connection>("127.0.0.1", 8080, awp);
//     // 3. 通过连接创建信道
//     xzqmq::Channel::ptr channel = conn->openChannel();
//     // 4. 通过信道提供的服务完成所需
//     //   1. 声明一个交换机exchange1, 交换机类型为广播模式
//     google::protobuf::Map<std::string, std::string> tmp_map;
//     channel->declareExchange("exchange1", xzqmq::ExchangeType::TOPIC, true, false, tmp_map);
//     //  2. 声明一个队列queue1
//     channel->declareQueue("queue1", true, false, false, tmp_map);
//     //  3. 声明一个队列queue2
//     channel->declareQueue("queue2", true, false, false, tmp_map);
//     //  4. 绑定queue1-exchange1，且binding_key设置为queue1
//     channel->queueBind("exchange1", "queue1", "queue1");
//     //  5. 绑定queue2-exchange1，且binding_key设置为news.music.#
//     channel->queueBind("exchange1", "queue2", "news.music.#");

//     auto functor = std::bind(cb, channel, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
//     channel->basicConsume("consumer1", argv[1], false, functor);

//     while (1)
//     {
//         std::this_thread::sleep_for(std::chrono::seconds(3));
//     }
//     conn->closeChannel(channel);

//     return 0;
// }

#include "connection.hpp"
#include "worker.hpp"
#include <iostream>
#include <unistd.h>

using namespace xzqmq;

// 定义用户的业务层回调函数
// 当底层的 Worker 线程池发现有你的消息时，会立刻调用这个函数
void MyBusinessCallback(const std::string &tag, const BasicProperties *bp, const std::string &body)
{
    std::cout << "============================================" << std::endl;
    std::cout << "[业务层回调触发]" << std::endl;
    std::cout << "  - 消费者标识: " << tag << std::endl;
    if (bp != nullptr)
    {
        std::cout << "  - 消息ID: " << bp->id() << std::endl;
        std::cout << "  - 路由键: " << bp->routing_key() << std::endl;
    }
    std::cout << "  - 消息正文: " << body << std::endl;
    std::cout << "============================================" << std::endl;
}

int main()
{
    // 1. 启动后台异步引擎
    AsyncWorker::ptr worker = std::make_shared<AsyncWorker>();

    // 2. 建立到底层 Broker 的物理连接
    Connection::ptr conn = std::make_shared<Connection>("127.0.0.1", 8080, worker);

    // 3. 打开逻辑信道 Channel
    Channel::ptr channel = conn->openChannel();
    if (channel.get() == nullptr)
    {
        std::cout << "打开信道失败，程序退出！" << std::endl;
        return -1;
    }

    // 4. 资源准备 (这步是防御性编程，防止先启动消费者时服务端还没有这个队列)
    google::protobuf::Map<std::string, std::string> args;
    channel->declareExchange("exchange_test", ExchangeType::DIRECT, true, false, args);
    channel->declareQueue("queue_test", true, false, false, args);
    channel->queueBind("exchange_test", "queue_test", "routing_key_test");

    // 5. 核心动作：向服务端发起订阅，并注入本地回调函数
    // 参数说明：消费者TAG, 订阅的队列名, 自动确认Ack开启, 绑定的回调函数
    std::string my_tag = "Consumer_" + UUIDHelper::uuid();
    bool sub_ret = channel->basicConsume(my_tag, "queue_test", true, MyBusinessCallback);
    if (!sub_ret)
    {
        std::cout << "订阅队列失败！" << std::endl;
        return -1;
    }

    std::cout << "消费者启动成功，开始死循环监听推送..." << std::endl;

    // 6. 阻塞主线程
    // 我们的网络接收在 loopthread，回调执行在 pool 线程池，
    // 这里主线程只要不死（用 while 挂起），程序就能一直异步工作。
    while (true)
    {
        sleep(1);
    }

    return 0; // 实际运行中要靠 Ctrl+C 杀掉进程
}