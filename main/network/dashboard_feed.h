// 声明看板的行情与新闻数据源：RAM 缓存、到期判断和一次联网抓取。
#pragma once

#include "market_config.h"
#include "market_quote_parser.h"
#include "news_parser.h"

#include <time.h>

struct DashFeedSnapshot {
    MarketConfig config;
    MarketQuote quotes[kMarketMaxSymbols];
    bool quote_valid[kMarketMaxSymbols] = {};
    time_t quotes_ok_at = 0;  // 上次成功抓到行情的时间，0 表示还没有
    NewsHeadlines news;
    time_t news_ok_at = 0;
};

void dashboard_feed_snapshot(DashFeedSnapshot *out);

// 现在是否该联网抓取行情/新闻；next_at 给出下一次到期时间（0 表示不会自动到期）。
bool dashboard_feed_due(time_t now, bool news_enabled, time_t *next_at);

// 在已连网的同步窗口里执行一次抓取（到期的项才会请求）。返回是否至少有一项成功。
bool perform_dashboard_feed_update(time_t now, bool news_enabled);

// 手动触发时让下一次判断立刻到期（例如用户刚打开新闻）。
void dashboard_feed_request_now();

// 新闻源变了（切语言或切来源）：清掉旧新闻并立刻重抓，避免两种语言混着显示。
void dashboard_feed_news_source_changed();
