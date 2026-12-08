<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import DeathPanel from './components/DeathPanel.vue'
import EventsPanel from './components/EventsPanel.vue'
import UnitsPanel from './components/UnitsPanel.vue'
import {
  currentLanguage,
  localizeServerText,
  setLanguage,
  t,
} from './i18n'
import { setSkin } from './skin'
import { useSnapshot } from './useSnapshot'
import type { AppLanguage, AppSkin, EventUnitFilter } from './types'

type TabId = 'deaths' | 'events' | 'units'

const tabs = computed<Array<{ id: TabId; label: string; hint: string }>>(() => [
  { id: 'deaths', label: t('tabs.deaths'), hint: 'SETTLEMENT' },
  { id: 'events', label: t('tabs.events'), hint: 'EVENTS' },
  { id: 'units', label: t('tabs.units'), hint: 'UNITS' },
])

const {
  snapshot,
  historyItems,
  historyError,
  settlementPage,
  settlementPageLoading,
  settlementPageError,
  eventPage,
  eventPageLoading,
  eventPageError,
  settlementDetail,
  settlementDetailLoading,
  settlementDetailError,
  command,
  requestSettlementPage,
  requestEventPage,
  requestSettlementDetail,
  requestHistory,
  loadHistory,
  resumeLive,
  windowMaximized,
  settings,
  settingsLoading,
  settingsSaving,
  settingsSaved,
  settingsError,
  logs,
  logsLoading,
  requestLogs,
  requestSettings,
  saveSettings,
} = useSnapshot()
const activeTab = ref<TabId>('deaths')
const query = ref('')
const victimFilter = ref<EventUnitFilter | null>(null)
const sourceFilter = ref<EventUnitFilter | null>(null)
const historyOpen = ref(false)
const settingsOpen = ref(false)
const settingsDraftShowInGameDeathSummary = ref(true)
const settingsDraftLanguage = ref<AppLanguage>('CN')
const settingsDraftSkin = ref<AppSkin>('ember')
const settingsDraftDebugLog = ref(false)
const settingsDraftIntervalMs = ref(50)
const settingsDraftAutoAttach = ref(true)
const settingsDraftForceVersion = ref('')
const settingsDraftReadPluginLog = ref(true)
const settingsDraftPluginLogPath = ref('')
const settingsDraftIgnoreUnitNames = ref('')
const settingsDraftAllySlots = ref('')
const settingsDraftModelEnabled = ref(true)
const settingsDraftModelSelftest = ref(false)
const settingsDraftModelPanelTest = ref(false)
const settingsDraftMapScan = ref(false)
const settingsDraftHookModel = ref(false)
const settingsDraftEngineProbe = ref(false)
const settingsDraftModelCam = ref('')
const settingsDraftModelGlowSlot = ref(-1)

const desktop = computed(() => snapshot.value.desktop)
const statusText = computed(() =>
  localizeServerText(desktop.value?.status || snapshot.value.message),
)
const sourceLabelText = computed(() =>
  localizeServerText(desktop.value?.sourceLabel || ''),
)

watch(settings, value => {
  if (!value) return
  settingsDraftShowInGameDeathSummary.value = value.showInGameDeathSummary
  settingsDraftLanguage.value = value.language
  settingsDraftSkin.value = value.skin
  settingsDraftDebugLog.value = value.debugLog ?? false
  settingsDraftIntervalMs.value = value.intervalMs ?? 50
  settingsDraftAutoAttach.value = value.autoAttach ?? true
  settingsDraftForceVersion.value = value.forceVersion ?? ''
  settingsDraftReadPluginLog.value = value.readPluginLog ?? true
  settingsDraftPluginLogPath.value = value.pluginLogPath ?? ''
  settingsDraftIgnoreUnitNames.value = value.ignoreUnitNames ?? ''
  settingsDraftAllySlots.value = value.allySlots ?? ''
  settingsDraftModelEnabled.value = value.modelEnabled ?? true
  settingsDraftModelSelftest.value = value.modelSelftest ?? false
  settingsDraftModelPanelTest.value = value.modelPanelTest ?? false
  settingsDraftMapScan.value = value.mapScan ?? false
  settingsDraftHookModel.value = value.hookModel ?? false
  settingsDraftEngineProbe.value = value.engineProbe ?? false
  settingsDraftModelCam.value = value.modelCam ?? settingsDraftModelCam.value
  settingsDraftModelGlowSlot.value = value.modelGlowSlot ?? -1
  setLanguage(value.language)
  setSkin(value.skin)
})

watch(settingsSaved, saved => {
  if (!saved) return
  settingsOpen.value = false
  settingsSaved.value = false
})

function openHistory() {
  historyOpen.value = true
  requestHistory()
}

function openSettings() {
  settingsOpen.value = true
  settingsDraftShowInGameDeathSummary.value = settings.value?.showInGameDeathSummary ?? true
  settingsDraftLanguage.value = settings.value?.language ?? currentLanguage.value
  settingsDraftSkin.value = settings.value?.skin ?? 'ember'
  settingsDraftDebugLog.value = settings.value?.debugLog ?? false
  settingsDraftIntervalMs.value = settings.value?.intervalMs ?? 50
  settingsDraftAutoAttach.value = settings.value?.autoAttach ?? true
  settingsDraftForceVersion.value = settings.value?.forceVersion ?? ''
  settingsDraftReadPluginLog.value = settings.value?.readPluginLog ?? true
  settingsDraftPluginLogPath.value = settings.value?.pluginLogPath ?? ''
  settingsDraftIgnoreUnitNames.value = settings.value?.ignoreUnitNames ?? ''
  settingsDraftAllySlots.value = settings.value?.allySlots ?? ''
  settingsDraftModelEnabled.value = settings.value?.modelEnabled ?? true
  settingsDraftModelSelftest.value = settings.value?.modelSelftest ?? false
  settingsDraftModelPanelTest.value = settings.value?.modelPanelTest ?? false
  settingsDraftMapScan.value = settings.value?.mapScan ?? false
  settingsDraftHookModel.value = settings.value?.hookModel ?? false
  settingsDraftEngineProbe.value = settings.value?.engineProbe ?? false
  settingsDraftModelCam.value = settings.value?.modelCam ?? settingsDraftModelCam.value
  settingsDraftModelGlowSlot.value = settings.value?.modelGlowSlot ?? -1
  requestSettings()
}

function closeSettings() {
  if (!settingsSaving.value) settingsOpen.value = false
}

function applySettings() {
  saveSettings(
    settingsDraftShowInGameDeathSummary.value,
    settingsDraftLanguage.value,
    settingsDraftSkin.value,
    {
      debugLog: settingsDraftDebugLog.value,
      intervalMs: settingsDraftIntervalMs.value,
      autoAttach: settingsDraftAutoAttach.value,
      forceVersion: settingsDraftForceVersion.value,
      readPluginLog: settingsDraftReadPluginLog.value,
      pluginLogPath: settingsDraftPluginLogPath.value,
      ignoreUnitNames: settingsDraftIgnoreUnitNames.value,
      allySlots: settingsDraftAllySlots.value,
      modelEnabled: settingsDraftModelEnabled.value,
      modelSelftest: settingsDraftModelSelftest.value,
      modelPanelTest: settingsDraftModelPanelTest.value,
      mapScan: settingsDraftMapScan.value,
      hookModel: settingsDraftHookModel.value,
      engineProbe: settingsDraftEngineProbe.value,
      modelCam: settingsDraftModelCam.value,
      modelGlowSlot: settingsDraftModelGlowSlot.value,
    },
  )
}

function selectHistory(sessionId: string) {
  loadHistory(sessionId)
  historyOpen.value = false
}

function backToLive() {
  resumeLive()
}

function sendNativeTitle(action: string) {
  window.chrome?.webview?.postMessage({ type: 'dss-titlebar', action })
}

function beginTitlebarDrag(event: PointerEvent) {
  if (event.button !== 0) return
  if ((event.target as HTMLElement).closest('button, input, a')) return
  sendNativeTitle('drag')
  event.preventDefault()
}

function loadEventPage(request: { page: number; pageSize: number }) {
  requestEventPage({
    sessionId: snapshot.value.sessionId,
    query: query.value,
    page: request.page,
    pageSize: request.pageSize,
    victimFilter: victimFilter.value,
    sourceFilter: sourceFilter.value,
  })
}

function loadSettlementPage(request: {
  page: number
  pageSize: number
  victimFilter: EventUnitFilter | null
}) {
  requestSettlementPage({
    sessionId: snapshot.value.sessionId,
    query: query.value,
    page: request.page,
    pageSize: request.pageSize,
    victimFilter: request.victimFilter,
  })
}
</script>

<template>
  <main class="app-shell" :class="{ 'desktop-app': desktop }">
    <header v-if="desktop" class="desktop-bar" @pointerdown="beginTitlebarDrag">
      <div class="brand">
        <span class="brand-mark">D</span>
        <div>
          <strong>{{ t('app.title') }}</strong>
          <small>{{ t('app.subtitle', { version: desktop.appVersion }) }}</small>
        </div>
      </div>

      <div class="desktop-actions">
        <button type="button" @click="openHistory">{{ t('actions.history') }}</button>
        <button
          v-if="desktop.mode === 'history'"
          type="button"
          class="accent"
          @click="backToLive"
        >
          {{ t('actions.backLive') }}
        </button>
        <button type="button" @click="command('open-logs')">{{ t('actions.logs') }}</button>
        <button type="button" @click="openSettings">{{ t('actions.settings') }}</button>
      </div>

      <div class="window-controls">
        <button
          type="button"
          :aria-label="t('window.minimize')"
          :title="t('window.minimize')"
          @click="sendNativeTitle('minimize')"
        >
          <svg aria-hidden="true" viewBox="0 0 10 10">
            <path d="M1 5.5h8" />
          </svg>
        </button>
        <button
          type="button"
          :aria-label="t(windowMaximized ? 'window.restore' : 'window.maximize')"
          :title="t(windowMaximized ? 'window.restore' : 'window.maximize')"
          @click="sendNativeTitle('toggle-maximize')"
        >
          <svg v-if="windowMaximized" aria-hidden="true" viewBox="0 0 10 10">
            <path d="M3.5 2.5h5v5" />
            <path d="M1.5 4.5h5v5h-5z" />
          </svg>
          <svg v-else aria-hidden="true" viewBox="0 0 10 10">
            <path d="M1.5 1.5h7v7h-7z" />
          </svg>
        </button>
        <button
          type="button"
          class="close"
          :aria-label="t('window.close')"
          :title="t('window.close')"
          @click="sendNativeTitle('close')"
        >
          <svg aria-hidden="true" viewBox="0 0 10 10">
            <path d="m1.5 1.5 7 7m0-7-7 7" />
          </svg>
        </button>
      </div>
    </header>

    <section class="controlbar">
      <nav class="tabs" :aria-label="t('tabs.aria')">
        <button
          v-for="tab in tabs"
          :key="tab.id"
          :class="{ active: activeTab === tab.id }"
          @click="activeTab = tab.id"
        >
          <span>{{ tab.label }}</span>
          <small>{{ tab.hint }}</small>
        </button>
      </nav>

      <label v-if="desktop" class="search-box">
        <span>{{ t('search.label') }}</span>
        <input
          v-model="query"
          type="text"
          inputmode="search"
          :placeholder="t('search.placeholder')"
        />
        <button v-if="query" :aria-label="t('search.clear')" @click="query = ''">×</button>
      </label>
    </section>

    <section class="content">
      <DeathPanel
        v-if="activeTab === 'deaths'"
        :key="snapshot.sessionId"
        :settlement-page="settlementPage"
        :loading="settlementPageLoading"
        :error="settlementPageError"
        :session-id="snapshot.sessionId"
        :settlement-revision="snapshot.counts.settlements"
        :query="query"
        :detail="settlementDetail"
        :detail-loading="settlementDetailLoading"
        :detail-error="settlementDetailError"
        @page-request="loadSettlementPage"
        @select-settlement="requestSettlementDetail"
      />
      <EventsPanel
        v-else-if="activeTab === 'events'"
        :event-page="eventPage"
        :loading="eventPageLoading"
        :error="eventPageError"
        :session-id="snapshot.sessionId"
        :event-revision="snapshot.eventRevision"
        :query="query"
        :victim-filter="victimFilter"
        :source-filter="sourceFilter"
        @update:victim-filter="victimFilter = $event"
        @update:source-filter="sourceFilter = $event"
        @page-request="loadEventPage"
      />
      <UnitsPanel
        v-else
        :units="snapshot.units"
        :query="query"
      />
    </section>

    <footer v-if="desktop" class="desktop-status">
      <span class="status-dot" :class="{ online: desktop.connected }" />
      <span>{{ statusText }}</span>
      <span class="status-separator" />
      <span>{{ sourceLabelText }}</span>
      <span v-if="desktop.sessionId" class="mono">
        {{ t('footer.session', { sessionId: desktop.sessionId }) }}
      </span>
      <span v-if="desktop.selfIntegrity" class="status-right">
        {{ t('footer.app', { level: desktop.selfIntegrity }) }}
        <template v-if="desktop.gameIntegrity">
          / {{ t('footer.game', { level: desktop.gameIntegrity }) }}
        </template>
      </span>
    </footer>

    <aside v-if="historyOpen" class="history-drawer">
      <div class="drawer-heading">
        <div>
          <span class="eyebrow">{{ t('history.eyebrow') }}</span>
          <h2>{{ t('history.title') }}</h2>
        </div>
        <button :aria-label="t('history.close')" @click="historyOpen = false">×</button>
      </div>
      <p v-if="historyError" class="drawer-error">{{ historyError }}</p>
      <div class="history-list">
        <button
          v-for="item in historyItems"
          :key="item.sessionId"
          class="history-item"
          @click="selectHistory(item.sessionId)"
        >
          <span class="history-map">{{ item.mapName || t('history.unnamedMap') }}</span>
          <span class="history-session mono">{{ item.sessionId }}</span>
          <span class="history-metrics">
            {{
              t('history.metrics', {
                settlements: item.settlementCount,
                events: item.eventCount,
                units: item.unitCount,
              })
            }}
          </span>
          <span class="history-damage">{{ item.totalDamage.toFixed(0) }}</span>
        </button>
        <div v-if="historyItems.length === 0" class="history-empty">
          {{ t('history.empty') }}
        </div>
      </div>
    </aside>
    <button
      v-if="historyOpen"
      class="drawer-backdrop"
      :aria-label="t('history.close')"
      @click="historyOpen = false"
    />

    <button
      v-if="settingsOpen"
      class="settings-backdrop"
      :aria-label="t('settings.close')"
      @click="closeSettings"
    />
    <section
      v-if="settingsOpen"
      class="settings-dialog"
      role="dialog"
      aria-modal="true"
      aria-labelledby="settings-title"
    >
      <header class="settings-heading">
        <div>
          <span class="eyebrow">{{ t('settings.eyebrow') }}</span>
          <h2 id="settings-title">{{ t('settings.title') }}</h2>
        </div>
        <button
          :aria-label="t('settings.close')"
          :disabled="settingsSaving"
          @click="closeSettings"
        >
          ×
        </button>
      </header>

      <div class="settings-body">
        <label class="settings-select-row">
          <span class="settings-copy">
            <strong>{{ t('settings.language') }}</strong>
          </span>
          <select
            v-model="settingsDraftLanguage"
            :disabled="settingsLoading || settingsSaving"
          >
            <option value="EN">English</option>
            <option value="RU">Русский</option>
            <option value="SE">Svenska</option>
            <option value="DE">Deutsch</option>
            <option value="VN">Tiếng Việt</option>
            <option value="CN">简体中文</option>
            <option value="KR">한국어</option>
            <option value="ES">Español</option>
            <option value="PT">Português</option>
          </select>
        </label>

        <label class="settings-select-row">
          <span class="settings-copy">
            <strong>{{ t('settings.skin') }}</strong>
          </span>
          <select
            v-model="settingsDraftSkin"
            :disabled="settingsLoading || settingsSaving"
          >
            <option value="ember">{{ t('skin.ember') }}</option>
            <option value="frost">{{ t('skin.frost') }}</option>
            <option value="crimson">{{ t('skin.crimson') }}</option>
            <option value="jade">{{ t('skin.jade') }}</option>
          </select>
        </label>

        <label class="settings-toggle-row">
          <span class="settings-copy">
            <strong>{{ t('settings.showSummary') }}</strong>
            <small>{{ t('settings.showSummaryDescription') }}</small>
          </span>
          <input
            v-model="settingsDraftShowInGameDeathSummary"
            type="checkbox"
            :disabled="settingsLoading || settingsSaving"
          />
          <span class="settings-switch" aria-hidden="true"><i /></span>
        </label>


        <label class="settings-toggle-row">
          <span class="settings-copy">
            <strong>调试日志</strong>
            <small>开启后写 %TEMP%\war3ddh-debug.log（配置键 debug_log）。</small>
          </span>
          <input type="checkbox" v-model="settingsDraftDebugLog" :disabled="settingsLoading || settingsSaving" />
          <span class="settings-switch" aria-hidden="true"><i /></span>
        </label>

        <div class="settings-model">
          <strong>连接与轮询</strong>
          <label class="settings-field">
            <span>轮询间隔（毫秒，10~5000）</span>
            <input v-model.number="settingsDraftIntervalMs" type="number" min="10" max="5000" />
          </label>
          <label class="settings-field">
            <span>强制版本号（留空自动识别，例如 1.27.0.52240）</span>
            <input v-model="settingsDraftForceVersion" type="text" spellcheck="false" />
          </label>
          <label class="settings-field">
            <span>插件日志路径（伤害来源补充）</span>
            <input v-model="settingsDraftPluginLogPath" type="text" spellcheck="false" />
          </label>
          <label class="settings-field">
            <span>忽略单位关键字（逗号分隔，留空不忽略）</span>
            <input v-model="settingsDraftIgnoreUnitNames" type="text" spellcheck="false" />
          </label>
          <label class="settings-field">
            <span>盟友玩家号（0 基，逗号分隔，例如 1,2）</span>
            <input v-model="settingsDraftAllySlots" type="text" spellcheck="false" />
          </label>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>启动自动连接</strong><small>auto_attach</small></span>
            <input type="checkbox" v-model="settingsDraftAutoAttach" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>读插件日志</strong><small>read_plugin_log</small></span>
            <input type="checkbox" v-model="settingsDraftReadPluginLog" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
        </div>

        <div class="settings-model">
          <strong>阵亡总结头像</strong>
          <small>选择 2D 类型图标或 3D 模型；3D 直接读取内存中的模型相机，2D 不创建模型帧。</small>
          <div class="settings-avatar-row">
            <label>
              <input type="radio" :value="false" v-model="settingsDraftModelEnabled"
                     :disabled="settingsLoading || settingsSaving" />
              <span>2D 图标</span>
            </label>
            <label>
              <input type="radio" :value="true" v-model="settingsDraftModelEnabled"
                     :disabled="settingsLoading || settingsSaving" />
              <span>3D 模型</span>
            </label>
          </div>
          <label class="settings-field">
            <span>相机（7 个数：srcx srcy srcz tgtx tgty tgtz size；仅 3D）</span>
            <input v-model="settingsDraftModelCam" type="text" spellcheck="false"
                   :disabled="settingsLoading || settingsSaving || !settingsDraftModelEnabled"
                   placeholder="留空 = 内存模型相机" />
          </label>
          <label class="settings-field">
            <span>光晕槽（-1 跟随玩家，0..23；仅 3D，保留项）</span>
            <input v-model.number="settingsDraftModelGlowSlot" type="number" min="-1" max="23"
                   :disabled="settingsLoading || settingsSaving || !settingsDraftModelEnabled" />
          </label>
        </div>

        <div class="settings-model">
          <strong>调试开关</strong>
          <small>全部存 app_settings，改完按两下 ~ 或重启游戏生效。</small>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>模型自检</strong><small>model_selftest</small></span>
            <input type="checkbox" v-model="settingsDraftModelSelftest" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>模型面板自检</strong><small>model2_panel_test</small></span>
            <input type="checkbox" v-model="settingsDraftModelPanelTest" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>地图扫描</strong><small>map_scan</small></span>
            <input type="checkbox" v-model="settingsDraftMapScan" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>模型钩子调试</strong><small>hook_model</small></span>
            <input type="checkbox" v-model="settingsDraftHookModel" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>引擎伤害探针</strong><small>engine_probe</small></span>
            <input type="checkbox" v-model="settingsDraftEngineProbe" :disabled="settingsLoading || settingsSaving" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
        </div>

        <p v-if="settingsLoading" class="settings-feedback">{{ t('settings.loading') }}</p>
        <p v-if="settingsError" class="settings-feedback error">{{ settingsError }}</p>
      </div>

      <footer class="settings-actions">
        <button type="button" :disabled="settingsSaving" @click="closeSettings">
          {{ t('settings.cancel') }}
        </button>
        <button
          type="button"
          class="primary"
          :disabled="settingsLoading || settingsSaving"
          @click="applySettings"
        >
          {{ t(settingsSaving ? 'settings.saving' : 'settings.save') }}
        </button>
      </footer>
    </section>
  </main>
</template>
