#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Per-endpoint settings for the two dimmer controllers (on-board encoder EP1,
 * external encoder EP3), persisted in NVS and exposed to the coordinator as
 * attributes of a manufacturer-specific cluster on each dimmer endpoint.
 *
 * Level with on/off: rotating sends the level control "Step with On/Off"
 * command instead of plain "Step". With on/off, dimming down to the minimum
 * turns the light off and dimming up from off turns it on; without, rotation
 * only changes the brightness of a light that is already on.
 */

/* Manufacturer-specific cluster holding the dimmer settings (server role). */
#define DIMMER_CONFIG_CLUSTER_ID                0xFC00
/* Boolean, read/write: 1 = level commands "with on/off" (default), 0 = plain. */
#define DIMMER_CONFIG_ATTR_LEVEL_WITH_ON_OFF_ID 0x0000

/** @brief Load the persisted settings from NVS. Call once, after nvs_flash_init(). */
void dimmer_settings_load(void);

/** @brief Whether the dimmer on `endpoint` sends level commands with on/off. */
bool dimmer_settings_level_with_on_off(uint8_t endpoint);

/** @brief Set and persist the level-with-on/off setting for `endpoint`. */
void dimmer_settings_set_level_with_on_off(uint8_t endpoint, bool with_on_off);

#ifdef __cplusplus
}
#endif
