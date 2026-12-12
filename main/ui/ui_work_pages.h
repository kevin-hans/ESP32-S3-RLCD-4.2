// 声明低刷新工作页的构建和按需刷新入口。
#pragma once

#include <time.h>

bool update_history_page(const struct tm &local);
void build_history_page();
bool update_gallery_page(const struct tm &local);
void build_gallery_page();
bool update_calendar_page(const struct tm &local);
void build_calendar_page();
bool update_weather_board_page(const struct tm &local);
void build_weather_board_page();
// 信息页（4 屏）。
bool update_info_page(const struct tm &local);
void build_info_page();
void clear_info_page_object_refs();
void invalidate_info_page();
int info_page_screen();
void info_page_reset_screen();
// 翻到下一屏；已经是最后一屏时回到第 0 屏并返回 false（调用方应切到下一个页面）。
bool info_page_advance_screen();
