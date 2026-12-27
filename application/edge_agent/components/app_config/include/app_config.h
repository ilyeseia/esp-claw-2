/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "app_claw.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_CONFIG_STR_LEN        320
#define APP_CONFIG_TIMEZONE_LEN   32

#define APP_WIFI_SSID             CONFIG_APP_WIFI_SSID
#define APP_WIFI_PASSWORD         CONFIG_APP_WIFI_PASSWORD
#define APP_SEARCH_HTTP_ALLOWLIST CONFIG_APP_SEARCH_HTTP_ALLOWLIST

typedef struct {
    char wifi_ssid[APP_CONFIG_STR_LEN];
    char wifi_password[APP_CONFIG_STR_LEN];
    char ap_ssid[APP_CONFIG_STR_LEN];
    char ap_password[APP_CONFIG_STR_LEN];
    char ap_behavior[16];
    char llm_api_key[APP_CONFIG_STR_LEN];
    char llm_backend_type[32];
    char llm_model[64];
    char llm_base_url[APP_CONFIG_STR_LEN];
    char llm_auth_type[32];
    char llm_timeout_ms[16];
    char llm_max_tokens[16];
    char llm_default_image_max_bytes[16];
    char llm_max_tokens_field[32];
    char llm_reasoning_effort[16];
    char llm_supports_tools[8];
    char llm_supports_vision[8];
    char llm_image_remote_url_only[8];
    /* Optional fallback chain: primary -> llm2 -> llm3, tried in order when
     * the previous one fails (e.g. rate-limited/quota exhausted/down). Empty
     * backend_type/base_url/model disables a slot (llm3 may be enabled
     * without llm2). Each fallback slot shares timeout/max_tokens/image/
     * tool/vision knobs with the primary. */
    char llm2_api_key[APP_CONFIG_STR_LEN];
    char llm2_backend_type[32];
    char llm2_model[64];
    char llm2_base_url[APP_CONFIG_STR_LEN];
    char llm2_auth_type[32];
    char llm2_max_tokens_field[32];
    char llm3_api_key[APP_CONFIG_STR_LEN];
    char llm3_backend_type[32];
    char llm3_model[64];
    char llm3_base_url[APP_CONFIG_STR_LEN];
    char llm3_auth_type[32];
    char llm3_max_tokens_field[32];
    char qq_app_id[32];
    char qq_app_secret[APP_CONFIG_STR_LEN];
    char qq_msg_type[8];
    char feishu_app_id[64];
    char feishu_app_secret[APP_CONFIG_STR_LEN];
    char tg_bot_token[APP_CONFIG_STR_LEN];
    char tg_allowed_user_id[24];
    char wechat_token[APP_CONFIG_STR_LEN];
    char wechat_base_url[APP_CONFIG_STR_LEN];
    char wechat_cdn_base_url[APP_CONFIG_STR_LEN];
    char wechat_account_id[32];
    char search_provider[16];
    char search_bocha_key[APP_CONFIG_STR_LEN];
    char search_brave_key[APP_CONFIG_STR_LEN];
    char search_tavily_key[APP_CONFIG_STR_LEN];
    char search_http_allowlist[APP_CONFIG_STR_LEN];
    char search_searxng_url[APP_CONFIG_STR_LEN];
    char mqtt_enabled[8];
    char mqtt_broker[APP_CONFIG_STR_LEN];
    char mqtt_port[16];
    char mqtt_tls_enabled[8];
    char mqtt_username[APP_CONFIG_STR_LEN];
    char mqtt_password[APP_CONFIG_STR_LEN];
    char mqtt_client_id[64];
    char mqtt_keepalive[16];
    char mqtt_qos[16];
    char mqtt_base_topic[64];
    /* Tailscale gateway (Option C) VPN integration. No WireGuard runs on the
     * device; these describe the LAN gateway and a tailnet host to probe. */
    char vpn_enabled[8];                    /* "true" / "false" */
    char vpn_gateway[APP_CONFIG_STR_LEN];   /* subnet-router host/IP on the LAN (informational) */
    char vpn_test_host[APP_CONFIG_STR_LEN]; /* tailnet host to probe, e.g. "*.ts.net" */
    char vpn_test_port[16];                 /* TCP port to probe, default 80 */
    /* On-device WireGuard tunnel (mode "wireguard"). Keys are secrets. */
    char vpn_mode[24];                      /* off | tailscale-gateway | wireguard */
    char wg_private_key[64];                /* secret */
    char wg_address[48];                    /* device tunnel IP, optionally "ip/cidr" */
    char wg_peer_public_key[64];
    char wg_endpoint[128];                  /* peer host or IP */
    char wg_endpoint_port[16];              /* default 51820 */
    char wg_allowed_ips[128];
    char wg_keepalive[16];                  /* seconds, 0 => off */
    char wg_preshared_key[64];              /* secret, optional */
    char wg_make_default[8];                /* "true" => full tunnel */
    /* Static IP for the Wi-Fi STA interface. When net_use_static is false the
     * device uses DHCP. Applied on (re)connect, so a restart is needed to change. */
    char net_use_static[8];                 /* "true" / "false" */
    char net_ip[20];
    char net_gateway[20];
    char net_netmask[20];                   /* default 255.255.255.0 */
    char net_dns[20];                       /* primary DNS */
    char net_dns2[20];                      /* secondary DNS (optional) */
    /* cap_mcp_server (MCP protocol server, separate from the /api/config HTTP
     * server). No secrets here — mcp_mdns_config_t mirrors these sizes. */
    char mcp_enabled[8];                    /* "true" / "false" */
    char mcp_hostname[64];                  /* mDNS hostname, without ".local" */
    char mcp_instance_name[64];
    char mcp_endpoint[64];                  /* HTTP path, e.g. "mcp" */
    char mcp_server_port[16];
    char mcp_ctrl_port[16];                 /* esp_http_server control port */
    /* cap_ssh (network-reachable SSH console). Client keys: RSA/ECDSA only,
     * ed25519 is rejected by this wolfSSH build (see cap_ssh.h). Reboot
     * required to apply a changed key on an already-running server. */
    char ssh_enabled[8];                    /* "true" / "false" */
    char ssh_host_private_key_der_b64[3800]; /* base64-encoded DER, secret — see
                                              * cap_ssh.c's CAP_SSH_HOSTKEY_B64_MAX
                                              * for why this stays under NVS's
                                              * 4000-byte string limit */
    char ssh_authorized_public_key[1024];   /* OpenSSH public key line */
    /* cap_home_assistant: talks to a Home Assistant instance's REST API. */
    char ha_enabled[8];                     /* "true" / "false" */
    char ha_base_url[APP_CONFIG_STR_LEN];   /* e.g. "http://homeassistant.local:8123", no trailing slash */
    char ha_token[APP_CONFIG_STR_LEN];      /* Home Assistant long-lived access token, secret */
    /* cap_hardware: operator-defined GPIO/sensor devices the AI may read/control by name.
     * JSON array, see cap_hardware.h for the exact shape. */
    char hw_pins[1024];
    char enabled_cap_groups[APP_CONFIG_STR_LEN];
    char llm_visible_cap_groups[APP_CONFIG_STR_LEN];
    char enabled_lua_modules[APP_CONFIG_STR_LEN];
    char time_timezone[APP_CONFIG_TIMEZONE_LEN];
} app_config_t;

esp_err_t app_config_init(void);
void app_config_load_defaults(app_config_t *config);
esp_err_t app_config_load(app_config_t *config);
esp_err_t app_config_save(const app_config_t *config);
esp_err_t app_config_validate_wifi(const app_config_t *config, const char **message);
void app_config_to_claw(const app_config_t *config, app_claw_config_t *out);
const char *app_config_get_timezone(const app_config_t *config);

#ifdef __cplusplus
}
#endif
