// 声明小智语音工具：待办、倒数日、便签、喝水、看板设置。业务全部落在 dashboard_state。
#pragma once

#include "cJSON.h"

#include <stddef.h>

namespace xiaozhi_mcp_dashboard {

// 把所有看板工具追加到 tools 数组；失败返回 false（调用方负责释放数组）。
bool append_tools(cJSON *tools);
bool is_tool(const char *name);
// 执行工具并把给模型看的文本写入 result。返回 false 表示操作被拒绝（result 里是原因）；
// 参数结构非法（缺字段、类型不对）时 *invalid_params 置 true。
bool call(const char *name, const cJSON *arguments, char *result, size_t result_len, bool *invalid_params);

} // namespace xiaozhi_mcp_dashboard
