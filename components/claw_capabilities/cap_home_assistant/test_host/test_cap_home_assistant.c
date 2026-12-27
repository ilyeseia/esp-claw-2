/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/* Compiles the real cap_home_assistant.c on the host with a fake esp_http_client. Run with run.sh. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int esp_err_t;
enum { ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NO_MEM = 0x101, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE,
       ESP_ERR_INVALID_SIZE, ESP_ERR_NOT_FOUND, ESP_ERR_NOT_SUPPORTED, ESP_ERR_HTTP_CONNECT = 0x7002,
       ESP_ERR_HTTP_EAGAIN = 0x7007 };
static const char *esp_err_to_name(esp_err_t err) { (void)err; return "ESP_ERR"; }
#define ESP_LOGI(tag, ...) ((void)(tag))
#define pdMS_TO_TICKS(ms) (ms)
static uint32_t s_delay;
static void vTaskDelay(uint32_t ticks) { s_delay = ticks; }
static size_t test_strlcpy(char *d, const char *s, size_t n) { snprintf(d, n, "%s", s); return strlen(s); }
static size_t test_strlcat(char *d, const char *s, size_t n) { size_t l = strlen(d); snprintf(d + l, n - l, "%s", s); return l; }
#define strlcpy test_strlcpy
#define strlcat test_strlcat

typedef struct { int caller; } claw_cap_call_context_t;
enum { CLAW_CAP_KIND_CALLABLE, CLAW_CAP_FLAG_CALLABLE_BY_LLM };
typedef struct {
    const char *id, *name, *family, *description, *input_schema_json;
    int kind, cap_flags;
    esp_err_t (*execute)(const char *, const claw_cap_call_context_t *, char *, size_t);
} claw_cap_descriptor_t;
typedef struct { const char *group_id; const claw_cap_descriptor_t *descriptors; size_t descriptor_count; } claw_cap_group_t;
static bool claw_cap_group_exists(const char *id) { (void)id; return false; }
static esp_err_t claw_cap_register_group(const claw_cap_group_t *g) { (void)g; return ESP_OK; }

typedef enum { HTTP_EVENT_ON_DATA = 1 } esp_http_client_event_id_t;
typedef enum { HTTP_METHOD_POST = 1 } esp_http_client_method_t;
typedef struct { esp_http_client_event_id_t event_id; void *user_data; void *data; int data_len; } esp_http_client_event_t;
typedef struct {
    const char *url; esp_err_t (*event_handler)(esp_http_client_event_t *); void *user_data;
    int timeout_ms, buffer_size; esp_err_t (*crt_bundle_attach)(void *);
} esp_http_client_config_t;
typedef esp_http_client_config_t *esp_http_client_handle_t;
static esp_err_t esp_crt_bundle_attach(void *conf) { (void)conf; return ESP_OK; }

/* Fake Home Assistant */
static char *s_states;
static const char *s_services =
    "[{\"domain\":\"light\",\"services\":{\"turn_on\":{\"fields\":{\"brightness\":{\"selector\":"
    "{\"entity\":[{\"domain\":[\"light\"]}]}},\"entity_id\":{}}},\"turn_off\":{\"fields\":{}}}},"
    "{\"domain\":\"todo\",\"services\":{\"get_items\":{\"description\":\"Get\",\"fields\":{\"status\":{}}}}}]";
static char s_last_url[512];
static char s_last_body[512];
static int s_posts;
static int s_force_status;
static esp_err_t s_force_err;
static int s_status;

static esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c)
{
    esp_http_client_handle_t h = malloc(sizeof(*h));
    *h = *c;
    strlcpy(s_last_url, c->url, sizeof(s_last_url));
    s_last_body[0] = '\0';
    return h;
}
static void esp_http_client_set_header(esp_http_client_handle_t h, const char *k, const char *v) { (void)h; (void)k; (void)v; }
static void esp_http_client_set_method(esp_http_client_handle_t h, esp_http_client_method_t m) { (void)h; (void)m; s_posts++; }
static void esp_http_client_set_post_field(esp_http_client_handle_t h, const char *d, int n) { (void)h; (void)n; strlcpy(s_last_body, d, sizeof(s_last_body)); }
static int esp_http_client_get_status_code(esp_http_client_handle_t h) { (void)h; return s_status; }
static void esp_http_client_cleanup(esp_http_client_handle_t h) { free(h); }
static esp_err_t esp_http_client_perform(esp_http_client_handle_t h)
{
    const char *path = strstr(h->url, "/api/");
    const char *body = "[]";

    s_status = 200;
    if (s_force_status || s_force_err) {
        s_status = s_force_status;
        body = "{\"message\":\"Entity is busy\"}";
    } else if (strcmp(path, "/api/states") == 0) {
        body = s_states;
    } else if (strcmp(path, "/api/services") == 0) {
        body = s_services;
    } else if (strcmp(path, "/api/states/camera.door") == 0) {
        body = "{\"state\":\"idle\",\"attributes\":{\"access_token\":\"SECRET\",\"entity_picture\":\"/x?token=SECRET\","
               "\"brand\":\"Z\"}}";
    } else if (strcmp(path, "/api/states/light.new") == 0) {
        body = "{\"state\":\"on\",\"attributes\":{\"friendly_name\":\"New\",\"brightness\":120}}";
    } else if (strncmp(path, "/api/states/", 12) == 0) {
        s_status = 404;
        body = "{\"message\":\"Entity not found.\"}";
    } else if (strstr(path, "?return_response")) {
        body = "{\"changed_states\":[],\"service_response\":{\"todo.list\":{\"items\":[\"milk\"]}}}";
    }
    for (size_t left = strlen(body), n; left; left -= n, body += n) {
        n = left > 2048 ? 2048 : left;
        esp_http_client_event_t e = { HTTP_EVENT_ON_DATA, h->user_data, (void *)body, (int)n };
        h->event_handler(&e);
    }
    return s_force_err;
}

#include "../src/cap_home_assistant.c"

static char s_out[32 * 1024];
static esp_err_t call(const char *id, const char *input)
{
    for (size_t i = 0; i < s_ha_group.descriptor_count; i++) {
        cJSON *schema = cJSON_Parse(s_ha_descriptors[i].input_schema_json);
        assert(schema);
        cJSON_Delete(schema);
    }
    for (size_t i = 0; i < s_ha_group.descriptor_count; i++) {
        if (strcmp(s_ha_descriptors[i].id, id) == 0) {
            s_out[0] = '\0';
            return s_ha_descriptors[i].execute(input, NULL, s_out, sizeof(s_out));
        }
    }
    assert(!"unknown tool");
    return ESP_FAIL;
}
#define HAS(text) assert(strstr(s_out, text) || (fprintf(stderr, "missing '%s' in: %.400s\n", text, s_out), 0))
#define HASNT(text) assert(!strstr(s_out, text))

int main(void)
{
    /* 400 entities, about 190 KB: four times the old 48 KB limit. */
    s_states = calloc(1, 400 * 1024);
    char *w = s_states;
    *w++ = '[';
    for (int i = 0; i < 400; i++) {
        w += sprintf(w, "%s{\"entity_id\":\"%s.item_%d\",\"state\":\"on\",\"attributes\":{\"friendly_name\":\"N%d\",\"pad\":\"%0400d\"}}",
                     i ? "," : "", i < 50 ? "switch" : "sensor", i, i, 0);
    }
    strcpy(w, "]");

    assert(call("ha_get_entities", "{}") == ESP_ERR_INVALID_STATE);
    cap_home_assistant_set_config(true, "http://ha:8123", "T0KEN");

    assert(call("ha_get_entities", "{}") == ESP_OK);
    HAS("\"total_matching\":400"); HAS("\"truncated\":true");
    assert(call("ha_get_entities", "{\"domain\":\"switch\"}") == ESP_OK);
    HAS("\"total_matching\":50"); HAS("\"truncated\":false"); HAS("switch.item_49");
    assert(call("ha_search_entity", "{\"query\":\"ITEM_399\"}") == ESP_OK);
    HAS("sensor.item_399");

    assert(call("ha_get_state", "{\"entity_id\":\"light.new\"}") == ESP_OK);
    HAS("\"brightness\":120");
    assert(call("ha_get_state", "{\"entity_id\":\"camera.door\"}") == ESP_OK);
    HAS("\"brand\":\"Z\""); HASNT("SECRET");
    assert(call("ha_get_state", "{\"entity_id\":\"light.none\"}") == ESP_ERR_NOT_FOUND);
    HAS("no such entity 'light.none'");
    assert(call("ha_get_state", "{\"entity_id\":\"../config\"}") == ESP_ERR_INVALID_ARG);

    assert(call("ha_list_services", "{}") == ESP_OK);
    HAS("{\"light\":[\"turn_on\",\"turn_off\"],\"todo\":[\"get_items\"]}");
    assert(call("ha_list_services", "{\"domain\":\"light\"}") == ESP_OK);
    HAS("\"turn_on\":[\"brightness\",\"entity_id\"]"); HASNT("get_items");
    assert(call("ha_list_services", "{\"domain\":\"todo\",\"service\":\"get_items\"}") == ESP_OK);
    HAS("\"description\":\"Get\"");
    assert(call("ha_list_services", "{\"domain\":\"nope\"}") == ESP_ERR_NOT_FOUND);

    s_posts = 0;
    assert(call("ha_call_service", "{\"domain\":\"light\",\"service\":\"turn_on\",\"data\":{\"entity_id\":\"light.none\"}}") == ESP_ERR_NOT_FOUND);
    assert(call("ha_call_service", "{\"domain\":\"light\",\"service\":\"turn_on\",\"data\":{\"entity_id\":[\"light.new\",\"light.none\"]}}") == ESP_ERR_NOT_FOUND);
    HAS("Nothing was done"); assert(s_posts == 0);
    assert(call("ha_call_service", "{\"domain\":\"light\",\"service\":\"turn_on\",\"delay_seconds\":2,"
                "\"data\":{\"entity_id\":\"light.new\",\"reason\":\"x\"}}") == ESP_OK);
    HAS("\"ok\":true"); assert(s_posts == 1 && s_delay == 2000 && !strstr(s_last_body, "reason"));
    assert(call("ha_call_service", "{\"domain\":\"light\",\"service\":\"turn_off\",\"data\":{\"entity_id\":\"all\"}}") == ESP_OK);
    assert(call("ha_call_service", "{\"domain\":\"todo\",\"service\":\"get_items\",\"return_response\":true}") == ESP_OK);
    HAS("\"milk\""); assert(strstr(s_last_url, "/api/services/todo/get_items?return_response"));

    s_force_status = 401; s_force_err = ESP_ERR_NOT_SUPPORTED;
    assert(call("ha_get_entities", "{}") == ESP_FAIL);
    HAS("rejected the access token"); HASNT("T0KEN");
    s_force_status = 400; s_force_err = ESP_OK;
    assert(call("ha_call_service", "{\"domain\":\"light\",\"service\":\"nope\"}") == ESP_FAIL);
    HAS("Entity is busy"); HAS("ha_list_services");
    s_force_status = 0; s_force_err = ESP_ERR_HTTP_CONNECT;
    assert(call("ha_list_services", "{}") == ESP_FAIL);
    HAS("could not reach Home Assistant");
    s_force_err = ESP_ERR_HTTP_EAGAIN;
    assert(call("ha_call_service", "{\"domain\":\"script\",\"service\":\"turn_on\"}") == ESP_FAIL);
    HAS("may still have run");

    free(s_states);
    puts("cap_home_assistant host test: OK");
    return 0;
}
