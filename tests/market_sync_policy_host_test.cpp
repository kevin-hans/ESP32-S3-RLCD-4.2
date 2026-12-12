// 验证行情同步的到期判断、失败退避、省电间隔和休市放慢规则。
#include "market_sync_policy.h"

#include <assert.h>

namespace {
constexpr time_t kNow = 1800000000;

MarketSyncInput ready_input()
{
    MarketSyncInput in;
    in.now = kNow;
    in.feature_enabled = true;
    in.wifi_configured = true;
    in.time_valid = true;
    return in;
}

void test_disabled_conditions_never_sync()
{
    for (int mask = 1; mask < 32; ++mask) {
        MarketSyncInput in = ready_input();
        in.last_attempt = 0;
        if (mask & 1) in.feature_enabled = false;
        if (mask & 2) in.wifi_configured = false;
        if (mask & 4) in.offline_mode = true;
        if (mask & 8) in.low_battery = true;
        if (mask & 16) in.time_valid = false;
        const MarketSyncDecision d = market_sync_decide(in);
        assert(!d.due && d.next_at == 0);
    }
}

void test_first_attempt_and_clock_rollback_are_due_now()
{
    MarketSyncInput in = ready_input();
    MarketSyncDecision d = market_sync_decide(in);
    assert(d.due && d.next_at == kNow);
    in.last_attempt = kNow + 500;  // 系统时间被校准回拨
    d = market_sync_decide(in);
    assert(d.due && d.next_at == kNow);
}

void test_success_intervals()
{
    MarketSyncInput in = ready_input();
    in.last_attempt = kNow - 100;
    in.newest_market_time = kNow - 60;
    MarketSyncDecision d = market_sync_decide(in);
    assert(!d.due && d.next_at == in.last_attempt + kMarketIntervalBatterySec);
    in.now = d.next_at - 1;
    assert(!market_sync_decide(in).due);
    in.now = d.next_at;
    assert(market_sync_decide(in).due);

    in = ready_input();
    in.charging = true;
    in.last_attempt = kNow - 100;
    in.newest_market_time = kNow - 60;
    d = market_sync_decide(in);
    assert(!d.due && d.next_at == in.last_attempt + kMarketIntervalChargingSec);
    in.now = d.next_at;
    assert(market_sync_decide(in).due);
}

void test_idle_market_slows_down()
{
    MarketSyncInput in = ready_input();
    in.last_attempt = kNow - 100;
    in.newest_market_time = kNow - kMarketIdleAfterSec;  // 刚好到休市阈值
    MarketSyncDecision d = market_sync_decide(in);
    assert(d.next_at == in.last_attempt + kMarketIdleIntervalBatterySec);
    in.charging = true;
    d = market_sync_decide(in);
    assert(d.next_at == in.last_attempt + kMarketIdleIntervalChargingSec);
    in.newest_market_time = kNow - kMarketIdleAfterSec + 1;  // 差 1 秒，仍算开市
    d = market_sync_decide(in);
    assert(d.next_at == in.last_attempt + kMarketIntervalChargingSec);
    in.newest_market_time = 0;  // 没有任何数据：按开市处理，不能误判休市
    d = market_sync_decide(in);
    assert(d.next_at == in.last_attempt + kMarketIntervalChargingSec);
    in.newest_market_time = kNow + 10;  // 行情时间在未来：按开市处理
    d = market_sync_decide(in);
    assert(d.next_at == in.last_attempt + kMarketIntervalChargingSec);
}

void test_failure_backoff_sequence()
{
    const time_t expected[] = {60, 120, 300, 900, 1800, 1800, 1800};
    for (int i = 0; i < 7; ++i) {
        const uint8_t failures = static_cast<uint8_t>(i + 1);
        assert(market_backoff_delay_sec(failures) == expected[i]);
        MarketSyncInput in = ready_input();
        in.last_attempt = kNow - 10;
        in.consecutive_failures = failures;
        in.charging = true;
        const MarketSyncDecision d = market_sync_decide(in);
        assert(d.next_at == in.last_attempt + expected[i]);
        assert(d.due == (expected[i] <= 10));
    }
    assert(market_backoff_delay_sec(0) == 0);
    assert(market_backoff_delay_sec(255) == 1800);
    // 失败退避优先于休市间隔，且从不超过电池常规间隔。
    MarketSyncInput in = ready_input();
    in.last_attempt = kNow - 10;
    in.consecutive_failures = 1;
    in.newest_market_time = kNow - 10 * kMarketIdleAfterSec;
    assert(market_sync_decide(in).next_at == in.last_attempt + 60);
}

void test_stale_detection()
{
    assert(market_quotes_stale(kNow, 0));
    assert(market_quotes_stale(kNow, -5));
    assert(market_quotes_stale(kNow - 1, kNow));  // 时钟回拨
    assert(!market_quotes_stale(kNow, kNow));
    assert(!market_quotes_stale(kNow + kMarketStaleAfterSec - 1, kNow));
    assert(market_quotes_stale(kNow + kMarketStaleAfterSec, kNow));
}

void test_interval_helpers()
{
    assert(market_success_interval_sec(true, false) == kMarketIntervalChargingSec);
    assert(market_success_interval_sec(false, false) == kMarketIntervalBatterySec);
    assert(market_success_interval_sec(true, true) == kMarketIdleIntervalChargingSec);
    assert(market_success_interval_sec(false, true) == kMarketIdleIntervalBatterySec);
}
} // namespace

int main()
{
    test_disabled_conditions_never_sync();
    test_first_attempt_and_clock_rollback_are_due_now();
    test_success_intervals();
    test_idle_market_slows_down();
    test_failure_backoff_sequence();
    test_stale_detection();
    test_interval_helpers();
    return 0;
}
