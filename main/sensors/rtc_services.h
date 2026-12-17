// 声明 RTC 时间恢复与系统时间回写的窄服务接口。
#pragma once

void restore_system_time_from_rtc();
void sync_rtc_from_system_time();

// 系统时间在轻睡眠期间会漂移；定期用 RTC 芯片（晶振）校正。内部限频，可频繁调用。
void correct_system_time_from_rtc();
