// 抓取看板用的行情（Yahoo spark）和新闻标题（RSS 前几条），结果只放内存。
#include "dashboard_feed.h"

#include "app_language.h"
#include "battery_runtime_state.h"
#include "dashboard_state.h"
#include "news_source.h"
#include "market_sync_policy.h"
#include "network_http_client.h"
#include "scoped_heap_buffer.h"
#include "setup_portal_control.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#include <string.h>

namespace {
constexpr const char *kTag = "dash_feed";
constexpr size_t kQuoteBufferSize = 6 * 1024;
constexpr size_t kNewsBufferSize = 24 * 1024;
constexpr time_t kNewsIntervalSec = 30 * 60;
constexpr time_t kNewsRetrySec = 5 * 60;
constexpr time_t kFeedRetryGapSec = 30;

struct FeedState {
    DashFeedSnapshot data;
    bool initialized = false;
    time_t quote_last_attempt = 0;
    uint8_t quote_failures = 0;
    time_t news_last_attempt = 0;
    bool news_failed = false;
    bool force = false;
    time_t defer_until = 0; // 判定到期后至少隔这么久才再次判定，避免联网会话被取消时空转
};

FeedState s_state;
SemaphoreHandle_t s_mutex = nullptr;
portMUX_TYPE s_create_lock = portMUX_INITIALIZER_UNLOCKED;

class Lock {
public:
    Lock()
    {
        if (!s_mutex) {
            // 首次调用可能来自同步任务或 UI 任务，用自旋锁保证只创建一次。
            SemaphoreHandle_t created = xSemaphoreCreateMutex();
            portENTER_CRITICAL(&s_create_lock);
            if (!s_mutex) {
                s_mutex = created;
                created = nullptr;
            }
            portEXIT_CRITICAL(&s_create_lock);
            if (created) {
                vSemaphoreDelete(created);
            }
        }
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        if (!s_state.initialized) {
            s_state.data.config = market_config_dashboard_default();
            s_state.initialized = true;
        }
    }
    ~Lock() { xSemaphoreGive(s_mutex); }
};

time_t newest_market_time(const DashFeedSnapshot &d)
{
    time_t newest = 0;
    for (int i = 0; i < d.config.count; ++i) {
        if (d.quote_valid[i] && d.quotes[i].market_time > newest) {
            newest = static_cast<time_t>(d.quotes[i].market_time);
        }
    }
    return newest;
}

MarketSyncDecision quote_decision(const FeedState &s, time_t now)
{
    MarketSyncInput in;
    in.now = now;
    in.last_attempt = s.quote_last_attempt;
    in.consecutive_failures = s.quote_failures;
    in.newest_market_time = newest_market_time(s.data);
    in.feature_enabled = s.data.config.count > 0;
    in.wifi_configured = true;
    in.offline_mode = false;
    in.low_battery = battery_low_mode_load();
    in.charging = battery_charging_load();
    in.time_valid = now > 1700000000;
    return market_sync_decide(in);
}

bool fetch_quotes(time_t now)
{
    MarketConfig config;
    {
        Lock lock;
        config = s_state.data.config;
    }
    const char *symbols[kMarketMaxSymbols] = {};
    for (int i = 0; i < config.count; ++i) {
        symbols[i] = config.entries[i].symbol;
    }
    char url[kMarketSparkUrlMaxLen];
    if (config.count == 0 || !market_spark_build_url(symbols, config.count, url, sizeof(url))) {
        return false;
    }
    ScopedHeapBuffer<char> response(kQuoteBufferSize, HeapBufferInit::kZeroed, HeapBufferStorage::kPsramPreferred);
    if (!response) {
        return false;
    }
    if (http_get_text(url, response.get(), kQuoteBufferSize) != ESP_OK) {
        return false;
    }
    MarketQuote quotes[kMarketMaxSymbols];
    bool valid[kMarketMaxSymbols] = {};
    const int ok = market_quote_parse_yahoo_spark(response.get(), symbols, config.count, quotes, valid);
    if (ok <= 0) {
        ESP_LOGW(kTag, "quote parse returned %d", ok);
        return false;
    }
    Lock lock;
    // 配置在抓取期间没变才写入（目前配置只在启动时设置，保持检查以防以后可改）。
    if (s_state.data.config.count == config.count) {
        for (int i = 0; i < config.count; ++i) {
            s_state.data.quotes[i] = quotes[i];
            s_state.data.quote_valid[i] = valid[i];
        }
        s_state.data.quotes_ok_at = now;
    }
    return true;
}

NewsSource current_news_source()
{
    return news_source_select(language_get() == Language::kJa, dashboard_news_alt_source());
}

bool fetch_news(time_t now)
{
    const NewsSource source = current_news_source();
    ScopedHeapBuffer<char> response(kNewsBufferSize, HeapBufferInit::kZeroed, HeapBufferStorage::kPsramPreferred);
    if (!response) {
        return false;
    }
    if (http_get_text(news_source_url(source), response.get(), kNewsBufferSize, nullptr, true) != ESP_OK) {
        return false;
    }
    static NewsHeadlines headlines; // 2 KB 多，放静态区不占栈
    const int n = news_parse_rss(response.get(), strlen(response.get()), &headlines, kNewsMaxHeadlines);
    if (n <= 0) {
        ESP_LOGW(kTag, "news parse found no headlines");
        return false;
    }
    if (current_news_source() != source) {
        return false; // 抓取期间用户切了语言或来源：这份结果作废，等下一次重抓
    }
    ESP_LOGI(kTag, "news headlines parsed: %d", n);
    Lock lock;
    s_state.data.news = headlines;
    s_state.data.news_ok_at = now;
    return true;
}
} // namespace

void dashboard_feed_snapshot(DashFeedSnapshot *out)
{
    if (!out) {
        return;
    }
    Lock lock;
    *out = s_state.data;
}

bool dashboard_feed_due(time_t now, bool news_enabled, time_t *next_at)
{
    Lock lock;
    if (next_at) {
        *next_at = 0;
    }
    if (battery_low_mode_load() || now <= 1700000000) {
        return false;
    }
    if (now < s_state.defer_until) {
        if (next_at) {
            *next_at = s_state.defer_until;
        }
        return false;
    }
    bool due = s_state.force;
    time_t next = 0;
    const MarketSyncDecision quotes = quote_decision(s_state, now);
    if (quotes.due) {
        due = true;
    } else if (quotes.next_at > 0) {
        next = quotes.next_at;
    }
    if (news_enabled) {
        const time_t interval = s_state.news_failed ? kNewsRetrySec : kNewsIntervalSec;
        const time_t at = s_state.news_last_attempt + interval;
        if (s_state.news_last_attempt == 0 || now >= at) {
            due = true;
        } else if (next == 0 || at < next) {
            next = at;
        }
    }
    if (due) {
        // 联网会话可能因资源或环境变化被取消；30 秒内不再重复判定到期，防止同步任务空转。
        s_state.defer_until = now + kFeedRetryGapSec;
    }
    if (next_at) {
        *next_at = next;
    }
    return due;
}

bool perform_dashboard_feed_update(time_t now, bool news_enabled)
{
    time_t unused = 0;
    bool quotes_due = false;
    bool news_due = false;
    {
        Lock lock;
        quotes_due = s_state.force || quote_decision(s_state, now).due;
        news_due = news_enabled && (s_state.force || s_state.news_last_attempt == 0 ||
                                    now >= s_state.news_last_attempt + (s_state.news_failed ? kNewsRetrySec : kNewsIntervalSec));
        s_state.force = false;
    }
    (void)unused;
    bool any_ok = false;
    if (quotes_due && !setup_portal_start_requested()) {
        const bool ok = fetch_quotes(now);
        Lock lock;
        s_state.quote_last_attempt = now;
        s_state.quote_failures = ok ? 0 : (s_state.quote_failures < 250 ? s_state.quote_failures + 1 : 250);
        any_ok = any_ok || ok;
    }
    if (news_due && !setup_portal_start_requested()) {
        const bool ok = fetch_news(now);
        Lock lock;
        s_state.news_last_attempt = now;
        s_state.news_failed = !ok;
        any_ok = any_ok || ok;
    }
    return any_ok;
}

void dashboard_feed_news_source_changed()
{
    Lock lock;
    s_state.data.news = NewsHeadlines{};
    s_state.data.news_ok_at = 0;
    s_state.news_last_attempt = 0;
    s_state.news_failed = false;
    s_state.force = true;
}

void dashboard_feed_request_now()
{
    Lock lock;
    s_state.force = true;
}
