// 声明天气时钟页的信息看板：创建全屏 canvas、隐藏旧版面对象，并按当前数据刷新。
#pragma once

#include "lvgl.h"

#include <time.h>

#include "ui_info_view.h"

// 看板接管了预警显示：旧的页眉预警胶囊不再显示。
inline constexpr bool kDashboardShowsAlerts = true;

// 在页面根上创建看板 canvas（置于最底层），并隐藏被取代的旧对象。
void build_dashboard_canvas(lv_obj_t *screen);
// 每秒调用；内容有变化才重绘，返回是否重绘。
bool update_dashboard(const struct tm &local, bool low_battery_mode, bool setup_portal_active);
// 看板是否已创建（创建后旧版时钟面板被取代）。
bool dashboard_active();
// 配网期间隐藏看板，让配网提示面板露出来。
void dashboard_set_visible(bool visible);
// 下次 update_dashboard 必定重绘（语言切换、重新进入页面时用）。
void invalidate_dashboard();
// 信息页：按屏号（0 待办/倒数日 1 行情 2 新闻 3 留言/提醒）填充视图数据。
struct InfoView;
void dashboard_info_fill(int screen, const struct tm &local, InfoView *out);
// 页面对象被清空（lv_obj_clean）后调用：丢掉失效的画布指针，下次建页会重新创建并隐藏旧控件。
void dashboard_clear_refs();
