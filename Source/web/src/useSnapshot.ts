import { onBeforeUnmount, onMounted, ref } from 'vue'
import { emptySnapshot } from './format'
import { t } from './i18n'
import type {
  LogLine,
  AppLanguage,
  AppSkin,
  AppSettings,
  EventPage,
  EventUnitFilter,
  HistoryItem,
  PlayerChart,
  SettlementDetail,
  SettlementPage,
  Snapshot,
  UnitDetail,
} from './types'

interface EventPageRequest {
  sessionId: string
  query: string
  page: number
  pageSize: number
  victimFilter: EventUnitFilter | null
  sourceFilter: EventUnitFilter | null
}

interface SettlementPageRequest {
  sessionId: string
  query: string
  page: number
  pageSize: number
  victimFilter: EventUnitFilter | null
}

const emptySettlementPage: SettlementPage = {
  schemaVersion: 1,
  type: 'settlement-page',
  requestId: 0,
  sessionId: '',
  page: 0,
  pageSize: 200,
  total: 0,
  error: '',
  rows: [],
}

const emptyEventPage: EventPage = {
  schemaVersion: 1,
  type: 'event-page',
  requestId: 0,
  sessionId: '',
  page: 0,
  pageSize: 500,
  total: 0,
  eventRevision: 0,
  error: '',
  rows: [],
}

export function useSnapshot() {
  const snapshot = ref<Snapshot>(emptySnapshot)
  const connected = ref(false)
  const lastMessageAt = ref('')
  const historyItems = ref<HistoryItem[]>([])
  const historyError = ref('')
  const busy = ref(false)
  const settlementPage = ref<SettlementPage>(emptySettlementPage)
  const settlementPageLoading = ref(false)
  const settlementPageError = ref('')
  const eventPage = ref<EventPage>(emptyEventPage)
  const eventPageLoading = ref(false)
  const eventPageError = ref('')
  const settlementDetail = ref<SettlementDetail | null>(null)
  const settlementDetailLoading = ref(false)
  const settlementDetailError = ref('')
  const unitDetail = ref<UnitDetail | null>(null)
  const unitDetailLoading = ref(false)
  const unitDetailError = ref('')
  const playerChart = ref<PlayerChart | null>(null)
  const playerChartLoading = ref(false)
  const playerChartError = ref('')
  const windowMaximized = ref(false)
  const settings = ref<AppSettings | null>(null)
  const logs = ref<LogLine[]>([])
  const logsLoading = ref(false)
  const settingsLoading = ref(false)
  const settingsSaving = ref(false)
  const settingsSaved = ref(false)
  const settingsError = ref('')

  let nextSettlementRequestId = 0
  let nextEventRequestId = 0
  let nextDetailRequestId = 0
  let nextUnitDetailRequestId = 0
  let nextPlayerChartRequestId = 0

  const post = (message: unknown) => {
    window.chrome?.webview?.postMessage(message)
  }

  const onMessage = (event: MessageEvent) => {
    const value = event.data as Partial<Snapshot> & {
      type?: string
      requestId?: number
      items?: HistoryItem[]
      error?: string
      busy?: boolean
      maximized?: boolean
      saved?: boolean
      settings?: AppSettings
      lines?: LogLine[]
    } | null
    if (!value) return

    if (value.type === 'window-state') {
      windowMaximized.value = Boolean(value.maximized)
      return
    }
    if (value.type === 'settings-state') {
      settings.value = value.settings ?? null
      settingsError.value = value.error ?? ''
      settingsLoading.value = false
      settingsSaving.value = false
      settingsSaved.value = Boolean(value.saved)
      return
    }
    if (value.type === 'logs-state') {
      logs.value = (value.lines ?? []) as LogLine[]
      logsLoading.value = false
      return
    }
    if (value.type === 'history-list') {
      historyItems.value = value.items ?? []
      historyError.value = value.error ?? ''
      return
    }
    if (value.type === 'command-result') {
      busy.value = Boolean(value.busy)
      if (value.error) historyError.value = value.error
      return
    }
    if (value.type === 'settlement-page') {
      if (value.requestId !== nextSettlementRequestId) return
      settlementPage.value = value as SettlementPage
      settlementPageError.value = value.error ?? ''
      settlementPageLoading.value = false
      return
    }
    if (value.type === 'event-page') {
      if (value.requestId !== nextEventRequestId) return
      eventPage.value = value as EventPage
      eventPageError.value = value.error ?? ''
      eventPageLoading.value = false
      return
    }
    if (value.type === 'settlement-detail') {
      if (value.requestId !== nextDetailRequestId) return
      settlementDetail.value = value as SettlementDetail
      settlementDetailError.value = value.error ?? ''
      settlementDetailLoading.value = false
      return
    }
    if (value.type === 'unit-detail') {
      if (value.requestId !== nextUnitDetailRequestId) return
      unitDetail.value = value as UnitDetail
      unitDetailError.value = value.error ?? ''
      unitDetailLoading.value = false
      return
    }
    if (value.type === 'player-chart') {
      if (value.requestId !== nextPlayerChartRequestId) return
      playerChart.value = value as PlayerChart
      playerChartError.value = value.error ?? ''
      playerChartLoading.value = false
      return
    }
    if (value.schemaVersion !== 1) return

    snapshot.value = value as Snapshot
    connected.value = true
    lastMessageAt.value = new Date().toLocaleTimeString('zh-CN', { hour12: false })
  }

  onMounted(() => {
    window.chrome?.webview?.addEventListener('message', onMessage)
    post({ type: 'dss-ready' })
    if (!window.chrome?.webview) {
      import('./demo').then(({ demoSnapshot }) => {
        snapshot.value = demoSnapshot
        connected.value = true
        lastMessageAt.value = t('preview.mode')
        settlementPage.value = {
          ...emptySettlementPage,
          sessionId: demoSnapshot.sessionId,
          total: demoSnapshot.settlements.length,
          rows: demoSnapshot.settlements,
        }
      })
    }
  })

  onBeforeUnmount(() => {
    window.chrome?.webview?.removeEventListener('message', onMessage)
  })

  const command = (action: string, payload: Record<string, unknown> = {}) => {
    busy.value = true
    historyError.value = ''
    post({ type: 'dss-command', action, ...payload })
  }

  const requestEventPage = (request: EventPageRequest) => {
    const requestId = ++nextEventRequestId
    eventPageLoading.value = true
    eventPageError.value = ''
    post({
      type: 'dss-command',
      action: 'event-page',
      requestId,
      sessionId: request.sessionId,
      query: request.query,
      page: request.page,
      pageSize: request.pageSize,
      victimCode: request.victimFilter?.typeCode ?? '',
      victimIllusion: request.victimFilter?.illusion ?? false,
      sourceCode: request.sourceFilter?.typeCode ?? '',
      sourceIllusion: request.sourceFilter?.illusion ?? false,
    })
  }

  const requestSettlementPage = (request: SettlementPageRequest) => {
    const requestId = ++nextSettlementRequestId
    settlementPageLoading.value = true
    settlementPageError.value = ''
    post({
      type: 'dss-command',
      action: 'settlement-page',
      requestId,
      sessionId: request.sessionId,
      query: request.query,
      page: request.page,
      pageSize: request.pageSize,
      victimCode: request.victimFilter?.typeCode ?? '',
    })
  }

  const requestSettlementDetail = (seq: number) => {
    const requestId = ++nextDetailRequestId
    settlementDetailLoading.value = true
    settlementDetailError.value = ''
    post({
      type: 'dss-command',
      action: 'settlement-detail',
      requestId,
      sessionId: snapshot.value.sessionId,
      seq,
    })
  }

  const requestUnitDetail = (request: {
    sessionId: string
    typeCode: string
    illusion: boolean
    ownerSlot: number
  }) => {
    const requestId = ++nextUnitDetailRequestId
    unitDetailLoading.value = true
    unitDetailError.value = ''
    post({
      type: 'dss-command',
      action: 'unit-detail',
      requestId,
      sessionId: request.sessionId,
      typeCode: request.typeCode,
      illusion: request.illusion,
      ownerSlot: request.ownerSlot,
    })
  }

  const requestPlayerChart = (request: { sessionId: string; ownerSlot: number }) => {
    const requestId = ++nextPlayerChartRequestId
    playerChartLoading.value = true
    playerChartError.value = ''
    post({
      type: 'dss-command',
      action: 'player-chart',
      requestId,
      sessionId: request.sessionId,
      ownerSlot: request.ownerSlot,
    })
  }

  const requestHistory = () => command('history-list')
  const loadHistory = (sessionId: string) => command('history-load', { sessionId })
  const resumeLive = () => command('resume-live')
  const requestLogs = () => {
    logsLoading.value = true
    post({ type: 'dss-command', action: 'logs-recent' })
  }
  const requestSettings = () => {
    settingsLoading.value = true
    settingsSaving.value = false
    settingsSaved.value = false
    settingsError.value = ''
    post({ type: 'dss-command', action: 'settings-get' })
  }
  const saveSettings = (
    showInGameDeathSummary: boolean,
    language: AppLanguage,
    skin: AppSkin,
    model: {
      debugEnabled: boolean
      debugLog: boolean
      modelEnabled: boolean
      modelSelftest: boolean
      modelPanelTest: boolean
      mapScan: boolean
      hookModel: boolean
      engineProbe: boolean
      hotkeyTilde: string
      hotkeyRecord: string
      hotkeyCancel: string
      hotkeyQuery: string
      hotkeySelftest: string
      summaryNameMode: string
    },
  ) => {
    settingsSaving.value = true
    settingsSaved.value = false
    settingsError.value = ''
    post({
      type: 'dss-command',
      action: 'settings-save',
      showInGameDeathSummary,
      language,
      skin,
      ...model,
    })
  }

  return {
    snapshot,
    connected,
    lastMessageAt,
    historyItems,
    historyError,
    busy,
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
    requestLogs,
    logs,
    logsLoading,
    requestSettings,
    saveSettings,
  }
}
