#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "net/cloud_client.h"

#define TIMEOUT_MS 30000

static const char *TAG = "cloud";
static const char TRUSTED_REDIRECT[] = "https://script.googleusercontent.com/";

extern const uint8_t ca_pem_start[] asm("_binary_google_tls_intermediates_pem_start");
extern const uint8_t ca_pem_end[] asm("_binary_google_tls_intermediates_pem_end");

typedef struct {
    cloud_response_t *response;
    char location[384];
    bool truncated;
    bool redirect_rejected;
} exchange_t;

static SemaphoreHandle_t request_mutex(void)
{
    static StaticSemaphore_t storage;
    static SemaphoreHandle_t mutex;
    static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    if (mutex == NULL) {
        taskENTER_CRITICAL(&lock);
        if (mutex == NULL) mutex = xSemaphoreCreateMutexStatic(&storage);
        taskEXIT_CRITICAL(&lock);
    }
    return mutex;
}

void cloud_client_lock(void)
{
    xSemaphoreTake(request_mutex(), portMAX_DELAY);
}

void cloud_client_unlock(void)
{
    xSemaphoreGive(request_mutex());
}

static void follow_redirect(esp_http_client_handle_t client, exchange_t *exchange)
{
    if (strncmp(exchange->location, TRUSTED_REDIRECT, sizeof(TRUSTED_REDIRECT) - 1) != 0) {
        exchange->redirect_rejected = true;
        ESP_LOGE(TAG, "Untrusted redirect; deploy the web app with access 'Anyone'");
        return;
    }
    const int status = esp_http_client_get_status_code(client);
    esp_err_t error = ESP_OK;
    if (status == 301 || status == 302 || status == 303) {
        error = esp_http_client_set_method(client, HTTP_METHOD_GET);
        if (error == ESP_OK) error = esp_http_client_set_post_field(client, NULL, 0);
    }
    if (error == ESP_OK) error = esp_http_client_set_redirection(client);
    if (error != ESP_OK) {
        exchange->redirect_rejected = true;
        ESP_LOGE(TAG, "Cannot follow HTTP %d redirect: %s", status, esp_err_to_name(error));
    }
}

static esp_err_t on_event(esp_http_client_event_t *event)
{
    exchange_t *exchange = event->user_data;
    cloud_response_t *response = exchange->response;
    switch (event->event_id) {
        case HTTP_EVENT_ON_STATUS_CODE:
            response->length = 0;
            response->body[0] = '\0';
            response->json = false;
            exchange->truncated = false;
            exchange->location[0] = '\0';
            break;
        case HTTP_EVENT_ON_HEADER:
            if (event->header_key == NULL || event->header_value == NULL) break;
            if (strcasecmp(event->header_key, "Content-Type") == 0) {
                const char *value = event->header_value;
                while (*value == ' ') value++;
                response->json = strncasecmp(value, "application/json", 16) == 0;
            } else if (strcasecmp(event->header_key, "Location") == 0) {
                snprintf(exchange->location, sizeof(exchange->location), "%s",
                         event->header_value);
            }
            break;
        case HTTP_EVENT_REDIRECT:
            follow_redirect(event->client, exchange);
            break;
        case HTTP_EVENT_ON_DATA: {
            if (event->data == NULL || event->data_len <= 0) break;
            const size_t room = sizeof(response->body) - response->length - 1;
            const size_t take = (size_t)event->data_len < room ? (size_t)event->data_len : room;
            memcpy(response->body + response->length, event->data, take);
            response->length += take;
            response->body[response->length] = '\0';
            if (take < (size_t)event->data_len) exchange->truncated = true;
            break;
        }
        default:
            break;
    }
    return ESP_OK;
}

esp_err_t cloud_post(const char *url, const char *json, cloud_response_t *response)
{
    if (url == NULL || json == NULL || response == NULL) return ESP_ERR_INVALID_ARG;
    memset(response, 0, sizeof(*response));
    exchange_t exchange = {.response = response};
    const esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = TIMEOUT_MS,
        .disable_auto_redirect = true,
        .max_redirection_count = 5,
        .cert_pem = (const char *)ca_pem_start,
        .cert_len = (size_t)(ca_pem_end - ca_pem_start),
        .event_handler = on_event,
        .user_data = &exchange,
    };
    cloud_client_lock();
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        cloud_client_unlock();
        return ESP_ERR_NO_MEM;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, json, (int)strlen(json));
    const int64_t started = esp_timer_get_time();
    const esp_err_t error = esp_http_client_perform(client);
    response->latency_ms = (uint32_t)((esp_timer_get_time() - started) / 1000);
    response->http_status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    cloud_client_unlock();
    response->complete = error == ESP_OK && !exchange.truncated && !exchange.redirect_rejected &&
                         response->http_status >= 200 && response->http_status < 300;
    return error;
}
