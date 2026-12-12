// 实现小智语音工具对看板数据的增删查改。
#include "xiaozhi_mcp_dashboard.h"

#include "dashboard_pet.h"
#include "dashboard_state.h"
#include "dashboard_text.h"
#include "world_clock.h"
#include "xiaozhi_mcp_json.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace xiaozhi_mcp_dashboard {
namespace {
using xiaozhi_mcp_json::add_owned_item_to_array;
using xiaozhi_mcp_json::add_owned_item_to_object;
using xiaozhi_mcp_json::add_string;

constexpr const char *kTodoAdd = "self.todo.add";
constexpr const char *kTodoComplete = "self.todo.complete";
constexpr const char *kTodoDelete = "self.todo.delete";
constexpr const char *kTodoList = "self.todo.list";
constexpr const char *kDaysAdd = "self.days.add";
constexpr const char *kDaysDelete = "self.days.delete";
constexpr const char *kDaysList = "self.days.list";
constexpr const char *kNoteSet = "self.note.set";
constexpr const char *kNoteClear = "self.note.clear";
constexpr const char *kWaterLog = "self.water.log";
constexpr const char *kWaterUndo = "self.water.undo";
constexpr const char *kSettings = "self.dashboard.settings";

struct Prop {
    const char *name;
    const char *type;
    const char *description;
};

struct ToolSpec {
    const char *name;
    const char *description;
    Prop props[4];
    int prop_count;
    const char *required; // 单个必填字段名，没有则为 nullptr
};

constexpr ToolSpec kTools[] = {
    {kTodoAdd,
     "Add an item to the on-screen to-do list (max 16 items, text up to 16 characters). Optional due is a date "
     "such as 2026-12-25 or 12-25; items due today or overdue are highlighted. Use for requests like 加一条待办 / ToDoを追加.",
     {{"text", "string", "What to do, at most 16 characters."},
      {"due", "string", "Optional due date, YYYY-MM-DD or MM-DD."}},
     2,
     "text"},
    {kTodoComplete,
     "Mark a to-do item as done. text is a word from the item; leave it out to complete the first unfinished item. "
     "Set undo=true to mark it unfinished again.",
     {{"text", "string", "A word contained in the item."}, {"undo", "boolean", "true to reopen the item."}},
     2,
     nullptr},
    {kTodoDelete,
     "Delete a to-do item whose text contains the given word.",
     {{"text", "string", "A word contained in the item."}},
     1,
     "text"},
    {kTodoList, "List all to-do items.", {}, 0, nullptr},
    {kDaysAdd,
     "Add a countdown day (max 8): the screen shows how many days remain until the date. Name up to 8 characters. "
     "Adding the same name again changes its date.",
     {{"name", "string", "Event name, at most 8 characters."}, {"date", "string", "YYYY-MM-DD or MM-DD."}},
     2,
     "name"},
    {kDaysDelete,
     "Delete a countdown day whose name contains the given word.",
     {{"name", "string", "A word contained in the name."}},
     1,
     "name"},
    {kDaysList, "List all countdown days with the days remaining.", {}, 0, nullptr},
    {kNoteSet,
     "Leave a short note (up to 40 characters) on the screen for the family. A new note takes over the display for 30 "
     "seconds, then stays in rotation for 24 hours. Up to 4 notes are kept; adding a fifth drops the oldest.",
     {{"text", "string", "The note text."}},
     1,
     "text"},
    {kNoteClear, "Remove all notes from the screen.", {}, 0, nullptr},
    {kWaterLog,
     "Record that the user drank one cup of water (8 cups per day goal). Use when the user says they drank water.",
     {},
     0,
     nullptr},
    {kWaterUndo, "Undo the last water cup logged within the last 10 seconds.", {}, 0, nullptr},
    {kSettings,
     "Change dashboard settings. pet_name renames the desk cat (up to 4 characters). simple_mode=true shows only "
     "alarms and countdowns. news_enabled turns the headline display on or off. world_cities is up to three city "
     "names separated by commas for the world clock; supported: Beijing, Tokyo, Seoul, Singapore, Sydney, Dubai, "
     "London, Paris, New York, Los Angeles, Bangkok, Delhi (Chinese or Japanese names also work).",
     {{"pet_name", "string", "New cat name."},
      {"simple_mode", "boolean", "Simple mode on or off."},
      {"news_enabled", "boolean", "News headlines on or off."},
      {"world_cities", "string", "Comma separated city names."}},
     4,
     nullptr},
};

cJSON *build_schema(const ToolSpec &spec)
{
    cJSON *schema = cJSON_CreateObject();
    cJSON *props = cJSON_CreateObject();
    if (!schema || !props || !add_string(schema, "type", "object")) {
        cJSON_Delete(schema);
        cJSON_Delete(props);
        return nullptr;
    }
    for (int i = 0; i < spec.prop_count; ++i) {
        cJSON *prop = cJSON_CreateObject();
        if (!prop || !add_string(prop, "type", spec.props[i].type) ||
            !add_string(prop, "description", spec.props[i].description) ||
            !add_owned_item_to_object(props, spec.props[i].name, prop)) {
            cJSON_Delete(schema);
            cJSON_Delete(props);
            return nullptr;
        }
    }
    if (!add_owned_item_to_object(schema, "properties", props)) {
        cJSON_Delete(schema);
        return nullptr;
    }
    if (spec.required) {
        cJSON *required = cJSON_CreateArray();
        if (!required || !add_owned_item_to_array(required, cJSON_CreateString(spec.required)) ||
            !add_owned_item_to_object(schema, "required", required)) {
            cJSON_Delete(required);
            cJSON_Delete(schema);
            return nullptr;
        }
    }
    return schema;
}

const char *string_arg(const cJSON *arguments, const char *name)
{
    const cJSON *item = cJSON_IsObject(arguments) ? cJSON_GetObjectItemCaseSensitive(arguments, name) : nullptr;
    return cJSON_IsString(item) && item->valuestring ? item->valuestring : nullptr;
}

// 取布尔参数：不存在返回 -1，存在但类型不对也返回 -2。
int bool_arg(const cJSON *arguments, const char *name)
{
    const cJSON *item = cJSON_IsObject(arguments) ? cJSON_GetObjectItemCaseSensitive(arguments, name) : nullptr;
    if (!item) {
        return -1;
    }
    return cJSON_IsBool(item) ? (cJSON_IsTrue(item) ? 1 : 0) : -2;
}

void set_result(char *out, size_t len, const char *format, ...) __attribute__((format(printf, 3, 4)));
void set_result(char *out, size_t len, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(out, len, format, args);
    va_end(args);
}

bool do_todo_add(const cJSON *args, char *result, size_t len, bool *invalid)
{
    const char *text = string_arg(args, "text");
    if (!text) {
        *invalid = true;
        return false;
    }
    switch (dashboard_todo_add(text, string_arg(args, "due"))) {
    case TodoAddStatus::kOk:
        set_result(result, len, "added");
        return true;
    case TodoAddStatus::kFull:
        set_result(result, len, "to-do list is full (16 items); delete or finish some first");
        return false;
    case TodoAddStatus::kBadDue:
        set_result(result, len, "invalid due date; use YYYY-MM-DD or MM-DD");
        return false;
    default:
        set_result(result, len, "text must be 1 to 16 characters");
        return false;
    }
}

bool do_todo_list(char *result, size_t len)
{
    DashboardData data;
    dashboard_state_get(&data);
    if (data.todo.count == 0) {
        set_result(result, len, "no to-do items");
        return true;
    }
    size_t pos = 0;
    for (int i = 0; i < data.todo.count && pos + 1 < len; ++i) {
        const TodoItem &item = data.todo.items[i];
        const int n = snprintf(result + pos, len - pos, "%d. %s%s", i + 1, item.text, item.done_date ? " [done]" : "");
        if (n < 0 || static_cast<size_t>(n) >= len - pos) {
            break;
        }
        pos += static_cast<size_t>(n);
        if (item.due && pos + 24 < len) {
            pos += static_cast<size_t>(snprintf(result + pos, len - pos, " (due %u)", static_cast<unsigned>(item.due)));
        }
        if (pos + 2 < len) {
            result[pos++] = '\n';
            result[pos] = '\0';
        }
    }
    return true;
}

bool do_days_list(char *result, size_t len)
{
    DashboardData data;
    dashboard_state_get(&data);
    const DashboardClock clock = dashboard_clock_now();
    if (data.days.count == 0) {
        set_result(result, len, "no countdown days");
        return true;
    }
    size_t pos = 0;
    result[0] = '\0';
    for (int i = 0; i < data.days.count && pos + 1 < len; ++i) {
        const int32_t left = clock.valid ? days_remaining(data.days.items[i], clock.today) : 0;
        const int n = snprintf(result + pos, len - pos, "%s: %u (%d days)\n", data.days.items[i].name,
                               static_cast<unsigned>(data.days.items[i].date), static_cast<int>(left));
        if (n < 0 || static_cast<size_t>(n) >= len - pos) {
            break;
        }
        pos += static_cast<size_t>(n);
    }
    return true;
}

bool do_settings(const cJSON *args, char *result, size_t len, bool *invalid)
{
    const char *pet = string_arg(args, "pet_name");
    const char *cities = string_arg(args, "world_cities");
    const int simple = bool_arg(args, "simple_mode");
    const int news = bool_arg(args, "news_enabled");
    if (simple == -2 || news == -2 || (!pet && !cities && simple == -1 && news == -1)) {
        *invalid = true;
        return false;
    }
    DashboardData data;
    dashboard_state_get(&data);
    DashboardConfig config = data.config;
    if (pet) {
        char trimmed[kPetNameMaxBytes + 1];
        dashboard_trim_copy(trimmed, sizeof(trimmed), pet);
        if (!pet_name_valid(pet)) {
            set_result(result, len, "pet name must be 1 to 4 characters");
            return false;
        }
        strlcpy(config.pet_name, trimmed, sizeof(config.pet_name));
    }
    if (simple >= 0) {
        config.simple_mode = simple == 1;
    }
    if (news >= 0) {
        config.news_enabled = news == 1;
    }
    if (cities) {
        uint8_t ids[kWorldClockSlots];
        world_clock_default_ids(ids);
        int count = 0;
        char buffer[96];
        strlcpy(buffer, cities, sizeof(buffer));
        for (char *token = strtok(buffer, ",，、"); token && count < kWorldClockSlots; token = strtok(nullptr, ",，、")) {
            const int id = world_city_find_by_name(token);
            if (id < 0) {
                set_result(result, len, "unknown city; supported: Beijing, Tokyo, Seoul, Singapore, Sydney, Dubai, London, Paris, New York, Los Angeles, Bangkok, Delhi");
                return false;
            }
            ids[count++] = static_cast<uint8_t>(id);
        }
        if (count != kWorldClockSlots || !world_clock_ids_valid(ids)) {
            set_result(result, len, "provide exactly three different cities");
            return false;
        }
        memcpy(config.world_ids, ids, sizeof(ids));
    }
    if (!dashboard_config_update(config)) {
        set_result(result, len, "settings rejected");
        return false;
    }
    set_result(result, len, "settings updated");
    return true;
}
} // namespace

bool append_tools(cJSON *tools)
{
    for (const ToolSpec &spec : kTools) {
        cJSON *tool = cJSON_CreateObject();
        cJSON *schema = build_schema(spec);
        if (!tool || !schema || !add_string(tool, "name", spec.name) || !add_string(tool, "description", spec.description) ||
            !add_owned_item_to_object(tool, "inputSchema", schema) || !add_owned_item_to_array(tools, tool)) {
            if (tool && !cJSON_GetObjectItemCaseSensitive(tool, "inputSchema")) {
                cJSON_Delete(schema);
            }
            return false;
        }
    }
    return true;
}

bool is_tool(const char *name)
{
    if (!name) {
        return false;
    }
    for (const ToolSpec &spec : kTools) {
        if (strcmp(spec.name, name) == 0) {
            return true;
        }
    }
    return false;
}

bool call(const char *name, const cJSON *args, char *result, size_t len, bool *invalid)
{
    *invalid = false;
    if (len == 0) {
        return false;
    }
    result[0] = '\0';
    if (strcmp(name, kTodoAdd) == 0) {
        return do_todo_add(args, result, len, invalid);
    }
    if (strcmp(name, kTodoComplete) == 0) {
        const int undo = bool_arg(args, "undo");
        if (undo == -2) {
            *invalid = true;
            return false;
        }
        const char *text = string_arg(args, "text");
        const int index = dashboard_todo_set_done(text ? text : "", undo != 1);
        if (index < 0) {
            set_result(result, len, "no matching to-do item");
            return false;
        }
        DashboardData data;
        dashboard_state_get(&data);
        set_result(result, len, "%s: %s", undo == 1 ? "reopened" : "completed", index < data.todo.count ? data.todo.items[index].text : "");
        return true;
    }
    if (strcmp(name, kTodoDelete) == 0) {
        const char *text = string_arg(args, "text");
        if (!text) {
            *invalid = true;
            return false;
        }
        if (dashboard_todo_remove(text) < 0) {
            set_result(result, len, "no matching to-do item");
            return false;
        }
        set_result(result, len, "deleted");
        return true;
    }
    if (strcmp(name, kTodoList) == 0) {
        return do_todo_list(result, len);
    }
    if (strcmp(name, kDaysAdd) == 0) {
        const char *item_name = string_arg(args, "name");
        const char *date = string_arg(args, "date");
        if (!item_name || !date) {
            *invalid = true;
            return false;
        }
        switch (dashboard_days_add(item_name, date)) {
        case DaysAddStatus::kOk:
            set_result(result, len, "added");
            return true;
        case DaysAddStatus::kDuplicate:
            set_result(result, len, "already exists with the same date");
            return true;
        case DaysAddStatus::kFull:
            set_result(result, len, "countdown day list is full (8)");
            return false;
        case DaysAddStatus::kBadDate:
            set_result(result, len, "invalid date; use YYYY-MM-DD or MM-DD");
            return false;
        default:
            set_result(result, len, "name must be 1 to 8 characters");
            return false;
        }
    }
    if (strcmp(name, kDaysDelete) == 0) {
        const char *item_name = string_arg(args, "name");
        if (!item_name) {
            *invalid = true;
            return false;
        }
        if (dashboard_days_remove(item_name) < 0) {
            set_result(result, len, "no matching countdown day");
            return false;
        }
        set_result(result, len, "deleted");
        return true;
    }
    if (strcmp(name, kDaysList) == 0) {
        return do_days_list(result, len);
    }
    if (strcmp(name, kNoteSet) == 0) {
        const char *text = string_arg(args, "text");
        if (!text) {
            *invalid = true;
            return false;
        }
        if (!dashboard_note_set(text)) {
            set_result(result, len, "note must be 1 to 40 characters and the clock must be synced");
            return false;
        }
        set_result(result, len, "note added");
        return true;
    }
    if (strcmp(name, kNoteClear) == 0) {
        dashboard_note_clear();
        set_result(result, len, "notes removed");
        return true;
    }
    if (strcmp(name, kWaterLog) == 0 || strcmp(name, kWaterUndo) == 0) {
        const bool log = strcmp(name, kWaterLog) == 0;
        const bool ok = log ? dashboard_water_log_cup() : dashboard_water_undo();
        DashboardData data;
        dashboard_state_get(&data);
        if (!ok) {
            set_result(result, len, log ? "not recorded (already 8 cups today or the clock is not synced); cups today: %d/8"
                                        : "nothing to undo; cups today: %d/8",
                       data.water.cups);
            return false;
        }
        set_result(result, len, "cups today: %d/8", data.water.cups);
        return true;
    }
    if (strcmp(name, kSettings) == 0) {
        return do_settings(args, result, len, invalid);
    }
    set_result(result, len, "unknown tool");
    return false;
}

} // namespace xiaozhi_mcp_dashboard
