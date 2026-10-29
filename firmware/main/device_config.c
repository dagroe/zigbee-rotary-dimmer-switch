#include "string.h"
#include "freertos/FreeRTOS.h"
#include "ha/esp_zigbee_ha_standard.h"
#include "device_config.h"
#include "ota_driver.h"
#include "relay_driver.h"
#include "dimmer_settings.h"
#include "version.h"

char modelid[] = { 12, 'E','S','P','_','D','I','M','M','E','R','_','1' };
char manufname[] = { 14, 'D','G',' ','E','l','e','c','t','r','o','n','i','c','s' };
/* ZCL string ([len][chars...]); filled from FW_VERSION_STRING in configure_device. */
char sw_build_version[16];

/* Add the manufacturer-specific dimmer settings cluster (server role, so the
   coordinator can read/write it) to a dimmer endpoint's cluster list. Initial
   values are the persisted settings; writes are handled in the action handler. */
static void add_dimmer_config_cluster(esp_zb_cluster_list_t *cluster_list, uint8_t endpoint)
{
    uint8_t level_with_on_off = dimmer_settings_level_with_on_off(endpoint) ? 1 : 0;
    esp_zb_attribute_list_t *config_cluster = esp_zb_zcl_attr_list_create(DIMMER_CONFIG_CLUSTER_ID);
    esp_zb_custom_cluster_add_custom_attr(config_cluster, DIMMER_CONFIG_ATTR_LEVEL_WITH_ON_OFF_ID,
                                          ESP_ZB_ZCL_ATTR_TYPE_BOOL, ESP_ZB_ZCL_ATTR_ACCESS_READ_WRITE,
                                          &level_with_on_off);
    esp_zb_cluster_list_add_custom_cluster(cluster_list, config_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
}

/* Build a controller endpoint's cluster list: identify + on/off client, and
   (for a full dimmer) level + color client clusters. These are CLIENT clusters
   because the endpoint *commands* a bound light rather than holding state -- the
   same shape as endpoint 1. Used for the external encoder (EP3, with_level_color
   = true) and the external wall switch (EP4, on/off only). A full dimmer also
   gets the dimmer settings cluster for `endpoint`. */
static esp_zb_cluster_list_t *create_controller_cluster_list(uint8_t endpoint, bool with_level_color)
{
    esp_zb_identify_cluster_cfg_t identify_cfg = {
        .identify_time = ESP_ZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE,
    };
    esp_zb_attribute_list_t *identify_cluster = esp_zb_identify_cluster_create(&identify_cfg);

    esp_zb_on_off_cluster_cfg_t on_off_cfg = { .on_off = ESP_ZB_ZCL_ON_OFF_ON_OFF_DEFAULT_VALUE };
    esp_zb_attribute_list_t *on_off_cluster = esp_zb_on_off_cluster_create(&on_off_cfg);

    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_cluster_list_add_identify_cluster(cluster_list, identify_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_on_off_cluster(cluster_list, on_off_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);

    if (with_level_color) {
        esp_zb_level_cluster_cfg_t level_cfg = { .current_level = ESP_ZB_ZCL_LEVEL_CONTROL_CURRENT_LEVEL_DEFAULT_VALUE };
        esp_zb_attribute_list_t *level_cluster = esp_zb_level_cluster_create(&level_cfg);
        esp_zb_cluster_list_add_level_cluster(cluster_list, level_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);

        esp_zb_color_cluster_cfg_t color_cfg;
        color_cfg.current_x = ESP_ZB_ZCL_COLOR_CONTROL_CURRENT_X_DEF_VALUE;
        color_cfg.current_y = ESP_ZB_ZCL_COLOR_CONTROL_CURRENT_Y_DEF_VALUE;
        color_cfg.color_mode = ESP_ZB_ZCL_COLOR_CONTROL_COLOR_MODE_DEFAULT_VALUE;
        color_cfg.options = ESP_ZB_ZCL_COLOR_CONTROL_OPTIONS_DEFAULT_VALUE;
        color_cfg.enhanced_color_mode = ESP_ZB_ZCL_COLOR_CONTROL_ENHANCED_COLOR_MODE_DEFAULT_VALUE;
        color_cfg.color_capabilities = ESP_ZB_ZCL_COLOR_CONTROL_COLOR_CAPABILITIES_DEFAULT_VALUE;
        esp_zb_attribute_list_t *color_cluster = esp_zb_color_control_cluster_create(&color_cfg);
        esp_zb_cluster_list_add_color_control_cluster(cluster_list, color_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);
        add_dimmer_config_cluster(cluster_list, endpoint);
    }
    return cluster_list;
}

void configure_device(void)
{
    /* Basic-cluster SW Build ID = the single-source firmware version string. */
    size_t vlen = strlen(FW_VERSION_STRING);
    sw_build_version[0] = (char)vlen;
    memcpy(&sw_build_version[1], FW_VERSION_STRING, vlen);

    /* initialize Zigbee stack with Zigbee end-device config */
    esp_zb_cfg_t zb_nwk_cfg = ESP_ZB_ZC_CONFIG();
    esp_zb_init(&zb_nwk_cfg);
    esp_zb_set_primary_network_channel_set(ESP_ZB_PRIMARY_CHANNEL_MASK);

    /* set the on-off light device config */
    uint8_t zcl_version, power_source_id, identify_time;
 
    zcl_version = ESP_ZB_ZCL_BASIC_ZCL_VERSION_DEFAULT_VALUE;
    power_source_id = 0x01;//zb_zcl_basic_power_source_e.ZB_ZCL_BASIC_POWER_SOURCE_MAINS_SINGLE_PHASE;
    identify_time = ESP_ZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE;
    /* basic cluster create with fully customized */
    esp_zb_attribute_list_t *esp_zb_basic_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_BASIC);
    esp_zb_basic_cluster_add_attr(esp_zb_basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_ZCL_VERSION_ID, &zcl_version);
    esp_zb_basic_cluster_add_attr(esp_zb_basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_POWER_SOURCE_ID, &power_source_id);
    esp_zb_basic_cluster_add_attr(esp_zb_basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, &modelid[0]);
    esp_zb_basic_cluster_add_attr(esp_zb_basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, &manufname[0]);
    esp_zb_basic_cluster_add_attr(esp_zb_basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_SW_BUILD_ID, &sw_build_version[0]);
    /* identify cluster create with fully customized */
    esp_zb_attribute_list_t *esp_zb_identify_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_IDENTIFY);
    esp_zb_identify_cluster_add_attr(esp_zb_identify_cluster, ESP_ZB_ZCL_ATTR_IDENTIFY_IDENTIFY_TIME_ID, &identify_time);
    /* group cluster create with fully customized */
    // esp_zb_attribute_list_t *esp_zb_groups_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_GROUPS);
    // esp_zb_groups_cluster_add_attr(esp_zb_groups_cluster, ESP_ZB_ZCL_ATTR_GROUPS_NAME_SUPPORT_ID, &test_attr);
    /* scenes cluster create with standard cluster + customized */
    // esp_zb_attribute_list_t *esp_zb_scenes_cluster = esp_zb_scenes_cluster_create(NULL);
    // esp_zb_cluster_update_attr(esp_zb_scenes_cluster, ESP_ZB_ZCL_ATTR_SCENES_NAME_SUPPORT_ID, &test_attr);

    /* on-off cluster create with standard cluster config*/
    esp_zb_on_off_cluster_cfg_t on_off_cfg;
    on_off_cfg.on_off = ESP_ZB_ZCL_ON_OFF_ON_OFF_DEFAULT_VALUE;
    esp_zb_attribute_list_t *esp_zb_on_off_cluster = esp_zb_on_off_cluster_create(&on_off_cfg);

    // switch cluster
    esp_zb_on_off_switch_cluster_cfg_t on_off_switch_cfg;
    on_off_switch_cfg.switch_type = ESP_ZB_ZCL_ON_OFF_SWITCH_CONFIGURATION_SWITCH_TYPE_MULTIFUNCTION;
    on_off_switch_cfg.switch_action = ESP_ZB_ZCL_ON_OFF_SWITCH_CONFIGURATION_SWITCH_ACTIONS_TOGGLE;
    esp_zb_attribute_list_t *esp_zb_on_off_switch_cluster = esp_zb_on_off_switch_config_cluster_create(&on_off_switch_cfg);

    // level control cluster
    esp_zb_level_cluster_cfg_t level_control_cfg;
    level_control_cfg.current_level = ESP_ZB_ZCL_LEVEL_CONTROL_CURRENT_LEVEL_DEFAULT_VALUE;
    esp_zb_attribute_list_t *esp_zb_level_control_cluster = esp_zb_level_cluster_create(&level_control_cfg);

    // color control
    esp_zb_color_cluster_cfg_t color_control_cfg;
    color_control_cfg.current_x = ESP_ZB_ZCL_COLOR_CONTROL_CURRENT_X_DEF_VALUE;
    color_control_cfg.current_y = ESP_ZB_ZCL_COLOR_CONTROL_CURRENT_Y_DEF_VALUE;
    color_control_cfg.color_mode = ESP_ZB_ZCL_COLOR_CONTROL_COLOR_MODE_DEFAULT_VALUE;
    color_control_cfg.options = ESP_ZB_ZCL_COLOR_CONTROL_OPTIONS_DEFAULT_VALUE;
    color_control_cfg.enhanced_color_mode = ESP_ZB_ZCL_COLOR_CONTROL_ENHANCED_COLOR_MODE_DEFAULT_VALUE;
    color_control_cfg.color_capabilities = ESP_ZB_ZCL_COLOR_CONTROL_COLOR_CAPABILITIES_DEFAULT_VALUE;
    esp_zb_attribute_list_t *esp_zb_color_control_cluster = esp_zb_color_control_cluster_create(&color_control_cfg);

    /* create cluster lists for this endpoint */
    esp_zb_cluster_list_t *esp_zb_cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_cluster_list_add_basic_cluster(esp_zb_cluster_list, esp_zb_basic_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    /* update basic cluster in the existed cluster list */
    //esp_zb_cluster_list_update_basic_cluster(esp_zb_cluster_list, esp_zb_basic_cluster_create(NULL), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_identify_cluster(esp_zb_cluster_list, esp_zb_identify_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    // esp_zb_cluster_list_add_groups_cluster(esp_zb_cluster_list, esp_zb_groups_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    // esp_zb_cluster_list_add_scenes_cluster(esp_zb_cluster_list, esp_zb_scenes_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_on_off_cluster(esp_zb_cluster_list, esp_zb_on_off_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);
    esp_zb_cluster_list_add_on_off_switch_config_cluster(esp_zb_cluster_list, esp_zb_on_off_switch_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);
    esp_zb_cluster_list_add_level_cluster(esp_zb_cluster_list, esp_zb_level_control_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);
    esp_zb_cluster_list_add_color_control_cluster(esp_zb_cluster_list, esp_zb_color_control_cluster, ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE);
    add_dimmer_config_cluster(esp_zb_cluster_list, HA_ONOFF_SWITCH_ENDPOINT);

    /* OTA Upgrade (client) cluster: lets any standard coordinator push firmware. */
    ESP_ERROR_CHECK(ota_add_cluster(esp_zb_cluster_list));

    esp_zb_ep_list_t *esp_zb_ep_list = esp_zb_ep_list_create();
    /* add created endpoint (cluster_list) to endpoint list */
    esp_zb_endpoint_config_t endpoint_config = {
        .endpoint = HA_ONOFF_SWITCH_ENDPOINT,
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .app_device_id = ESP_ZB_HA_ON_OFF_SWITCH_DEVICE_ID,
        .app_device_version = 0,
    };
    esp_zb_ep_list_add_ep(esp_zb_ep_list, esp_zb_cluster_list, endpoint_config);

    /* Endpoint 2: on/off SERVER for the local 230V relay, so the coordinator can
       switch the connected lamp socket (e.g. emergency cut-off). The on/off
       attribute means "outlet powered"; the GPIO (with NC inversion) is driven
       from the attribute write in the action handler. Default ON = powered,
       matching the relay's de-energized NC default. */
    esp_zb_on_off_cluster_cfg_t relay_on_off_cfg = { .on_off = relay_get() ? 1 : 0 };  /* restored state */
    esp_zb_attribute_list_t *relay_on_off_cluster = esp_zb_on_off_cluster_create(&relay_on_off_cfg);
    /* StartUpOnOff (z2m "power_on_behavior"): off/on/toggle/previous. Initial value
       is the persisted setting; coordinator writes are handled in the action handler. */
    uint8_t relay_startup = relay_get_startup_behavior();
    esp_zb_cluster_add_attr(relay_on_off_cluster, ESP_ZB_ZCL_CLUSTER_ID_ON_OFF,
                            ESP_ZB_ZCL_ATTR_ON_OFF_START_UP_ON_OFF,
                            ESP_ZB_ZCL_ATTR_TYPE_8BIT_ENUM, ESP_ZB_ZCL_ATTR_ACCESS_READ_WRITE,
                            &relay_startup);
    esp_zb_identify_cluster_cfg_t relay_identify_cfg = {
        .identify_time = ESP_ZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE,
    };
    esp_zb_attribute_list_t *relay_identify_cluster = esp_zb_identify_cluster_create(&relay_identify_cfg);

    esp_zb_cluster_list_t *relay_cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_cluster_list_add_identify_cluster(relay_cluster_list, relay_identify_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_on_off_cluster(relay_cluster_list, relay_on_off_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    esp_zb_endpoint_config_t relay_endpoint_config = {
        .endpoint = HA_RELAY_ENDPOINT,
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .app_device_id = ESP_ZB_HA_ON_OFF_OUTPUT_DEVICE_ID,
        .app_device_version = 0,
    };
    esp_zb_ep_list_add_ep(esp_zb_ep_list, relay_cluster_list, relay_endpoint_config);

    /* Endpoint 3: external encoder daughterboard -- a second, independently
       bindable dimmer controller (on/off + level + color), mirroring EP1. */
    esp_zb_endpoint_config_t ext_encoder_endpoint_config = {
        .endpoint = HA_EXT_ENCODER_ENDPOINT,
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .app_device_id = ESP_ZB_HA_ON_OFF_SWITCH_DEVICE_ID,
        .app_device_version = 0,
    };
    esp_zb_ep_list_add_ep(esp_zb_ep_list, create_controller_cluster_list(HA_EXT_ENCODER_ENDPOINT, true), ext_encoder_endpoint_config);

    /* Endpoint 4: external wall switch -- a simple on/off controller. */
    esp_zb_endpoint_config_t ext_switch_endpoint_config = {
        .endpoint = HA_EXT_SWITCH_ENDPOINT,
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .app_device_id = ESP_ZB_HA_ON_OFF_SWITCH_DEVICE_ID,
        .app_device_version = 0,
    };
    esp_zb_ep_list_add_ep(esp_zb_ep_list, create_controller_cluster_list(HA_EXT_SWITCH_ENDPOINT, false), ext_switch_endpoint_config);

    esp_zb_device_register(esp_zb_ep_list);
}