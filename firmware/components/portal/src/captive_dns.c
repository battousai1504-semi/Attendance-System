#include <stdatomic.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include "portal/captive_dns.h"

static atomic_bool s_running;
static uint8_t s_ip[4];

static void dns_task(void *argument)
{
    const int sock = (int)(intptr_t)argument;
    uint8_t query[256];
    uint8_t reply[sizeof(query) + 16];
    while (atomic_load(&s_running)) {
        struct sockaddr_in client;
        socklen_t client_size = sizeof(client);
        const int length = recvfrom(sock, query, sizeof(query), 0, (struct sockaddr *)&client,
                                    &client_size);
        if (length <= 0) continue; /* timeout: look at s_running again */
        const size_t size = captive_dns_reply(query, (size_t)length, s_ip, reply, sizeof(reply));
        if (size > 0) sendto(sock, reply, size, 0, (struct sockaddr *)&client, client_size);
    }
    close(sock);
    vTaskDelete(NULL);
}

esp_err_t captive_dns_start(const uint8_t ip[4])
{
    memcpy(s_ip, ip, 4);
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) return ESP_FAIL;
    const int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    const struct timeval timeout = {.tv_sec = 1};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons(53)};
    memcpy(&address.sin_addr.s_addr, ip, 4); /* the robot's own network only */
    atomic_store(&s_running, true);
    if (bind(sock, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        xTaskCreate(dns_task, "captive_dns", 3072, (void *)(intptr_t)sock, 3, NULL) != pdPASS) {
        atomic_store(&s_running, false);
        close(sock);
        return ESP_FAIL;
    }
    return ESP_OK;
}

void captive_dns_stop(void)
{
    atomic_store(&s_running, false);
    vTaskDelay(pdMS_TO_TICKS(1100)); /* the task frees port 53 within its timeout */
}
