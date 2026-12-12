// 声明信息看板渲染：把 DashView 画到 400x300 的 LVGL canvas 上。
#pragma once

#include "ui_dashboard_view.h"
#include "ui_info_view.h"

#include "lvgl.h"

inline constexpr int kDashCanvasWidth = 400;
inline constexpr int kDashCanvasHeight = 300;

void dashboard_render(lv_obj_t *canvas, const DashView &view);

// 信息页画布（364x228，页面上放在 (18,63)）。
inline constexpr int kInfoCanvasWidth = 364;
inline constexpr int kInfoCanvasHeight = 228;
void info_render(lv_obj_t *canvas, const InfoView &view);
