import { createEffect, createMemo, createSignal, Show, type Component } from 'solid-js';
import { t } from '../i18n';
import type { AppConfig } from '../api/client';
import { createConfigTab } from '../state/configTab';
import { TabShell } from '../components/layout/TabShell';
import { PageHeader } from '../components/ui/PageHeader';
import { CollapsibleConfigBlock, StaticConfigBlock } from '../components/ui/ConfigBlocks';
import { TextInput } from '../components/ui/FormField';
import { SavePanel } from '../components/ui/SavePanel';
import { Banner } from '../components/ui/Banner';
import { Switch } from '../components/ui/Switch';
import { Button } from '../components/ui/Button';
import { LabelLink } from '../components/ui/LabelLink';
import { getProviderLinks } from '../constants/externalLinks';
import { pushToast } from '../state/toast';

type PresetKey =
  | 'openai'
  | 'bailian'
  | 'deepseek'
  | 'anthropic'
  | 'kimi_global'
  | 'kimi_cn'
  | 'minimax_global'
  | 'minimax_cn'
  | 'openrouter'
  | 'nvidia'
  | 'groq'
  | 'anthropic_compatible'
  | 'openai_compatible';

type ProviderPreset = {
  llm_backend_type: string;
  llm_base_url: string;
  llm_auth_type: string;
  llm_max_tokens_field: string;
  llm_reasoning_effort?: string;
  llm_default_image_max_bytes: string;
  llm_supports_tools: boolean;
  llm_supports_vision: boolean;
  llm_image_remote_url_only: boolean;
  llm_model: string;
  advanced: boolean;
};

const PROVIDER_PRESETS: Record<PresetKey, ProviderPreset> = {
  openai: {
    llm_backend_type: 'openai_responses',
    llm_base_url: 'https://api.openai.com/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_output_tokens',
    llm_reasoning_effort: 'medium',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'gpt-5.6-sol',
    advanced: false,
  },
  bailian: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://dashscope.aliyuncs.com/compatible-mode/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'qwen3.6-plus',
    advanced: false,
  },
  deepseek: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://api.deepseek.com',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_completion_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: false,
    llm_image_remote_url_only: false,
    llm_model: 'deepseek-v4-pro',
    advanced: false,
  },
  anthropic: {
    llm_backend_type: 'anthropic_compatible',
    llm_base_url: 'https://api.anthropic.com/v1',
    llm_auth_type: 'none',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'claude-sonnet-4-6',
    advanced: false,
  },
  kimi_global: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://api.moonshot.ai/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_completion_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'kimi-k2.6',
    advanced: false,
  },
  kimi_cn: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://api.moonshot.cn/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_completion_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'kimi-k2.6',
    advanced: false,
  },
  minimax_global: {
    llm_backend_type: 'anthropic_compatible',
    llm_base_url: 'https://api.minimaxi.io/anthropic',
    llm_auth_type: 'none',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'MiniMax-M3',
    advanced: false,
  },
  minimax_cn: {
    llm_backend_type: 'anthropic_compatible',
    llm_base_url: 'https://api.minimaxi.com/anthropic',
    llm_auth_type: 'none',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'MiniMax-M3',
    advanced: false,
  },
  openrouter: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://openrouter.ai/api/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: false,
    llm_image_remote_url_only: false,
    llm_model: 'meta-llama/llama-3.3-70b-instruct:free',
    advanced: false,
  },
  nvidia: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://integrate.api.nvidia.com/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: false,
    llm_image_remote_url_only: false,
    llm_model: 'nvidia/nemotron-3.5-lightning-30b-a3b',
    advanced: false,
  },
  groq: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://api.groq.com/openai/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: false,
    llm_image_remote_url_only: false,
    llm_model: 'llama-3.3-70b-versatile',
    advanced: false,
  },
  openai_compatible: {
    llm_backend_type: 'openai_compatible',
    llm_base_url: 'https://api.openai.com/v1',
    llm_auth_type: 'bearer',
    llm_max_tokens_field: 'max_completion_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'gpt-5.4',
    advanced: true,
  },
  anthropic_compatible: {
    llm_backend_type: 'anthropic_compatible',
    llm_base_url: 'https://api.anthropic.com/v1',
    llm_auth_type: 'none',
    llm_max_tokens_field: 'max_tokens',
    llm_default_image_max_bytes: '524288',
    llm_supports_tools: true,
    llm_supports_vision: true,
    llm_image_remote_url_only: false,
    llm_model: 'claude-sonnet-4-6',
    advanced: true,
  },
};

const PRESET_BUTTONS: PresetKey[] = [
  'openai',
  'bailian',
  'deepseek',
  'anthropic',
  'kimi_global',
  'kimi_cn',
  'minimax_global',
  'minimax_cn',
  'openrouter',
  'nvidia',
  'groq',
  'openai_compatible',
  'anthropic_compatible',
];

type LlmForm = {
  llm_api_key: string;
  llm_model: string;
  llm_timeout_ms: string;
  llm_max_tokens: string;
  llm_backend_type: string;
  llm_base_url: string;
  llm_auth_type: string;
  llm_default_image_max_bytes: string;
  llm_max_tokens_field: string;
  llm_reasoning_effort: string;
  llm_supports_tools: boolean;
  llm_supports_vision: boolean;
  llm_image_remote_url_only: boolean;
  llm2_api_key: string;
  llm2_model: string;
  llm2_backend_type: string;
  llm2_base_url: string;
  llm2_auth_type: string;
  llm2_max_tokens_field: string;
  llm3_api_key: string;
  llm3_model: string;
  llm3_backend_type: string;
  llm3_base_url: string;
  llm3_auth_type: string;
  llm3_max_tokens_field: string;
};

function isPositiveInteger(value: string): boolean {
  return /^[1-9]\d*$/.test(value);
}

function parseBool(value: string | undefined): boolean {
  return value === 'true' || value === '1';
}

function presetLabel(key: PresetKey): string {
  switch (key) {
    case 'openai':
      return t('llmProviderOpenai') as string;
    case 'bailian':
      return t('setupLlmProviderBailian') as string;
    case 'deepseek':
      return t('llmProviderDeepSeek') as string;
    case 'anthropic':
      return t('llmProviderAnthropic') as string;
    case 'kimi_global':
      return t('llmProviderKimiGlobal') as string;
    case 'kimi_cn':
      return t('llmProviderKimiCn') as string;
    case 'minimax_global':
      return t('llmProviderMinimaxGlobal') as string;
    case 'minimax_cn':
      return t('llmProviderMinimaxCn') as string;
    case 'openrouter':
      return t('llmProviderOpenRouter') as string;
    case 'nvidia':
      return t('llmProviderNvidia') as string;
    case 'groq':
      return t('llmProviderGroq') as string;
    case 'openai_compatible':
      return t('llmProviderOpenaiCompatible') as string;
    case 'anthropic_compatible':
      return t('llmProviderAnthropicCompatible') as string;
  }
}

export const LlmPage: Component = () => {
  const tab = createConfigTab<LlmForm>({
    tab: 'llm',
    groups: ['llm'],
    toForm: (config: Partial<AppConfig>) => ({
      llm_api_key: config.llm_api_key ?? '',
      llm_model: config.llm_model ?? '',
      llm_timeout_ms: config.llm_timeout_ms ?? '',
      llm_max_tokens: config.llm_max_tokens ?? '',
      llm_backend_type: config.llm_backend_type ?? '',
      llm_base_url: config.llm_base_url ?? '',
      llm_auth_type: config.llm_auth_type ?? '',
      llm_default_image_max_bytes: config.llm_default_image_max_bytes ?? '',
      llm_max_tokens_field: config.llm_max_tokens_field ?? '',
      llm_reasoning_effort: config.llm_reasoning_effort ?? 'medium',
      llm_supports_tools: parseBool(config.llm_supports_tools),
      llm_supports_vision: parseBool(config.llm_supports_vision),
      llm_image_remote_url_only: parseBool(config.llm_image_remote_url_only),
      llm2_api_key: config.llm2_api_key ?? '',
      llm2_model: config.llm2_model ?? '',
      llm2_backend_type: config.llm2_backend_type ?? '',
      llm2_base_url: config.llm2_base_url ?? '',
      llm2_auth_type: config.llm2_auth_type ?? '',
      llm2_max_tokens_field: config.llm2_max_tokens_field ?? '',
      llm3_api_key: config.llm3_api_key ?? '',
      llm3_model: config.llm3_model ?? '',
      llm3_backend_type: config.llm3_backend_type ?? '',
      llm3_base_url: config.llm3_base_url ?? '',
      llm3_auth_type: config.llm3_auth_type ?? '',
      llm3_max_tokens_field: config.llm3_max_tokens_field ?? '',
    }),
    fromForm: (form) => ({
      llm_api_key: form.llm_api_key.trim(),
      llm_model: form.llm_model.trim(),
      llm_timeout_ms: form.llm_timeout_ms.trim(),
      llm_max_tokens: form.llm_max_tokens.trim(),
      llm_backend_type: form.llm_backend_type.trim(),
      llm_base_url: form.llm_base_url.trim(),
      llm_auth_type: form.llm_auth_type.trim(),
      llm_default_image_max_bytes: form.llm_default_image_max_bytes.trim(),
      llm_max_tokens_field: form.llm_max_tokens_field.trim(),
      llm_reasoning_effort: form.llm_reasoning_effort.trim(),
      llm_supports_tools: String(form.llm_supports_tools),
      llm_supports_vision: String(form.llm_supports_vision),
      llm_image_remote_url_only: String(form.llm_image_remote_url_only),
      llm2_api_key: form.llm2_api_key.trim(),
      llm2_model: form.llm2_model.trim(),
      llm2_backend_type: form.llm2_backend_type.trim(),
      llm2_base_url: form.llm2_base_url.trim(),
      llm2_auth_type: form.llm2_auth_type.trim(),
      llm2_max_tokens_field: form.llm2_max_tokens_field.trim(),
      llm3_api_key: form.llm3_api_key.trim(),
      llm3_model: form.llm3_model.trim(),
      llm3_backend_type: form.llm3_backend_type.trim(),
      llm3_base_url: form.llm3_base_url.trim(),
      llm3_auth_type: form.llm3_auth_type.trim(),
      llm3_max_tokens_field: form.llm3_max_tokens_field.trim(),
    }),
  });
  const [validationError, setValidationError] = createSignal<string | null>(null);
  const [advancedOpen, setAdvancedOpen] = createSignal(false);
  const [fallbackOpen, setFallbackOpen] = createSignal(false);
  const [fallback2Open, setFallback2Open] = createSignal(false);
  const [selectedPreset, setSelectedPreset] = createSignal<PresetKey | null>(null);
  const [selectedFallbackPreset, setSelectedFallbackPreset] = createSignal<PresetKey | null>(null);
  const [selectedFallback2Preset, setSelectedFallback2Preset] = createSignal<PresetKey | null>(
    null,
  );
  const providerLinks = createMemo(() => {
    const key = selectedPreset();
    return key ? getProviderLinks(key) : undefined;
  });
  const fallbackProviderLinks = createMemo(() => {
    const key = selectedFallbackPreset();
    return key ? getProviderLinks(key) : undefined;
  });
  const fallback2ProviderLinks = createMemo(() => {
    const key = selectedFallback2Preset();
    return key ? getProviderLinks(key) : undefined;
  });

  createEffect(() => {
    void tab.form.llm_api_key;
    void tab.form.llm_model;
    void tab.form.llm_max_tokens;
    void tab.form.llm_backend_type;
    void tab.form.llm_base_url;
    void tab.form.llm_auth_type;
    void tab.form.llm_default_image_max_bytes;
    void tab.form.llm_max_tokens_field;
    void tab.form.llm_reasoning_effort;
    void tab.form.llm_supports_tools;
    void tab.form.llm_supports_vision;
    void tab.form.llm_image_remote_url_only;
    void tab.form.llm2_api_key;
    void tab.form.llm2_model;
    void tab.form.llm2_backend_type;
    void tab.form.llm2_base_url;
    void tab.form.llm2_auth_type;
    void tab.form.llm2_max_tokens_field;
    void tab.form.llm3_api_key;
    void tab.form.llm3_model;
    void tab.form.llm3_backend_type;
    void tab.form.llm3_base_url;
    void tab.form.llm3_auth_type;
    void tab.form.llm3_max_tokens_field;
    setValidationError(null);
  });

  const applyPreset = (key: PresetKey) => {
    const preset = PROVIDER_PRESETS[key];
    tab.setForm('llm_backend_type', preset.llm_backend_type);
    tab.setForm('llm_base_url', preset.llm_base_url);
    tab.setForm('llm_auth_type', preset.llm_auth_type);
    tab.setForm('llm_max_tokens_field', preset.llm_max_tokens_field);
    tab.setForm('llm_reasoning_effort', preset.llm_reasoning_effort ?? 'medium');
    tab.setForm('llm_default_image_max_bytes', preset.llm_default_image_max_bytes);
    tab.setForm('llm_supports_tools', preset.llm_supports_tools);
    tab.setForm('llm_supports_vision', preset.llm_supports_vision);
    tab.setForm('llm_image_remote_url_only', preset.llm_image_remote_url_only);
    tab.setForm('llm_model', preset.llm_model);
    setSelectedPreset(key);
    setAdvancedOpen(preset.advanced);
  };

  const applyFallbackPreset = (key: PresetKey) => {
    const preset = PROVIDER_PRESETS[key];
    tab.setForm('llm2_backend_type', preset.llm_backend_type);
    tab.setForm('llm2_base_url', preset.llm_base_url);
    tab.setForm('llm2_auth_type', preset.llm_auth_type);
    tab.setForm('llm2_max_tokens_field', preset.llm_max_tokens_field);
    tab.setForm('llm2_model', preset.llm_model);
    setSelectedFallbackPreset(key);
  };

  const clearFallback = () => {
    tab.setForm('llm2_api_key', '');
    tab.setForm('llm2_model', '');
    tab.setForm('llm2_backend_type', '');
    tab.setForm('llm2_base_url', '');
    tab.setForm('llm2_auth_type', '');
    tab.setForm('llm2_max_tokens_field', '');
    setSelectedFallbackPreset(null);
  };

  const applyFallback2Preset = (key: PresetKey) => {
    const preset = PROVIDER_PRESETS[key];
    tab.setForm('llm3_backend_type', preset.llm_backend_type);
    tab.setForm('llm3_base_url', preset.llm_base_url);
    tab.setForm('llm3_auth_type', preset.llm_auth_type);
    tab.setForm('llm3_max_tokens_field', preset.llm_max_tokens_field);
    tab.setForm('llm3_model', preset.llm_model);
    setSelectedFallback2Preset(key);
  };

  const clearFallback2 = () => {
    tab.setForm('llm3_api_key', '');
    tab.setForm('llm3_model', '');
    tab.setForm('llm3_backend_type', '');
    tab.setForm('llm3_base_url', '');
    tab.setForm('llm3_auth_type', '');
    tab.setForm('llm3_max_tokens_field', '');
    setSelectedFallback2Preset(null);
  };

  const handleSave = async () => {
    const requiredFields: Array<[keyof LlmForm, string]> = [
      ['llm_api_key', t('llmApiKey') as string],
      ['llm_model', t('llmModel') as string],
      ['llm_max_tokens', t('llmMaxTokens') as string],
      ['llm_backend_type', t('llmBackend') as string],
      ['llm_base_url', t('llmBaseUrl') as string],
      ['llm_auth_type', t('llmAuthType') as string],
      ['llm_default_image_max_bytes', t('llmDefaultImageMaxBytes') as string],
      ['llm_max_tokens_field', t('llmMaxTokensField') as string],
      ['llm_reasoning_effort', t('llmReasoningEffort') as string],
    ];
    const missing = requiredFields
      .filter(([key]) => typeof tab.form[key] === 'string' && !(tab.form[key] as string).trim())
      .map(([, label]) => label);

    if (missing.length > 0) {
      const message = (t('llmValidationRequiredFields') as string).replace(
        '{fields}',
        missing.join(' / '),
      );
      setValidationError(message);
      pushToast(message, 'error', 5000);
      return;
    }

    if (!isPositiveInteger(tab.form.llm_max_tokens.trim())) {
      const message = t('llmValidationMaxTokens') as string;
      setValidationError(message);
      pushToast(message, 'error', 5000);
      return;
    }

    if (!isPositiveInteger(tab.form.llm_default_image_max_bytes.trim())) {
      const message = t('llmValidationImageMaxBytes') as string;
      setValidationError(message);
      pushToast(message, 'error', 5000);
      return;
    }

    await tab.save();
  };

  return (
    <TabShell>
      <PageHeader title={t('navLlm') as string} description={t('sectionLlm') as string} />
      <Show when={validationError() ?? tab.error()}>
        <div class="px-5 pt-4">
          <Banner kind="error" message={validationError() ?? tab.error() ?? undefined} />
        </div>
      </Show>
      <div class="divide-y divide-[var(--color-border-subtle)] mt-2">
        <StaticConfigBlock title={t('sectionLlm') as string}>
          <div class="flex flex-col gap-3 pt-2">
            <div class="flex flex-col gap-2">
              <div class="text-[0.8rem] text-[var(--color-text-secondary)] font-medium">
                {t('llmFillDefaults') as string}
              </div>
              <div class="flex flex-wrap gap-2">
                {PRESET_BUTTONS.map((key) => (
                  <Button
                    size="sm"
                    variant="secondary"
                    active={selectedPreset() === key}
                    onClick={() => applyPreset(key)}
                  >
                    {presetLabel(key)}
                  </Button>
                ))}
              </div>
            </div>
            <div class="grid gap-3 sm:grid-cols-2">
              <TextInput
                type="password"
                label={
                  <>
                    {t('llmApiKey')}
                    <Show when={providerLinks()}>
                      {(links) => (
                        <LabelLink href={links().consoleUrl}>
                          {t('llmProviderConsole') as string} ↗
                        </LabelLink>
                      )}
                    </Show>
                  </>
                }
                value={tab.form.llm_api_key}
                onInput={(event) => tab.setForm('llm_api_key', event.currentTarget.value)}
              />
              <TextInput
                label={
                  <>
                    {t('llmModel')}
                    <Show when={providerLinks()}>
                      {(links) => (
                        <LabelLink href={links().docsUrl}>
                          {t('llmProviderDocs') as string} ↗
                        </LabelLink>
                      )}
                    </Show>
                  </>
                }
                value={tab.form.llm_model}
                onInput={(event) => tab.setForm('llm_model', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmMaxTokens')}
                placeholder={t('llmMaxTokensPlaceholder') as string}
                value={tab.form.llm_max_tokens}
                onInput={(event) => tab.setForm('llm_max_tokens', event.currentTarget.value)}
              />
            </div>
          </div>
        </StaticConfigBlock>
        <CollapsibleConfigBlock
          title={t('llmAdvanced') as string}
          defaultOpen={false}
          open={advancedOpen()}
          onOpenChange={setAdvancedOpen}
        >
          <div class="grid gap-3 sm:grid-cols-2 pt-2">
            <TextInput
              label={t('llmBackend')}
              placeholder={t('llmBackendPlaceholder') as string}
              value={tab.form.llm_backend_type}
              onInput={(event) => tab.setForm('llm_backend_type', event.currentTarget.value)}
            />
            <TextInput
              type="url"
              label={t('llmBaseUrl')}
              placeholder={t('llmBaseUrlPlaceholder') as string}
              value={tab.form.llm_base_url}
              onInput={(event) => tab.setForm('llm_base_url', event.currentTarget.value)}
            />
            <TextInput
              label={t('llmAuthType')}
              placeholder={t('llmAuthTypePlaceholder') as string}
              value={tab.form.llm_auth_type}
              onInput={(event) => tab.setForm('llm_auth_type', event.currentTarget.value)}
            />
            <TextInput
              label={t('llmMaxTokensField')}
              placeholder={t('llmMaxTokensFieldPlaceholder') as string}
              value={tab.form.llm_max_tokens_field}
              onInput={(event) => tab.setForm('llm_max_tokens_field', event.currentTarget.value)}
            />
            <TextInput
              label={t('llmDefaultImageMaxBytes')}
              placeholder={t('llmDefaultImageMaxBytesPlaceholder') as string}
              value={tab.form.llm_default_image_max_bytes}
              onInput={(event) =>
                tab.setForm('llm_default_image_max_bytes', event.currentTarget.value)
              }
            />
            <TextInput
              label={t('llmReasoningEffort')}
              placeholder={t('llmReasoningEffortPlaceholder') as string}
              value={tab.form.llm_reasoning_effort}
              onInput={(event) => tab.setForm('llm_reasoning_effort', event.currentTarget.value)}
            />
            <TextInput
              label={t('llmTimeout')}
              placeholder={t('llmTimeoutPlaceholder') as string}
              value={tab.form.llm_timeout_ms}
              onInput={(event) => tab.setForm('llm_timeout_ms', event.currentTarget.value)}
            />
            <div class="flex items-start">
              <Switch
                checked={tab.form.llm_supports_tools}
                onChange={(checked) => tab.setForm('llm_supports_tools', checked)}
                label={t('llmSupportsTools') as string}
              />
            </div>
            <div class="flex items-start">
              <Switch
                checked={tab.form.llm_supports_vision}
                onChange={(checked) => tab.setForm('llm_supports_vision', checked)}
                label={t('llmSupportsVision') as string}
              />
            </div>
            <div class="flex items-start">
              <Switch
                checked={tab.form.llm_image_remote_url_only}
                onChange={(checked) => tab.setForm('llm_image_remote_url_only', checked)}
                label={t('llmImageRemoteUrlOnly') as string}
              />
            </div>
          </div>
        </CollapsibleConfigBlock>
        <CollapsibleConfigBlock
          title={t('llmFallbackTitle') as string}
          defaultOpen={false}
          open={fallbackOpen()}
          onOpenChange={setFallbackOpen}
        >
          <div class="flex flex-col gap-3 pt-2">
            <p class="text-[0.78rem] text-[var(--color-text-muted)] m-0">{t('llmFallbackHint')}</p>
            <div class="flex flex-col gap-2">
              <div class="flex flex-wrap gap-2">
                {PRESET_BUTTONS.map((key) => (
                  <Button
                    size="sm"
                    variant="secondary"
                    active={selectedFallbackPreset() === key}
                    onClick={() => applyFallbackPreset(key)}
                  >
                    {presetLabel(key)}
                  </Button>
                ))}
                <Button size="sm" variant="secondary" onClick={clearFallback}>
                  {t('llmFallbackClear') as string}
                </Button>
              </div>
            </div>
            <div class="grid gap-3 sm:grid-cols-2">
              <TextInput
                type="password"
                label={
                  <>
                    {t('llmFallbackApiKey')}
                    <Show when={fallbackProviderLinks()}>
                      {(links) => (
                        <LabelLink href={links().consoleUrl}>
                          {t('llmProviderConsole') as string} ↗
                        </LabelLink>
                      )}
                    </Show>
                  </>
                }
                value={tab.form.llm2_api_key}
                onInput={(event) => tab.setForm('llm2_api_key', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallbackModel') as string}
                value={tab.form.llm2_model}
                onInput={(event) => tab.setForm('llm2_model', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallbackBackend') as string}
                placeholder={t('llmBackendPlaceholder') as string}
                value={tab.form.llm2_backend_type}
                onInput={(event) => tab.setForm('llm2_backend_type', event.currentTarget.value)}
              />
              <TextInput
                type="url"
                label={t('llmFallbackBaseUrl') as string}
                placeholder={t('llmBaseUrlPlaceholder') as string}
                value={tab.form.llm2_base_url}
                onInput={(event) => tab.setForm('llm2_base_url', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallbackAuthType') as string}
                placeholder={t('llmAuthTypePlaceholder') as string}
                value={tab.form.llm2_auth_type}
                onInput={(event) => tab.setForm('llm2_auth_type', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallbackMaxTokensField') as string}
                placeholder={t('llmMaxTokensFieldPlaceholder') as string}
                value={tab.form.llm2_max_tokens_field}
                onInput={(event) => tab.setForm('llm2_max_tokens_field', event.currentTarget.value)}
              />
            </div>
          </div>
        </CollapsibleConfigBlock>
        <CollapsibleConfigBlock
          title={t('llmFallback2Title') as string}
          defaultOpen={false}
          open={fallback2Open()}
          onOpenChange={setFallback2Open}
        >
          <div class="flex flex-col gap-3 pt-2">
            <p class="text-[0.78rem] text-[var(--color-text-muted)] m-0">{t('llmFallback2Hint')}</p>
            <div class="flex flex-col gap-2">
              <div class="flex flex-wrap gap-2">
                {PRESET_BUTTONS.map((key) => (
                  <Button
                    size="sm"
                    variant="secondary"
                    active={selectedFallback2Preset() === key}
                    onClick={() => applyFallback2Preset(key)}
                  >
                    {presetLabel(key)}
                  </Button>
                ))}
                <Button size="sm" variant="secondary" onClick={clearFallback2}>
                  {t('llmFallback2Clear') as string}
                </Button>
              </div>
            </div>
            <div class="grid gap-3 sm:grid-cols-2">
              <TextInput
                type="password"
                label={
                  <>
                    {t('llmFallback2ApiKey')}
                    <Show when={fallback2ProviderLinks()}>
                      {(links) => (
                        <LabelLink href={links().consoleUrl}>
                          {t('llmProviderConsole') as string} ↗
                        </LabelLink>
                      )}
                    </Show>
                  </>
                }
                value={tab.form.llm3_api_key}
                onInput={(event) => tab.setForm('llm3_api_key', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallback2Model') as string}
                value={tab.form.llm3_model}
                onInput={(event) => tab.setForm('llm3_model', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallback2Backend') as string}
                placeholder={t('llmBackendPlaceholder') as string}
                value={tab.form.llm3_backend_type}
                onInput={(event) => tab.setForm('llm3_backend_type', event.currentTarget.value)}
              />
              <TextInput
                type="url"
                label={t('llmFallback2BaseUrl') as string}
                placeholder={t('llmBaseUrlPlaceholder') as string}
                value={tab.form.llm3_base_url}
                onInput={(event) => tab.setForm('llm3_base_url', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallback2AuthType') as string}
                placeholder={t('llmAuthTypePlaceholder') as string}
                value={tab.form.llm3_auth_type}
                onInput={(event) => tab.setForm('llm3_auth_type', event.currentTarget.value)}
              />
              <TextInput
                label={t('llmFallback2MaxTokensField') as string}
                placeholder={t('llmMaxTokensFieldPlaceholder') as string}
                value={tab.form.llm3_max_tokens_field}
                onInput={(event) => tab.setForm('llm3_max_tokens_field', event.currentTarget.value)}
              />
            </div>
          </div>
        </CollapsibleConfigBlock>
      </div>
      <SavePanel
        dirty={tab.dirty()}
        saving={tab.saving()}
        onSave={() => handleSave().catch(() => undefined)}
        onDiscard={tab.discard}
        note={t('restartHint') as string}
      />
    </TabShell>
  );
};
