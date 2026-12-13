#pragma once

/* Host build: log calls only type-check their arguments. */

#include <stdio.h>

#include "esp_err.h"

static inline const char *esp_err_to_name(esp_err_t error)
{
    (void)error;
    return "err";
}

#define HOST_LOG(...) do { if (0) printf(__VA_ARGS__); } while (0)
#define ESP_LOGE(tag, ...) do { (void)(tag); HOST_LOG(__VA_ARGS__); } while (0)
#define ESP_LOGW ESP_LOGE
#define ESP_LOGI ESP_LOGE
#define ESP_LOGD ESP_LOGE
