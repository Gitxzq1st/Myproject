#include <iostream>
#include <gtest/gtest.h>
#include "../../mqcommon/log.hpp"
#include "../../mqcommon/helper.hpp"
#include "../../mqserver/host.hpp" // 包含你的 VirtualHost 头文件

using namespace xzqmq;

VirtualHost::ptr vhost;

class VirtualHostTest : public testing::Environment {
public:
    virtual void SetUp() override {
        // 测试开始前清理一下历史环境，保证每次测试起点的纯洁性
        FileHelper::removeDirectory("./data/host/");
        FileHelper::removeFile("./data/host.db");
        
        vhost = std::make_shared<VirtualHost>("test_host", "./data/host/", "./data/host.db");
    }
    virtual void TearDown() override {
        // 🚨 故意不调用 vhost->clear()，让数据留在硬盘上供我们查看！
        std::cout << "\n========================================================" << std::endl;
        std::cout << "测试结束！数据已成功保留，你可以前往 ./data/ 目录查看！" << std::endl;
        std::cout << "========================================================\n" << std::endl;
    }
};

// 1. 正常的声明与绑定测试
TEST(HostTest, DeclareAndBind) {
    bool ret = vhost->declareExchange("test_exchange", ExchangeType::DIRECT, true, false, {});
    ASSERT_TRUE(ret);

    ret = vhost->declareQueue("test_queue", true, false, false, {});
    ASSERT_TRUE(ret);

    ret = vhost->Bind("test_exchange", "test_queue", "test.key");
    ASSERT_TRUE(ret);
}

// 2. 消息的生产与消费
TEST(HostTest, MessagePublishAndConsume) {
    BasicProperties properties;
    properties.set_id(UUIDHelper::uuid());
    properties.set_delivery_mode(DeliveryMode::DURABLE);
    properties.set_routing_key("test.key");

    // 发送一条并消费掉 (这条在磁盘里会变成 valid="0")
    vhost->basicPublish("test_queue", &properties, "This message will be consumed.");
    MessagePtr msg = vhost->basicConsumer("test_queue");
    vhost->basicAck("test_queue", msg->payload().properties().id());
}

// 3. 🌟 专门留存数据供查看的测试 🌟
TEST(HostTest, LeaveDataForInspection) {
    // 新建一套专门用来查看的 交换机 和 队列
    vhost->declareExchange("inspect_exchange", ExchangeType::TOPIC, true, false, {});
    vhost->declareQueue("inspect_queue", true, false, false, {});
    vhost->Bind("inspect_exchange", "inspect_queue", "inspect.routing.key");

    // 往 inspect_queue 里面塞 3 条持久化消息，并且【绝对不消费它们】！
    BasicProperties properties;
    properties.set_delivery_mode(DeliveryMode::DURABLE);
    properties.set_routing_key("inspect.routing.key");

    properties.set_id(UUIDHelper::uuid());
    vhost->basicPublish("inspect_queue", &properties, "Hello! I am Message 1 in disk.");

    properties.set_id(UUIDHelper::uuid());
    vhost->basicPublish("inspect_queue", &properties, "Hello! I am Message 2 in disk.");

    properties.set_id(UUIDHelper::uuid());
    vhost->basicPublish("inspect_queue", &properties, "Hello! I am Message 3 in disk.");

    // 此时 inspect_queue.mqd 文件中应该有 3 条有效的序列化二进制数据！
}

int main(int argc, char *argv[]) {
    testing::InitGoogleTest(&argc, argv);
    testing::AddGlobalTestEnvironment(new VirtualHostTest);
    return RUN_ALL_TESTS();
}