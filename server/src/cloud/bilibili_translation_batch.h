#pragma once

#include "bilibili_translation.h"
#include <functional>

namespace BilibiliTranslation
{
// Publish each completed candidate before requesting the next one. Cancellation stops
// both the active HTTP request and the remaining batch, without reporting a failure.
std::vector<std::string> TextTranslateBatch(const Config &config, const std::vector<std::string> &texts,
                                            const std::string &source, const std::string &target,
                                            std::string *failure_detail, const std::function<bool()> &cancelled,
                                            const std::function<void(size_t, const std::string &)> &on_translated = {});
} // namespace BilibiliTranslation
