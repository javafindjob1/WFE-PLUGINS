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
