<script setup lang="ts">
import { computed, reactive, ref, watch } from 'vue'
import DeathPanel from './components/DeathPanel.vue'
import EventsPanel from './components/EventsPanel.vue'
import PlayerChart from './components/PlayerChart.vue'
import UnitsPanel from './components/UnitsPanel.vue'
import {
  currentLanguage,
  localizeServerText,
  setLanguage,
  t,
  type MessageKey,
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
  unitDetail,
  unitDetailLoading,
  unitDetailError,
  playerChart,
  playerChartLoading,
  playerChartError,
  command,
  requestSettlementPage,
  requestEventPage,
  requestSettlementDetail,
  requestUnitDetail,
  requestPlayerChart,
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
const playerChartOwner = ref<number | null>(null)
const settingsDraftShowInGameDeathSummary = ref(true)
const settingsDraftLanguage = ref<AppLanguage>('CN')
const settingsDraftSkin = ref<AppSkin>('ember')
const settingsDraftDebugEnabled = ref(false)
const settingsDraftDebugLog = ref(false)
const settingsDraftModelEnabled = ref(true)
const settingsDraftSummaryNameMode = ref<'player' | 'hero'>('player')
const settingsDraftModelSelftest = ref(false)
const settingsDraftModelPanelTest = ref(false)
const settingsDraftMapScan = ref(false)
const settingsDraftHookModel = ref(false)
const settingsDraftEngineProbe = ref(false)

type HotkeyField = 'tilde' | 'record' | 'cancel' | 'query' | 'selftest'
const hotkeyDefaults: Record<HotkeyField, string> = {
  tilde: '~',
  record: 'ctrl+alt+r',
  cancel: 'ctrl+alt+s',
  query: 'ctrl+alt+q',
  selftest: 'ctrl+alt+m',
}
const hotkeyRows: Array<{ field: HotkeyField; labelKey: MessageKey; hintKey: MessageKey }> = [
  { field: 'tilde', labelKey: 'settings.hotkeyTilde', hintKey: 'settings.hotkeyTildeHint' },
  { field: 'record', labelKey: 'settings.hotkeyRecord', hintKey: 'settings.hotkeyRecordHint' },
  { field: 'cancel', labelKey: 'settings.hotkeyCancel', hintKey: 'settings.hotkeyCancelHint' },
  { field: 'query', labelKey: 'settings.hotkeyQuery', hintKey: 'settings.hotkeyQueryHint' },
  { field: 'selftest', labelKey: 'settings.hotkeySelftest', hintKey: 'settings.hotkeySelftestHint' },
]
const settingsDraftHotkeys = reactive<Record<HotkeyField, string>>({
  tilde: '~',
  record: 'ctrl+alt+r',
  cancel: 'ctrl+alt+s',
  query: 'ctrl+alt+q',
  selftest: 'ctrl+alt+m',
})
const capturingHotkey = ref<HotkeyField | ''>('')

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
  settingsDraftDebugEnabled.value = value.debugEnabled ?? false
  settingsDraftDebugLog.value = value.debugLog ?? false
  settingsDraftModelEnabled.value = value.modelEnabled ?? true
  settingsDraftSummaryNameMode.value = value.summaryNameMode === 'hero' ? 'hero' : 'player'
  settingsDraftModelSelftest.value = value.modelSelftest ?? false
  settingsDraftModelPanelTest.value = value.modelPanelTest ?? false
  settingsDraftMapScan.value = value.mapScan ?? false
  settingsDraftHookModel.value = value.hookModel ?? false
  settingsDraftEngineProbe.value = value.engineProbe ?? false
  settingsDraftHotkeys.tilde = value.hotkeyTilde ?? hotkeyDefaults.tilde
  settingsDraftHotkeys.record = value.hotkeyRecord ?? hotkeyDefaults.record
  settingsDraftHotkeys.cancel = value.hotkeyCancel ?? hotkeyDefaults.cancel
  settingsDraftHotkeys.query = value.hotkeyQuery ?? hotkeyDefaults.query
  settingsDraftHotkeys.selftest = value.hotkeySelftest ?? hotkeyDefaults.selftest
  setLanguage(value.language)
  setSkin(value.skin)
})

const autoSaveHint = ref('')
let autoSaveTimer: number | undefined

watch(settingsSaved, saved => {
  if (!saved) return
  settingsSaved.value = false
  autoSaveHint.value = '已保存'
  if (autoSaveTimer) {
    window.clearTimeout(autoSaveTimer)
    autoSaveTimer = undefined
  }
  window.setTimeout(() => {
    autoSaveHint.value = ''
  }, 1500)
})

function scheduleAutoSave() {
  if (settingsLoading.value) return
  if (autoSaveTimer) window.clearTimeout(autoSaveTimer)
  autoSaveTimer = window.setTimeout(() => {
    autoSaveTimer = undefined
    applySettings()
  }, 250)
}

function openHistory() {
  historyOpen.value = true
  requestHistory()
}

function openSettings() {
  settingsOpen.value = true
  settingsDraftShowInGameDeathSummary.value = settings.value?.showInGameDeathSummary ?? true
  settingsDraftLanguage.value = settings.value?.language ?? currentLanguage.value
  settingsDraftSkin.value = settings.value?.skin ?? 'ember'
  settingsDraftDebugEnabled.value = settings.value?.debugEnabled ?? false
  settingsDraftDebugLog.value = settings.value?.debugLog ?? false
  settingsDraftModelEnabled.value = settings.value?.modelEnabled ?? true
  settingsDraftSummaryNameMode.value = settings.value?.summaryNameMode === 'hero' ? 'hero' : 'player'
  settingsDraftModelSelftest.value = settings.value?.modelSelftest ?? false
  settingsDraftModelPanelTest.value = settings.value?.modelPanelTest ?? false
  settingsDraftMapScan.value = settings.value?.mapScan ?? false
  settingsDraftHookModel.value = settings.value?.hookModel ?? false
  settingsDraftEngineProbe.value = settings.value?.engineProbe ?? false
  settingsDraftHotkeys.tilde = settings.value?.hotkeyTilde ?? hotkeyDefaults.tilde
  settingsDraftHotkeys.record = settings.value?.hotkeyRecord ?? hotkeyDefaults.record
  settingsDraftHotkeys.cancel = settings.value?.hotkeyCancel ?? hotkeyDefaults.cancel
  settingsDraftHotkeys.query = settings.value?.hotkeyQuery ?? hotkeyDefaults.query
  settingsDraftHotkeys.selftest = settings.value?.hotkeySelftest ?? hotkeyDefaults.selftest
  requestSettings()
}

function displayHotkey(value: string): string {
  if (!value) return t('settings.hotkeyUnset')
  return value
    .split('+')
    .map(part => {
      const p = part.toLowerCase()
      if (p === 'ctrl' || p === 'control') return 'Ctrl'
      if (p === 'alt') return 'Alt'
      if (p === 'shift') return 'Shift'
      if (p === 'win' || p === 'meta') return 'Win'
      if (p.length === 1) return p.toUpperCase()
      return p
    })
    .join('+')
}

function hotkeyFromEvent(e: KeyboardEvent): string {
  const parts: string[] = []
  if (e.ctrlKey) parts.push('ctrl')
  if (e.altKey) parts.push('alt')
  if (e.shiftKey && e.code !== 'Backquote') parts.push('shift')
  if (e.metaKey) parts.push('win')

  let key = ''
  if (/^Key[A-Z]$/.test(e.code)) key = e.code.slice(3).toLowerCase()
  else if (/^Digit[0-9]$/.test(e.code)) key = e.code.slice(5)
  else if (/^Numpad[0-9]$/.test(e.code)) key = 'numpad' + e.code.slice(6)
  else if (/^F([1-9]|1[0-9]|2[0-4])$/.test(e.code)) key = e.code.toLowerCase()
  else {
    const codes: Record<string, string> = {
      Backquote: '~', Minus: '-', Equal: '=', BracketLeft: '[', BracketRight: ']',
      Semicolon: ';', Quote: "'", Comma: ',', Period: '.', Slash: '/', Backslash: '\\',
      Space: 'space', Tab: 'tab',
      NumpadAdd: 'numpadadd', NumpadSubtract: 'numpadsubtract',
      NumpadMultiply: 'numpadmultiply', NumpadDivide: 'numpaddivide',
    }
    key = codes[e.code] ?? ''
  }
  if (!key) return ''
  parts.push(key)
  return parts.join('+')
}

function stopHotkeyCapture() {
  if (!capturingHotkey.value) return
  window.removeEventListener('keydown', onHotkeyCapture, true)
  capturingHotkey.value = ''
}

function onHotkeyCapture(e: KeyboardEvent) {
  if (!capturingHotkey.value) return
  e.preventDefault()
  e.stopPropagation()
  if (e.key === 'Escape') {
    stopHotkeyCapture()
    return
  }
  if (e.code === 'Backspace' || e.code === 'Delete') {
    resetHotkey(capturingHotkey.value)
    stopHotkeyCapture()
    return
  }
  if (e.key === 'Control' || e.key === 'Alt' || e.key === 'Shift' || e.key === 'Meta') return
  const combo = hotkeyFromEvent(e)
  if (!combo) return
  settingsDraftHotkeys[capturingHotkey.value] = combo
  stopHotkeyCapture()
  scheduleAutoSave()
}

function captureHotkey(field: HotkeyField) {
  if (settingsLoading.value || settingsSaving.value) return
  stopHotkeyCapture()
  capturingHotkey.value = field
  window.addEventListener('keydown', onHotkeyCapture, true)
}

function resetHotkey(field: HotkeyField) {
  settingsDraftHotkeys[field] = hotkeyDefaults[field]
  scheduleAutoSave()
}

function closeSettings() {
  stopHotkeyCapture()
  if (!settingsSaving.value) settingsOpen.value = false
}

function applySettings() {
  saveSettings(
    settingsDraftShowInGameDeathSummary.value,
    settingsDraftLanguage.value,
    settingsDraftSkin.value,
    {
      debugEnabled: settingsDraftDebugEnabled.value,
      debugLog: settingsDraftDebugLog.value,
      modelEnabled: settingsDraftModelEnabled.value,
      modelSelftest: settingsDraftModelSelftest.value,
      modelPanelTest: settingsDraftModelPanelTest.value,
      mapScan: settingsDraftMapScan.value,
      hookModel: settingsDraftHookModel.value,
      engineProbe: settingsDraftEngineProbe.value,
      hotkeyTilde: settingsDraftHotkeys.tilde,
      hotkeyRecord: settingsDraftHotkeys.record,
      hotkeyCancel: settingsDraftHotkeys.cancel,
      hotkeyQuery: settingsDraftHotkeys.query,
      hotkeySelftest: settingsDraftHotkeys.selftest,
      summaryNameMode: settingsDraftSummaryNameMode.value,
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

function openPlayerChart(ownerSlot: number) {
  playerChartOwner.value = ownerSlot
  requestPlayerChart({ sessionId: snapshot.value.sessionId, ownerSlot })
}

function closePlayerChart() {
  playerChartOwner.value = null
}

watch(
  () => snapshot.value.sessionId,
  () => {
    if (playerChartOwner.value !== null) closePlayerChart()
  },
)

watch(
  () => snapshot.value.eventRevision,
  () => {
    if (playerChartOwner.value === null) return
    requestPlayerChart({
      sessionId: snapshot.value.sessionId,
      ownerSlot: playerChartOwner.value,
    })
  },
)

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
        @open-player-chart="openPlayerChart"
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
        @open-player-chart="openPlayerChart"
      />
      <UnitsPanel
        v-else
        :key="snapshot.sessionId"
        :units="snapshot.units"
        :query="query"
        :session-id="snapshot.sessionId"
        :detail="unitDetail"
        :detail-loading="unitDetailLoading"
        :detail-error="unitDetailError"
        @select-unit="requestUnitDetail"
        @open-player-chart="openPlayerChart"
      />
    </section>

    <PlayerChart
      v-if="playerChartOwner !== null"
      :chart="playerChart"
      :loading="playerChartLoading"
      :error="playerChartError"
      :owner-slot="playerChartOwner"
      @close="closePlayerChart"
    />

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
            @change="scheduleAutoSave"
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
            @change="scheduleAutoSave"
          >
            <option value="ember">{{ t('skin.ember') }}</option>
            <option value="frost">{{ t('skin.frost') }}</option>
            <option value="crimson">{{ t('skin.crimson') }}</option>
            <option value="jade">{{ t('skin.jade') }}</option>
          </select>
        </label>

        <div class="settings-model">
          <strong>{{ t('settings.summarySection') }}</strong>
          <small>{{ t('settings.showSummaryDescription') }}</small>
          <label class="settings-toggle-row">
            <span class="settings-copy">
              <strong>{{ t('settings.showSummary') }}</strong>
            </span>
            <input
              v-model="settingsDraftShowInGameDeathSummary"
              type="checkbox"
              :disabled="settingsLoading || settingsSaving"
              @change="scheduleAutoSave"
            />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <template v-if="settingsDraftShowInGameDeathSummary">
            <div class="settings-avatar-row">
              <label>
                <input type="radio" :value="false" v-model="settingsDraftModelEnabled"
                       :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
                <span>{{ t('settings.avatar2d') }}</span>
              </label>
              <label>
                <input type="radio" :value="true" v-model="settingsDraftModelEnabled"
                       :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
                <span>{{ t('settings.avatar3d') }}</span>
              </label>
            </div>
            <small>{{ t('settings.avatarDescription') }}</small>
          </template>
        </div>

        <div class="settings-model">
          <strong>{{ t('settings.dpsSection') }}</strong>
          <small>{{ t('settings.summaryNameModeHint') }}</small>
          <div class="settings-avatar-row">
            <label>
              <input type="radio" value="player" v-model="settingsDraftSummaryNameMode"
                     :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span>{{ t('settings.summaryNamePlayer') }}</span>
            </label>
            <label>
              <input type="radio" value="hero" v-model="settingsDraftSummaryNameMode"
                     :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span>{{ t('settings.summaryNameHero') }}</span>
            </label>
          </div>
        </div>

        <div class="settings-model">
          <strong>{{ t('settings.debugSection') }}</strong>
          <small>{{ t('settings.debugDescription') }}</small>
          <label class="settings-toggle-row">
            <span class="settings-copy"><strong>{{ t('settings.debugEnabled') }}</strong><small>debug_enabled</small></span>
            <input type="checkbox" v-model="settingsDraftDebugEnabled" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
            <span class="settings-switch" aria-hidden="true"><i /></span>
          </label>
          <template v-if="settingsDraftDebugEnabled">
            <label class="settings-toggle-row">
              <span class="settings-copy"><strong>{{ t('settings.debugLog') }}</strong><small>{{ t('settings.debugLogHint') }}</small></span>
              <input type="checkbox" v-model="settingsDraftDebugLog" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span class="settings-switch" aria-hidden="true"><i /></span>
            </label>
            <label class="settings-toggle-row">
              <span class="settings-copy"><strong>{{ t('settings.modelSelftest') }}</strong><small>model_selftest</small></span>
              <input type="checkbox" v-model="settingsDraftModelSelftest" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span class="settings-switch" aria-hidden="true"><i /></span>
            </label>
            <label class="settings-toggle-row">
              <span class="settings-copy"><strong>{{ t('settings.modelPanelTest') }}</strong><small>model2_panel_test</small></span>
              <input type="checkbox" v-model="settingsDraftModelPanelTest" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span class="settings-switch" aria-hidden="true"><i /></span>
            </label>
            <label class="settings-toggle-row">
              <span class="settings-copy"><strong>{{ t('settings.mapScan') }}</strong><small>map_scan</small></span>
              <input type="checkbox" v-model="settingsDraftMapScan" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span class="settings-switch" aria-hidden="true"><i /></span>
            </label>
            <label class="settings-toggle-row">
              <span class="settings-copy"><strong>{{ t('settings.hookModel') }}</strong><small>hook_model</small></span>
              <input type="checkbox" v-model="settingsDraftHookModel" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span class="settings-switch" aria-hidden="true"><i /></span>
            </label>
            <label class="settings-toggle-row">
              <span class="settings-copy"><strong>{{ t('settings.engineProbe') }}</strong><small>engine_probe</small></span>
              <input type="checkbox" v-model="settingsDraftEngineProbe" :disabled="settingsLoading || settingsSaving" @change="scheduleAutoSave" />
              <span class="settings-switch" aria-hidden="true"><i /></span>
            </label>
          </template>
        </div>

        <div class="settings-model">
          <strong>{{ t('settings.hotkeysSection') }}</strong>
          <div v-for="row in hotkeyRows" :key="row.field" class="settings-hotkey-row">
            <span class="settings-copy">
              <strong>{{ t(row.labelKey) }}</strong>
              <small>{{ t(row.hintKey) }}</small>
            </span>
            <button
              type="button"
              class="settings-hotkey-button"
              :disabled="settingsLoading || settingsSaving"
              @click="captureHotkey(row.field)"
            >
              {{ capturingHotkey === row.field ? t('settings.hotkeyCapture') : displayHotkey(settingsDraftHotkeys[row.field]) }}
            </button>
            <button
              type="button"
              class="settings-hotkey-reset"
              :disabled="settingsLoading || settingsSaving"
              @click="resetHotkey(row.field)"
            >
              {{ t('settings.hotkeyDefault') }}
            </button>
          </div>
        </div>

        <p v-if="settingsLoading" class="settings-feedback">{{ t('settings.loading') }}</p>
        <p v-if="settingsError" class="settings-feedback error">{{ settingsError }}</p>
      </div>

    </section>
  </main>
</template>
