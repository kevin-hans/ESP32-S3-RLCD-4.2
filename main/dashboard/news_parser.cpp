// 实现新闻 RSS 标题解析。
#include "news_parser.h"

#include "dashboard_text.h"

#include <string.h>

namespace {
const char *find_ci(const char *begin, const char *end, const char *needle)
{
    const size_t n = strlen(needle);
    for (const char *p = begin; p + n <= end; ++p) {
        size_t i = 0;
        while (i < n && (p[i] | 0x20) == (needle[i] | 0x20)) {
            ++i;
        }
        if (i == n) {
            return p;
        }
    }
    return nullptr;
}

bool starts_with(const char *p, const char *end, const char *prefix)
{
    const size_t n = strlen(prefix);
    return static_cast<size_t>(end - p) >= n && strncmp(p, prefix, n) == 0;
}

// 把字库里没有的符号换成能显示的近似符号，全角空格换成普通空格（日语新闻里很常见）。
void normalize_symbols(char *text)
{
    struct Map {
        const char *from;
        const char *to;
    };
    static const Map kMap[] = {
        {"\xE3\x80\x80", " "},  // 全角空格
        {"\xE2\x80\x99", "'"},  // ’
        {"\xE2\x80\x98", "'"},  // ‘
        {"\xE2\x80\x9C", "\""}, // “
        {"\xE2\x80\x9D", "\""}, // ”
        {"\xE2\x80\x95", "-"},  // ―
        {"\xE2\x94\x80", "-"},  // ─
        {"\xE2\x86\x92", ">"},  // →
        {"\xCE\xB2", "B"},       // β
    };
    char *w = text;
    for (const char *r = text; *r;) {
        bool hit = false;
        for (const Map &m : kMap) {
            const size_t n = strlen(m.from);
            if (strncmp(r, m.from, n) == 0) {
                const size_t k = strlen(m.to);
                memcpy(w, m.to, k);
                w += k;
                r += n;
                hit = true;
                break;
            }
        }
        if (!hit) {
            *w++ = *r++;
        }
    }
    *w = '\0';
}

// 解码标题正文：CDATA、实体、去标签、合并空白。
void decode_title(const char *begin, const char *end, char *out, size_t out_len, bool strip_escaped_tags = false)
{
    size_t pos = 0;
    bool last_space = true;
    auto put = [&](const char *s, size_t n) {
        for (size_t i = 0; i < n && pos + 1 < out_len; ++i) {
            const char c = s[i];
            const bool space = c == ' ' || c == '\n' || c == '\r' || c == '\t';
            if (space) {
                if (!last_space) {
                    out[pos++] = ' ';
                }
                last_space = true;
            } else {
                out[pos++] = c;
                last_space = false;
            }
        }
    };
    const char *p = begin;
    while (p < end) {
        if (starts_with(p, end, "<![CDATA[")) {
            p += 9; // CDATA 里常带 HTML 标签和实体：去掉标记后按普通文本继续处理
        } else if (starts_with(p, end, "]]>")) {
            p += 3;
        } else if (*p == '<') {
            const char *gt = static_cast<const char *>(memchr(p, '>', static_cast<size_t>(end - p)));
            p = gt ? gt + 1 : end; // 文本中的 HTML 标签直接丢弃
        } else if (*p == '&') {
            struct Entity {
                const char *name;
                const char *text;
            };
            static const Entity kEntities[] = {{"&amp;", "&"},  {"&lt;", "<"},   {"&gt;", ">"},    {"&quot;", "\""},
                                               {"&apos;", "'"}, {"&#39;", "'"},  {"&nbsp;", " "},  {"&#x27;", "'"}};
            bool matched = false;
            if (strip_escaped_tags && starts_with(p, end, "&lt;")) {
                // 摘要里的 HTML 被转义成 &lt;p&gt;：整段标签丢掉。
                const char *close = find_ci(p, end, "&gt;");
                p = close ? close + 4 : end;
                continue;
            }
            for (const Entity &e : kEntities) {
                if (starts_with(p, end, e.name)) {
                    put(e.text, strlen(e.text));
                    p += strlen(e.name);
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                put(p, 1);
                ++p;
            }
        } else {
            put(p, 1);
            ++p;
        }
    }
    while (pos > 0 && out[pos - 1] == ' ') {
        --pos;
    }
    out[pos] = '\0';
    normalize_symbols(out);
}
} // namespace

int news_parse_rss(const char *xml, size_t length, NewsHeadlines *out, int max_items)
{
    if (!out) {
        return 0;
    }
    *out = NewsHeadlines{};
    if (!xml || length == 0 || max_items <= 0) {
        return 0;
    }
    if (max_items > kNewsMaxHeadlines) {
        max_items = kNewsMaxHeadlines;
    }
    const char *end = xml + length;
    const char *cursor = xml;
    while (out->count < max_items) {
        const char *item = find_ci(cursor, end, "<item");
        const char *entry = find_ci(cursor, end, "<entry");
        const char *start = item;
        if (!start || (entry && entry < start)) {
            start = entry;
        }
        if (!start) {
            break;
        }
        const char *item_end = find_ci(start, end, start == item ? "</item>" : "</entry>");
        const char *limit = item_end ? item_end : end;
        const char *title = find_ci(start, limit, "<title");
        if (!title) {
            cursor = limit == end ? end : limit;
            if (limit == end) {
                break;
            }
            continue;
        }
        const char *open_end = static_cast<const char *>(memchr(title, '>', static_cast<size_t>(limit - title)));
        const char *close = open_end ? find_ci(open_end + 1, limit, "</title>") : nullptr;
        if (open_end && close) {
            const int slot = out->count;
            // 解码缓冲放静态区，避免占用联网任务的栈（只有联网任务一个调用者）。
            static char text[kNewsHeadlineMaxBytes * 4];
            decode_title(open_end + 1, close, text, sizeof(text));
            dashboard_truncate_chars(text, kNewsHeadlineMaxChars);
            if (text[0] != '\0' && dashboard_utf8_char_count(text) > 0) {
                strlcpy(out->items[out->count++], text, sizeof(out->items[0]));
                const char *desc = find_ci(start, limit, "<description");
                const char *desc_open = desc ? static_cast<const char *>(memchr(desc, '>', static_cast<size_t>(limit - desc))) : nullptr;
                const char *desc_close = desc_open ? find_ci(desc_open + 1, limit, "</description>") : nullptr;
                if (desc_open) {
                    // 被 Range 截断的最后一条没有结束标签，取到末尾也可以。
                    static char summary[kNewsSummaryMaxBytes * 3];
                    decode_title(desc_open + 1, desc_close ? desc_close : limit, summary, sizeof(summary), true);
                    char *body = summary;
                    // 去掉“IT之家 12 月 12 日消息，”这类来源日期前缀。
                    char *marker = strstr(summary, "消息");
                    if (marker && marker - summary <= 48) {
                        body = marker + strlen("消息");
                        if (strncmp(body, "，", 3) == 0 || strncmp(body, "：", 3) == 0 || strncmp(body, ",", 1) == 0) {
                            body += (*body == ',') ? 1 : 3;
                        }
                    }
                    dashboard_truncate_chars(body, kNewsSummaryMaxChars);
                    strlcpy(out->summaries[slot], body, sizeof(out->summaries[0]));
                }
            }
        }
        if (!item_end) {
            break; // 被截断的最后一条：已尽力解析
        }
        cursor = item_end + 1;
    }
    return out->count;
}
