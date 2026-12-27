/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/* Only the allowed Telegram user may reach the agent. Run with run.sh. */
#undef NDEBUG
#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"

typedef int esp_err_t;
enum { ESP_OK = 0, ESP_ERR_INVALID_ARG = 0x102, ESP_ERR_INVALID_STATE };
#define ESP_LOGI(tag, ...) ((void)0)
#define ESP_LOGW(tag, ...) ((void)0)
#define strlcpy(d, s, n) ((void)snprintf(d, n, "%s", s))

static struct { char allowed_user_id[24]; bool enable_inbound_attachments; int64_t next_update_id; } s_tg;
static bool s_tg_initialized = true;
static int s_texts, s_files;

static bool cap_im_tg_dedup_check_and_record(const char *key) { (void)key; return false; }
static cJSON *cap_im_tg_select_best_photo(cJSON *m) { return cJSON_GetArrayItem(cJSON_GetObjectItem(m, "photo"), 0); }
static void cap_im_tg_queue_attachment(const char *c, const char *s, const char *m, const char *k, const char *f,
                                       const char *n, const char *mime, const char *cap, const char *t)
{ (void)c; (void)s; (void)m; (void)k; (void)f; (void)n; (void)mime; (void)cap; (void)t; s_files++; }
static esp_err_t cap_im_tg_publish_inbound_text(const char *c, const char *s, const char *m, const char *t)
{ (void)c; (void)s; (void)m; (void)t; s_texts++; return ESP_OK; }

#include "cap_im_tg_cut.inc"

/* Sends one update with a text, a photo and a document; returns how many of the three got through. */
static int deliver(const char *from, const char *chat)
{
    static int id;
    char json[512];

    snprintf(json, sizeof(json), "{\"update_id\":%d,\"message\":{\"message_id\":1,%s\"chat\":{\"id\":%s},"
             "\"text\":\"open the lock\",\"photo\":[{\"file_id\":\"p\"}],\"document\":{\"file_id\":\"d\"}}}",
             ++id, from, chat);
    cJSON *update = cJSON_Parse(json);
    assert(update);
    s_texts = s_files = 0;
    cap_im_tg_handle_update(update);
    cJSON_Delete(update);
    assert(s_tg.next_update_id == id + 1); /* a refused message must not be fetched again */
    return s_texts + s_files;
}

int main(void)
{
    s_tg.enable_inbound_attachments = true;
    assert(deliver("\"from\":{\"id\":111},", "111") == 3); /* no restriction configured */

    assert(cap_im_tg_set_allowed_user("9876543210") == ESP_OK); /* above 32 bits, like recent accounts */
    assert(deliver("\"from\":{\"id\":9876543210},", "9876543210") == 3);
    assert(deliver("\"from\":{\"id\":9876543210},", "-100123") == 3);  /* owner in a group */
    assert(deliver("\"from\":{\"id\":111},", "111") == 0);
    assert(deliver("\"from\":{\"id\":111},", "9876543210") == 0);     /* the chat ID is not enough */
    assert(deliver("\"from\":{\"id\":98765432101},", "1") == 0);
    assert(deliver("\"from\":{\"id\":987654321},", "1") == 0);
    assert(deliver("", "9876543210") == 0);                            /* no sender at all */

    assert(cap_im_tg_set_allowed_user("123456789012345678901234") == ESP_ERR_INVALID_ARG);
    assert(deliver("\"from\":{\"id\":111},", "111") == 0); /* a refused setting keeps the old one */
    printf("cap_im_tg sender test: OK\n");
    return 0;
}
