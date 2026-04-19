#include <gtest/gtest.h>
#include "../../mqserver/consumer.hpp" // 请根据你的实际路径调整

using namespace xzqmq;

// 准备一个临时的空属性指针和空回调函数，用于测试
BasicProperties* dummy_bp = nullptr;
void DummyCallback(const std::string& qname, const BasicProperties* bp, const std::string& body) {
    // 测试用，什么都不做
}

// ==========================================
// 1. 单队列消费者管理测试 (QueueConsumer)
// ==========================================
class QueueConsumerTest : public ::testing::Test {
protected:
    void SetUp() override {
        qc = std::make_shared<QueueConsumer>("test_queue");
    }
    QueueConsumer::ptr qc;
};

// 测试：基础的增删查空逻辑
TEST_F(QueueConsumerTest, BasicOperations) {
    EXPECT_TRUE(qc->empty());

    // 1. 新增消费者
    auto c1 = qc->create("tag_A", "test_queue", true, DummyCallback);
    ASSERT_NE(c1, nullptr);
    EXPECT_FALSE(qc->empty());
    EXPECT_TRUE(qc->exists("tag_A"));

    // 2. 不能添加同名 tag 的消费者
    auto c2 = qc->create("tag_A", "test_queue", true, DummyCallback);
    EXPECT_EQ(c2, nullptr);

    // 3. 删除消费者
    qc->remove("tag_A");
    EXPECT_TRUE(qc->empty());
    EXPECT_FALSE(qc->exists("tag_A"));
}

// 测试：核心的 RR (Round-Robin) 轮询获取逻辑
TEST_F(QueueConsumerTest, ChooseRoundRobin) {
    qc->create("tag_A", "test_queue", true, DummyCallback);
    qc->create("tag_B", "test_queue", true, DummyCallback);
    qc->create("tag_C", "test_queue", true, DummyCallback);

    // 第一次应该取到 A
    EXPECT_EQ(qc->choose()->tag, "tag_A");
    // 第二次应该取到 B
    EXPECT_EQ(qc->choose()->tag, "tag_B");
    // 第三次应该取到 C
    EXPECT_EQ(qc->choose()->tag, "tag_C");
    // 第四次应该回到 A (触发取模逻辑)
    EXPECT_EQ(qc->choose()->tag, "tag_A");
    
    // 如果删除了其中一个，剩下的继续轮询
    qc->remove("tag_B");
    qc->clear(); // 清空一下，重新测试
    
    EXPECT_TRUE(qc->empty());
    EXPECT_EQ(qc->choose(), nullptr); // 空队列应该返回空指针
}

// ==========================================
// 2. 全局消费者管理器测试 (ConsumerManager)
// ==========================================
class ConsumerManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        manager = std::make_shared<ConsumerManager>();
    }
    ConsumerManager::ptr manager;
};

// 测试：队列句柄的初始化与销毁
TEST_F(ConsumerManagerTest, InitAndDestroyQueue) {
    // 如果没有初始化队列，直接操作应该失败/返回空
    EXPECT_FALSE(manager->exists("tag_A", "queue_1"));
    EXPECT_EQ(manager->choose("queue_1"), nullptr);

    // 初始化队列
    manager->initQueueConsumer("queue_1");
    
    // 创建消费者
    auto c1 = manager->create("tag_A", "queue_1", true, DummyCallback);
    ASSERT_NE(c1, nullptr);
    EXPECT_TRUE(manager->exists("tag_A", "queue_1"));

    // 销毁队列句柄后，消费者也应该一并被销毁
    manager->destroyQueueConsumer("queue_1");
    EXPECT_FALSE(manager->exists("tag_A", "queue_1"));
}

// 测试：多队列互相隔离与获取
TEST_F(ConsumerManagerTest, MultiQueueIsolation) {
    manager->initQueueConsumer("queue_A");
    manager->initQueueConsumer("queue_B");

    // 分别给两个队列添加消费者
    manager->create("worker_A1", "queue_A", true, DummyCallback);
    manager->create("worker_B1", "queue_B", true, DummyCallback);

    // 验证在 queue_A 中查找 B 的消费者应该失败
    EXPECT_FALSE(manager->exists("worker_B1", "queue_A"));
    
    // 验证从 queue_A 中 choose 出来的只能是 queue_A 的消费者
    auto chosen_A = manager->choose("queue_A");
    ASSERT_NE(chosen_A, nullptr);
    EXPECT_EQ(chosen_A->tag, "worker_A1");

    // 清空管理器
    manager->clear();
    EXPECT_FALSE(manager->exists("worker_A1", "queue_A"));
}