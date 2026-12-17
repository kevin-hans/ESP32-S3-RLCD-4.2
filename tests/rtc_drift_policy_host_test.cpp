// 验证 RTC 漂移校正的阈值：小偏差忽略，合理偏差校正，过大偏差（如改时区）不动。
#include "rtc_drift_policy.h"

#include <assert.h>

int main()
{
    const int64_t t = 1800000000;
    assert(!rtc_drift_should_correct(t, t));
    assert(!rtc_drift_should_correct(t, t + 1));     // 亚秒/1 秒抖动
    assert(!rtc_drift_should_correct(t + 1, t));
    assert(rtc_drift_should_correct(t + 2, t));      // 系统时间慢了
    assert(rtc_drift_should_correct(t, t + 90));     // 系统时间快了
    assert(rtc_drift_should_correct(t + 300, t));
    assert(!rtc_drift_should_correct(t + 301, t));
    assert(!rtc_drift_should_correct(t + 3600, t));  // 改时区
    assert(!rtc_drift_should_correct(t - 32400, t));
    return 0;
}
