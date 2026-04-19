#include <iostream>
#include <gtest/gtest.h>
#include "../mqcommon/log.hpp"
#include "../mqcommon/helper.hpp"
#include "../mqcommon/msg.pb.h"
#include "../mqserver/message.hpp"

// 切换到你自己的命名空间
using namespace xzqmq; 

// 全局的指针，跨测试用例共享状态
MessageManager::ptr mmp;

// =========================================================
// 环境一：测试正常流程 (插入 -> 消费 -> 确认)
// =========================================================
class MessageTest : public testing::Environment {
public:
    virtual void SetUp() override {
        // 为了防止脏数据，每次跑测试前先清空一下历史目录
        FileHelper::removeDirectory("./data/message/");
        
        mmp = std::make_shared<MessageManager>("./data/message/");
        mmp->initQueueMessage("queue1");
    }
    virtual void TearDown() override {
        // 这里先不清理数据，因为我们要留给环境二测试“断电恢复”
    }
};

// 1. 新增消息测试
// 插入 4 条持久化消息，1 条非持久化消息
TEST(message_test, insert_test) {
    BasicProperties properties;
    properties.set_id(UUIDHelper::uuid());
    properties.set_delivery_mode(DeliveryMode::DURABLE);
    properties.set_routing_key("news.music.pop");

    // 插入消息
    mmp->insert("queue1", &properties, "Hello World-1", DeliveryMode::DURABLE);
    mmp->insert("queue1", nullptr, "Hello World-2", DeliveryMode::DURABLE);
    mmp->insert("queue1", nullptr, "Hello World-3", DeliveryMode::DURABLE);
    mmp->insert("queue1", nullptr, "Hello World-4", DeliveryMode::DURABLE);
    mmp->insert("queue1", nullptr, "Hello World-5", DeliveryMode::UNDURABLE); // 仅存内存

    // 校验计数器 (此时 msgs_ 中有 5 条，落盘 4 条)
    ASSERT_EQ(mmp->getable_count("queue1"), 5);
    ASSERT_EQ(mmp->total_count("queue1"), 4);
    ASSERT_EQ(mmp->durable_count("queue1"), 4);
    ASSERT_EQ(mmp->waitack_count("queue1"), 0);
}

// 2. 获取消息测试 (出队但不确认)
TEST(message_test, select_test) {
    // 承接上一个测试，此时应该有 5 条待推送
    ASSERT_EQ(mmp->getable_count("queue1"), 5);

    // 取出第一条
    MessagePtr msg1 = mmp->front("queue1");
    ASSERT_NE(msg1.get(), nullptr);
    ASSERT_EQ(msg1->payload().body(), std::string("Hello World-1"));
    ASSERT_EQ(mmp->getable_count("queue1"), 4); // 待推送减1
    ASSERT_EQ(mmp->waitack_count("queue1"), 1); // 待确认加1

    // 取出第二条
    MessagePtr msg2 = mmp->front("queue1");
    ASSERT_NE(msg2.get(), nullptr);
    ASSERT_EQ(msg2->payload().body(), std::string("Hello World-2"));
    ASSERT_EQ(mmp->getable_count("queue1"), 3);
    ASSERT_EQ(mmp->waitack_count("queue1"), 2);
}

// 3. 确认消息测试 (逻辑删除)
TEST(message_test, delete_test) {
    // 承接上一个测试，再取一条出来（第3条）
    MessagePtr msg3 = mmp->front("queue1");
    ASSERT_NE(msg3.get(), nullptr);
    ASSERT_EQ(msg3->payload().body(), std::string("Hello World-3"));
    
    // 此时 waitack = 3 (msg1, msg2, msg3)
    ASSERT_EQ(mmp->waitack_count("queue1"), 3);

    // 确认 msg3 (模拟消费成功，触发磁盘 valid="0")
    mmp->ack("queue1", msg3->payload().properties().id());

    // 校验计数器
    ASSERT_EQ(mmp->waitack_count("queue1"), 2); // msg3 被移除了，剩 msg1, msg2
    ASSERT_EQ(mmp->durable_count("queue1"), 3); // msg3 从持久化索引抹除，剩 3 条有效
    ASSERT_EQ(mmp->total_count("queue1"), 4);   // 总数没变，因为还没触发 GC 阈值
}


// =========================================================
// 环境二：测试容灾恢复 (模拟系统断电重启)
// =========================================================
MessageManager::ptr mmp2;

class MessageTest2 : public testing::Environment {
public:
    virtual void SetUp() override {
        // 模拟系统重启：原来的 mmp 销毁了，重新 new 一个新的大管家
        // 注意：这里千万不能去 removeDirectory！我们要读取刚刚残留的磁盘数据
        mmp2 = std::make_shared<MessageManager>("./data/message/");
    }
    virtual void TearDown() override {
        // 测试全部结束，清空物理文件
        mmp2->destroyQueueMessage("queue1");
    }
};

// 4. 恢复历史数据测试
TEST(message_test2, recovery_test) {
    // 触发恢复机制 (会读取硬盘文件)
    mmp2->initQueueMessage("queue1");

    // 🌟 核心逻辑验证 🌟
    // 宕机前的数据状态分析：
    // msg1 (DURABLE): 取出了没确认 -> 留在磁盘 (valid=1) -> 应当恢复！
    // msg2 (DURABLE): 取出了没确认 -> 留在磁盘 (valid=1) -> 应当恢复！
    // msg3 (DURABLE): 确认被删了   -> 磁盘里是垃圾 (valid=0) -> 被丢弃！
    // msg4 (DURABLE): 没被取出来   -> 留在磁盘 (valid=1) -> 应当恢复！
    // msg5 (UNDURABLE):在内存里    -> 宕机消失 -> 彻底丢失！
    
    // 所以，重启后，内存里应该只恢复了 3 条有效消息！
    ASSERT_EQ(mmp2->getable_count("queue1"), 3);
    ASSERT_EQ(mmp2->durable_count("queue1"), 3);
    ASSERT_EQ(mmp2->waitack_count("queue1"), 0); // 刚重启，还没有人来取

    // 验证顺序和内容 (应当是 1, 2, 4)
    MessagePtr r_msg1 = mmp2->front("queue1");
    ASSERT_EQ(r_msg1->payload().body(), std::string("Hello World-1"));

    MessagePtr r_msg2 = mmp2->front("queue1");
    ASSERT_EQ(r_msg2->payload().body(), std::string("Hello World-2"));

    MessagePtr r_msg4 = mmp2->front("queue1");
    ASSERT_EQ(r_msg4->payload().body(), std::string("Hello World-4"));

    // 队列再次被取空了
    ASSERT_EQ(mmp2->getable_count("queue1"), 0);
    ASSERT_EQ(mmp2->waitack_count("queue1"), 3);
}

// 5. 销毁队列测试
TEST(message_test2, clear_test) {
    // 彻底销毁这个队列相关的句柄和文件
    mmp2->destroyQueueMessage("queue1");
    
    // 验证大管家里已经查不到它了
    ASSERT_EQ(mmp2->getable_count("queue1"), 0); 
}

int main(int argc, char *argv[])
{
    testing::InitGoogleTest(&argc, argv);
    // 注册两个环境，gtest 会按顺序执行
    testing::AddGlobalTestEnvironment(new MessageTest);
    testing::AddGlobalTestEnvironment(new MessageTest2);
    
    return RUN_ALL_TESTS();
}