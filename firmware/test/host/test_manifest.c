#include "harness.h"
#include "ota/manifest.h"

#define SHA "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
#define MANIFEST(version, url, size, sha) \
    "{\"ok\":true,\"available\":true,\"version\":\"" version "\",\"url\":\"" url \
    "\",\"size\":" size ",\"sha256\":\"" sha "\"}"

void test_manifest(void)
{
    ota_manifest_t manifest;
    CHECK(ota_manifest_parse("{\"ok\":true,\"available\":false}", "4.0.0", &manifest));
    CHECK(!manifest.available);

    CHECK(ota_manifest_parse(MANIFEST("4.0.1", "https:\\/\\/host\\/fw.bin", "4725520", SHA),
                             "4.0.0", &manifest));
    CHECK(manifest.available);
    CHECK_STR(manifest.version, "4.0.1");
    CHECK_STR(manifest.url, "https://host/fw.bin");
    CHECK_INT(manifest.size, 4725520);
    CHECK_INT(manifest.sha256[0], 0x00);
    CHECK_INT(manifest.sha256[1], 0x11);
    CHECK_INT(manifest.sha256[31], 0xff);

    /* Already running it. */
    CHECK(ota_manifest_parse(MANIFEST("4.0.1", "https://h/f", "100", SHA), "4.0.1", &manifest));
    CHECK(!manifest.available);

    CHECK(!ota_manifest_parse(MANIFEST("4.0.1", "http://h/f", "100", SHA), "4.0.0", &manifest));
    CHECK(!ota_manifest_parse(MANIFEST("4.0.1", "https://h/f", "0", SHA), "4.0.0", &manifest));
    CHECK(!ota_manifest_parse(MANIFEST("4.0.1", "https://h/f", "6291457", SHA), "4.0.0", &manifest));
    CHECK(!ota_manifest_parse(MANIFEST("4.0.1", "https://h/f", "-5", SHA), "4.0.0", &manifest));
    CHECK(!ota_manifest_parse(MANIFEST("4.0.1", "https://h/f", "100", "abc"), "4.0.0", &manifest));
    CHECK(!ota_manifest_parse("{\"ok\":false,\"error\":\"busy\"}", "4.0.0", &manifest));
    CHECK(!ota_manifest_parse("{\"ok\":true}", "4.0.0", &manifest));
    CHECK(!ota_manifest_parse("not json", "4.0.0", &manifest));
}
