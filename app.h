/* HYDRA: a library of liquids for the FM-1, in tune (engine.h). Built on fm1-base (MPL-2.0).
 * This header is the app's half of the contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "HYDRA"
#define APP_SPLASH_RGB RGB(60, 170, 235)
#define APP_SPLASH                       /* app_splash: the dark the intro starts from */
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h): pressure pours */

/* the store: the settings, the panel calibration (the platform's), the patterns (four an object); OBJ_BLE unused */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_PAT0, OBJ_PAT1, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u}

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_splash(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
