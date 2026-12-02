#include "dimmer_settings.h"

#include <stdio.h>

#include "esp_log.h"
#include "nvs.h"

#include "device_config.h"

static const char *TAG = "DIMMER_SETTINGS";

#define DIMMER_NVS_NS "dimmer"

// Indexed by dimmer: 0 = on-board encoder (EP1), 1 = external encoder (EP3).
// Written by the Zigbee task, read by the encoder tasks; a single bool needs no lock.
static volatile bool s_level_with_on_off[2] = { true, true };

static int dimmer_index(uint8_t endpoint)
{
    switch (endpoint) {
    case HA_ONOFF_SWITCH_ENDPOINT: return 0;
    case HA_EXT_ENCODER_ENDPOINT:  return 1;
    default:                       return -1;
    }
}

// NVS key per endpoint, e.g. "lvl_onoff_1".
static void level_key(uint8_t endpoint, char *key, size_t len)
{
    snprintf(key, len, "lvl_onoff_%u", endpoint);
}

void dimmer_settings_load(void)
{
    const uint8_t endpoints[] = { HA_ONOFF_SWITCH_ENDPOINT, HA_EXT_ENCODER_ENDPOINT };
    nvs_handle_t h;
    bool opened = nvs_open(DIMMER_NVS_NS, NVS_READONLY, &h) == ESP_OK;   // fails until first write
    for (size_t i = 0; i < sizeof(endpoints); i++) {
        uint8_t v = 1;   // default: with on/off
        if (opened) {
            char key[16];
            level_key(endpoints[i], key, sizeof(key));
            nvs_get_u8(h, key, &v);   // leaves v == default if the key is missing
        }
        s_level_with_on_off[dimmer_index(endpoints[i])] = v != 0;
        ESP_LOGI(TAG, "EP%u level commands %s", endpoints[i], v ? "with on/off" : "without on/off");
    }
    if (opened) {
        nvs_close(h);
    }
}

bool dimmer_settings_level_with_on_off(uint8_t endpoint)
{
    int i = dimmer_index(endpoint);
    return i < 0 ? true : s_level_with_on_off[i];
}

void dimmer_settings_set_level_with_on_off(uint8_t endpoint, bool with_on_off)
{
    int i = dimmer_index(endpoint);
    if (i < 0) {
        return;
    }
    s_level_with_on_off[i] = with_on_off;

    char key[16];
    level_key(endpoint, key, sizeof(key));
    nvs_handle_t h;
    if (nvs_open(DIMMER_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, key, with_on_off ? 1 : 0);
        nvs_commit(h);
        nvs_close(h);
    } else {
        ESP_LOGW(TAG, "nvs_open failed persisting %s", key);
    }
    ESP_LOGI(TAG, "EP%u level commands set %s", endpoint, with_on_off ? "with on/off" : "without on/off");
}
