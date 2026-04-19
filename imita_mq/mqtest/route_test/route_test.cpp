#include "../../mqserver/route.hpp" 
#include <gtest/gtest.h>
#include <assert.h>

using namespace xzqmq;


// ==========================================
// 1. 测试 RoutingKey 的合法性
// ==========================================
TEST(RouteTest, LegalRoutingKey) {
    // 合法用例
    EXPECT_TRUE(Route::isLegalRoutingKey("news.music.pop"));
    EXPECT_TRUE(Route::isLegalRoutingKey("news_music_123"));
    EXPECT_TRUE(Route::isLegalRoutingKey("A.B.C"));

    // 非法用例 (包含非法字符)
    EXPECT_FALSE(Route::isLegalRoutingKey("news#music"));
    EXPECT_FALSE(Route::isLegalRoutingKey("news*music"));
    EXPECT_FALSE(Route::isLegalRoutingKey("news/music"));
    EXPECT_FALSE(Route::isLegalRoutingKey("news music")); // 包含空格
}

// ==========================================
// 2. 测试 BindingKey 的合法性
// ==========================================
TEST(RouteTest, LegalBindingKey) {
    // 合法用例
    EXPECT_TRUE(Route::isLegalBindingKey("news.*.pop"));
    EXPECT_TRUE(Route::isLegalBindingKey("news.#"));
    EXPECT_TRUE(Route::isLegalBindingKey("#.news"));
    EXPECT_TRUE(Route::isLegalBindingKey("#"));
    EXPECT_TRUE(Route::isLegalBindingKey("*"));

    // 非法用例：包含非法字符
    EXPECT_FALSE(Route::isLegalBindingKey("news@music"));
    
    // 非法用例：通配符不是独立单词
    EXPECT_FALSE(Route::isLegalBindingKey("a*b"));
    EXPECT_FALSE(Route::isLegalBindingKey("news.a#"));
    EXPECT_FALSE(Route::isLegalBindingKey("news.#a"));

    // 非法用例：连续通配符 / #前后出现通配符
    EXPECT_FALSE(Route::isLegalBindingKey("news.#.*"));
    EXPECT_FALSE(Route::isLegalBindingKey("news.*.#"));
    EXPECT_FALSE(Route::isLegalBindingKey("news.#.#"));
    // EXPECT_FALSE(Route::isLegalBindingKey("news.*.*")); // 注意：你的代码允许 * 连着 *，如果这符合你的预期，这行可以不测。
}

// ==========================================
// 3. 测试 Direct 和 Fanout 模式
// ==========================================
TEST(RouteTest, DirectAndFanoutExchange) {
    // Direct：必须完全相等
    EXPECT_TRUE(Route::route(ExchangeType::DIRECT, "a.b.c", "a.b.c"));
    EXPECT_FALSE(Route::route(ExchangeType::DIRECT, "a.b.c", "a.b.d"));
    EXPECT_FALSE(Route::route(ExchangeType::DIRECT, "a.b.c", "a.b.c.d"));

    // Fanout：永远为 true
    EXPECT_TRUE(Route::route(ExchangeType::FANOUT, "any.key", "other.key"));
    EXPECT_TRUE(Route::route(ExchangeType::FANOUT, "", ""));
}

// ==========================================
// 4. 测试 Topic 模式 (核心动态规划逻辑)
// ==========================================
TEST(RouteTest, TopicExchange) {
    // '*' 匹配一个单词
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "aaa.bbb.ccc", "aaa.*.ccc"));
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "aaa.bbb", "aaa.*"));
    EXPECT_FALSE(Route::route(ExchangeType::TOPIC, "aaa.bbb.ccc", "aaa.*")); // 长度不匹配
    EXPECT_FALSE(Route::route(ExchangeType::TOPIC, "aaa", "aaa.*"));         // * 必须匹配一个

    // '#' 匹配零个或多个单词
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "aaa.bbb.ccc", "aaa.#"));
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "aaa.bbb.ccc", "#.ccc"));
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "aaa.bbb.ccc", "#"));
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "aaa.bbb.ccc", "aaa.bbb.ccc.#")); // # 匹配零个单词
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "a.c", "a.#.c"));                 // # 匹配零个单词在中间

    // 混合复杂匹配
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "a.b.c.d.e", "a.*.#.e"));
    EXPECT_TRUE(Route::route(ExchangeType::TOPIC, "a.b.c.d.e", "a.b.#.d.e"));
    
    // 失败的 Topic 匹配
    EXPECT_FALSE(Route::route(ExchangeType::TOPIC, "a.b.c", "a.#.d"));
    EXPECT_FALSE(Route::route(ExchangeType::TOPIC, "a.b.c", "*.b"));
}