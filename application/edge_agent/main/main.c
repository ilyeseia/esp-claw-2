/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "app_claw.h"
#include "app_claw_hw_bridge.h"
#include "app_fs.h"
#include "claw_version.h"
#include "claw_paths.h"
#include "edge_agent_version.h"
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include "wifi_manager.h"
#include "time.h"
#include "nvs_flash.h"
#include "http_server.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_system.h"
#include "esp_board_manager_includes.h"
#include "captive_dns.h"
#include "cmd_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if CONFIG_APP_CLAW_CAP_IM_WECHAT
#include "cap_im_wechat.h"
#endif
#include "app_config.h"
#if CONFIG_APP_CLAW_CAP_SYSTEM
#include "cap_system.h"
#endif
#if CONFIG_APP_CLAW_CAP_MCP_SERVER
#include "cap_mcp_bridge.h"
#include "cap_mcp_server.h"
#include "mcp_mdns.h"
#endif

#define APP_ENABLE_MEM_LOG        (0)

static const char *TAG = "app";

static esp_err_t init_timezone(const char *timezone);

static claw_hw_registry_handle_t s_hw_registry;
static app_config_t *s_config;
static app_claw_config_t *s_claw_config;

static esp_err_t app_allocate_runtime_state(void)
{
    if (!s_config) {
        s_config = calloc(1, sizeof(*s_config));
    }
    if (!s_claw_config) {
        s_claw_config = calloc(1, sizeof(*s_claw_config));
    }

    ESP_RETURN_ON_FALSE(s_config && s_claw_config, ESP_ERR_NO_MEM, TAG,
                        "Failed to allocate runtime state");

    return ESP_OK;
}

static void app_free_runtime_state(void)
{
    free(s_claw_config);
    s_claw_config = NULL;

    free(s_config);
    s_config = NULL;
}

static void log_wifi_startup_config(const app_config_t *config)
{
    ESP_LOGI(TAG,
             "Wi-Fi startup STA: ssid=%s pwd_len=%u",
             config->wifi_ssid[0] ? config->wifi_ssid : "(empty)",
             (unsigned)strlen(config->wifi_password));

    ESP_LOGI(TAG,
             "Wi-Fi startup AP: ssid=%s pwd_len=%u behavior=%s",
             config->ap_ssid[0] ? config->ap_ssid : "(auto:mac-suffix)",
             (unsigned)strlen(config->ap_password),
             config->ap_behavior[0] ? config->ap_behavior : "keep");
}

static void on_wifi_state_changed(bool connected, void *user_ctx)
{
    (void)user_ctx;

    wifi_manager_status_t status = {0};
    wifi_manager_get_status(&status);
    const char *ap_ssid = status.ap_active ? status.ap_ssid : NULL;

    ESP_LOGI(TAG, "Wi-Fi state: sta_connected=%d ap_active=%d mode=%s ap_ssid=%s",
             connected,
             status.ap_active,
             status.mode ? status.mode : "off",
             ap_ssid ? ap_ssid : "(none)");

    esp_err_t err = app_claw_set_network_status(connected, ap_ssid);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to update network UI: %s", esp_err_to_name(err));
    }
}

static esp_err_t main_load_config(app_config_t *config)
{
    return app_config_load(config);
}

static esp_err_t main_save_config(const app_config_t *config)
{
    esp_err_t err;
    app_claw_config_t *claw_config = NULL;

    ESP_RETURN_ON_FALSE(config, ESP_ERR_INVALID_ARG, TAG, "config is NULL");
    ESP_RETURN_ON_ERROR(app_config_validate_wifi(config, NULL), TAG, "Invalid Wi-Fi config");

    err = app_config_save(config);
    if (err != ESP_OK) {
        return err;
    }

    /* Timezone changes from the Web UI take effect immediately (no reboot). */
    init_timezone(config->time_timezone);

    claw_config = calloc(1, sizeof(*claw_config));
    if (!claw_config) {
        ESP_LOGW(TAG, "Failed to allocate Claw config for runtime update");
        return ESP_OK;
    }
    app_config_to_claw(config, claw_config);
    err = app_claw_update_config(claw_config);
    free(claw_config);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Failed to update running Claw config: %s", esp_err_to_name(err));
    }
    return ESP_OK;
}

static void main_copy_claw_to_app_config(const app_claw_config_t *src, app_config_t *dst)
{
    strlcpy(dst->llm_api_key, src->llm_api_key, sizeof(dst->llm_api_key));
    strlcpy(dst->llm_backend_type, src->llm_backend_type, sizeof(dst->llm_backend_type));
    strlcpy(dst->llm_model, src->llm_model, sizeof(dst->llm_model));
    strlcpy(dst->llm_base_url, src->llm_base_url, sizeof(dst->llm_base_url));
    strlcpy(dst->llm_auth_type, src->llm_auth_type, sizeof(dst->llm_auth_type));
    strlcpy(dst->llm_timeout_ms, src->llm_timeout_ms, sizeof(dst->llm_timeout_ms));
    strlcpy(dst->llm_max_tokens, src->llm_max_tokens, sizeof(dst->llm_max_tokens));
    strlcpy(dst->llm_default_image_max_bytes,
            src->llm_default_image_max_bytes,
            sizeof(dst->llm_default_image_max_bytes));
    strlcpy(dst->llm_max_tokens_field, src->llm_max_tokens_field, sizeof(dst->llm_max_tokens_field));
    strlcpy(dst->llm_reasoning_effort, src->llm_reasoning_effort, sizeof(dst->llm_reasoning_effort));
    strlcpy(dst->llm_supports_tools, src->llm_supports_tools, sizeof(dst->llm_supports_tools));
    strlcpy(dst->llm_supports_vision, src->llm_supports_vision, sizeof(dst->llm_supports_vision));
    strlcpy(dst->llm_image_remote_url_only,
            src->llm_image_remote_url_only,
            sizeof(dst->llm_image_remote_url_only));
    strlcpy(dst->llm2_api_key, src->llm2_api_key, sizeof(dst->llm2_api_key));
    strlcpy(dst->llm2_backend_type, src->llm2_backend_type, sizeof(dst->llm2_backend_type));
    strlcpy(dst->llm2_model, src->llm2_model, sizeof(dst->llm2_model));
    strlcpy(dst->llm2_base_url, src->llm2_base_url, sizeof(dst->llm2_base_url));
    strlcpy(dst->llm2_auth_type, src->llm2_auth_type, sizeof(dst->llm2_auth_type));
    strlcpy(dst->llm2_max_tokens_field, src->llm2_max_tokens_field, sizeof(dst->llm2_max_tokens_field));
    strlcpy(dst->llm3_api_key, src->llm3_api_key, sizeof(dst->llm3_api_key));
    strlcpy(dst->llm3_backend_type, src->llm3_backend_type, sizeof(dst->llm3_backend_type));
    strlcpy(dst->llm3_model, src->llm3_model, sizeof(dst->llm3_model));
    strlcpy(dst->llm3_base_url, src->llm3_base_url, sizeof(dst->llm3_base_url));
    strlcpy(dst->llm3_auth_type, src->llm3_auth_type, sizeof(dst->llm3_auth_type));
    strlcpy(dst->llm3_max_tokens_field, src->llm3_max_tokens_field, sizeof(dst->llm3_max_tokens_field));

    /* Persist every field the claw config carries (mirror of app_config_to_claw),
     * not just LLM — otherwise runtime changes routed through app_claw_apply_config
     * (e.g. mqtt_configure / vpn_configure) are silently dropped on save. Wi-Fi/AP
     * and timezone are not part of app_claw_config_t, so they keep the values just
     * loaded from NVS. */
    strlcpy(dst->qq_app_id, src->qq_app_id, sizeof(dst->qq_app_id));
    strlcpy(dst->qq_app_secret, src->qq_app_secret, sizeof(dst->qq_app_secret));
    strlcpy(dst->qq_msg_type, src->qq_msg_type, sizeof(dst->qq_msg_type));
    strlcpy(dst->feishu_app_id, src->feishu_app_id, sizeof(dst->feishu_app_id));
    strlcpy(dst->feishu_app_secret, src->feishu_app_secret, sizeof(dst->feishu_app_secret));
    strlcpy(dst->tg_bot_token, src->tg_bot_token, sizeof(dst->tg_bot_token));
    strlcpy(dst->tg_allowed_user_id, src->tg_allowed_user_id, sizeof(dst->tg_allowed_user_id));
    strlcpy(dst->wechat_token, src->wechat_token, sizeof(dst->wechat_token));
    strlcpy(dst->wechat_base_url, src->wechat_base_url, sizeof(dst->wechat_base_url));
    strlcpy(dst->wechat_cdn_base_url, src->wechat_cdn_base_url, sizeof(dst->wechat_cdn_base_url));
    strlcpy(dst->wechat_account_id, src->wechat_account_id, sizeof(dst->wechat_account_id));
    strlcpy(dst->search_brave_key, src->search_brave_key, sizeof(dst->search_brave_key));
    strlcpy(dst->search_tavily_key, src->search_tavily_key, sizeof(dst->search_tavily_key));
    strlcpy(dst->search_http_allowlist, src->search_http_allowlist, sizeof(dst->search_http_allowlist));
    strlcpy(dst->search_searxng_url, src->search_searxng_url, sizeof(dst->search_searxng_url));
    strlcpy(dst->search_provider, src->search_provider, sizeof(dst->search_provider));
    strlcpy(dst->search_bocha_key, src->search_bocha_key, sizeof(dst->search_bocha_key));
    strlcpy(dst->mqtt_enabled, src->mqtt_enabled, sizeof(dst->mqtt_enabled));
    strlcpy(dst->mqtt_broker, src->mqtt_broker, sizeof(dst->mqtt_broker));
    strlcpy(dst->mqtt_port, src->mqtt_port, sizeof(dst->mqtt_port));
    strlcpy(dst->mqtt_tls_enabled, src->mqtt_tls_enabled, sizeof(dst->mqtt_tls_enabled));
    strlcpy(dst->mqtt_username, src->mqtt_username, sizeof(dst->mqtt_username));
    strlcpy(dst->mqtt_password, src->mqtt_password, sizeof(dst->mqtt_password));
    strlcpy(dst->mqtt_client_id, src->mqtt_client_id, sizeof(dst->mqtt_client_id));
    strlcpy(dst->mqtt_keepalive, src->mqtt_keepalive, sizeof(dst->mqtt_keepalive));
    strlcpy(dst->mqtt_qos, src->mqtt_qos, sizeof(dst->mqtt_qos));
    strlcpy(dst->mqtt_base_topic, src->mqtt_base_topic, sizeof(dst->mqtt_base_topic));
    strlcpy(dst->vpn_enabled, src->vpn_enabled, sizeof(dst->vpn_enabled));
    strlcpy(dst->vpn_gateway, src->vpn_gateway, sizeof(dst->vpn_gateway));
    strlcpy(dst->vpn_test_host, src->vpn_test_host, sizeof(dst->vpn_test_host));
    strlcpy(dst->vpn_test_port, src->vpn_test_port, sizeof(dst->vpn_test_port));
    strlcpy(dst->vpn_mode, src->vpn_mode, sizeof(dst->vpn_mode));
    strlcpy(dst->wg_private_key, src->wg_private_key, sizeof(dst->wg_private_key));
    strlcpy(dst->wg_address, src->wg_address, sizeof(dst->wg_address));
    strlcpy(dst->wg_peer_public_key, src->wg_peer_public_key, sizeof(dst->wg_peer_public_key));
    strlcpy(dst->wg_endpoint, src->wg_endpoint, sizeof(dst->wg_endpoint));
    strlcpy(dst->wg_endpoint_port, src->wg_endpoint_port, sizeof(dst->wg_endpoint_port));
    strlcpy(dst->wg_allowed_ips, src->wg_allowed_ips, sizeof(dst->wg_allowed_ips));
    strlcpy(dst->wg_keepalive, src->wg_keepalive, sizeof(dst->wg_keepalive));
    strlcpy(dst->wg_preshared_key, src->wg_preshared_key, sizeof(dst->wg_preshared_key));
    strlcpy(dst->wg_make_default, src->wg_make_default, sizeof(dst->wg_make_default));
    strlcpy(dst->ssh_enabled, src->ssh_enabled, sizeof(dst->ssh_enabled));
    strlcpy(dst->ssh_host_private_key_der_b64, src->ssh_host_private_key_der_b64,
            sizeof(dst->ssh_host_private_key_der_b64));
    strlcpy(dst->ssh_authorized_public_key, src->ssh_authorized_public_key,
            sizeof(dst->ssh_authorized_public_key));
    strlcpy(dst->ha_enabled, src->ha_enabled, sizeof(dst->ha_enabled));
    strlcpy(dst->ha_base_url, src->ha_base_url, sizeof(dst->ha_base_url));
    strlcpy(dst->ha_token, src->ha_token, sizeof(dst->ha_token));
    strlcpy(dst->hw_pins, src->hw_pins, sizeof(dst->hw_pins));
    strlcpy(dst->net_use_static, src->net_use_static, sizeof(dst->net_use_static));
    strlcpy(dst->net_ip, src->net_ip, sizeof(dst->net_ip));
    strlcpy(dst->net_gateway, src->net_gateway, sizeof(dst->net_gateway));
    strlcpy(dst->net_netmask, src->net_netmask, sizeof(dst->net_netmask));
    strlcpy(dst->net_dns, src->net_dns, sizeof(dst->net_dns));
    strlcpy(dst->net_dns2, src->net_dns2, sizeof(dst->net_dns2));
    strlcpy(dst->enabled_cap_groups, src->enabled_cap_groups, sizeof(dst->enabled_cap_groups));
    strlcpy(dst->llm_visible_cap_groups, src->llm_visible_cap_groups, sizeof(dst->llm_visible_cap_groups));
    strlcpy(dst->enabled_lua_modules, src->enabled_lua_modules, sizeof(dst->enabled_lua_modules));
}

static esp_err_t main_save_claw_config(const app_claw_config_t *config, void *user_ctx)
{
    esp_err_t err;
    app_config_t *app_config = NULL;

    (void)user_ctx;
    ESP_RETURN_ON_FALSE(config, ESP_ERR_INVALID_ARG, TAG, "config is NULL");

    app_config = calloc(1, sizeof(*app_config));
    ESP_RETURN_ON_FALSE(app_config, ESP_ERR_NO_MEM, TAG, "Failed to allocate app config for Claw save");

    err = app_config_load(app_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to load config for Claw save: %s", esp_err_to_name(err));
        free(app_config);
        return err;
    }
    main_copy_claw_to_app_config(config, app_config);
    err = app_config_save(app_config);
    free(app_config);
    return err;
}

static esp_err_t main_get_wifi_status(http_server_wifi_status_t *status)
{
    ESP_RETURN_ON_FALSE(status, ESP_ERR_INVALID_ARG, TAG, "status is NULL");

    wifi_manager_status_t wifi_status = {0};
    wifi_manager_get_status(&wifi_status);
    status->wifi_connected = wifi_status.sta_connected;
    status->ip = wifi_status.sta_ip;
    status->ap_active = wifi_status.ap_active;
    status->ap_ssid = wifi_status.ap_ssid;
    status->ap_ip = wifi_status.ap_ip;
    status->wifi_mode = wifi_status.mode;
    return ESP_OK;
}

static void main_restart_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

static esp_err_t main_restart_device(void)
{
    BaseType_t ok = xTaskCreate(main_restart_task, "http_restart", 2048, NULL, 5, NULL);
    ESP_RETURN_ON_FALSE(ok == pdPASS, ESP_ERR_NO_MEM, TAG, "Failed to create restart task");
    return ESP_OK;
}

#if CONFIG_APP_CLAW_CAP_IM_WECHAT
static esp_err_t main_wechat_login_start(const char *account_id, bool force)
{
    return cap_im_wechat_qr_login_start(account_id, force);
}

static esp_err_t main_wechat_login_get_status(http_server_wechat_login_status_t *status)
{
    esp_err_t ret = ESP_OK;
    cap_im_wechat_qr_login_status_t *raw = NULL;

    ESP_RETURN_ON_FALSE(status, ESP_ERR_INVALID_ARG, TAG, "status is NULL");

    raw = calloc(1, sizeof(*raw));
    ESP_RETURN_ON_FALSE(raw, ESP_ERR_NO_MEM, TAG, "Failed to allocate login status");

    ESP_GOTO_ON_ERROR(cap_im_wechat_qr_login_get_status(raw), cleanup, TAG,
                      "Failed to query WeChat login status");

    memset(status, 0, sizeof(*status));
    status->active = raw->active;
    status->configured = raw->configured;
    status->completed = raw->completed;
    status->persisted = raw->persisted;
    strlcpy(status->session_key, raw->session_key, sizeof(status->session_key));
    strlcpy(status->status, raw->status, sizeof(status->status));
    strlcpy(status->message, raw->message, sizeof(status->message));
    strlcpy(status->qr_data_url, raw->qr_data_url, sizeof(status->qr_data_url));
    strlcpy(status->account_id, raw->account_id, sizeof(status->account_id));
    strlcpy(status->user_id, raw->user_id, sizeof(status->user_id));
    strlcpy(status->token, raw->token, sizeof(status->token));
    strlcpy(status->base_url, raw->base_url, sizeof(status->base_url));

cleanup:
    free(raw);
    return ret;
}

static esp_err_t main_wechat_login_cancel(void)
{
    return cap_im_wechat_qr_login_cancel();
}

static esp_err_t main_wechat_login_mark_persisted(void)
{
    return cap_im_wechat_qr_login_mark_persisted();
}
#endif

static esp_err_t init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

static esp_err_t init_timezone(const char *timezone)
{
    esp_err_t ret = ESP_OK;

    ESP_GOTO_ON_FALSE(timezone && timezone[0] != '\0', ESP_ERR_INVALID_ARG, tz_default, TAG,
                      "Timezone is empty.");
    ESP_GOTO_ON_FALSE(setenv("TZ", timezone, 1) == 0, ESP_FAIL, tz_default, TAG,
                      "Failed to set TZ env");
    tzset();
    ESP_LOGI(TAG, "Timezone set to %s", timezone);
    return ESP_OK;

tz_default:
    assert(setenv("TZ", "CET-1", 1) == 0);
    tzset();
    ESP_LOGI(TAG, "Timezone set to default: CET-1");
    return ret;
}

#if APP_ENABLE_MEM_LOG

#include "esp_gmf_oal_sys.h"

void print_memory_info(const char *tag)
{
    // Get basic heap memory information
    size_t free_heap = esp_get_free_heap_size();
    size_t min_free_heap = esp_get_minimum_free_heap_size();

    // Get memory region information
    size_t total_internal = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
    size_t free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t largest_free_internal = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);

    size_t total_spiram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    size_t free_spiram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t largest_free_spiram = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);

    size_t total_dma = heap_caps_get_total_size(MALLOC_CAP_DMA);
    size_t free_dma = heap_caps_get_free_size(MALLOC_CAP_DMA);

    // FreeRTOS heap information
    size_t free_rtos_heap = xPortGetFreeHeapSize();
    size_t min_free_rtos_heap = xPortGetMinimumEverFreeHeapSize();

    // Calculate usage percentage
    size_t used_heap = total_internal - free_internal;
    float usage_percent = total_internal > 0 ? (float)used_heap * 100.0f / total_internal : 0.0f;

    // Print header
    ESP_LOGI(tag, "╔══════════════════════════════════════════════════════════════╗");
    ESP_LOGI(tag, "║              Memory Detail Report                            ║");
    ESP_LOGI(tag, "╠══════════════════════════════════════════════════════════════╣");

    // Overall heap memory information
    ESP_LOGI(tag, "║ Overall Heap Memory:                                         ║");
    ESP_LOGI(tag, "║   Current Free Heap:     %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)free_heap, free_heap / 1024.0f);
    ESP_LOGI(tag, "║   Min Free Ever:         %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)min_free_heap, min_free_heap / 1024.0f);
    ESP_LOGI(tag, "╠══════════════════════════════════════════════════════════════╣");

    // Internal memory region (SRAM)
    ESP_LOGI(tag, "║ Internal Memory (SRAM):                                      ║");
    ESP_LOGI(tag, "║   Total Capacity:        %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)total_internal, total_internal / 1024.0f);
    ESP_LOGI(tag, "║   Used:                  %8" PRIu32 " bytes (%6.1f KB) [%5.1f%%] ║",
             (uint32_t)used_heap, used_heap / 1024.0f, usage_percent);
    ESP_LOGI(tag, "║   Free:                  %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)free_internal, free_internal / 1024.0f);
    ESP_LOGI(tag, "║   Largest Free Block:    %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)largest_free_internal, largest_free_internal / 1024.0f);

    // SPI RAM region (if exists)
    if (total_spiram > 0) {
        ESP_LOGI(tag, "╠══════════════════════════════════════════════════════════════╣");
        ESP_LOGI(tag, "║ SPI RAM Memory:                                              ║");
        ESP_LOGI(tag, "║   Total Capacity:        %8" PRIu32 " bytes (%6.1f KB)          ║",
                 (uint32_t)total_spiram, total_spiram / 1024.0f);
        ESP_LOGI(tag, "║   Free:                  %8" PRIu32 " bytes (%6.1f KB)          ║",
                 (uint32_t)free_spiram, free_spiram / 1024.0f);
        ESP_LOGI(tag, "║   Largest Free Block:    %8" PRIu32 " bytes (%6.1f KB)          ║",
                 (uint32_t)largest_free_spiram, largest_free_spiram / 1024.0f);
    }

    // DMA memory region
    if (total_dma > 0) {
        ESP_LOGI(tag, "╠══════════════════════════════════════════════════════════════╣");
        ESP_LOGI(tag, "║ DMA Memory:                                                  ║");
        ESP_LOGI(tag, "║   Total Capacity:        %8" PRIu32 " bytes (%6.1f KB)          ║",
                 (uint32_t)total_dma, total_dma / 1024.0f);
        ESP_LOGI(tag, "║   Free:                  %8" PRIu32 " bytes (%6.1f KB)          ║",
                 (uint32_t)free_dma, free_dma / 1024.0f);
    }

    // FreeRTOS heap information
    ESP_LOGI(tag, "╠══════════════════════════════════════════════════════════════╣");
    ESP_LOGI(tag, "║ FreeRTOS Heap:                                               ║");
    ESP_LOGI(tag, "║   Current Free:          %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)free_rtos_heap, free_rtos_heap / 1024.0f);
    ESP_LOGI(tag, "║   Min Free Ever:         %8" PRIu32 " bytes (%6.1f KB)          ║",
             (uint32_t)min_free_rtos_heap, min_free_rtos_heap / 1024.0f);

    // Memory health status
    ESP_LOGI(tag, "╠══════════════════════════════════════════════════════════════╣");
    if (free_heap < 10 * 1024) {
        ESP_LOGW(tag, "║ WARNING: Free memory below 10KB, possible memory leak!       ║");
    } else if (free_heap < 50 * 1024) {
        ESP_LOGW(tag, "║ CAUTION: Free memory below 50KB, monitor usage carefully     ║");
    } else {
        ESP_LOGI(tag, "║ Status: OK                                                   ║");
    }

    // Footer
    ESP_LOGI(tag, "╚══════════════════════════════════════════════════════════════╝");
}

static void memory_monitor_task(void *arg)
{
    (void)arg;
    #define PERF_REPORT_INTERVAL_MS 5000

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(PERF_REPORT_INTERVAL_MS));

       esp_gmf_oal_sys_get_real_time_stats(PERF_REPORT_INTERVAL_MS, 0);
       print_memory_info(TAG);

        ESP_LOGI(TAG, "=====================================================\n");
    }
}
#endif

#if CONFIG_APP_CLAW_CAP_SYSTEM
/* Persist a timezone chosen via the set_timezone tool (e.g. over Telegram) into
 * the NVS-backed app config. The tool already applied it live; this makes it
 * survive a reboot. */
static esp_err_t main_persist_timezone(const char *timezone, void *ctx)
{
    (void)ctx;
    ESP_RETURN_ON_FALSE(timezone && timezone[0], ESP_ERR_INVALID_ARG, TAG, "empty timezone");

    app_config_t *cfg = calloc(1, sizeof(*cfg));
    ESP_RETURN_ON_FALSE(cfg, ESP_ERR_NO_MEM, TAG, "alloc config for tz persist");

    esp_err_t err = app_config_load(cfg);
    if (err == ESP_OK) {
        strlcpy(cfg->time_timezone, timezone, sizeof(cfg->time_timezone));
        err = app_config_save(cfg);
    }
    free(cfg);
    return err;
}
#endif

void app_main(void)
{
    esp_log_level_set("esp-x509-crt-bundle", ESP_LOG_WARN);
    esp_log_level_set("http_reuse", ESP_LOG_WARN);

    ESP_LOGI(TAG, "Starting app");
    ESP_LOGI(TAG, "ESP-Claw version: %s", claw_get_version());
    ESP_LOGI(TAG, "ESP-Claw git version: %s", claw_get_git_version());
    ESP_LOGI(TAG, "Edge Agent version: %s", edge_agent_get_version());
    ESP_ERROR_CHECK(app_allocate_runtime_state());
    ESP_ERROR_CHECK(init_nvs());
    ESP_ERROR_CHECK(app_config_init());
    ESP_ERROR_CHECK(app_config_load(s_config));
    app_config_to_claw(s_config, s_claw_config);
    init_timezone(app_config_get_timezone(s_config)); // no need to check error
    ESP_ERROR_CHECK(claw_hw_registry_create(&s_hw_registry));
    ESP_ERROR_CHECK(app_claw_hw_bridge_init(s_hw_registry));
    ESP_ERROR_CHECK(esp_board_manager_init());
    ESP_ERROR_CHECK(app_fs_init());

    /* Publish the resolved storage roots so any component can compose paths
     * without knowing whether data lives on flash or an SD card. */
    ESP_ERROR_CHECK(claw_paths_set(CLAW_PATH_DATA, app_fs_storage_base_path()));
    ESP_ERROR_CHECK(claw_paths_set(CLAW_PATH_SYSTEM, app_fs_system_base_path()));
    ESP_ERROR_CHECK(claw_paths_set_space_provider(CLAW_PATH_DATA,
                                                  app_fs_get_storage_space,
                                                  NULL));

    ESP_ERROR_CHECK(wifi_manager_init());

    ESP_ERROR_CHECK(app_claw_ui_start());

    ESP_ERROR_CHECK(http_server_init(&(http_server_config_t) {
        .storage_base_path = app_fs_storage_base_path(),
        .services = {
            .load_config = main_load_config,
            .save_config = main_save_config,
            .get_wifi_status = main_get_wifi_status,
            .restart_device = main_restart_device,
#if CONFIG_APP_CLAW_CAP_IM_WECHAT
            .wechat_login_start = main_wechat_login_start,
            .wechat_login_get_status = main_wechat_login_get_status,
            .wechat_login_cancel = main_wechat_login_cancel,
            .wechat_login_mark_persisted = main_wechat_login_mark_persisted,
#endif
        },
    }));
    ESP_ERROR_CHECK(wifi_manager_register_state_callback(on_wifi_state_changed, NULL));

    log_wifi_startup_config(s_config);

    esp_err_t wifi_err = wifi_manager_start(&(wifi_manager_config_t) {
        .sta_ssid = s_config->wifi_ssid,
        .sta_password = s_config->wifi_password,
        .ap_ssid = s_config->ap_ssid[0] ? s_config->ap_ssid : NULL,
        .ap_password = s_config->ap_password[0] ? s_config->ap_password : NULL,
        .ap_behavior = s_config->ap_behavior,
        .use_static_ip = (strcmp(s_config->net_use_static, "true") == 0 ||
                          strcmp(s_config->net_use_static, "1") == 0),
        .static_ip = s_config->net_ip[0] ? s_config->net_ip : NULL,
        .static_gateway = s_config->net_gateway[0] ? s_config->net_gateway : NULL,
        .static_netmask = s_config->net_netmask[0] ? s_config->net_netmask : NULL,
        .static_dns = s_config->net_dns[0] ? s_config->net_dns : NULL,
        .static_dns2 = s_config->net_dns2[0] ? s_config->net_dns2 : NULL,
    });
    if (wifi_err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi start failed: %s", esp_err_to_name(wifi_err));
    } else {
        ESP_ERROR_CHECK(http_server_start());
        if (captive_dns_start(&(captive_dns_config_t) {
                .ap_netif = wifi_manager_get_ap_netif(),
                .configure_dhcp_dns = true,
            }) != ESP_OK) {
            ESP_LOGW(TAG, "Captive DNS could not start, portal pop-up disabled");
        }

        if (s_config->wifi_ssid[0] != '\0') {
            esp_err_t wait_err = wifi_manager_wait_connected(30000);
            if (wait_err == ESP_OK) {
                wifi_manager_status_t status = {0};
                wifi_manager_get_status(&status);
                ESP_LOGI(TAG, "Wi-Fi STA ready: %s", status.sta_ip);
            } else if (wait_err == ESP_ERR_TIMEOUT) {
                wifi_manager_status_t status = {0};
                wifi_manager_get_status(&status);
                ESP_LOGW(TAG,
                         "Wi-Fi STA not connected within wait window; retrying in background: mode=%s ap_active=%d ap_ip=%s",
                         status.mode ? status.mode : "off",
                         status.ap_active,
                         status.ap_ip ? status.ap_ip : "0.0.0.0");
            } else {
                ESP_LOGW(TAG, "Wi-Fi STA wait returned error: %s", esp_err_to_name(wait_err));
            }
        }

        wifi_manager_status_t status = {0};
        wifi_manager_get_status(&status);
        if (status.ap_active) {
            const char *portal_auth = s_config->ap_password[0] ? "wpa2" : "open";
            ESP_LOGW(TAG,
                     "*** Provisioning portal: SSID=\"%s\" (auth=%s) IP=%s URL=http://%s/ ***",
                     status.ap_ssid,
                     portal_auth,
                     status.ap_ip,
                     status.ap_ip);
        }
    }

    ESP_ERROR_CHECK(app_claw_set_save_config_callback(main_save_claw_config, NULL));
    esp_err_t claw_err = app_claw_start(s_claw_config, s_hw_registry);
    if (claw_err != ESP_OK) {
        ESP_LOGE(TAG, "app_claw_start failed (%s); web UI and SSH stay up for recovery",
                 esp_err_to_name(claw_err));
    } else {
#if CONFIG_APP_CLAW_CAP_SYSTEM
    /* Let the set_timezone agent tool (e.g. via Telegram) persist to NVS. */
    ESP_ERROR_CHECK(cap_system_set_timezone_persist_provider(main_persist_timezone, NULL));
#endif
#if CONFIG_APP_CLAW_CAP_IM_LOCAL
    ESP_ERROR_CHECK(http_server_webim_bind_im());
#endif
#if CONFIG_APP_CLAW_CAP_MCP_SERVER
    /* Same init->tools->start order as application/mcp_server_point/main/main.c
     * (that app's tools come from its own cap_mcp_lua; edge_agent's equivalent
     * is cap_mcp_bridge, which forwards to claw_cap generically — see
     * cap_mcp_bridge.h for why that's two generic tools rather than one MCP
     * tool per capability). Hostname/instance/endpoint/ports are
     * user-configurable via /api/config (group "mcp"); mcp_mdns_set_config()
     * must run before cap_mcp_server_start(), since it refuses changes once
     * started. */
    if (strcmp(s_config->mcp_enabled, "false") != 0) {
        mcp_mdns_config_t mcp_cfg = {
            .hostname = s_config->mcp_hostname,
            .instance_name = s_config->mcp_instance_name,
            .endpoint = s_config->mcp_endpoint,
            .server_port = (uint16_t)atoi(s_config->mcp_server_port),
            .ctrl_port = (uint16_t)atoi(s_config->mcp_ctrl_port),
        };
        ESP_ERROR_CHECK(mcp_mdns_set_config(&mcp_cfg));
        ESP_ERROR_CHECK(cap_mcp_server_init());
        ESP_ERROR_CHECK(cap_mcp_bridge_init());
        ESP_ERROR_CHECK(cap_mcp_server_start());
    } else {
        ESP_LOGI(TAG, "MCP server disabled via config");
    }
#endif
    }

    register_wifi_command();

#if APP_ENABLE_MEM_LOG
    xTaskCreate(memory_monitor_task, "mem_mon", 4096, NULL, 1, NULL);
#endif

    app_free_runtime_state();
}
