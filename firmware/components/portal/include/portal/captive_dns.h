#pragma once

/* Answers every name with the robot's address, which makes phones open the
 * setup page by themselves ("Sign in to network"). */

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Pure: builds the reply to one query; 0 = ignore the packet. */
size_t captive_dns_reply(const uint8_t *query, size_t length, const uint8_t ip[4], uint8_t *out,
                         size_t out_size);

esp_err_t captive_dns_start(const uint8_t ip[4]);
void captive_dns_stop(void);
