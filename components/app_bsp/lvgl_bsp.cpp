// 封装 LVGL 初始化、锁和显示驱动对接逻辑。
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include "lvgl_bsp.h"
#include "lvgl_lock_health.h"
#include "lvgl_memory_pool.h"
#include <esp_system.h>
#include <esp_attr.h>
#include <assert.h>

// 所有 LVGL 对象共用的 256 KB 固定 PSRAM 对象池，不占内部 RAM / DMA 内存（上游 v1.6.0，
// 用来解决连续翻页后进设置可能因 LVGL 堆耗尽而崩溃的问题）。
alignas(8) static EXT_RAM_BSS_ATTR uint8_t s_lvgl_pool[256 * 1024];
extern "C" void *weather_clock_lvgl_pool(size_t size)
{
    assert(size == sizeof(s_lvgl_pool));
    return s_lvgl_pool;
}

#define LVGL_BUFFER_ALLOCATION_FAILED_FORMAT "%s allocation failed bytes=%u psram_free=%u psram_largest=%u internal_free=%u dma_largest=%u"
#define LVGL_DRAW_BUFFER_LOG_FORMAT "LVGL draw buffer: %dx%d rows x2, %u bytes each"
static lv_disp_draw_buf_t disp_buf; 		// contains internal graphic buffer(s) called draw buffer(s)
static lv_disp_drv_t disp_drv;      		// contains callback functions
static LvglLockHealth lvgl_lock_health; // 持续拿不到 LVGL 锁时的恢复（上游 v1.6.5）
static StaticSemaphore_t lvgl_mux_storage = {};
static SemaphoreHandle_t lvgl_mux = NULL;
static TaskHandle_t lvgl_task_handle = NULL;
static int64_t lvgl_tick_last_us = 0;

static const char *TAG = "LvglPort";
static constexpr int kDrawBufferRows = 40;
static constexpr const char *kLvglTaskName = "LVGL";
static constexpr const char *kLvglLockBeforeInitLog = "LVGL lock requested before init";
static constexpr const char *kLvglUnlockBeforeInitLog = "LVGL unlock requested before init";
static constexpr const char *kLvglMutexCreateFailedLog = "LVGL mutex creation failed";
static constexpr const char *kLvglDisplayRegisterFailedLog = "LVGL display registration failed";
static constexpr const char *kLvglRegisterDisplayLog = "Register display driver to LVGL";
static constexpr const char *kLvglTaskCreateFailedLog = "LVGL task creation failed";
static constexpr uint32_t kLvglTaskStackBytes = 8 * 1024;
static constexpr UBaseType_t kLvglTaskPriority = 5;
static constexpr BaseType_t kLvglTaskCore = 0;
static constexpr int64_t kMicrosecondsPerMillisecond = 1000;
static_assert(kDrawBufferRows > 0, "LVGL draw buffer rows must be positive");
static_assert(kLvglTaskName[0] != '\0', "LVGL task name must not be empty");
static_assert(kLvglLockBeforeInitLog[0] != '\0', "LVGL lock-before-init log must not be empty");
static_assert(kLvglUnlockBeforeInitLog[0] != '\0', "LVGL unlock-before-init log must not be empty");
static_assert(kLvglMutexCreateFailedLog[0] != '\0', "LVGL mutex failure log must not be empty");
static_assert(kLvglDisplayRegisterFailedLog[0] != '\0', "LVGL display failure log must not be empty");
static_assert(kLvglRegisterDisplayLog[0] != '\0', "LVGL register-display log must not be empty");
static_assert(kLvglTaskCreateFailedLog[0] != '\0', "LVGL task failure log must not be empty");
static_assert(kLvglTaskStackBytes > 0, "LVGL task stack size must be positive");
static_assert(kLvglTaskStackBytes % sizeof(StackType_t) == 0,
              "LVGL task stack must align to StackType_t");
static_assert(kLvglTaskPriority > tskIDLE_PRIORITY, "LVGL task priority must exceed idle");
static_assert(kLvglTaskCore >= 0, "LVGL task core must be non-negative");
static_assert(kMicrosecondsPerMillisecond == 1000, "millisecond to microsecond conversion must stay stable");

static StackType_t lvgl_task_stack[kLvglTaskStackBytes / sizeof(StackType_t)] = {};
static StaticTask_t lvgl_task_storage = {};

static void LogLvglBufferAllocationFailure(const char *name, size_t bytes)
{
    ESP_LOGE(TAG,
             LVGL_BUFFER_ALLOCATION_FAILED_FORMAT,
             name,
             (unsigned)bytes,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
}

static void UpdateLvglTickLocked()
{
    const int64_t now_us = esp_timer_get_time();
    if (lvgl_tick_last_us == 0 || now_us < lvgl_tick_last_us) {
        lvgl_tick_last_us = now_us;
        return;
    }
    const uint64_t elapsed_ms =
        static_cast<uint64_t>((now_us - lvgl_tick_last_us) / kMicrosecondsPerMillisecond);
    if (elapsed_ms == 0) {
        return;
    }
    lv_tick_inc(static_cast<uint32_t>(elapsed_ms));
    lvgl_tick_last_us += static_cast<int64_t>(elapsed_ms) * kMicrosecondsPerMillisecond;
}

static void ReleaseLvglInitResources(lv_disp_t *display,
                                     lv_color_t *buffer1,
                                     lv_color_t *buffer2)
{
    if (display != NULL) {
        lv_disp_remove(display);
    }
    lv_deinit();
    if (buffer2 != NULL) {
        heap_caps_free(buffer2);
    }
    if (buffer1 != NULL) {
        heap_caps_free(buffer1);
    }
    disp_buf = {};
    disp_drv = {};
    lvgl_tick_last_us = 0;
    lvgl_task_handle = NULL;
    if (lvgl_mux != NULL) {
        vSemaphoreDelete(lvgl_mux);
        lvgl_mux = NULL;
    }
}

bool Lvgl_lock(int timeout_ms)
{
    if (lvgl_mux == NULL) {
        ESP_LOGW(TAG, "%s", kLvglLockBeforeInitLog);
        return false;
    }
    // 永久等待改成 1 秒一段；连续 60 秒没有任何一次成功取锁就判定界面卡死并重启。
    const TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms < 0 ? 1000 : timeout_ms);
    while (xSemaphoreTake(lvgl_mux, timeout_ticks) != pdTRUE) {
        if (lvgl_lock_health.failed(xTaskGetTickCount(), pdMS_TO_TICKS(60000))) {
            const TaskHandle_t owner = xSemaphoreGetMutexHolder(lvgl_mux);
            ESP_LOGE(TAG, "LVGL stalled 60s: caller=%s owner=%s internal=%u dma_largest=%u; restarting",
                     pcTaskGetName(nullptr), owner ? pcTaskGetName(owner) : "none",
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
            esp_restart();
        }
        if (timeout_ms >= 0) {
            return false;
        }
    }
    lvgl_lock_health.progress();
    UpdateLvglTickLocked();
    return true;
}

void Lvgl_unlock(void)
{
    if (lvgl_mux == NULL) {
        ESP_LOGW(TAG, "%s", kLvglUnlockBeforeInitLog);
        return;
    }
    const TaskHandle_t caller = xTaskGetCurrentTaskHandle();
    xSemaphoreGive(lvgl_mux);
    if (lvgl_task_handle != NULL && caller != lvgl_task_handle) {
        xTaskNotifyGive(lvgl_task_handle);
    }
}

static void Lvgl_port_task(void *arg)
{
    uint32_t task_delay_ms = LVGL_TASK_MAX_DELAY_MS;
    for (;;) {
        if (Lvgl_lock(-1)) {
            task_delay_ms = lv_timer_handler();
            Lvgl_unlock();
        }
        if (task_delay_ms == LV_NO_TIMER_READY) {
            (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        if (task_delay_ms > LVGL_TASK_MAX_DELAY_MS) {
            task_delay_ms = LVGL_TASK_MAX_DELAY_MS;
        } else if (task_delay_ms < LVGL_TASK_MIN_DELAY_MS) {
            task_delay_ms = LVGL_TASK_MIN_DELAY_MS;
        }
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(task_delay_ms));
    }
}


bool Lvgl_PortInit(int width, int height,DispFlushCb flush_cb) {
    if (lvgl_mux != NULL) {
        return true;
    }
    lvgl_mux = xSemaphoreCreateMutexStatic(&lvgl_mux_storage);
    if (lvgl_mux == NULL) {
        ESP_LOGE(TAG, "%s", kLvglMutexCreateFailedLog);
        return false;
    }
    lv_init();
    int buffer_rows = height < kDrawBufferRows ? height : kDrawBufferRows;
    size_t buffer_pixels = (size_t)width * buffer_rows;
    size_t buffer_bytes = buffer_pixels * sizeof(lv_color_t);
    lv_color_t *buffer1 = (lv_color_t *)heap_caps_malloc(buffer_pixels * sizeof(lv_color_t),
                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buffer1 == NULL) {
        LogLvglBufferAllocationFailure("LVGL draw buffer 1", buffer_bytes);
        ReleaseLvglInitResources(NULL, NULL, NULL);
        return false;
    }
	lv_color_t *buffer2 = (lv_color_t *)heap_caps_malloc(buffer_pixels * sizeof(lv_color_t),
                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buffer2 == NULL) {
        LogLvglBufferAllocationFailure("LVGL draw buffer 2", buffer_bytes);
        ReleaseLvglInitResources(NULL, buffer1, NULL);
        return false;
    }

    lv_disp_draw_buf_init(&disp_buf, buffer1, buffer2, buffer_pixels);
    ESP_LOGI(TAG, LVGL_DRAW_BUFFER_LOG_FORMAT,
             width, buffer_rows, (unsigned)(buffer_pixels * sizeof(lv_color_t)));
    ESP_LOGI(TAG, "%s", kLvglRegisterDisplayLog);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = width;
    disp_drv.ver_res = height;
    disp_drv.flush_cb = flush_cb;
    disp_drv.full_refresh = 0;
    disp_drv.draw_buf = &disp_buf;
    lv_disp_t *display = lv_disp_drv_register(&disp_drv);
    if (display == NULL) {
        ESP_LOGE(TAG, "%s", kLvglDisplayRegisterFailedLog);
        ReleaseLvglInitResources(NULL, buffer1, buffer2);
        return false;
    }

    lvgl_tick_last_us = esp_timer_get_time();

    TaskHandle_t task_handle = xTaskCreateStaticPinnedToCore(Lvgl_port_task,
                                                              kLvglTaskName,
                                                              kLvglTaskStackBytes,
                                                              NULL,
                                                              kLvglTaskPriority,
                                                              lvgl_task_stack,
                                                              &lvgl_task_storage,
                                                              kLvglTaskCore);
    if (task_handle == NULL) {
        ESP_LOGE(TAG, "%s", kLvglTaskCreateFailedLog);
        ReleaseLvglInitResources(display, buffer1, buffer2);
        return false;
    }
    lvgl_task_handle = task_handle;
    return true;
}
