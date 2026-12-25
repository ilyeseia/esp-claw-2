/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "claw_core_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"

static const char *TAG = "claw_core_llm";

#ifndef CLAW_CORE_LOG_FULL_LLM_REQUEST
#define CLAW_CORE_LOG_FULL_LLM_REQUEST 0
#endif

static portMUX_TYPE s_usage_mux = portMUX_INITIALIZER_UNLOCKED;
static claw_core_llm_usage_totals_t s_usage_totals;

/* Called after every successful chat_messages() call (primary or fallback
 * backend). Only whole requests are counted here — a per-round accounting
 * inside the agent's tool-call loop would double count, since each round of
 * that loop is itself a full chat_messages() call already. */
static void claw_core_llm_accumulate_usage(const claw_llm_response_t *response)
{
    if (!response) {
        return;
    }

    bool has_usage = response->usage_prompt_tokens >= 0 ||
                     response->usage_completion_tokens >= 0 ||
                     response->usage_total_tokens >= 0;

    portENTER_CRITICAL(&s_usage_mux);
    if (has_usage) {
        s_usage_totals.request_count_with_usage++;
        if (response->usage_prompt_tokens >= 0) {
            s_usage_totals.total_prompt_tokens += (uint64_t)response->usage_prompt_tokens;
        }
        if (response->usage_completion_tokens >= 0) {
            s_usage_totals.total_completion_tokens += (uint64_t)response->usage_completion_tokens;
        }
        if (response->usage_total_tokens >= 0) {
            s_usage_totals.total_tokens += (uint64_t)response->usage_total_tokens;
        } else if (response->usage_prompt_tokens >= 0 && response->usage_completion_tokens >= 0) {
            s_usage_totals.total_tokens +=
                (uint64_t)(response->usage_prompt_tokens + response->usage_completion_tokens);
        }
    } else {
        s_usage_totals.request_count_unknown_usage++;
    }
    portEXIT_CRITICAL(&s_usage_mux);
}

void claw_core_llm_get_usage_totals(claw_core_llm_usage_totals_t *out_totals)
{
    if (!out_totals) {
        return;
    }
    portENTER_CRITICAL(&s_usage_mux);
    *out_totals = s_usage_totals;
    portEXIT_CRITICAL(&s_usage_mux);
}

void claw_core_llm_reset_usage_totals(void)
{
    portENTER_CRITICAL(&s_usage_mux);
    memset(&s_usage_totals, 0, sizeof(s_usage_totals));
    portEXIT_CRITICAL(&s_usage_mux);
}

static char *dup_printf(const char *fmt, ...)
{
    va_list args;
    va_list copy;
    int needed;
    char *buf;

    va_start(args, fmt);
    va_copy(copy, args);
    needed = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (needed < 0) {
        va_end(args);
        return NULL;
    }

    buf = calloc(1, (size_t)needed + 1);
    if (!buf) {
        va_end(args);
        return NULL;
    }

    vsnprintf(buf, (size_t)needed + 1, fmt, args);
    va_end(args);
    return buf;
}

void claw_core_llm_config_free(claw_core_llm_config_t *config)
{
    if (!config) {
        return;
    }

    free((char *)config->api_key);
    free((char *)config->backend_type);
    free((char *)config->model);
    free((char *)config->base_url);
    free((char *)config->auth_type);
    free((char *)config->max_tokens_field);
    free((char *)config->reasoning_effort);
    memset(config, 0, sizeof(*config));
}

esp_err_t claw_core_llm_config_copy(claw_core_llm_config_t *dst,
                                    const claw_core_llm_config_t *src)
{
    if (!dst || !src) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(dst, 0, sizeof(*dst));
    dst->api_key = src->api_key ? strdup(src->api_key) : NULL;
    dst->backend_type = src->backend_type ? strdup(src->backend_type) : NULL;
    dst->model = src->model ? strdup(src->model) : NULL;
    dst->base_url = src->base_url ? strdup(src->base_url) : NULL;
    dst->auth_type = src->auth_type ? strdup(src->auth_type) : NULL;
    dst->max_tokens_field = src->max_tokens_field ? strdup(src->max_tokens_field) : NULL;
    dst->reasoning_effort = src->reasoning_effort ? strdup(src->reasoning_effort) : NULL;
    dst->timeout_ms = src->timeout_ms;
    dst->max_tokens = src->max_tokens;
    dst->image_max_bytes = src->image_max_bytes;
    dst->supports_tools = src->supports_tools;
    dst->supports_vision = src->supports_vision;
    dst->image_remote_url_only = src->image_remote_url_only;

    if ((src->api_key && !dst->api_key) ||
            (src->backend_type && !dst->backend_type) ||
            (src->model && !dst->model) ||
            (src->base_url && !dst->base_url) ||
            (src->auth_type && !dst->auth_type) ||
            (src->max_tokens_field && !dst->max_tokens_field) ||
            (src->reasoning_effort && !dst->reasoning_effort)) {
        claw_core_llm_config_free(dst);
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

bool claw_core_llm_config_ready(claw_core_state_t *core,
                                char *message,
                                size_t message_size)
{
    bool ready = false;
    const char *reason = NULL;

    if (!core || !message || message_size == 0) {
        return false;
    }

    message[0] = '\0';
    if (core->llm_lock) {
        xSemaphoreTake(core->llm_lock, portMAX_DELAY);
    }
    if ((!core->llm_config.api_key || !core->llm_config.api_key[0]) &&
            (!core->llm_config.backend_type ||
             strcmp(core->llm_config.backend_type, "trial") != 0)) {
        reason = "LLM API token is not configured. Open the device settings page and set the LLM API token before chatting.";
    } else if (!core->llm_config.backend_type || !core->llm_config.backend_type[0]) {
        reason = "LLM backend is not configured. Open the device settings page and select an LLM backend before chatting.";
    } else if (!core->llm_config.model || !core->llm_config.model[0]) {
        reason = "LLM model is not configured. Open the device settings page and set an LLM model before chatting.";
    } else if (!core->llm_config.base_url || !core->llm_config.base_url[0]) {
        reason = "LLM base URL is not configured. Open the device settings page and set the LLM base URL before chatting.";
    } else {
        ready = true;
    }
    if (!ready && reason) {
        strlcpy(message, reason, message_size);
    }
    if (core->llm_lock) {
        xSemaphoreGive(core->llm_lock);
    }
    return ready;
}

esp_err_t claw_core_llm_init(const claw_core_llm_config_t *config,
                             claw_llm_runtime_t **out_runtime,
                             char **out_error_message)
{
    claw_llm_runtime_config_t runtime_config = {0};
    esp_err_t err;

    if (out_runtime) {
        *out_runtime = NULL;
    }
    if (out_error_message) {
        *out_error_message = NULL;
    }
    if (!config || !config->api_key || !config->model || !out_runtime || !out_error_message) {
        return ESP_ERR_INVALID_ARG;
    }

    runtime_config.api_key = config->api_key;
    runtime_config.backend_type = config->backend_type;
    runtime_config.model = config->model;
    runtime_config.base_url = config->base_url;
    runtime_config.auth_type = config->auth_type;
    runtime_config.max_tokens_field = config->max_tokens_field;
    runtime_config.reasoning_effort = config->reasoning_effort;
    runtime_config.timeout_ms = config->timeout_ms;
    runtime_config.max_tokens = config->max_tokens;
    runtime_config.image_max_bytes = config->image_max_bytes;
    runtime_config.supports_tools = config->supports_tools;
    runtime_config.supports_vision = config->supports_vision;
    runtime_config.image_remote_url_only = config->image_remote_url_only;
    err = claw_llm_runtime_init(out_runtime, &runtime_config, out_error_message);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init: runtime init failed err=0x%x", err);
    }
    return err;
}

static esp_err_t claw_core_llm_ensure_runtime_locked(claw_core_handle_t core,
                                                     char **out_error_message)
{
    if (!core || !out_error_message) {
        return ESP_ERR_INVALID_ARG;
    }
    if (core->llm_runtime) {
        return ESP_OK;
    }
    return claw_core_llm_init(&core->llm_config, &core->llm_runtime, out_error_message);
}

bool claw_core_llm_fallback_config_ready(claw_core_state_t *core)
{
    if (!core) {
        return false;
    }
    return core->llm_fallback_config.backend_type && core->llm_fallback_config.backend_type[0] &&
           core->llm_fallback_config.base_url && core->llm_fallback_config.base_url[0] &&
           core->llm_fallback_config.model && core->llm_fallback_config.model[0];
}

bool claw_core_llm_fallback2_config_ready(claw_core_state_t *core)
{
    if (!core) {
        return false;
    }
    return core->llm_fallback2_config.backend_type && core->llm_fallback2_config.backend_type[0] &&
           core->llm_fallback2_config.base_url && core->llm_fallback2_config.base_url[0] &&
           core->llm_fallback2_config.model && core->llm_fallback2_config.model[0];
}

static esp_err_t claw_core_llm_ensure_fallback_runtime_locked(claw_core_handle_t core,
                                                               char **out_error_message)
{
    if (!core || !out_error_message) {
        return ESP_ERR_INVALID_ARG;
    }
    if (core->llm_fallback_runtime) {
        return ESP_OK;
    }
    return claw_core_llm_init(&core->llm_fallback_config, &core->llm_fallback_runtime, out_error_message);
}

static esp_err_t claw_core_llm_ensure_fallback2_runtime_locked(claw_core_handle_t core,
                                                                char **out_error_message)
{
    if (!core || !out_error_message) {
        return ESP_ERR_INVALID_ARG;
    }
    if (core->llm_fallback2_runtime) {
        return ESP_OK;
    }
    return claw_core_llm_init(&core->llm_fallback2_config, &core->llm_fallback2_runtime, out_error_message);
}

/* The HTTP transport (claw_llm_http_transport.c) collapses every non-200
 * response into ESP_FAIL, but it does encode the numeric status and the
 * provider's own error text into *out_error_message as "HTTP <status>: ...".
 * Recognize a quota/rate-limit-exhausted backend from that text so the
 * fallback chain can report *why* it is moving to the next model, without
 * threading a new structured error type through every backend's vtable.
 * Covers OpenAI/DeepSeek/Qwen-style 429 + "insufficient_quota"/"rate_limit"
 * and Anthropic's "rate_limit_error", plus a plain-text "quota" mention for
 * backends whose JSON error shape isn't one of the above. */
static bool claw_core_llm_error_is_quota_exceeded(const char *error_message)
{
    int status = 0;

    if (!error_message) {
        return false;
    }
    if (sscanf(error_message, "HTTP %d", &status) == 1 && status == 429) {
        return true;
    }
    return strcasestr(error_message, "insufficient_quota") != NULL ||
           strcasestr(error_message, "rate_limit") != NULL ||
           strcasestr(error_message, "rate limit") != NULL ||
           strcasestr(error_message, "quota") != NULL;
}

static const char *claw_core_llm_error_reason(const char *error_message)
{
    return claw_core_llm_error_is_quota_exceeded(error_message) ?
           "quota/rate-limit exceeded" : "error";
}

esp_err_t claw_core_llm_chat_messages(claw_core_handle_t core,
                                      const char *system_prompt,
                                      cJSON *messages,
                                      const char *tools_json,
                                      claw_core_llm_response_t *out_response,
                                      char **out_error_message)
{
    claw_llm_chat_request_t request = {0};
#if CLAW_CORE_LOG_FULL_LLM_REQUEST
    char *messages_json = NULL;
#endif

    if (!core) {
        if (out_error_message) {
            *out_error_message = dup_printf("LLM runtime is not initialized");
        }
        ESP_LOGE(TAG, "chat_messages: runtime is not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    if (!system_prompt || !messages || !out_response || !out_error_message || !cJSON_IsArray(messages)) {
        return ESP_ERR_INVALID_ARG;
    }

    request.system_prompt = system_prompt;
    request.messages = messages;
    request.tools_json = tools_json;
    request.abort_flag = &core->inflight_abort;

#if CLAW_CORE_LOG_FULL_LLM_REQUEST
    messages_json = cJSON_PrintUnformatted(messages);
    if (messages_json) {
        ESP_LOGI(TAG, "llm_request system_prompt=%s", system_prompt);
        ESP_LOGI(TAG, "llm_request messages=%s", messages_json);
        ESP_LOGI(TAG, "llm_request tools=%s", tools_json ? tools_json : "[]");
        free(messages_json);
    } else {
        ESP_LOGE(TAG, "failed to render full LLM request messages");
    }
#endif

    if (core->llm_lock) {
        xSemaphoreTake(core->llm_lock, portMAX_DELAY);
    }
    esp_err_t err = claw_core_llm_ensure_runtime_locked(core, out_error_message);
    if (err == ESP_OK) {
        err = claw_llm_runtime_chat(core->llm_runtime, &request, out_response, out_error_message);
    }
    if (err != ESP_OK && claw_core_llm_fallback_config_ready(core)) {
        ESP_LOGW(TAG, "chat_messages: primary backend failed (%s, err=0x%x); trying fallback backend 1",
                 claw_core_llm_error_reason(out_error_message ? *out_error_message : NULL), err);
        if (out_error_message && *out_error_message) {
            free(*out_error_message);
            *out_error_message = NULL;
        }
        err = claw_core_llm_ensure_fallback_runtime_locked(core, out_error_message);
        if (err == ESP_OK) {
            err = claw_llm_runtime_chat(core->llm_fallback_runtime, &request, out_response,
                                        out_error_message);
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "chat_messages: fallback backend 1 succeeded");
        } else {
            ESP_LOGW(TAG, "chat_messages: fallback backend 1 failed (%s, err=0x%x)",
                     claw_core_llm_error_reason(out_error_message ? *out_error_message : NULL), err);
        }
    }
    if (err != ESP_OK && claw_core_llm_fallback2_config_ready(core)) {
        if (out_error_message && *out_error_message) {
            free(*out_error_message);
            *out_error_message = NULL;
        }
        err = claw_core_llm_ensure_fallback2_runtime_locked(core, out_error_message);
        if (err == ESP_OK) {
            err = claw_llm_runtime_chat(core->llm_fallback2_runtime, &request, out_response,
                                        out_error_message);
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "chat_messages: fallback backend 2 succeeded");
        } else {
            ESP_LOGE(TAG, "chat_messages: fallback backend 2 also failed err=0x%x", err);
        }
    }
    if (core->llm_lock) {
        xSemaphoreGive(core->llm_lock);
    }
    if (err == ESP_OK) {
        claw_core_llm_accumulate_usage(out_response);
    } else {
        ESP_LOGE(TAG, "chat_messages: runtime chat failed err=0x%x", err);
    }
    return err;
}

esp_err_t claw_core_llm_infer_media(claw_core_handle_t core,
                                    const claw_llm_media_request_t *request,
                                    char **out_text,
                                    char **out_error_message)
{
    esp_err_t err;

    if (!core) {
        if (out_error_message) {
            *out_error_message = dup_printf("LLM runtime is not initialized");
        }
        ESP_LOGE(TAG, "infer_media: runtime is not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    if (!request || !out_text || !out_error_message) {
        return ESP_ERR_INVALID_ARG;
    }
    if (core->llm_lock) {
        xSemaphoreTake(core->llm_lock, portMAX_DELAY);
    }
    err = claw_core_llm_ensure_runtime_locked(core, out_error_message);
    if (err == ESP_OK) {
        err = claw_llm_runtime_infer_media(core->llm_runtime, request, out_text, out_error_message);
    }
    if (err != ESP_OK && claw_core_llm_fallback_config_ready(core)) {
        ESP_LOGW(TAG, "infer_media: primary backend failed (%s, err=0x%x); trying fallback backend 1",
                 claw_core_llm_error_reason(out_error_message ? *out_error_message : NULL), err);
        if (out_error_message && *out_error_message) {
            free(*out_error_message);
            *out_error_message = NULL;
        }
        err = claw_core_llm_ensure_fallback_runtime_locked(core, out_error_message);
        if (err == ESP_OK) {
            err = claw_llm_runtime_infer_media(core->llm_fallback_runtime, request, out_text,
                                               out_error_message);
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "infer_media: fallback backend 1 succeeded");
        } else {
            ESP_LOGW(TAG, "infer_media: fallback backend 1 failed (%s, err=0x%x)",
                     claw_core_llm_error_reason(out_error_message ? *out_error_message : NULL), err);
        }
    }
    if (err != ESP_OK && claw_core_llm_fallback2_config_ready(core)) {
        if (out_error_message && *out_error_message) {
            free(*out_error_message);
            *out_error_message = NULL;
        }
        err = claw_core_llm_ensure_fallback2_runtime_locked(core, out_error_message);
        if (err == ESP_OK) {
            err = claw_llm_runtime_infer_media(core->llm_fallback2_runtime, request, out_text,
                                               out_error_message);
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "infer_media: fallback backend 2 succeeded");
        } else {
            ESP_LOGE(TAG, "infer_media: fallback backend 2 also failed err=0x%x", err);
        }
    }
    if (core->llm_lock) {
        xSemaphoreGive(core->llm_lock);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "infer_media: runtime inference failed err=0x%x media_count=%zu",
                 err, request->media_count);
    }
    return err;
}

esp_err_t claw_core_llm_register_custom_backend(const claw_llm_custom_backend_registration_t *registration)
{
    esp_err_t err = claw_llm_register_custom_backend(registration);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "register_custom_backend: failed err=0x%x", err);
    }
    return err;
}

void claw_core_llm_response_free(claw_core_llm_response_t *response)
{
    claw_llm_response_free(response);
}
