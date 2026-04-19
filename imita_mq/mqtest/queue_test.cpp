#include "../mqserver/queue.hpp"
#include <gtest/gtest.h>

xzqmq::MsgQueueManager::ptr mqmp;

class QueueTest : public testing::Environment {
    public:
        virtual void SetUp() override {
            mqmp = std::make_shared<xzqmq::MsgQueueManager>("./data/meta2.db");
        }
        virtual void TearDown() override {
            //mqmp->clear();
        }
};

TEST(queue_test, insert_test) {
    std::unordered_map<std::string, std::string> map = {{"k1", "v1"}};
    mqmp->declareMsgqueue("queue1", true, false, false, map);
    mqmp->declareMsgqueue("queue2", true, false, false, map);
    mqmp->declareMsgqueue("queue3", true, false, false, map);
    mqmp->declareMsgqueue("queue4", true, false, false, map);
    ASSERT_EQ(mqmp->size(), 4);
}

TEST(queue_test, select_test) {
    ASSERT_EQ(mqmp->exists("queue1"), false);
    ASSERT_EQ(mqmp->exists("queue2"), false);
    ASSERT_EQ(mqmp->exists("queue3"), true);
    ASSERT_EQ(mqmp->exists("queue4"), true);

    xzqmq::MsgQueue::ptr mqp = mqmp->selectMsgqueue("queue3");
    ASSERT_NE(mqp.get(), nullptr);
    ASSERT_EQ(mqp->name, "queue3");
    ASSERT_EQ(mqp->durable, true);
    ASSERT_EQ(mqp->exclusive, false);
    ASSERT_EQ(mqp->auto_delete, false);
    ASSERT_EQ(mqp->getArgs(), std::string("k1=v1&"));
}

// TEST(queue_test, remove_test) {
//     mqmp->deleteMsgqueue("queue3");
//     ASSERT_EQ(mqmp->exists("queue3"), false);
// }

int main(int argc,char *argv[])
{
    testing::InitGoogleTest(&argc, argv);
    testing::AddGlobalTestEnvironment(new QueueTest);
    int n = RUN_ALL_TESTS();
    return 0;
}