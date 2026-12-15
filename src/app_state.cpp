#include "app_state.h"

AppShared g_app;

void appInit() {
  if (g_app.mutex == nullptr) {
    g_app.mutex = xSemaphoreCreateMutex();
  }
}

bool appLock(uint32_t timeoutMs) {
  if (g_app.mutex == nullptr) return true;
  return xSemaphoreTake(g_app.mutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void appUnlock() {
  if (g_app.mutex != nullptr) xSemaphoreGive(g_app.mutex);
}
