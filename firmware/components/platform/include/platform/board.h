#pragma once

/* Pin map of the ESP32-S3-WROOM N16R8 camera board (Freenove /
 * ESP32S3_EYE-compatible routing). The camera sits on the PCB's FPC
 * connector; only the DFPlayer is wired by hand. */

/* Camera (internal bus) */
#define BOARD_CAM_PWDN   -1
#define BOARD_CAM_RESET  -1
#define BOARD_CAM_XCLK   15
#define BOARD_CAM_SDA     4
#define BOARD_CAM_SCL     5
#define BOARD_CAM_D7     16
#define BOARD_CAM_D6     17
#define BOARD_CAM_D5     18
#define BOARD_CAM_D4     12
#define BOARD_CAM_D3     10
#define BOARD_CAM_D2      8
#define BOARD_CAM_D1      9
#define BOARD_CAM_D0     11
#define BOARD_CAM_VSYNC   6
#define BOARD_CAM_HREF    7
#define BOARD_CAM_PCLK   13

/* Plain status LED next to "IO2" (GPIO48 is a WS2812, not a plain LED). */
#define BOARD_STATUS_LED  2

/* BOOT button; also the ROM download strap, so it is never held in reset. */
#define BOARD_BOOT_BUTTON 0

/* DFPlayer Mini: GPIO41 TX -> 1 kOhm -> RX, GPIO42 RX <- TX. GPIO19/20
 * carry native USB and the console pins are left alone. */
#define BOARD_AUDIO_UART  1
#define BOARD_AUDIO_TX   41
#define BOARD_AUDIO_RX   42
