// #include "../mqserver/exchange.hpp"
// #include <gtest/gtest.h>

// xzqmq::ExchangeManager::ptr emp;

// class ExchangeTest : public testing::Environment
// {
// public:
//     virtual void SetUp() override
//     {
//         emp = std::make_shared<xzqmq::ExchangeManager>("./data/meta.db");
//     }

//     virtual void TearDown() override
//     {
//         //emp->clear();
//     }
// };

// TEST(exchange_test, insert_test) {
//     std::unordered_map<std::string, std::string> map;
//     emp->declareExchange("exchange1", xzqmq::ExchangeType::DIRECT, true, false, map);
//     emp->declareExchange("exchange2", xzqmq::ExchangeType::DIRECT, true, false, map);
//     emp->declareExchange("exchange3", xzqmq::ExchangeType::DIRECT, true, false, map);
//     emp->declareExchange("exchange4", xzqmq::ExchangeType::DIRECT, true, false, map);
//     ASSERT_EQ(emp->size(), 4);
// }
// TEST(exchange_test, select_test) {
//     ASSERT_EQ(emp->exists("exchange1"), true);
//     ASSERT_EQ(emp->exists("exchange2"), true);
//     ASSERT_EQ(emp->exists("exchange3"), false);
//     ASSERT_EQ(emp->exists("exchange4"), true);
//     xzqmq::Exchange::ptr exp = emp->selectExchange("exchange2");
//     ASSERT_NE(exp.get(), nullptr);
//     ASSERT_EQ(exp->name, "exchange2");
//     ASSERT_EQ(exp->durable, true);
//     ASSERT_EQ(exp->auto_delete, false);
//     ASSERT_EQ(exp->type, xzqmq::ExchangeType::DIRECT);
//     ASSERT_EQ(exp->getArgs(), std::string("k1=v1&k2=v2&"));
// }

// // TEST(exchange_test, remove_test) {
// //     emp->deleteExchange("exchange2");
// //     xzqmq::Exchange::ptr exp = emp->selectExchange("exchange2");
// //     ASSERT_EQ(exp.get(), nullptr);
// //     ASSERT_EQ(emp->exists("exchange2"), false);
// // }


// int main(int argc,char *argv[])
// {
//     testing::InitGoogleTest(&argc, argv);
//     testing::AddGlobalTestEnvironment(new ExchangeTest);
//     int n = RUN_ALL_TESTS();
//     return 0;
// }


#include "../mqserver/exchange.hpp"
#include <gtest/gtest.h>
#include <vector>

xzqmq::ExchangeManager::ptr emp;

class ExchangeTest : public testing::Environment
{
public:
    virtual void SetUp() override
    {
        emp = std::make_shared<xzqmq::ExchangeManager>("./data/meta.db1");
    }

    virtual void TearDown() override
    {
        // ⚠️ 注意：为了能查看到数据，先把这行清理操作注释掉！
        // emp->clear(); 
        std::cout << "TearDown: 数据库清理已跳过，保留数据供查看。" << std::endl;
    }
};

TEST(exchange_test, insert_test) {
    std::unordered_map<std::string, std::string> map;
    // 💡 顺便帮你加点参数，不然你下面的 select_test 校验 "k1=v1&k2=v2&" 会失败的哦
    map["k1"] = "v1";
    map["k2"] = "v2";

    emp->declareExchange("exchange1", xzqmq::ExchangeType::DIRECT, true, false, map);
    emp->declareExchange("exchange2", xzqmq::ExchangeType::DIRECT, true, false, map);
    emp->declareExchange("exchange3", xzqmq::ExchangeType::DIRECT, true, false, map);
    emp->declareExchange("exchange4", xzqmq::ExchangeType::DIRECT, true, false, map);
    ASSERT_EQ(emp->size(), 4);
}

// 这是你原来的测试
TEST(exchange_test, select_test) {
    ASSERT_EQ(emp->exists("exchange1"), true);
    // ... (保留你原来的断言) ...
}

// 🌟 新增：专门用来打印数据库当前内容的测试用例
TEST(exchange_test, print_db_test) {
    std::cout << "\n========== 打印数据库中的交换机信息 ==========" << std::endl;
    
    // 我们知道刚才插入了这四个交换机
    std::vector<std::string> names = {"exchange1", "exchange2", "exchange3", "exchange4"};
    
    for (const auto& name : names) {
        if (emp->exists(name)) {
            xzqmq::Exchange::ptr exp = emp->selectExchange(name);
            std::cout << "[找到交换机] "
                      << "名称: " << exp->name 
                      << " | 类型: " << exp->type 
                      << " | 持久化: " << (exp->durable ? "true" : "false")
                      << " | 自动删除: " << (exp->auto_delete ? "true" : "false")
                      << " | 参数: [" << exp->getArgs() << "]" << std::endl;
        } else {
            std::cout << "[未找到] 交换机 [" << name << "] 不存在。" << std::endl;
        }
    }
    std::cout << "==============================================\n" << std::endl;
}

int main(int argc, char *argv[])
{
    testing::InitGoogleTest(&argc, argv);
    testing::AddGlobalTestEnvironment(new ExchangeTest);
    int n = RUN_ALL_TESTS();
    return 0;
}