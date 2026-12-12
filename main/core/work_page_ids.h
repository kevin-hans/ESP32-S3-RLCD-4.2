// 统一定义跨 UI、输入、网络和存储使用的稳定工作页编号。
#pragma once

inline constexpr int kWorkPageWeatherClock = 0;
inline constexpr int kWorkPageGallery = 1;
inline constexpr int kWorkPageWeatherBoard = 2;
inline constexpr int kWorkPageFlipClock = 3;
inline constexpr int kWorkPageCalendar = 4;
inline constexpr int kWorkPageHistory = 5;
inline constexpr int kWorkPageXiaozhiAI = 6;
// 信息页：内部有待办/倒数日、行情、新闻、留言/提醒 4 屏，按 BOOT 依次翻完才去下一页。
inline constexpr int kWorkPageInfo = 7;
inline constexpr int kWorkPageCount = 8;

// 显示设置中的页面开关与工作页编号保持一一对应。
inline constexpr int kDisplaySettingsPageItemCount = kWorkPageCount;

static_assert(kWorkPageWeatherClock == 0,
              "work page ids must start at weather clock zero");
static_assert(kWorkPageCount == kWorkPageInfo + 1,
              "work page count must match the last work page id");
static_assert(kDisplaySettingsPageItemCount == kWorkPageCount,
              "display page setting count must match work page count");
