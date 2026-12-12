// 声明 SDL 信息看板预览：用示例数据把方案 F 画到 400x300 的 canvas 上。
#pragma once

#include "lvgl.h"

void build_dashboard_preview(lv_obj_t *screen, const char *mode);
