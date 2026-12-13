#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "net/wifi_link.h"
#include "platform/clock.h"

#define QUICK_RETRIES  5
#define QUICK_RETRY_MS 2000
#define SLOW_RETRY_MS  30000
#define SCAN_MAX       24

#define TRIAL_ONLINE BIT0
#define TRIAL_FAILED BIT1

static const char *TAG = "wifi";
static atomic_bool s_online;
static atomic_llong s_offline_since;
static atomic_int s_ap_clients;
static atomic_int s_last_reason;
static atomic_bool s_trial;   /* wifi_link_try decides about reconnecting */
static atomic_bool s_joined;  /* a network is configured */
static int s_attempts;
static bool s_sntp_started;
static esp_timer_handle_t s_reconnect_timer;
static EventGroupHandle_t s_trial_events;

/* ---- clock ---- */

static void on_time_synced(struct timeval *tv)
{
    (void)tv;
    char stamp[CLOCK_TIMESTAMP_SIZE];
    clock_format(clock_wall_now(), stamp, sizeof(stamp));
    ESP_LOGI(TAG, "Clock set by NTP: %s", stamp);
}

static void start_sntp(void *argument)
{
    (void)argument;
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        3, ESP_SNTP_SERVER_LIST("time.google.com", "pool.ntp.org", "time.cloudflare.com"));
    config.sync_cb = on_time_synced;
    const esp_err_t error = esp_netif_sntp_init(&config);
    if (error != ESP_OK) ESP_LOGE(TAG, "SNTP failed to start: %s", esp_err_to_name(error));
}

static void on_first_online(void)
{
    if (s_sntp_started) return;
    s_sntp_started = true;
#ifdef TEST_DELAY_NTP_S
    /* Test-only (-DTEST_DELAY_NTP_S=N): a router whose Internet comes up late. */
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t args = {.callback = start_sntp, .name = "ntp_test"};
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_once(timer, TEST_DELAY_NTP_S * 1000000ULL));
    ESP_LOGW(TAG, "TEST BUILD: NTP starts in %d s", TEST_DELAY_NTP_S);
#else
    start_sntp(NULL);
#endif
}

/* ---- station ---- */

static void schedule_reconnect(int delay_ms)
{
    esp_timer_stop(s_reconnect_timer);
    esp_timer_start_once(s_reconnect_timer, (uint64_t)delay_ms * 1000);
}

static void reconnect(void *argument)
{
    (void)argument;
    if (atomic_load(&s_trial) || !atomic_load(&s_joined)) return;
    /* Searching for the school network takes the radio off the setup page's
     * channel and would drop the teacher's phone. */
    if (atomic_load(&s_ap_clients) > 0) {
        schedule_reconnect(SLOW_RETRY_MS);
        return;
    }
    esp_wifi_connect();
}

static void on_disconnected(const wifi_event_sta_disconnected_t *event)
{
    atomic_store(&s_last_reason, event->reason);
    if (atomic_exchange(&s_online, false)) atomic_store(&s_offline_since, clock_monotonic_s());
    if (atomic_load(&s_trial)) {
        xEventGroupSetBits(s_trial_events, TRIAL_FAILED);
        return;
    }
    if (!atomic_load(&s_joined)) return;
    s_attempts++;
    const int delay_ms = s_attempts <= QUICK_RETRIES ? QUICK_RETRY_MS : SLOW_RETRY_MS;
    ESP_LOGW(TAG, "Disconnected (reason=%d); reconnecting in %d s", (int)event->reason,
             delay_ms / 1000);
    schedule_reconnect(delay_ms);
}

static void on_event(void *argument, esp_event_base_t base, int32_t id, void *data)
{
    (void)argument;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_attempts = 0;
        atomic_store(&s_online, true);
        ESP_LOGI(TAG, "Online (rssi %d dBm)", wifi_link_rssi());
        on_first_online();
        xEventGroupSetBits(s_trial_events, TRIAL_ONLINE);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        on_disconnected(data);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        atomic_fetch_add(&s_ap_clients, 1);
        ESP_LOGI(TAG, "Phone joined the setup network");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (atomic_load(&s_ap_clients) > 0) atomic_fetch_sub(&s_ap_clients, 1);
    }
}

esp_err_t wifi_link_init(void)
{
    s_trial_events = xEventGroupCreate();
    if (s_trial_events == NULL) return ESP_ERR_NO_MEM;
    atomic_store(&s_offline_since, clock_monotonic_s());
    const esp_timer_create_args_t timer = {.callback = reconnect, .name = "wifi_reconnect"};
    esp_err_t error = esp_timer_create(&timer, &s_reconnect_timer);
    if (error == ESP_OK) error = esp_netif_init();
    if (error == ESP_OK) error = esp_event_loop_create_default();
    if (error != ESP_OK) return error;
    if (esp_netif_create_default_wifi_sta() == NULL || esp_netif_create_default_wifi_ap() == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    error = esp_wifi_init(&init);
    if (error == ESP_OK) error = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (error == ESP_OK) {
        error = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    }
    if (error == ESP_OK) {
        error = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
    }
    if (error == ESP_OK) error = esp_wifi_set_mode(WIFI_MODE_STA);
    if (error == ESP_OK) error = esp_wifi_start();
    if (error == ESP_OK) esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    return error;
}

static esp_err_t set_station(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL || ssid[0] == '\0' || strlen(ssid) > 32 ||
        strlen(password) > 63) {
        return ESP_ERR_INVALID_ARG;
    }
    wifi_config_t config = {0};
    memcpy(config.sta.ssid, ssid, strlen(ssid));
    memcpy(config.sta.password, password, strlen(password));
    config.sta.threshold.authmode = password[0] == '\0' ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.pmf_cfg.capable = true;
    return esp_wifi_set_config(WIFI_IF_STA, &config);
}

esp_err_t wifi_link_join(const char *ssid, const char *password)
{
    const esp_err_t error = set_station(ssid, password);
    if (error != ESP_OK) return error;
    atomic_store(&s_joined, true);
    s_attempts = 0;
    ESP_LOGI(TAG, "Joining the configured network");
    return esp_wifi_connect();
}

static wifi_join_result_t result_for_reason(int reason)
{
    switch (reason) {
        case WIFI_REASON_AUTH_EXPIRE:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_MIC_FAILURE:
            return WIFI_JOIN_WRONG_PASSWORD;
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
            return WIFI_JOIN_NOT_FOUND;
        default:
            return WIFI_JOIN_FAILED;
    }
}

wifi_join_result_t wifi_link_try(const char *ssid, const char *password, int timeout_s)
{
    wifi_config_t previous;
    const bool had_network = atomic_load(&s_joined) &&
                             esp_wifi_get_config(WIFI_IF_STA, &previous) == ESP_OK;
    atomic_store(&s_trial, true);
    esp_timer_stop(s_reconnect_timer);
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300)); /* let the old link's event pass */

    wifi_join_result_t result = WIFI_JOIN_FAILED;
    const int64_t deadline = clock_monotonic_s() + timeout_s;
    if (set_station(ssid, password) == ESP_OK) {
        /* The first attempt can fail for transient reasons; try three times. */
        for (int attempt = 0; attempt < 3 && clock_monotonic_s() < deadline; attempt++) {
            xEventGroupClearBits(s_trial_events, TRIAL_ONLINE | TRIAL_FAILED);
            if (esp_wifi_connect() != ESP_OK) break;
            const int64_t left_s = deadline - clock_monotonic_s();
            const EventBits_t bits =
                xEventGroupWaitBits(s_trial_events, TRIAL_ONLINE | TRIAL_FAILED, pdFALSE, pdFALSE,
                                    pdMS_TO_TICKS(1000) * (TickType_t)(left_s > 0 ? left_s : 1));
            if (bits & TRIAL_ONLINE) {
                result = WIFI_JOIN_OK;
                break;
            }
            if (bits & TRIAL_FAILED) result = result_for_reason(atomic_load(&s_last_reason));
        }
    }
    if (result == WIFI_JOIN_OK) {
        atomic_store(&s_joined, true);
    } else {
        ESP_LOGW(TAG, "New network failed (reason=%d)", atomic_load(&s_last_reason));
        esp_wifi_disconnect();
        if (had_network) esp_wifi_set_config(WIFI_IF_STA, &previous);
    }
    atomic_store(&s_trial, false);
    if (!wifi_link_online() && had_network) schedule_reconnect(QUICK_RETRY_MS);
    return result;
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

void wifi_link_ssid(char out[33])
{
    wifi_config_t config;
    out[0] = '\0';
    if (atomic_load(&s_joined) && esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK) {
        memcpy(out, config.sta.ssid, 32);
        out[32] = '\0';
    }
}

/* ---- access point ---- */

esp_err_t wifi_link_open_ap(const char *ssid, const char *password)
{
    wifi_config_t config = {.ap = {.channel = 6, .max_connection = 4,
                                   .authmode = WIFI_AUTH_WPA2_PSK}};
    if (strlen(ssid) > 32 || strlen(password) < 8 || strlen(password) > 63) {
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(config.ap.ssid, ssid, strlen(ssid));
    memcpy(config.ap.password, password, strlen(password));
    config.ap.ssid_len = (uint8_t)strlen(ssid);
    atomic_store(&s_ap_clients, 0);
    esp_err_t error = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (error == ESP_OK) error = esp_wifi_set_config(WIFI_IF_AP, &config);
    /* Power save makes phones lose an idle access point. */
    if (error == ESP_OK) esp_wifi_set_ps(WIFI_PS_NONE);
    return error;
}

void wifi_link_close_ap(void)
{
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    atomic_store(&s_ap_clients, 0);
    if (!wifi_link_online() && atomic_load(&s_joined)) schedule_reconnect(QUICK_RETRY_MS);
}

/* ---- scan ---- */

int wifi_link_scan(wifi_network_t *out, int capacity)
{
    /* The radio refuses to scan in the middle of a connection attempt. */
    if (!wifi_link_online()) {
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    wifi_ap_record_t *records = calloc(SCAN_MAX, sizeof(*records));
    uint16_t found = SCAN_MAX;
    int count = 0;
    if (records == NULL || esp_wifi_scan_start(NULL, true) != ESP_OK ||
        esp_wifi_scan_get_ap_records(&found, records) != ESP_OK) {
        found = 0;
    }
    for (int i = 0; i < found && count < capacity; i++) { /* strongest first */
        const char *ssid = (const char *)records[i].ssid;
        bool skip = ssid[0] == '\0';
        for (int k = 0; k < count && !skip; k++) skip = strcmp(out[k].ssid, ssid) == 0;
        if (skip) continue;
        strlcpy(out[count].ssid, ssid, sizeof(out[count].ssid));
        out[count].rssi = records[i].rssi;
        out[count].open = records[i].authmode == WIFI_AUTH_OPEN;
        count++;
    }
    free(records);
    return count;
}
