// 声明小智 MCP 工具名称以及 initialize/tools-list JSON 构建入口。
#pragma once

#include "cJSON.h"

namespace xiaozhi_mcp_schema {

extern const char kDeviceStatusTool[];
extern const char kSetVolumeTool[];
extern const char kSetAlarmTool[];
extern const char kDisableAlarmTool[];
extern const char kListAlarmsTool[];
extern const char kDeleteAlarmTool[];
extern const char kSetCountdownTool[];
extern const char kCancelCountdownTool[];
extern const char kPomodoroControlTool[];
extern const char kSetWeatherCityTool[];

// 每个字段对应一个已注册 handler 的工具；未注册的工具不会公布。
struct ToolAvailability {
    bool alarm_set;
    bool alarm_disable;
    bool alarm_list;
    bool alarm_delete;
    bool countdown_set;
    bool countdown_cancel;
    bool pomodoro;
    bool weather_city;
    bool dashboard = false; // 追加看板工具（待办/倒数日/便签/喝水/设置）
};

cJSON *create_tools_list_result(const ToolAvailability &tools);
cJSON *create_initialize_result(const char *app_version);

} // namespace xiaozhi_mcp_schema
