// 用 std::mutex 实现的互斥信号量桩，让多线程测试真实地检验锁的互斥性。
#pragma once

#include "FreeRTOS.h"

#include <mutex>

struct StaticSemaphore_t {
    std::mutex mutex;
};
using SemaphoreHandle_t = StaticSemaphore_t *;

inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *storage)
{
    return storage;
}

inline BaseType_t xSemaphoreTake(SemaphoreHandle_t handle, TickType_t)
{
    handle->mutex.lock();
    return pdTRUE;
}

inline BaseType_t xSemaphoreGive(SemaphoreHandle_t handle)
{
    handle->mutex.unlock();
    return pdTRUE;
}
