// 决定系统时间与 RTC 芯片时间的偏差是否需要校正，纯逻辑。
#pragma once

#include <stdint.h>

// 偏差至少这么多秒才校正：RTC 只有秒精度，读取时刻的亚秒差最多 1 秒。
inline constexpr int64_t kRtcDriftMinSec = 2;
// 偏差超过这个值不校正：更像是改了时区或 RTC 数据异常，等下一次 NTP 处理。
inline constexpr int64_t kRtcDriftMaxSec = 300;
// 两次校正检查的最小间隔。
inline constexpr int64_t kRtcDriftCheckIntervalSec = 10 * 60;

// 返回 true 表示应把系统时间设为 rtc_epoch（偏差在 [min, max] 之间）。
inline bool rtc_drift_should_correct(int64_t rtc_epoch, int64_t system_epoch)
{
    const int64_t diff = rtc_epoch > system_epoch ? rtc_epoch - system_epoch : system_epoch - rtc_epoch;
    return diff >= kRtcDriftMinSec && diff <= kRtcDriftMaxSec;
}
