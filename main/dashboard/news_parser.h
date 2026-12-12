// 声明新闻 RSS 标题解析：只取前几条 <title>，容忍被 Range 截断的尾部，纯逻辑。
#pragma once

#include <stddef.h>

inline constexpr int kNewsMaxHeadlines = 8;
inline constexpr size_t kNewsHeadlineMaxChars = 40;
inline constexpr size_t kNewsHeadlineMaxBytes = kNewsHeadlineMaxChars * 3;
inline constexpr size_t kNewsSummaryMaxChars = 100;
inline constexpr size_t kNewsSummaryMaxBytes = kNewsSummaryMaxChars * 3;

struct NewsHeadlines {
    int count = 0;
    char items[kNewsMaxHeadlines][kNewsHeadlineMaxBytes + 1] = {};
    // 摘要：取自 <description>，已去标签、去掉“IT之家 X 月 X 日消息，”之类的开头；可能为空。
    char summaries[kNewsMaxHeadlines][kNewsSummaryMaxBytes + 1] = {};
};

// 解析 RSS/Atom 文本里 <item>（或 <entry>）下的 <title>，跳过频道自己的标题。
// 处理 CDATA 和常见 HTML 实体，去标签，超长按字符截断。返回解析到的条数。
int news_parse_rss(const char *xml, size_t length, NewsHeadlines *out, int max_items);
