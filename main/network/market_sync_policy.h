// 声明行情同步的到期判断、失败退避和省电间隔，纯逻辑不访问网络或任务状态。
#pragma once

#include <stdint.h>
#include <time.h>

// 成功后的常规间隔：充电时 10 分钟，电池供电 30 分钟。
inline constexpr time_t kMarketIntervalChargingSec = 10 * 60;
inline constexpr time_t kMarketIntervalBatterySec = 30 * 60;
// 所有指数的最新行情时间都超过此时长没变化，视为休市，放慢到休市间隔。
inline constexpr time_t kMarketIdleAfterSec = 2 * 60 * 60;
inline constexpr time_t kMarketIdleIntervalChargingSec = 60 * 60;
inline constexpr time_t kMarketIdleIntervalBatterySec = 2 * 60 * 60;
// 失败退避：1、2、5、15、30 分钟，之后保持 30 分钟。
inline constexpr int kMarketBackoffStepCount = 5;
// 行情超过此时长没有更新成功，界面应标记"过期"（两倍电池供电间隔）。
inline constexpr time_t kMarketStaleAfterSec = 2 * kMarketIntervalBatterySec;

struct MarketSyncInput {
    time_t now = 0;
    time_t last_attempt = 0;          // 上一次尝试（成功或失败）的时间，0 表示从未尝试
    uint8_t consecutive_failures = 0; // 连续失败次数，成功后清零
    time_t newest_market_time = 0;    // 已缓存报价里最新的行情时间，0 表示没有数据
    bool feature_enabled = false;     // 已配置指数且行情功能开启
    bool wifi_configured = false;
    bool offline_mode = false;
    bool low_battery = false;
    bool charging = false;            // 外部供电
    bool time_valid = false;          // 系统时间已校准
};

struct MarketSyncDecision {
    bool due = false;
    time_t next_at = 0; // due 为 false 且为 0 时表示当前条件下不会自动同步
};

time_t market_backoff_delay_sec(uint8_t consecutive_failures);
time_t market_success_interval_sec(bool charging, bool market_idle);
bool market_quotes_stale(time_t now, time_t last_success);
MarketSyncDecision market_sync_decide(const MarketSyncInput &input);
