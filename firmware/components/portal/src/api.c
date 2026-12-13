/* JSON API of the setup page. Requests are form-encoded. Every answer has
 * "ok"; failures add "error", a code the page translates for the teacher.
 * Secrets are never sent back. */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "api.h"
#include "audio/audio.h"
#include "connect_job.h"
#include "net/wifi_link.h"
#include "platform/text.h"
#include "storage/config.h"
#include "storage/settings.h"

#define SCAN_RESULTS 12

static portal_config_t s_config;

extern const char page_start[] asm("_binary_setup_html_start");

/* ---- helpers ---- */

typedef struct {
    char *text;
    size_t size;
    size_t length;
    bool ok;
} json_t;

static json_t json_new(size_t size)
{
    json_t json = {.text = malloc(size), .size = size};
    json.ok = json.text != NULL;
    return json;
}

static void put(json_t *json, const char *format, ...)
{
    if (!json->ok) return;
    va_list args;
    va_start(args, format);
    const int written =
        vsnprintf(json->text + json->length, json->size - json->length, format, args);
    va_end(args);
    json->ok = written >= 0 && (size_t)written < json->size - json->length;
    if (json->ok) json->length += (size_t)written;
}

static void put_text(json_t *json, const char *value)
{
    json->ok = json->ok && text_json_append_string(json->text, json->size, &json->length, value);
}

static esp_err_t send_json(httpd_req_t *request, json_t *json)
{
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t error = json->ok ? httpd_resp_send(request, json->text, json->length)
                                     : httpd_resp_send_500(request);
    free(json->text);
    return error;
}

static esp_err_t send_result(httpd_req_t *request, const char *error_code, size_t line)
{
    json_t json = json_new(96);
    if (error_code == NULL) put(&json, "{\"ok\":true}");
    else put(&json, "{\"ok\":false,\"error\":\"%s\",\"line\":%u}", error_code, (unsigned)line);
    return send_json(request, &json);
}

static esp_err_t send_ok(httpd_req_t *request) { return send_result(request, NULL, 0); }

/* Whole request body, NUL-terminated, or NULL. Caller frees. */
static char *read_body(httpd_req_t *request, size_t limit)
{
    if (request->content_len > limit) return NULL;
    char *body = calloc(request->content_len + 1, 1);
    size_t total = 0;
    while (body != NULL && total < request->content_len) {
        const int got = httpd_req_recv(request, body + total, request->content_len - total);
        if (got <= 0) {
            free(body);
            return NULL;
        }
        total += (size_t)got;
    }
    return body;
}

static int form_number(const char *body, const char *key)
{
    char text[8];
    if (!text_form_get(body, key, text, sizeof(text))) return -1;
    char *end = NULL;
    const long value = strtol(text, &end, 10);
    return end != text && *end == '\0' && value >= 0 && value <= UINT16_MAX ? (int)value : -1;
}

/* ---- reading ---- */

static esp_err_t get_page(httpd_req_t *request)
{
    api_note_use();
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, page_start, HTTPD_RESP_USE_STRLEN);
}

static void put_capture(json_t *json)
{
    static const char *const states[] = {"idle", "countdown", "taking", "done", "failed",
                                         "lookalike"};
    static const char *const hints[] = {"", "no_face", "many_faces", "too_far", "camera",
                                        "not_saved"};
    const capture_status_t status = api_capture_status();
    put(json, "\"capture\":{\"state\":\"%s\",\"hint\":\"%s\",\"id\":%u,\"photos\":%d,"
              "\"countdown\":%d,\"lookalike\":%u}",
        states[status.state], hints[status.hint], (unsigned)status.student_id, status.photos,
        status.countdown_s, (unsigned)status.lookalike);
}

static esp_err_t get_state(httpd_req_t *request)
{
    api_note_use();
    config_values_t *config = malloc(sizeof(*config));
    if (config == NULL) return httpd_resp_send_500(request);
    const bool configured = config_load(s_config.kv, config, NULL) == ESP_OK;
    char ssid[33];
    wifi_link_ssid(ssid);
    const classroom_counts_t counts = classroom_counts(s_config.room);
    json_t json = json_new(768);
    put(&json, "{\"ok\":true,\"configured\":%s,\"online\":%s,\"rssi\":%d,\"ssid\":",
        configured ? "true" : "false", wifi_link_online() ? "true" : "false", wifi_link_rssi());
    put_text(&json, ssid);
    put(&json, ",\"connect\":\"%s\",\"students\":%d,\"enrolled\":%d,\"audio\":%s,\"device\":",
        connect_job_code(connect_job_state()), counts.students, counts.enrolled,
        audio_current().enabled ? "true" : "false");
    put_text(&json, configured ? config->device_id : "");
    put(&json, ",\"speaker\":%s,\"version\":", audio_module_responding() ? "true" : "false");
    put_text(&json, s_config.firmware_version);
    put(&json, ",");
    put_capture(&json);
    put(&json, "}");
    free(config);
    return send_json(request, &json);
}

typedef struct {
    json_t *json;
    bool first;
} list_t;

static void put_student(const student_t *student, int photos, void *context)
{
    list_t *list = context;
    put(list->json, "%s{\"id\":%u,\"photos\":%d,\"name\":", list->first ? "" : ",",
        (unsigned)student->id, photos);
    put_text(list->json, student->name);
    put(list->json, ",\"class\":");
    put_text(list->json, student->class_name);
    put(list->json, "}");
    list->first = false;
}

static esp_err_t get_students(httpd_req_t *request)
{
    api_note_use();
    json_t json = json_new(8192);
    list_t list = {.json = &json, .first = true};
    put(&json, "{\"ok\":true,\"students\":[");
    classroom_for_each(s_config.room, put_student, &list);
    put(&json, "]}");
    return send_json(request, &json);
}

static esp_err_t get_networks(httpd_req_t *request)
{
    api_note_use();
    wifi_network_t networks[SCAN_RESULTS];
    const int count = wifi_link_scan(networks, SCAN_RESULTS);
    json_t json = json_new(1536);
    put(&json, "{\"ok\":true,\"networks\":[");
    for (int i = 0; i < count; i++) {
        put(&json, "%s{\"rssi\":%d,\"open\":%s,\"ssid\":", i == 0 ? "" : ",", networks[i].rssi,
            networks[i].open ? "true" : "false");
        put_text(&json, networks[i].ssid);
        put(&json, "}");
    }
    put(&json, "]}");
    return send_json(request, &json);
}

/* ---- Wi-Fi and cloud ---- */

/* Overwrites field when the form has a non-empty value. Returns false when
 * the value does not fit; *changed is set when it differs. */
static bool take_field(const char *body, const char *key, char *field, size_t size, bool *changed)
{
    char raw[CONFIG_CLOUD_URL_MAX + 2];
    if (!text_form_get(body, key, raw, sizeof(raw))) return true;
    if (raw[0] == '\0') return true;
    if (strlen(raw) >= size) return false;
    if (strcmp(raw, field) != 0) *changed = true;
    memset(field, 0, size);
    strcpy(field, raw);
    return true;
}

static const char *start_connecting(const char *body, config_values_t *config)
{
    char ssid[CONFIG_WIFI_SSID_MAX + 1];
    const bool configured = config_load(s_config.kv, config, NULL) == ESP_OK;
    if (!configured) memset(config, 0, sizeof(*config));
    if (!text_form_get(body, "ssid", ssid, sizeof(ssid)) || ssid[0] == '\0') return "invalid";
    /* A known network keeps its password unless a new one is typed. */
    if (strcmp(ssid, config->wifi_ssid) != 0) {
        memset(config->wifi_ssid, 0, sizeof(config->wifi_ssid));
        memset(config->wifi_password, 0, sizeof(config->wifi_password));
        strcpy(config->wifi_ssid, ssid);
    }
    bool wifi_changed = false;
    bool cloud_changed = !configured;
    if (!take_field(body, "password", config->wifi_password, sizeof(config->wifi_password),
                    &wifi_changed) ||
        !take_field(body, "url", config->cloud_url, sizeof(config->cloud_url), &cloud_changed) ||
        !take_field(body, "device", config->device_id, sizeof(config->device_id),
                    &cloud_changed) ||
        !take_field(body, "secret", config->device_secret, sizeof(config->device_secret),
                    &cloud_changed) ||
        !config_values_valid(config)) {
        return "invalid";
    }
    return connect_job_start(s_config.kv, config, cloud_changed, s_config.firmware_version)
               ? NULL : "busy";
}

static esp_err_t post_connect(httpd_req_t *request)
{
    api_note_use();
    char *body = read_body(request, 2048);
    config_values_t *config = malloc(sizeof(*config));
    const char *error = body == NULL || config == NULL ? "invalid" : start_connecting(body, config);
    free(body);
    free(config);
    return send_result(request, error, 0);
}

/* ---- students ---- */

static esp_err_t post_capture(httpd_req_t *request)
{
    api_note_use();
    char *body = read_body(request, 64);
    if (body == NULL) return send_result(request, "invalid", 0);
    const int id = form_number(body, "id");
    const bool force = form_number(body, "force") == 1;
    free(body);
    if (id == 0) {
        api_cancel_capture();
        return send_ok(request);
    }
    student_t student;
    if (id < 0 || !classroom_student(s_config.room, (uint16_t)id, &student)) {
        return send_result(request, "unknown_student", 0);
    }
    api_request_capture((uint16_t)id, force);
    return send_ok(request);
}

static esp_err_t post_forget(httpd_req_t *request)
{
    api_note_use();
    char *body = read_body(request, 64);
    const int id = body == NULL ? -1 : form_number(body, "id");
    free(body);
    if (id <= 0 || classroom_forget(s_config.room, (uint16_t)id) != ESP_OK) {
        return send_result(request, "unknown_student", 0);
    }
    return send_ok(request);
}

static esp_err_t post_erase(httpd_req_t *request)
{
    api_note_use();
    char confirm[8] = "";
    char *body = read_body(request, 64);
    const bool confirmed = body != NULL && text_form_get(body, "confirm", confirm, sizeof(confirm)) &&
                           strcmp(confirm, "XOA") == 0;
    free(body);
    if (!confirmed) return send_result(request, "invalid", 0);
    return send_result(request, classroom_forget_all(s_config.room) == ESP_OK ? NULL : "not_saved",
                       0);
}

/* Body: the class list text itself. */
static esp_err_t post_roster(httpd_req_t *request)
{
    api_note_use();
    char *body = read_body(request, ROSTER_MAX_BYTES);
    if (body == NULL) return send_result(request, "roster_too_large", 0);
    roster_error_t parse_error;
    size_t line = 0;
    const roster_update_t result = classroom_set_roster(s_config.room, body, request->content_len,
                                                        &parse_error, &line);
    free(body);
    switch (result) {
        case ROSTER_UPDATE_OK: return send_ok(request);
        case ROSTER_UPDATE_INVALID: return send_result(request, roster_error_code(parse_error), line);
        case ROSTER_UPDATE_CONFLICT: return send_result(request, "roster_conflict", line);
        default: return send_result(request, "not_saved", 0);
    }
}

/* ---- sound and finishing ---- */

static esp_err_t post_audio(httpd_req_t *request)
{
    api_note_use();
    char *body = read_body(request, 64);
    if (body == NULL) return send_result(request, "invalid", 0);
    const int enabled = form_number(body, "enabled");
    const int track = form_number(body, "track");
    free(body);
    if (enabled == 0 || enabled == 1) {
        audio_settings_t settings = audio_current();
        settings.enabled = enabled == 1;
        if (audio_settings_save(s_config.kv, &settings) != ESP_OK) {
            return send_result(request, "not_saved", 0);
        }
        audio_apply(&settings);
    }
    if (track > 0 && audio_play_track((uint16_t)track) != ESP_OK) {
        return send_result(request, "audio_off", 0);
    }
    return send_ok(request);
}

static esp_err_t post_finish(httpd_req_t *request)
{
    api_note_use();
    config_values_t *config = malloc(sizeof(*config));
    const bool configured = config != NULL && config_load(s_config.kv, config, NULL) == ESP_OK;
    free(config);
    if (!configured) return send_result(request, "no_wifi", 0);
    if (classroom_counts(s_config.room).enrolled == 0) return send_result(request, "no_faces", 0);
    const esp_err_t error = send_ok(request);
    api_request_finish();
    return error;
}

esp_err_t api_register(httpd_handle_t server, const portal_config_t *config)
{
    s_config = *config;
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = get_page},
        {.uri = "/api/state", .method = HTTP_GET, .handler = get_state},
        {.uri = "/api/students", .method = HTTP_GET, .handler = get_students},
        {.uri = "/api/networks", .method = HTTP_GET, .handler = get_networks},
        {.uri = "/api/connect", .method = HTTP_POST, .handler = post_connect},
        {.uri = "/api/capture", .method = HTTP_POST, .handler = post_capture},
        {.uri = "/api/forget", .method = HTTP_POST, .handler = post_forget},
        {.uri = "/api/erase", .method = HTTP_POST, .handler = post_erase},
        {.uri = "/api/roster", .method = HTTP_POST, .handler = post_roster},
        {.uri = "/api/audio", .method = HTTP_POST, .handler = post_audio},
        {.uri = "/api/finish", .method = HTTP_POST, .handler = post_finish},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        const esp_err_t error = httpd_register_uri_handler(server, &routes[i]);
        if (error != ESP_OK) return error;
    }
    return ESP_OK;
}
