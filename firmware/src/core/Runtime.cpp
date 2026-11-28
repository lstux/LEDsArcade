#include "Runtime.h"

Runtime rt;
SemaphoreHandle_t Lock::mtx_ = nullptr;

void Lock::init() {
  if (!mtx_) mtx_ = xSemaphoreCreateRecursiveMutex();
}

Lock::Lock() { xSemaphoreTakeRecursive(mtx_, portMAX_DELAY); }
Lock::~Lock() { xSemaphoreGiveRecursive(mtx_); }
