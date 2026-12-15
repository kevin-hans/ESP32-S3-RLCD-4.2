// 构建小智 MCP initialize 响应和工具 JSON schema，不执行具体工具业务。
#include "xiaozhi_mcp_schema.h"
#include "xiaozhi_mcp_dashboard.h"
#include "xiaozhi_mcp_json.h"

#include <initializer_list>
#include <stdint.h>

namespace xiaozhi_mcp_schema {

const char kDeviceStatusTool[] = "self.get_device_status";
const char kSetVolumeTool[] = "self.audio_speaker.set_volume";
const char kSetAlarmTool[] = "self.alarm.set";
const char kDisableAlarmTool[] = "self.alarm.disable";
const char kListAlarmsTool[] = "self.alarm.list";
const char kDeleteAlarmTool[] = "self.alarm.delete";
const char kSetCountdownTool[] = "self.timer.set_countdown";
const char kCancelCountdownTool[] = "self.timer.cancel_countdown";
const char kPomodoroControlTool[] = "self.pomodoro.control";
const char kSetWeatherCityTool[] = "self.weather.set_city";

namespace {
constexpr const char *kMcpProtocolVersion = "2024-11-05";
constexpr const char *kMcpServerName = "ESP32-S3-RLCD-4.2";
constexpr const char *kJsonFieldType = "type";
constexpr const char *kJsonFieldProperties = "properties";
constexpr const char *kJsonFieldRequired = "required";
constexpr const char *kJsonFieldAction = "action";
constexpr const char *kJsonFieldDurationSeconds = "duration_seconds";
constexpr const char *kJsonTypeObject = "object";
constexpr const char *kJsonTypeString = "string";
constexpr const char *kJsonTypeInteger = "integer";
constexpr const char *kJsonTypeBoolean = "boolean";
constexpr const char *kPomodoroActionStart = "start";
constexpr const char *kPomodoroActionCancel = "cancel";
constexpr const char *kPomodoroActionStatus = "status";
constexpr const char *kDeviceStatusDescription =
    "Get local temperature, humidity, battery percentage and speaker volume.";
constexpr const char *kSetVolumeDescription =
    "Set the device speaker volume from 0 to 100 percent.";
constexpr const char *kSetAlarmDescription =
    "Create an alarm at a 24-hour local hour and minute. Up to 16 alarms can exist at once. "
    "repeat is once (default, rings at the next occurrence then turns off), daily, weekdays (Monday to Friday), weekends, or custom; "
    "for custom, or when only days is given, days lists the weekdays with 1=Monday through 7=Sunday. "
    "Do not combine days with a repeat value other than custom. "
    "The optional label is shown on screen when the alarm rings, so put what the alarm is for in it. "
    "Write the label in the same language the user spoke the request in (for example 吃药 for Chinese, 薬を飲む for Japanese), never translate it into another language. "
    "Setting the same time and repeat again updates that alarm instead of adding a new one. "
    "To change an alarm, delete it and set a new one. Never claim an alarm was set unless the tool returned success.";
constexpr const char *kDisableAlarmDescription =
    "Stop the ringing alarm and disable every alarm without deleting them. Use self.alarm.delete to remove alarms.";
constexpr const char *kListAlarmsDescription =
    "List all alarms and running countdowns with their ids, times, repeat rules and labels. "
    "Call this before deleting or cancelling when the user refers to an alarm or countdown by description.";
constexpr const char *kDeleteAlarmDescription =
    "Delete one alarm by id, or every alarm with all=true. Provide exactly one of id or all. Get ids from self.alarm.list.";
constexpr const char *kSetCountdownDescription =
    "Start a countdown reminder in seconds, for example 10 minutes is 600. Up to 4 countdowns can run at once. "
    "The optional label is shown on screen when it finishes; write it in the same language the user spoke in (for example 泡茶 for Chinese, お茶 for Japanese) and never translate it. "
    "Never use this tool for requests containing focus, 专注, 番茄钟, 集中, or ポモドーロ; those requests MUST use self.pomodoro.control.";
constexpr const char *kCancelCountdownDescription =
    "Cancel one running countdown by id, or every countdown with all=true. Provide exactly one of id or all. Get ids from self.alarm.list.";
constexpr const char *kPomodoroControlDescription =
    "Control the focus Pomodoro timer. You MUST call this tool for every request containing focus, 专注, 番茄钟, 集中, or ポモドーロ, and MUST NOT claim that a timer started or changed unless the tool returned success. "
    "Use start to create or replace it, cancel to stop it, and status to query it. "
    "Do not use alarm tools for focus or Pomodoro requests, and do not use this tool for ordinary reminders.";
constexpr const char *kSetWeatherCityDescription =
    "Set the QWeather location from the user's spoken city name. Pass the city exactly as spoken, including an optional Chinese 市 suffix; the device normalizes and validates a manual city with QWeather before saving. To restore IP-based automatic location, call this same tool with city=自动. Never claim the location changed unless the tool returned success.";
constexpr int kHoursPerDay = 24;
constexpr int kMinutesPerHour = 60;
constexpr uint32_t kMaxCountdownSeconds = 7U * 24U * 60U * 60U;
constexpr uint32_t kMaxPomodoroSeconds = 99U * 60U + 59U;

using xiaozhi_mcp_json::add_string;
using xiaozhi_mcp_json::add_owned_item_to_array;
using xiaozhi_mcp_json::add_owned_item_to_object;

cJSON *create_object_schema()
{
    cJSON *schema = cJSON_CreateObject();
    if (!schema || !add_string(schema, kJsonFieldType, kJsonTypeObject) ||
        !add_owned_item_to_object(schema,
                                  kJsonFieldProperties,
                                  cJSON_CreateObject())) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return schema;
}

cJSON *create_tool(const char *name, const char *description, cJSON *input_schema)
{
    if (!input_schema) {
        return nullptr;
    }
    cJSON *tool = cJSON_CreateObject();
    if (!tool || !add_string(tool, "name", name) ||
        !add_string(tool, "description", description)) {
        cJSON_Delete(tool);
        cJSON_Delete(input_schema);
        return nullptr;
    }
    if (!add_owned_item_to_object(tool, "inputSchema", input_schema)) {
        cJSON_Delete(tool);
        return nullptr;
    }
    return tool;
}

cJSON *get_or_create_required_array(cJSON *schema)
{
    cJSON *required = schema ? cJSON_GetObjectItem(schema, kJsonFieldRequired) : nullptr;
    if (required) {
        return cJSON_IsArray(required) ? required : nullptr;
    }
    required = cJSON_CreateArray();
    if (!add_owned_item_to_object(schema, kJsonFieldRequired, required)) {
        return nullptr;
    }
    return required;
}

bool add_required_integer(cJSON *schema,
                          const char *name,
                          int minimum,
                          int maximum)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    cJSON *required = get_or_create_required_array(schema);
    if (!cJSON_IsObject(properties) || !property || !cJSON_IsArray(required) ||
        !add_string(property, kJsonFieldType, kJsonTypeInteger) ||
        !cJSON_AddNumberToObject(property, "minimum", minimum) ||
        !cJSON_AddNumberToObject(property, "maximum", maximum) ||
        !add_owned_item_to_array(required, cJSON_CreateString(name))) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

bool add_optional_string(cJSON *schema, const char *name)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    if (!cJSON_IsObject(properties) || !property ||
        !add_string(property, kJsonFieldType, kJsonTypeString)) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

bool add_optional_boolean(cJSON *schema, const char *name)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    if (!cJSON_IsObject(properties) || !property ||
        !add_string(property, kJsonFieldType, kJsonTypeBoolean)) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

bool add_required_string(cJSON *schema, const char *name)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    cJSON *required = get_or_create_required_array(schema);
    if (!cJSON_IsObject(properties) || !property || !cJSON_IsArray(required) ||
        !add_string(property, kJsonFieldType, kJsonTypeString) ||
        !add_owned_item_to_array(required, cJSON_CreateString(name))) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

bool add_optional_integer(cJSON *schema, const char *name, int minimum, int maximum)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    if (!cJSON_IsObject(properties) || !property ||
        !add_string(property, kJsonFieldType, kJsonTypeInteger) ||
        !cJSON_AddNumberToObject(property, "minimum", minimum) ||
        !cJSON_AddNumberToObject(property, "maximum", maximum)) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

bool add_required_action(cJSON *schema)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    cJSON *values = cJSON_CreateArray();
    cJSON *required = cJSON_CreateArray();
    if (!cJSON_IsObject(properties) || !property || !values || !required ||
        !add_string(property, kJsonFieldType, kJsonTypeString) ||
        !add_owned_item_to_array(values, cJSON_CreateString(kPomodoroActionStart)) ||
        !add_owned_item_to_array(values, cJSON_CreateString(kPomodoroActionCancel)) ||
        !add_owned_item_to_array(values, cJSON_CreateString(kPomodoroActionStatus)) ||
        !add_owned_item_to_array(required, cJSON_CreateString(kJsonFieldAction))) {
        cJSON_Delete(property);
        cJSON_Delete(values);
        cJSON_Delete(required);
        return false;
    }
    if (!add_owned_item_to_object(property, "enum", values)) {
        cJSON_Delete(property);
        cJSON_Delete(required);
        return false;
    }
    if (!add_owned_item_to_object(properties, kJsonFieldAction, property)) {
        cJSON_Delete(required);
        return false;
    }
    return add_owned_item_to_object(schema, kJsonFieldRequired, required);
}

bool add_optional_enum(cJSON *schema,
                       const char *name,
                       std::initializer_list<const char *> values)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    cJSON *list = cJSON_CreateArray();
    if (!cJSON_IsObject(properties) || !property || !list ||
        !add_string(property, kJsonFieldType, kJsonTypeString)) {
        cJSON_Delete(property);
        cJSON_Delete(list);
        return false;
    }
    for (const char *value : values) {
        if (!add_owned_item_to_array(list, cJSON_CreateString(value))) {
            cJSON_Delete(property);
            cJSON_Delete(list);
            return false;
        }
    }
    if (!add_owned_item_to_object(property, "enum", list)) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

bool add_optional_integer_array(cJSON *schema, const char *name, int minimum, int maximum)
{
    cJSON *properties = schema ? cJSON_GetObjectItem(schema, kJsonFieldProperties) : nullptr;
    cJSON *property = cJSON_CreateObject();
    cJSON *items = cJSON_CreateObject();
    if (!cJSON_IsObject(properties) || !property || !items ||
        !add_string(property, kJsonFieldType, "array") ||
        !add_string(items, kJsonFieldType, kJsonTypeInteger) ||
        !cJSON_AddNumberToObject(items, "minimum", minimum) ||
        !cJSON_AddNumberToObject(items, "maximum", maximum)) {
        cJSON_Delete(property);
        cJSON_Delete(items);
        return false;
    }
    if (!add_owned_item_to_object(property, "items", items)) {
        cJSON_Delete(property);
        return false;
    }
    return add_owned_item_to_object(properties, name, property);
}

cJSON *create_integer_tool(const char *name,
                           const char *description,
                           const char *argument,
                           int minimum,
                           int maximum)
{
    cJSON *schema = create_object_schema();
    if (!schema || !add_required_integer(schema, argument, minimum, maximum)) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return create_tool(name, description, schema);
}

cJSON *create_alarm_tool()
{
    cJSON *schema = create_object_schema();
    if (!schema ||
        !add_required_integer(schema, "hour", 0, kHoursPerDay - 1) ||
        !add_required_integer(schema, "minute", 0, kMinutesPerHour - 1) ||
        !add_optional_enum(schema, "repeat", {"once", "daily", "weekdays", "weekends", "custom"}) ||
        !add_optional_integer_array(schema, "days", 1, 7) ||
        !add_optional_string(schema, "label")) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return create_tool(kSetAlarmTool, kSetAlarmDescription, schema);
}

cJSON *create_target_tool(const char *name, const char *description)
{
    cJSON *schema = create_object_schema();
    if (!schema || !add_optional_integer(schema, "id", 1, 255) ||
        !add_optional_boolean(schema, "all")) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return create_tool(name, description, schema);
}

cJSON *create_countdown_tool()
{
    cJSON *schema = create_object_schema();
    if (!schema ||
        !add_required_integer(schema,
                              kJsonFieldDurationSeconds,
                              1,
                              static_cast<int>(kMaxCountdownSeconds)) ||
        !add_optional_string(schema, "label")) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return create_tool(kSetCountdownTool, kSetCountdownDescription, schema);
}

cJSON *create_pomodoro_tool()
{
    cJSON *schema = create_object_schema();
    if (!schema || !add_required_action(schema) ||
        !add_optional_integer(schema,
                              kJsonFieldDurationSeconds,
                              1,
                              static_cast<int>(kMaxPomodoroSeconds))) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return create_tool(kPomodoroControlTool, kPomodoroControlDescription, schema);
}

cJSON *create_weather_city_tool()
{
    cJSON *schema = create_object_schema();
    if (!schema || !add_required_string(schema, "city")) {
        cJSON_Delete(schema);
        return nullptr;
    }
    return create_tool(kSetWeatherCityTool, kSetWeatherCityDescription, schema);
}

bool add_tool_if_present(cJSON *tools, cJSON *tool)
{
    return add_owned_item_to_array(tools, tool);
}
} // namespace

cJSON *create_tools_list_result(const ToolAvailability &available)
{
    cJSON *result = cJSON_CreateObject();
    if (!result) {
        return nullptr;
    }
    cJSON *tools = cJSON_CreateArray();
    if (!tools) {
        cJSON_Delete(result);
        return nullptr;
    }
    if (!add_tool_if_present(tools, create_tool(kDeviceStatusTool,
                                                kDeviceStatusDescription,
                                                create_object_schema())) ||
        !add_tool_if_present(tools, create_integer_tool(kSetVolumeTool,
                                                        kSetVolumeDescription,
                                                        "volume",
                                                        0,
                                                        100)) ||
        (available.alarm_set && !add_tool_if_present(tools, create_alarm_tool())) ||
        (available.alarm_disable &&
         !add_tool_if_present(tools, create_tool(kDisableAlarmTool,
                                                 kDisableAlarmDescription,
                                                 create_object_schema()))) ||
        (available.alarm_list &&
         !add_tool_if_present(tools, create_tool(kListAlarmsTool,
                                                 kListAlarmsDescription,
                                                 create_object_schema()))) ||
        (available.alarm_delete &&
         !add_tool_if_present(tools,
                              create_target_tool(kDeleteAlarmTool, kDeleteAlarmDescription))) ||
        (available.countdown_set && !add_tool_if_present(tools, create_countdown_tool())) ||
        (available.countdown_cancel &&
         !add_tool_if_present(tools,
                              create_target_tool(kCancelCountdownTool,
                                                 kCancelCountdownDescription))) ||
        (available.pomodoro && !add_tool_if_present(tools, create_pomodoro_tool())) ||
        (available.weather_city && !add_tool_if_present(tools, create_weather_city_tool())) ||
        (available.dashboard && !xiaozhi_mcp_dashboard::append_tools(tools))) {
        cJSON_Delete(tools);
        cJSON_Delete(result);
        return nullptr;
    }
    if (!add_owned_item_to_object(result, "tools", tools)) {
        cJSON_Delete(result);
        return nullptr;
    }
    return result;
}

cJSON *create_initialize_result(const char *app_version)
{
    cJSON *result = cJSON_CreateObject();
    if (!result) {
        return nullptr;
    }
    cJSON *capabilities = cJSON_CreateObject();
    if (!capabilities) {
        cJSON_Delete(result);
        return nullptr;
    }
    cJSON *tools = cJSON_CreateObject();
    if (!tools) {
        cJSON_Delete(capabilities);
        cJSON_Delete(result);
        return nullptr;
    }
    cJSON *server_info = cJSON_CreateObject();
    if (!server_info) {
        cJSON_Delete(tools);
        cJSON_Delete(capabilities);
        cJSON_Delete(result);
        return nullptr;
    }
    if (!add_string(result, "protocolVersion", kMcpProtocolVersion) ||
        !add_string(server_info, "name", kMcpServerName) ||
        !add_string(server_info, "version", app_version)) {
        cJSON_Delete(result);
        cJSON_Delete(capabilities);
        cJSON_Delete(tools);
        cJSON_Delete(server_info);
        return nullptr;
    }
    if (!add_owned_item_to_object(capabilities, "tools", tools)) {
        cJSON_Delete(result);
        cJSON_Delete(capabilities);
        cJSON_Delete(server_info);
        return nullptr;
    }
    if (!add_owned_item_to_object(result, "capabilities", capabilities)) {
        cJSON_Delete(result);
        cJSON_Delete(server_info);
        return nullptr;
    }
    if (!add_owned_item_to_object(result, "serverInfo", server_info)) {
        cJSON_Delete(result);
        return nullptr;
    }
    return result;
}

} // namespace xiaozhi_mcp_schema
