#include "tests/includes/test_framework.h"

#include "cloud/bilibili_translation.h"

TEST_CASE(BilibiliTranslationDefaultsToTwoBillionModel)
{
    REQUIRE_EQ(std::string(BilibiliTranslation::kDefaultModel), std::string("Index-Translate-2B"));
    REQUIRE_EQ(std::string(BilibiliTranslation::Models().front().id), std::string("Index-Translate-2B"));
    REQUIRE_EQ(BilibiliTranslation::Config{}.model, std::string("Index-Translate-2B"));
}

TEST_CASE(BilibiliTranslationAcceptsOnlyListedModels)
{
    REQUIRE(BilibiliTranslation::IsSupportedModel("Index-Translate-2B"));
    REQUIRE(BilibiliTranslation::IsSupportedModel("Index-Translate-9B"));
    REQUIRE(BilibiliTranslation::IsSupportedModel("Index-Translate-35B-A3B"));
    REQUIRE(!BilibiliTranslation::IsSupportedModel(""));
    REQUIRE(!BilibiliTranslation::IsSupportedModel("index-translate-2b"));
    REQUIRE_EQ(BilibiliTranslation::NormalizeModel("gpt-4o"), std::string("Index-Translate-2B"));
    REQUIRE_EQ(BilibiliTranslation::NormalizeModel("Index-Translate-9B"), std::string("Index-Translate-9B"));
}

TEST_CASE(BilibiliTranslationRequestsMultipleWordSensesInBothDirections)
{
    const auto to_english = BilibiliTranslation::detail::BuildPrompt("打开", "zh", "en");
    const auto to_chinese = BilibiliTranslation::detail::BuildPrompt("light", "en", "zh");
    REQUIRE(to_english.find("中文文本翻译为英语") != std::string::npos);
    REQUIRE(to_chinese.find("英语文本翻译为中文") != std::string::npos);
    for (const auto &prompt : {to_english, to_chinese})
    {
        REQUIRE(prompt.find("用分号分隔") != std::string::npos);
        REQUIRE(prompt.find("整句只给一条") != std::string::npos);
    }
}

TEST_CASE(BilibiliTranslationRequestDisablesThinking)
{
    const auto body = BilibiliTranslation::detail::BuildRequestBody({"Index-Translate-9B"}, "你好", "zh", "ja");
    REQUIRE_EQ(body.at("model").get<std::string>(), std::string("Index-Translate-9B"));
    REQUIRE(!body.at("stream").get<bool>());
    REQUIRE_EQ(body.at("temperature").get<double>(), 0.0);
    REQUIRE(!body.at("chat_template_kwargs").at("enable_thinking").get<bool>());
    REQUIRE_EQ(body.at("messages").size(), size_t{1});
    REQUIRE_EQ(body.at("messages")[0].at("role").get<std::string>(), std::string("user"));
    REQUIRE(body.at("messages")[0].at("content").get<std::string>().find("翻译为日语") != std::string::npos);

    // 配置里写坏的模型名不会原样发出去。
    const auto fallback = BilibiliTranslation::detail::BuildRequestBody({"bogus"}, "x", "en", "zh");
    REQUIRE_EQ(fallback.at("model").get<std::string>(), std::string("Index-Translate-2B"));
}
