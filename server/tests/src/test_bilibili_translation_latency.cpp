#include "tests/includes/test_framework.h"

#include "ai/chat_completions.h"
#include "cloud/bilibili_translation_batch.h"
#include <chrono>
#include <thread>

namespace
{
std::function<ChatCompletions::Result(long, const std::function<bool()> &)> fetch;
}

// Exercise the real batch loop with a deterministic transport, without network access.
ChatCompletions::Result ChatCompletions::FetchContent(const std::string &, const std::string &, const std::string &,
                                                      long timeout_ms, const std::function<bool()> &cancelled)
{
    return fetch(timeout_ms, cancelled);
}

std::string ChatCompletions::DescribeFailure(Failure, const std::string &)
{
    return "request failed";
}

TEST_CASE(BilibiliTranslationPublishesBeforeRequestingNextCandidate)
{
    size_t calls = 0;
    size_t published = 0;
    fetch = [&](long, const std::function<bool()> &) {
        REQUIRE_EQ(published, calls);
        ++calls;
        return ChatCompletions::Result{std::string(" translation "), ChatCompletions::Failure::None, {}};
    };
    const auto result = BilibiliTranslation::TextTranslateBatch({}, {"first", "second", "third"}, "zh", "en", nullptr,
                                                                {}, [&](size_t index, const std::string &text) {
                                                                    REQUIRE_EQ(index, published);
                                                                    REQUIRE_EQ(text, std::string("translation"));
                                                                    ++published;
                                                                });
    REQUIRE_EQ(result.size(), size_t{3});
    REQUIRE_EQ(published, size_t{3});
}

TEST_CASE(BilibiliTranslationStopsWhenCandidateGenerationChanges)
{
    size_t calls = 0;
    bool stale = false;
    fetch = [&](long, const std::function<bool()> &) {
        ++calls;
        return ChatCompletions::Result{std::string("first"), ChatCompletions::Failure::None, {}};
    };
    const auto result = BilibiliTranslation::TextTranslateBatch(
        {}, {"first", "second", "third"}, "zh", "en", nullptr, [&] { return stale; },
        [&](size_t, const std::string &) { stale = true; });
    REQUIRE_EQ(calls, size_t{1});
    REQUIRE_EQ(result.size(), size_t{1});
}

TEST_CASE(BilibiliTranslationCancelsActiveTransportWithoutReportingFailure)
{
    size_t calls = 0;
    bool stale = false;
    fetch = [&](long, const std::function<bool()> &cancelled) {
        ++calls;
        stale = true;
        REQUIRE(cancelled && cancelled());
        return ChatCompletions::Result{{}, ChatCompletions::Failure::Cancelled, {}};
    };
    std::string failure;
    const auto result =
        BilibiliTranslation::TextTranslateBatch({}, {"first", "second"}, "zh", "en", &failure, [&] { return stale; });
    REQUIRE_EQ(calls, size_t{1});
    REQUIRE(result.empty());
    REQUIRE(failure.empty());
}

TEST_CASE(BilibiliTranslationClampsTimeoutToRemainingBatchBudget)
{
    size_t calls = 0;
    fetch = [&](long timeout_ms, const std::function<bool()> &) {
        if (++calls == 1)
            std::this_thread::sleep_for(std::chrono::milliseconds(1200));
        else
            REQUIRE(timeout_ms < 4900);
        return ChatCompletions::Result{std::string("translated"), ChatCompletions::Failure::None, {}};
    };
    BilibiliTranslation::TextTranslateBatch({}, {"first", "second"}, "zh", "en");
    REQUIRE_EQ(calls, size_t{2});
}

TEST_CASE(BilibiliTranslationRetainsFailedSlotsAndSkipsEmptyProgress)
{
    size_t calls = 0;
    size_t published = 0;
    fetch = [&](long, const std::function<bool()> &) {
        if (++calls == 1)
            return ChatCompletions::Result{{}, ChatCompletions::Failure::Timeout, {}};
        return ChatCompletions::Result{std::string("second"), ChatCompletions::Failure::None, {}};
    };
    std::string failure;
    const auto result = BilibiliTranslation::TextTranslateBatch({}, {"first", "second"}, "zh", "en", &failure, {},
                                                                [&](size_t index, const std::string &text) {
                                                                    REQUIRE_EQ(index, size_t{1});
                                                                    REQUIRE_EQ(text, std::string("second"));
                                                                    ++published;
                                                                });
    REQUIRE_EQ(result.size(), size_t{2});
    REQUIRE(result[0].empty());
    REQUIRE_EQ(result[1], std::string("second"));
    REQUIRE(!failure.empty());
    REQUIRE_EQ(published, size_t{1});
}
