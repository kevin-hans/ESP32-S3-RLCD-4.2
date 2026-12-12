// 实现小智 WebSocket 上的轻量 MCP JSON-RPC 工具服务。
#include "xiaozhi_mcp.h"
#include "xiaozhi_mcp_arguments.h"
#include "xiaozhi_mcp_dashboard.h"
#include "xiaozhi_mcp_json.h"
#include "xiaozhi_mcp_request_parser.h"
#include "xiaozhi_mcp_schema.h"
#include "xiaozhi_json_owner.h"
#include "chime_runtime_state.h"

#ifdef XIAOZHI_MCP_HOST_TEST
#include "xiaozhi_mcp_host_port.h"
#else
#include "app_metadata.h"
#include "audio_services.h"
#include "battery_runtime_state.h"
#include "local_sensor_state.h"
#include "device_settings_persistence.h"
#endif

#include <atomic>
#include <stdint.h>
#include <memory>
#include <new>
#include <cstdio>
#include <string.h>

namespace {
constexpr const char *kMcpType = "mcp";
constexpr const char *kMcpJsonRpcVersion = "2.0";
constexpr const char *kMcpInitializeMethod = "initialize";
constexpr const char *kMcpToolsListMethod = "tools/list";
constexpr const char *kMcpToolsCallMethod = "tools/call";
constexpr const char *kMcpNotificationPrefix = "notifications";
constexpr const char *kJsonFieldType = "type";
constexpr const char *kJsonFieldPayload = "payload";
constexpr int kJsonRpcInvalidRequest = -32600;
constexpr int kJsonRpcMethodNotFound = -32601;
constexpr int kJsonRpcInvalidParams = -32602;
constexpr int kJsonRpcInternalError = -32603;
constexpr size_t kToolResultTextLen = 256;
// 列表工具返回纯文本，最坏 16 个闹钟 + 4 个倒计时约 2KB；整包回复写入 4KB 接收缓冲，需留出余量。
constexpr size_t kListResultTextLen = 2304;

using xiaozhi_mcp_schema::kDeviceStatusTool;
using xiaozhi_mcp_schema::kCancelCountdownTool;
using xiaozhi_mcp_schema::kDeleteAlarmTool;
using xiaozhi_mcp_schema::kDisableAlarmTool;
using xiaozhi_mcp_schema::kListAlarmsTool;
using xiaozhi_mcp_schema::kPomodoroControlTool;
using xiaozhi_mcp_schema::kSetAlarmTool;
using xiaozhi_mcp_schema::kSetCountdownTool;
using xiaozhi_mcp_schema::kSetVolumeTool;
using xiaozhi_mcp_schema::kSetWeatherCityTool;
using xiaozhi_mcp_json::add_owned_item_to_array;
using xiaozhi_mcp_json::add_owned_item_to_object;
using xiaozhi_mcp_json::add_string;

std::atomic<bool> s_volume_save_pending{false};
XiaozhiMcpAlarmHandler s_alarm_handler = nullptr;
XiaozhiMcpAlarmDisableHandler s_alarm_disable_handler = nullptr;
XiaozhiMcpAlarmListHandler s_alarm_list_handler = nullptr;
XiaozhiMcpTargetHandler s_alarm_delete_handler = nullptr;
XiaozhiMcpTargetHandler s_countdown_cancel_handler = nullptr;
XiaozhiMcpCountdownHandler s_countdown_handler = nullptr;
XiaozhiMcpPomodoroHandler s_pomodoro_handler = nullptr;
XiaozhiMcpWeatherCityHandler s_weather_city_handler = nullptr;
bool s_dashboard_tools_enabled = false;

// 整包回复要放进 4KB 缓冲（含 session_id 等外壳约 150 字节）。工具列表放不下时按 MCP 的
// cursor/nextCursor 分页：cursor 是下一页第一个工具的序号。
constexpr size_t kToolsListPageBudget = 3500;

int tools_list_cursor(const cJSON *params)
{
    const cJSON *cursor = cJSON_IsObject(params) ? cJSON_GetObjectItemCaseSensitive(params, "cursor") : nullptr;
    if (!cJSON_IsString(cursor) || !cursor->valuestring) {
        return 0;
    }
    int value = 0;
    for (const char *p = cursor->valuestring; *p >= '0' && *p <= '9' && value < 1000; ++p) {
        value = value * 10 + (*p - '0');
    }
    return value;
}

size_t printed_size(const cJSON *item)
{
    char *text = cJSON_PrintUnformatted(item);
    if (!text) {
        return SIZE_MAX;
    }
    const size_t size = strlen(text);
    cJSON_free(text);
    return size;
}

void paginate_tools_list(cJSON *result, const cJSON *params)
{
    cJSON *tools = result ? cJSON_GetObjectItemCaseSensitive(result, "tools") : nullptr;
    if (!cJSON_IsArray(tools)) {
        return;
    }
    const int total = cJSON_GetArraySize(tools);
    int start = tools_list_cursor(params);
    if (start > total) {
        start = total;
    }
    for (int i = 0; i < start; ++i) {
        cJSON_DeleteItemFromArray(tools, 0);
    }
    int kept = total - start;
    // 总长度已经放得下就整包返回（和分页前的行为一致）。
    while (kept > 1 && printed_size(result) > kToolsListPageBudget) {
        cJSON_DeleteItemFromArray(tools, kept - 1);
        --kept;
    }
    if (start + kept < total) {
        char next[12];
        snprintf(next, sizeof(next), "%d", start + kept);
        (void)add_string(result, "nextCursor", next);
    }
}

cJSON *create_tool_content(const char *text, bool is_error)
{
    cJSON *result = cJSON_CreateObject();
    cJSON *content = cJSON_CreateArray();
    cJSON *item = cJSON_CreateObject();
    if (!result || !content || !item ||
        !add_string(item, "type", "text") ||
        !add_string(item, "text", text ? text : "")) {
        cJSON_Delete(result);
        cJSON_Delete(content);
        cJSON_Delete(item);
        return nullptr;
    }
    if (!add_owned_item_to_array(content, item)) {
        cJSON_Delete(result);
        cJSON_Delete(content);
        return nullptr;
    }
    if (!add_owned_item_to_object(result, "content", content) ||
        !cJSON_AddBoolToObject(result, "isError", is_error)) {
        cJSON_Delete(result);
        return nullptr;
    }
    return result;
}

cJSON *create_device_status_result()
{
    float temperature = 0.0f;
    float humidity = 0.0f;
    bool sensor_available = get_local_sensor_snapshot(&temperature, &humidity, nullptr, nullptr);
    XiaozhiJsonOwner status{cJSON_CreateObject()};
    if (!status) {
        return nullptr;
    }
    cJSON_AddBoolToObject(status.get(), "sensor_available", sensor_available);
    if (sensor_available) {
        cJSON_AddNumberToObject(status.get(), "temperature_c", temperature);
        cJSON_AddNumberToObject(status.get(), "humidity_percent", humidity);
    } else {
        cJSON_AddNullToObject(status.get(), "temperature_c");
        cJSON_AddNullToObject(status.get(), "humidity_percent");
    }
    BatteryRuntimeSnapshot battery;
    battery_runtime_snapshot_load(&battery);
    bool battery_available = battery.percent >= 0 && battery.percent <= 100;
    cJSON_AddBoolToObject(status.get(), "battery_available", battery_available);
    if (battery_available) {
        cJSON_AddNumberToObject(status.get(), "battery_percent", battery.percent);
    } else {
        cJSON_AddNullToObject(status.get(), "battery_percent");
    }
    cJSON_AddNumberToObject(status.get(),
                            "volume_percent",
                            chime_runtime_volume_percent());
    char status_text[kToolResultTextLen] = {};
    if (!cJSON_PrintPreallocated(status.get(),
                                 status_text,
                                 static_cast<int>(sizeof(status_text)),
                                 false)) {
        return nullptr;
    }
    return create_tool_content(status_text, false);
}

cJSON *call_set_volume(const cJSON *arguments)
{
    int volume = 0;
    if (!xiaozhi_mcp_arguments::parse_volume(arguments, &volume)) {
        return nullptr;
    }
    if (chime_runtime_volume_percent() != volume) {
        chime_runtime_volume_percent_store(volume);
        s_volume_save_pending.store(true);
        apply_xiaozhi_speaker_volume(volume);
    }
    char result[kToolResultTextLen] = {};
    snprintf(result,
             sizeof(result),
             "{\"volume_percent\":%d}",
             chime_runtime_volume_percent());
    return create_tool_content(result, false);
}

cJSON *call_alarm(const cJSON *arguments)
{
    if (!s_alarm_handler) {
        return nullptr;
    }
    XiaozhiMcpAlarmRequest request = {};
    if (!xiaozhi_mcp_arguments::parse_alarm(arguments, &request)) {
        return nullptr;
    }
    char result[kToolResultTextLen] = {};
    return s_alarm_handler(request, result, sizeof(result))
               ? create_tool_content(result, false)
               : create_tool_content(result[0] ? result : "alarm rejected", true);
}

cJSON *call_disable_alarm()
{
    if (!s_alarm_disable_handler) {
        return nullptr;
    }
    char result[kToolResultTextLen] = {};
    return s_alarm_disable_handler(result, sizeof(result))
               ? create_tool_content(result, false)
               : create_tool_content(result[0] ? result : "alarm disable rejected", true);
}

cJSON *call_list_alarms()
{
    if (!s_alarm_list_handler) {
        return nullptr;
    }
    std::unique_ptr<char[]> result(new (std::nothrow) char[kListResultTextLen]());
    if (!result) {
        return nullptr;
    }
    return s_alarm_list_handler(result.get(), kListResultTextLen)
               ? create_tool_content(result.get(), false)
               : create_tool_content(result[0] ? result.get() : "alarm list unavailable", true);
}

cJSON *call_target(XiaozhiMcpTargetHandler handler,
                   const cJSON *arguments,
                   const char *rejected_text)
{
    if (!handler) {
        return nullptr;
    }
    XiaozhiMcpTargetRequest request = {};
    if (!xiaozhi_mcp_arguments::parse_target(arguments, &request)) {
        return nullptr;
    }
    char result[kToolResultTextLen] = {};
    return handler(request, result, sizeof(result))
               ? create_tool_content(result, false)
               : create_tool_content(result[0] ? result : rejected_text, true);
}

cJSON *call_countdown(const cJSON *arguments)
{
    if (!s_countdown_handler) {
        return nullptr;
    }
    XiaozhiMcpCountdownRequest request = {};
    if (!xiaozhi_mcp_arguments::parse_countdown(arguments, &request)) {
        return nullptr;
    }
    char result[kToolResultTextLen] = {};
    return s_countdown_handler(request, result, sizeof(result))
               ? create_tool_content(result, false)
               : create_tool_content(result[0] ? result : "countdown rejected", true);
}

cJSON *call_pomodoro(const cJSON *arguments)
{
    if (!s_pomodoro_handler) {
        return nullptr;
    }
    XiaozhiMcpPomodoroRequest request = {};
    if (!xiaozhi_mcp_arguments::parse_pomodoro(arguments, &request)) {
        return nullptr;
    }
    char result[kToolResultTextLen] = {};
    return s_pomodoro_handler(request, result, sizeof(result))
               ? create_tool_content(result, false)
               : create_tool_content(result[0] ? result : "pomodoro request rejected", true);
}

cJSON *call_weather_city(const cJSON *arguments)
{
    if (!s_weather_city_handler) {
        return nullptr;
    }
    XiaozhiMcpWeatherCityRequest request = {};
    if (!xiaozhi_mcp_arguments::parse_weather_city(arguments, &request)) {
        return nullptr;
    }
    char result[kToolResultTextLen] = {};
    return s_weather_city_handler(request, result, sizeof(result))
               ? create_tool_content(result, false)
               : create_tool_content(result[0] ? result : "weather city request rejected", true);
}

cJSON *create_tool_call_result(const cJSON *params,
                               bool allow_alarm_disable,
                               int *error_code,
                               const char **error_message)
{
    if (!error_code || !error_message) {
        return nullptr;
    }
    const bool params_are_object = params && cJSON_IsObject(params);
    const cJSON *name = params_are_object ? cJSON_GetObjectItem(params, "name") : nullptr;
    const cJSON *arguments =
        params_are_object ? cJSON_GetObjectItem(params, "arguments") : nullptr;
    if (!name || !cJSON_IsString(name) || !name->valuestring ||
        (arguments && !cJSON_IsObject(arguments))) {
        *error_code = kJsonRpcInvalidParams;
        *error_message = "Invalid tool parameters";
        return nullptr;
    }
    if (strcmp(name->valuestring, kDeviceStatusTool) == 0) {
        return create_device_status_result();
    }
    if (strcmp(name->valuestring, kSetVolumeTool) == 0) {
        cJSON *result = call_set_volume(arguments);
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "volume must be an integer from 0 to 100";
        }
        return result;
    }
    if (strcmp(name->valuestring, kSetAlarmTool) == 0 && s_alarm_handler) {
        cJSON *result = call_alarm(arguments);
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "Invalid alarm parameters";
        }
        return result;
    }
    if (strcmp(name->valuestring, kDisableAlarmTool) == 0 && s_alarm_disable_handler) {
        if (!allow_alarm_disable) {
            return create_tool_content("alarm unchanged while exiting Xiaozhi", false);
        }
        return call_disable_alarm();
    }
    if (strcmp(name->valuestring, kListAlarmsTool) == 0 && s_alarm_list_handler) {
        return call_list_alarms();
    }
    if (strcmp(name->valuestring, kDeleteAlarmTool) == 0 && s_alarm_delete_handler) {
        if (!allow_alarm_disable) {
            return create_tool_content("alarm unchanged while exiting Xiaozhi", false);
        }
        cJSON *result = call_target(s_alarm_delete_handler, arguments, "alarm delete rejected");
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "Provide exactly one of id (1-255) or all=true";
        }
        return result;
    }
    if (strcmp(name->valuestring, kCancelCountdownTool) == 0 && s_countdown_cancel_handler) {
        if (!allow_alarm_disable) {
            return create_tool_content("countdown unchanged while exiting Xiaozhi", false);
        }
        cJSON *result =
            call_target(s_countdown_cancel_handler, arguments, "countdown cancel rejected");
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "Provide exactly one of id (1-255) or all=true";
        }
        return result;
    }
    if (strcmp(name->valuestring, kSetCountdownTool) == 0 && s_countdown_handler) {
        cJSON *result = call_countdown(arguments);
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "Invalid countdown parameters";
        }
        return result;
    }
    if (strcmp(name->valuestring, kPomodoroControlTool) == 0 && s_pomodoro_handler) {
        cJSON *result = call_pomodoro(arguments);
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "Invalid pomodoro parameters";
        }
        return result;
    }
    if (strcmp(name->valuestring, kSetWeatherCityTool) == 0 && s_weather_city_handler) {
        cJSON *result = call_weather_city(arguments);
        if (!result) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "city must be a non-empty string";
        }
        return result;
    }
    if (xiaozhi_mcp_dashboard::is_tool(name->valuestring)) {
        // 看板工具：待办/倒数日/便签/喝水/设置。结果文本较长（列表），放堆上。
        std::unique_ptr<char[]> text(new (std::nothrow) char[kListResultTextLen]());
        if (!text) {
            return nullptr;
        }
        bool invalid = false;
        const bool ok =
            xiaozhi_mcp_dashboard::call(name->valuestring, arguments, text.get(), kListResultTextLen, &invalid);
        if (invalid) {
            *error_code = kJsonRpcInvalidParams;
            *error_message = "Invalid dashboard tool parameters";
            return nullptr;
        }
        return create_tool_content(text.get(), !ok);
    }
    *error_code = kJsonRpcMethodNotFound;
    *error_message = "Unknown tool";
    return nullptr;
}

bool write_response(const char *session_id,
                    const cJSON *request_id,
                    cJSON *result,
                    int error_code,
                    const char *error_message,
                    char *response,
                    size_t response_len)
{
    XiaozhiJsonOwner root{cJSON_CreateObject()};
    cJSON *payload = cJSON_CreateObject();
    if (!root || !payload || !response || response_len == 0 ||
        !add_string(root.get(), "session_id", session_id ? session_id : "") ||
        !add_string(root.get(), kJsonFieldType, kMcpType) ||
        !add_string(payload, "jsonrpc", kMcpJsonRpcVersion)) {
        cJSON_Delete(payload);
        cJSON_Delete(result);
        return false;
    }
    cJSON *id_copy = cJSON_Duplicate(request_id, true);
    if (!id_copy) {
        cJSON_Delete(payload);
        cJSON_Delete(result);
        return false;
    }
    if (!add_owned_item_to_object(payload, "id", id_copy)) {
        cJSON_Delete(payload);
        cJSON_Delete(result);
        return false;
    }
    if (result) {
        if (!add_owned_item_to_object(payload, "result", result)) {
            cJSON_Delete(payload);
            return false;
        }
    } else {
        cJSON *error = cJSON_CreateObject();
        if (!error || !cJSON_AddNumberToObject(error, "code", error_code) ||
            !add_string(error, "message", error_message ? error_message : "MCP error")) {
            cJSON_Delete(error);
            cJSON_Delete(payload);
            return false;
        }
        if (!add_owned_item_to_object(payload, "error", error)) {
            cJSON_Delete(payload);
            return false;
        }
    }
    if (!add_owned_item_to_object(root.get(), kJsonFieldPayload, payload)) {
        return false;
    }
    response[0] = '\0';
    return cJSON_PrintPreallocated(root.get(),
                                   response,
                                   static_cast<int>(response_len),
                                   false);
}
} // namespace

bool xiaozhi_mcp_message_calls_weather_city(const char *message, size_t message_len)
{
    if (!message || message_len == 0 || !xiaozhi_mcp_json_token_present(message, message_len)) {
        return false;
    }
    XiaozhiMcpRequestDocument request;
    return request.parse(message, message_len) &&
           request.type() && strcmp(request.type(), kMcpType) == 0 &&
           request.method() && strcmp(request.method(), kMcpToolsCallMethod) == 0 &&
           request.tool_name() && strcmp(request.tool_name(), kSetWeatherCityTool) == 0;
}

XiaozhiMcpMessageResult xiaozhi_mcp_handle_message(const char *message,
                                                   size_t message_len,
                                                   const char *session_id,
                                                   char *response,
                                                   size_t response_len,
                                                   bool allow_alarm_disable)
{
    if (!message || message_len == 0) {
        return kXiaozhiMcpNotHandled;
    }
    // 普通 STT/TTS/LLM 文本占绝大多数，先做有界 token 筛选，避免每帧
    // 在 MCP 和原会话处理器中重复分配并解析两棵 cJSON 树。
    if (!xiaozhi_mcp_json_token_present(message, message_len)) {
        return kXiaozhiMcpNotHandled;
    }
    XiaozhiMcpRequestDocument request;
    if (!request.parse(message, message_len) || !request.type() ||
        strcmp(request.type(), kMcpType) != 0) {
        return kXiaozhiMcpNotHandled;
    }
    if (response && response_len > 0) {
        response[0] = '\0';
    }
    const char *version = request.version();
    const char *method = request.method();
    if (!version || strcmp(version, kMcpJsonRpcVersion) != 0 || !method) {
        return kXiaozhiMcpHandledWithoutResponse;
    }
    if (strncmp(method, kMcpNotificationPrefix, strlen(kMcpNotificationPrefix)) == 0) {
        return kXiaozhiMcpHandledWithoutResponse;
    }
    const cJSON *id = request.id();
    if (!cJSON_IsNumber(id) && !cJSON_IsString(id)) {
        return kXiaozhiMcpHandledWithoutResponse;
    }
    const cJSON *params = request.params();
    cJSON *result = nullptr;
    int error_code = kJsonRpcInvalidRequest;
    const char *error_message = "Invalid MCP request";
    if (strcmp(method, kMcpInitializeMethod) == 0) {
        result = xiaozhi_mcp_schema::create_initialize_result(APP_VERSION);
    } else if (strcmp(method, kMcpToolsListMethod) == 0) {
        xiaozhi_mcp_schema::ToolAvailability available = {};
        available.alarm_set = s_alarm_handler != nullptr;
        available.alarm_disable = s_alarm_disable_handler != nullptr;
        available.alarm_list = s_alarm_list_handler != nullptr;
        available.alarm_delete = s_alarm_delete_handler != nullptr;
        available.countdown_set = s_countdown_handler != nullptr;
        available.countdown_cancel = s_countdown_cancel_handler != nullptr;
        available.pomodoro = s_pomodoro_handler != nullptr;
        available.weather_city = s_weather_city_handler != nullptr;
        available.dashboard = s_dashboard_tools_enabled;
        result = xiaozhi_mcp_schema::create_tools_list_result(available);
        paginate_tools_list(result, params);
    } else if (strcmp(method, kMcpToolsCallMethod) == 0) {
        result = create_tool_call_result(params,
                                         allow_alarm_disable,
                                         &error_code,
                                         &error_message);
    } else {
        error_code = kJsonRpcMethodNotFound;
        error_message = "Method not implemented";
    }
    if (!result && error_code == kJsonRpcInvalidRequest) {
        error_code = kJsonRpcInternalError;
        error_message = "MCP response allocation failed";
    }
    return write_response(session_id,
                          id,
                          result,
                          error_code,
                          error_message,
                          response,
                          response_len)
               ? kXiaozhiMcpHandledWithResponse
               : kXiaozhiMcpHandledWithoutResponse;
}

bool xiaozhi_mcp_volume_save_pending()
{
    return s_volume_save_pending.load();
}

bool xiaozhi_mcp_flush_pending_settings()
{
    if (!s_volume_save_pending.load()) {
        return true;
    }
    if (!save_hourly_chime_setting()) {
        return false;
    }
    s_volume_save_pending.store(false);
    return true;
}

void xiaozhi_mcp_register_alarm_handler(XiaozhiMcpAlarmHandler handler)
{
    s_alarm_handler = handler;
}

void xiaozhi_mcp_register_alarm_disable_handler(XiaozhiMcpAlarmDisableHandler handler)
{
    s_alarm_disable_handler = handler;
}

void xiaozhi_mcp_register_alarm_list_handler(XiaozhiMcpAlarmListHandler handler)
{
    s_alarm_list_handler = handler;
}

void xiaozhi_mcp_register_alarm_delete_handler(XiaozhiMcpTargetHandler handler)
{
    s_alarm_delete_handler = handler;
}

void xiaozhi_mcp_register_countdown_cancel_handler(XiaozhiMcpTargetHandler handler)
{
    s_countdown_cancel_handler = handler;
}

void xiaozhi_mcp_register_countdown_handler(XiaozhiMcpCountdownHandler handler)
{
    s_countdown_handler = handler;
}

void xiaozhi_mcp_register_pomodoro_handler(XiaozhiMcpPomodoroHandler handler)
{
    s_pomodoro_handler = handler;
}

void xiaozhi_mcp_enable_dashboard_tools(bool enabled)
{
    s_dashboard_tools_enabled = enabled;
}

void xiaozhi_mcp_register_weather_city_handler(XiaozhiMcpWeatherCityHandler handler)
{
    s_weather_city_handler = handler;
}
