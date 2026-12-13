#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include "api.h"
#include "connect_job.h"
#include "net/wifi_link.h"
#include "platform/clock.h"
#include "portal/captive_dns.h"
#include "portal/portal.h"

#define HOME_URL "http://192.168.4.1/"

static const char *TAG = "portal";
static const uint8_t AP_IP[4] = {192, 168, 4, 1}; /* esp_netif's default */
static portal_config_t s_config;
static httpd_handle_t s_server;

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static portal_capture_request_t s_capture_request;
static capture_status_t s_capture_status;
static bool s_finish;
static int64_t s_last_used_s = -1;

/* ---- mailbox ---- */

portal_capture_request_t portal_take_capture_request(void)
{
    taskENTER_CRITICAL(&s_lock);
    const portal_capture_request_t request = s_capture_request;
    s_capture_request = (portal_capture_request_t){0};
    taskEXIT_CRITICAL(&s_lock);
    return request;
}

void portal_publish_capture(const capture_status_t *status)
{
    taskENTER_CRITICAL(&s_lock);
    s_capture_status = *status;
    taskEXIT_CRITICAL(&s_lock);
}

bool portal_take_finish(void)
{
    taskENTER_CRITICAL(&s_lock);
    const bool finish = s_finish;
    s_finish = false;
    taskEXIT_CRITICAL(&s_lock);
    return finish;
}

void api_request_capture(uint16_t student_id, bool force)
{
    taskENTER_CRITICAL(&s_lock);
    s_capture_request =
        (portal_capture_request_t){.start = true, .student_id = student_id, .force = force};
    /* Shown until the loop picks the request up, so the page never reads the
     * result of the previous student. */
    s_capture_status = (capture_status_t){.state = CAPTURE_COUNTDOWN, .student_id = student_id,
                                          .countdown_s = CAPTURE_COUNTDOWN_MS / 1000};
    taskEXIT_CRITICAL(&s_lock);
}

void api_cancel_capture(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_capture_request = (portal_capture_request_t){.cancel = true};
    s_capture_status = (capture_status_t){0};
    taskEXIT_CRITICAL(&s_lock);
}

capture_status_t api_capture_status(void)
{
    taskENTER_CRITICAL(&s_lock);
    const capture_status_t status = s_capture_status;
    taskEXIT_CRITICAL(&s_lock);
    return status;
}

void api_request_finish(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_finish = true;
    taskEXIT_CRITICAL(&s_lock);
}

void api_note_use(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_last_used_s = clock_monotonic_s();
    taskEXIT_CRITICAL(&s_lock);
}

int64_t portal_last_used_s(void)
{
    taskENTER_CRITICAL(&s_lock);
    const int64_t last = s_last_used_s;
    taskEXIT_CRITICAL(&s_lock);
    return last;
}

bool portal_restart_needed(void)
{
    return connect_job_cloud_saved() ||
           (!s_config.uploader_running && (connect_job_state() == CONNECT_SAVED ||
                                           connect_job_state() == CONNECT_SAVED_NO_INTERNET));
}

/* ---- server ---- */

/* Unknown addresses are the phones' connectivity checks (/generate_204,
 * /hotspot-detect.html, ...): redirecting them opens the page. */
static esp_err_t redirect_home(httpd_req_t *request, httpd_err_code_t error)
{
    (void)error;
    httpd_resp_set_status(request, "302 Found");
    httpd_resp_set_hdr(request, "Location", HOME_URL);
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, "Robot", HTTPD_RESP_USE_STRLEN);
}

/* Serve only phones on the robot's own network, never the school's. */
static esp_err_t accept_own_network(httpd_handle_t server, int sock)
{
    (void)server;
    struct sockaddr_storage local;
    socklen_t size = sizeof(local);
    if (getsockname(sock, (struct sockaddr *)&local, &size) != 0) return ESP_FAIL;
    const uint8_t *address =
        local.ss_family == AF_INET6
            ? (const uint8_t *)&((struct sockaddr_in6 *)&local)->sin6_addr + 12 /* v4-mapped */
            : (const uint8_t *)&((struct sockaddr_in *)&local)->sin_addr;
    return memcmp(address, AP_IP, 4) == 0 ? ESP_OK : ESP_FAIL;
}

void portal_init(const portal_config_t *config)
{
    s_config = *config;
}

bool portal_is_open(void)
{
    return s_server != NULL;
}

esp_err_t portal_open(void)
{
    if (s_server != NULL) return ESP_OK;
    esp_err_t error = wifi_link_open_ap(s_config.ap_ssid, s_config.ap_password);
    if (error != ESP_OK) return error;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_uri_handlers = 16;
    config.max_open_sockets = 6;
    config.lru_purge_enable = true;
    config.open_fn = accept_own_network;
    error = httpd_start(&s_server, &config);
    if (error == ESP_OK) error = api_register(s_server, &s_config);
    if (error == ESP_OK) {
        error = httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, redirect_home);
    }
    if (error != ESP_OK) {
        portal_close();
        return error;
    }
    if (captive_dns_start(AP_IP) != ESP_OK) ESP_LOGW(TAG, "Page opens only by address");
    ESP_LOGI(TAG, "Open: network %s, %s", s_config.ap_ssid, HOME_URL);
    return ESP_OK;
}

void portal_close(void)
{
    if (s_server != NULL) {
        captive_dns_stop();
        httpd_stop(s_server);
        s_server = NULL;
        ESP_LOGI(TAG, "Closed");
    }
    wifi_link_close_ap();
}
