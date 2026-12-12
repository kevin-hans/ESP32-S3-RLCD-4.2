// 声明小智设备端 MCP 工具、消息分发和未来提醒功能注册接口。
#pragma once

#include <stddef.h>
#include <stdint.h>

enum XiaozhiMcpMessageResult {
    kXiaozhiMcpNotHandled = 0,
    kXiaozhiMcpHandledWithoutResponse,
    kXiaozhiMcpHandledWithResponse,
};

struct XiaozhiMcpAlarmRequest {
    int hour;
    int minute;
    uint8_t repeat_mask; // 星期掩码，bit0=周日；0 表示单次
    char label[64];
};

// 删除闹钟/取消倒计时：id 与 all 二选一。
struct XiaozhiMcpTargetRequest {
    bool all;
    uint8_t id;
};

struct XiaozhiMcpCountdownRequest {
    uint32_t duration_seconds;
    char label[64];
};

struct XiaozhiMcpWeatherCityRequest {
    char city[64];
};

enum XiaozhiMcpPomodoroAction {
    kXiaozhiMcpPomodoroStart = 0,
    kXiaozhiMcpPomodoroCancel,
    kXiaozhiMcpPomodoroStatus,
};

struct XiaozhiMcpPomodoroRequest {
    XiaozhiMcpPomodoroAction action;
    bool has_duration_seconds;
    uint32_t duration_seconds;
};

using XiaozhiMcpAlarmHandler = bool (*)(const XiaozhiMcpAlarmRequest &request,
                                        char *result,
                                        size_t result_len);
using XiaozhiMcpAlarmDisableHandler = bool (*)(char *result, size_t result_len);
using XiaozhiMcpAlarmListHandler = bool (*)(char *result, size_t result_len);
using XiaozhiMcpTargetHandler = bool (*)(const XiaozhiMcpTargetRequest &request,
                                         char *result,
                                         size_t result_len);
using XiaozhiMcpCountdownHandler = bool (*)(const XiaozhiMcpCountdownRequest &request,
                                            char *result,
                                            size_t result_len);
using XiaozhiMcpWeatherCityHandler = bool (*)(const XiaozhiMcpWeatherCityRequest &request,
                                              char *result,
                                              size_t result_len);
using XiaozhiMcpPomodoroHandler = bool (*)(const XiaozhiMcpPomodoroRequest &request,
                                           char *result,
                                           size_t result_len);

XiaozhiMcpMessageResult xiaozhi_mcp_handle_message(const char *message,
                                                   size_t message_len,
                                                   const char *session_id,
                                                   char *response,
                                                   size_t response_len,
                                                   bool allow_alarm_disable = true);
bool xiaozhi_mcp_message_calls_weather_city(const char *message, size_t message_len);
bool xiaozhi_mcp_volume_save_pending();
bool xiaozhi_mcp_flush_pending_settings();

// 未注册 handler 的工具不会向服务端公布。
void xiaozhi_mcp_register_alarm_handler(XiaozhiMcpAlarmHandler handler);
void xiaozhi_mcp_register_alarm_disable_handler(XiaozhiMcpAlarmDisableHandler handler);
void xiaozhi_mcp_register_alarm_list_handler(XiaozhiMcpAlarmListHandler handler);
void xiaozhi_mcp_register_alarm_delete_handler(XiaozhiMcpTargetHandler handler);
void xiaozhi_mcp_register_countdown_cancel_handler(XiaozhiMcpTargetHandler handler);
void xiaozhi_mcp_register_countdown_handler(XiaozhiMcpCountdownHandler handler);
void xiaozhi_mcp_register_pomodoro_handler(XiaozhiMcpPomodoroHandler handler);
void xiaozhi_mcp_register_weather_city_handler(XiaozhiMcpWeatherCityHandler handler);
// 发布看板工具（待办/倒数日/便签/喝水/设置）。它们的业务全在 dashboard_state，无需 handler。
void xiaozhi_mcp_enable_dashboard_tools(bool enabled);
