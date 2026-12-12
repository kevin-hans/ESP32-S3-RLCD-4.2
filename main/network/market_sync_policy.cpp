// 实现行情同步的到期判断、失败退避和省电间隔。
#include "market_sync_policy.h"

namespace {
constexpr time_t kBackoffSec[kMarketBackoffStepCount] = {60, 120, 300, 900, 1800};
static_assert(kBackoffSec[0] > 0, "first market retry delay must be positive");
static_assert(kBackoffSec[kMarketBackoffStepCount - 1] <= kMarketIntervalBatterySec,
              "failure backoff must never exceed the normal battery interval");
static_assert(kMarketIntervalChargingSec < kMarketIntervalBatterySec,
              "charging must refresh at least as often as battery");
static_assert(kMarketIdleIntervalChargingSec >= kMarketIntervalChargingSec &&
                  kMarketIdleIntervalBatterySec >= kMarketIntervalBatterySec,
              "idle market intervals must not be shorter than active ones");
} // namespace

time_t market_backoff_delay_sec(uint8_t consecutive_failures)
{
    if (consecutive_failures == 0) {
        return 0;
    }
    const int index = consecutive_failures > kMarketBackoffStepCount
                          ? kMarketBackoffStepCount - 1
                          : consecutive_failures - 1;
    return kBackoffSec[index];
}

time_t market_success_interval_sec(bool charging, bool market_idle)
{
    if (market_idle) {
        return charging ? kMarketIdleIntervalChargingSec : kMarketIdleIntervalBatterySec;
    }
    return charging ? kMarketIntervalChargingSec : kMarketIntervalBatterySec;
}

bool market_quotes_stale(time_t now, time_t last_success)
{
    if (last_success <= 0 || now < last_success) {
        return true;
    }
    return now - last_success >= kMarketStaleAfterSec;
}

MarketSyncDecision market_sync_decide(const MarketSyncInput &input)
{
    MarketSyncDecision decision;
    if (!input.feature_enabled || !input.wifi_configured || input.offline_mode ||
        input.low_battery || !input.time_valid) {
        return decision;
    }
    // 从未尝试过，或系统时间回拨到了上次尝试之前：立即同步一次。
    if (input.last_attempt <= 0 || input.last_attempt > input.now) {
        decision.due = true;
        decision.next_at = input.now;
        return decision;
    }
    time_t delay = 0;
    if (input.consecutive_failures > 0) {
        delay = market_backoff_delay_sec(input.consecutive_failures);
    } else {
        const bool idle = input.newest_market_time > 0 &&
                          input.now > input.newest_market_time &&
                          input.now - input.newest_market_time >= kMarketIdleAfterSec;
        delay = market_success_interval_sec(input.charging, idle);
    }
    decision.next_at = input.last_attempt + delay;
    decision.due = input.now >= decision.next_at;
    return decision;
}
