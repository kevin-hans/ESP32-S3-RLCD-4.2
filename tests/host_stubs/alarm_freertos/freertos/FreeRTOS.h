// 为主机测试提供最小 FreeRTOS 类型；仅用于闹钟运行态测试，与固件构建无关。
#pragma once

#include <stdint.h>

using TickType_t = uint32_t;
using BaseType_t = int;
inline constexpr TickType_t portMAX_DELAY = 0xFFFFFFFFu;
inline constexpr BaseType_t pdTRUE = 1;
inline constexpr BaseType_t pdFALSE = 0;
