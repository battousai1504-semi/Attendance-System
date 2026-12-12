#include "harness.h"
#include "storage/config.h"

static config_values_t sample(const char *ssid)
{
    config_values_t values;
    memset(&values, 0, sizeof(values));
    snprintf(values.wifi_ssid, sizeof(values.wifi_ssid), "%s", ssid);
    snprintf(values.wifi_password, sizeof(values.wifi_password), "password-1");
    snprintf(values.cloud_url, sizeof(values.cloud_url),
             "https://script.google.com/macros/s/AKfycbTEST/exec");
    snprintf(values.device_id, sizeof(values.device_id), "robot-01");
    snprintf(values.device_secret, sizeof(values.device_secret),
             "0123456789abcdef0123456789abcdef");
    return values;
}

void test_config(void)
{
    /* A record written by v3 firmware decodes unchanged. */
    config_record_t record;
    CHECK_INT(test_read_fixture("device_config_record_gen5.bin", &record, sizeof(record)),
              sizeof(record));
    CHECK(config_record_valid(&record));
    CHECK_INT(record.generation, 5);
    CHECK_STR(record.values.wifi_ssid, "Fixture WiFi");
    CHECK_STR(record.values.device_id, "robot-01");
    CHECK_STR(record.values.cloud_url, "https://script.google.com/macros/s/AKfycbFIXTURE/exec");
    config_record_t rebuilt;
    CHECK(config_record_prepare(&record.values, 5, &rebuilt));
    CHECK(memcmp(&rebuilt, &record, sizeof(record)) == 0);
    record.values.wifi_ssid[0] ^= 1;
    CHECK(!config_record_valid(&record));

    /* Validation. */
    config_values_t values = sample("School");
    CHECK(config_values_valid(&values));
    values.wifi_password[3] = '\0';
    CHECK(!config_values_valid(&values)); /* 1..7 characters */
    values.wifi_password[0] = '\0';
    CHECK(config_values_valid(&values)); /* open network */
    values = sample("School");
    snprintf(values.cloud_url, sizeof(values.cloud_url), "https://example.com/exec");
    CHECK(!config_values_valid(&values));
    values = sample("School");
    snprintf(values.device_id, sizeof(values.device_id), "robot 01");
    CHECK(!config_values_valid(&values));
    values = sample("School");
    values.device_secret[20] = '\0';
    CHECK(!config_values_valid(&values));

    CHECK_INT(config_choose_slot(CONFIG_SLOT_NONE, true, 3, true, 4), 1);
    CHECK_INT(config_choose_slot(0, true, 3, true, 4), 0);
    CHECK_INT(config_choose_slot(1, true, 3, false, 4), 0);
    CHECK_INT(config_choose_slot(CONFIG_SLOT_NONE, false, 0, false, 0), CONFIG_SLOT_NONE);

    /* A/B store. */
    kv_fake_reset();
    const kv_t *kv = kv_fake();
    config_values_t loaded;
    config_status_t status;
    CHECK_INT(config_load(kv, &loaded, &status), ESP_ERR_NOT_FOUND);
    CHECK(!status.configured);

    values = sample("First");
    CHECK_INT(config_save(kv, &values, &status), ESP_OK);
    CHECK_INT(status.generation, 1);
    CHECK_INT(status.active_slot, 0); /* first save lands in slot A, as in v3 */
    CHECK(!status.rollback_available);

    values = sample("Second");
    CHECK_INT(config_save(kv, &values, &status), ESP_OK);
    CHECK_INT(status.generation, 2);
    CHECK_INT(status.active_slot, 1);
    CHECK(status.rollback_available);
    CHECK_INT(config_load(kv, &loaded, NULL), ESP_OK);
    CHECK_STR(loaded.wifi_ssid, "Second");

    CHECK_INT(config_rollback(kv, &status), ESP_OK);
    CHECK_INT(config_load(kv, &loaded, NULL), ESP_OK);
    CHECK_STR(loaded.wifi_ssid, "First");

    /* A bad flash write is detected and the active slot stays in force. */
    values = sample("Broken");
    kv_fake_corrupt_next_blob();
    CHECK_INT(config_save(kv, &values, &status), ESP_FAIL);
    CHECK_INT(config_load(kv, &loaded, NULL), ESP_OK);
    CHECK_STR(loaded.wifi_ssid, "First");

    CHECK_INT(config_erase(kv), ESP_OK);
    CHECK_INT(config_load(kv, &loaded, NULL), ESP_ERR_NOT_FOUND);
}
