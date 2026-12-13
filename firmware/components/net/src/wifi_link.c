#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"

#include "net/wifi_link.h"
#include "platform/clock.h"

#define QUICK_RETRIES   5
#define QUICK_RETRY_MS  2000
#define SLOW_RETRY_MS   30000

static const char *TAG = "wifi";
static atomic_bool s_online;
static atomic_llong s_offline_since;
static int s_attempts;
static bool s_sntp_started;
static esp_timer_handle_t s_reconnect_timer;

static void on_time_synced(struct timeval *tv)
{
    (void)tv;
    char stamp[CLOCK_TIMESTAMP_SIZE];
    clock_format(clock_wall_now(), stamp, sizeof(stamp));
    ESP_LOGI(TAG, "Clock set by NTP: %s", stamp);
}

static void start_sntp(void)
{
    if (s_sntp_started) return;
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        3, ESP_SNTP_SERVER_LIST("time.google.com", "pool.ntp.org", "time.cloudflare.com"));
    config.sync_cb = on_time_synced;
    const esp_err_t error = esp_netif_sntp_init(&config);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "SNTP failed to start: %s", esp_err_to_name(error));
        return;
    }
    s_sntp_started = true;
}

#ifdef TEST_DELAY_NTP_S
/* Test-only (-DTEST_DELAY_NTP_S=N): a router whose Internet comes up late. */
static void start_sntp_later(void *argument)
{
    (void)argument;
    start_sntp();
}

static void schedule_sntp(void)
{
    static esp_timer_handle_t timer;
    if (timer != NULL) return;
    const esp_timer_create_args_t args = {.callback = start_sntp_later, .name = "ntp_test"};
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_once(timer, TEST_DELAY_NTP_S * 1000000ULL));
    ESP_LOGW(TAG, "TEST BUILD: NTP starts in %d s", TEST_DELAY_NTP_S);
}
#else
static void schedule_sntp(void) { start_sntp(); }
#endif

static void reconnect(void *argument)
{
    (void)argument;
    esp_wifi_connect();
}

static void on_wifi_event(void *argument, esp_event_base_t base, int32_t id, void *data)
{
    (void)argument;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        if (atomic_exchange(&s_online, false)) {
            atomic_store(&s_offline_since, clock_monotonic_s());
        }
        s_attempts++;
        const int delay_ms = s_attempts <= QUICK_RETRIES ? QUICK_RETRY_MS : SLOW_RETRY_MS;
        ESP_LOGW(TAG, "Disconnected (reason=%d); reconnecting in %d s",
                 event != NULL ? (int)event->reason : -1, delay_ms / 1000);
        esp_timer_stop(s_reconnect_timer);
        esp_timer_start_once(s_reconnect_timer, (uint64_t)delay_ms * 1000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_attempts = 0;
        atomic_store(&s_online, true);
        ESP_LOGI(TAG, "Online (rssi %d dBm)", wifi_link_rssi());
        schedule_sntp();
    }
}

esp_err_t wifi_link_start(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL || ssid[0] == '\0' || strlen(ssid) > 32 ||
        strlen(password) > 63) {
        return ESP_ERR_INVALID_ARG;
    }
    atomic_store(&s_offline_since, clock_monotonic_s());
    const esp_timer_create_args_t timer = {.callback = reconnect, .name = "wifi_reconnect"};
    esp_err_t error = esp_timer_create(&timer, &s_reconnect_timer);
    if (error != ESP_OK) return error;
    if (esp_netif_create_default_wifi_sta() == NULL) return ESP_ERR_NO_MEM;
    error = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
    if (error == ESP_OK) {
        error = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL);
    }
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (error == ESP_OK) error = esp_wifi_init(&init);
    if (error == ESP_OK) error = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (error == ESP_OK) error = esp_wifi_set_mode(WIFI_MODE_STA);
    wifi_config_t config = {0};
    strlcpy((char *)config.sta.ssid, ssid, sizeof(config.sta.ssid));
    strlcpy((char *)config.sta.password, password, sizeof(config.sta.password));
    config.sta.threshold.authmode = password[0] == '\0' ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.pmf_cfg.capable = true;
    if (error == ESP_OK) error = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (error == ESP_OK) error = esp_wifi_start();
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi failed to start: %s", esp_err_to_name(error));
        return error;
    }
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    ESP_LOGI(TAG, "Joining the configured network");
    return ESP_OK;
}

bool wifi_link_online(void)
{
    return atomic_load(&s_online);
}

int wifi_link_rssi(void)
{
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : -127;
}

int64_t wifi_link_offline_s(void)
{
    return wifi_link_online() ? 0 : clock_monotonic_s() - atomic_load(&s_offline_since);
}
