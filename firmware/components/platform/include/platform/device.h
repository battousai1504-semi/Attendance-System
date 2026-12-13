#pragma once

/* Device services with a host fake: hardware randomness and status LED. */

#include <stdbool.h>
#include <stdint.h>

uint32_t device_random32(void);

void led_init(void);
void led_set(bool on);
/* Blocks for times x 2 x period_ms and leaves the LED in its previous state. */
void led_blink(int times, int period_ms);
