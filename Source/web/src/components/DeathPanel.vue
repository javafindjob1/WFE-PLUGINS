<script setup lang="ts">
import { computed, onBeforeUnmount, ref, watch } from 'vue'
import {
  formatAddr,
  formatFixed,
  playerText,
  unitLabel,
} from '../format'
import { t } from '../i18n'
import type {
  BreakdownPlayer,
  BreakdownRow,
  EventUnitFilter,
  SettlementDetail,
  SettlementPage,
  SettlementRow,
} from '../types'

const props = defineProps<{
  settlementPage: SettlementPage
  loading: boolean
  error: string
  sessionId: string
  settlementRevision: number
  query: string
  detail: SettlementDetail | null
  detailLoading: boolean
  detailError: string
}>()
const emit = defineEmits<{
  'page-request': [value: {
    page: number
    pageSize: number
    victimFilter: EventUnitFilter | null
  }]
  'select-settlement': [seq: number]
  'open-player-chart': [ownerSlot: number]
}>()

const pageSize = 200
const page = ref(0)
const selectedSeq = ref<number | null>(null)
const victimFilter = ref<EventUnitFilter | null>(null)
const scrollElement = ref<HTMLElement | null>(null)
let requestTimer: ReturnType<typeof setTimeout> | undefined

const pageCount = computed(() =>
  Math.max(1, Math.ceil(props.settlementPage.total / pageSize)),
)
const rows = computed(() => props.settlementPage.rows)

function sendPage(reset: boolean, delay = 0) {
  if (reset) {
    page.value = 0
    if (scrollElement.value) scrollElement.value.scrollTop = 0
  }
  if (requestTimer) clearTimeout(requestTimer)
  requestTimer = setTimeout(() => {
    emit('page-request', {
      page: page.value,
      pageSize,
      victimFilter: victimFilter.value,
    })
  }, delay)
}

function changePage(delta: number) {
  page.value = Math.max(0, Math.min(pageCount.value - 1, page.value + delta))
  sendPage(false)
}

watch(
  rows,
  rows => {
    if (selectedSeq.value !== null && rows.some(row => row.seq === selectedSeq.value)) return
    selectedSeq.value = rows[0]?.seq ?? null
  },
  { immediate: true },
)

const selected = computed(() =>
  rows.value.find(row => row.seq === selectedSeq.value)
  ?? rows.value[0]
  ?? null,
)

type SortKey = 'raw' | 'engine' | 'effective' | 'net' | 'percent'
interface BreakdownViewRow {
  key: string
  row: BreakdownRow
  level: 'player' | 'unit' | 'combo'
  ownerSlot?: number
  expanded?: boolean
}

const selectedPlayer = ref<number | null>(null)
const sortKey = ref<SortKey>('raw')
const sortDesc = ref(true)

watch(
  () => props.detail?.seq ?? null,
  () => {
    selectedPlayer.value = null
  },
)

const detailPlayers = computed<BreakdownPlayer[]>(() => {
  if (!props.detail || props.detail.seq !== selected.value?.seq) return []
  return props.detail.players ?? []
})

function sortValue(row: BreakdownRow, key: SortKey): { valid: boolean; value: number } {
  switch (key) {
    case 'raw':
      return { valid: row.count > 0, value: row.raw }
    case 'engine':
      return { valid: row.engineValid, value: row.engine }
    case 'effective':
      return { valid: row.effectiveValid, value: row.effective }
    case 'net':
      return { valid: row.netValid, value: row.net }
    case 'percent':
      return { valid: true, value: row.percent }
  }
}

function compareRows(a: BreakdownRow, b: BreakdownRow): number {
  const av = sortValue(a, sortKey.value)
  const bv = sortValue(b, sortKey.value)
  if (av.valid !== bv.valid) return av.valid ? -1 : 1
  if (av.value !== bv.value) {
    return sortDesc.value ? bv.value - av.value : av.value - bv.value
  }
  return 0
}

function toggleSort(key: SortKey) {
  if (sortKey.value === key) {
    sortDesc.value = !sortDesc.value
  } else {
    sortKey.value = key
    sortDesc.value = true
  }
}

function sortArrow(key: SortKey): string {
  if (sortKey.value !== key) return ''
  return sortDesc.value ? '▼' : '▲'
}

function togglePlayer(ownerSlot: number) {
  selectedPlayer.value = selectedPlayer.value === ownerSlot ? null : ownerSlot
}

const breakdownDisplayRows = computed<BreakdownViewRow[]>(() => {
  const players = [...detailPlayers.value].sort((a, b) => compareRows(a.summary, b.summary))
  const out: BreakdownViewRow[] = []
  for (const player of players) {
    const expanded = selectedPlayer.value === player.ownerSlot
    out.push({
      key: `player-${player.ownerSlot}`,
      row: player.summary,
      level: 'player',
      ownerSlot: player.ownerSlot,
      expanded,
    })
    if (!expanded) continue
    const summaries = player.rows.filter(row => row.summary).sort(compareRows)
    const combos = player.rows.filter(row => !row.summary).sort(compareRows)
    summaries.forEach((row, index) => {
      out.push({ key: `unit-${player.ownerSlot}-${index}`, row, level: 'unit' })
    })
    combos.forEach((row, index) => {
      out.push({ key: `combo-${player.ownerSlot}-${index}`, row, level: 'combo' })
    })
  }
  return out
})

watch(
  () => selected.value?.seq ?? null,
  seq => {
    if (seq !== null) emit('select-settlement', seq)
  },
  { immediate: true },
)

function selectRow(row: SettlementRow) {
  selectedSeq.value = row.seq
}

function filterByVictim(row: SettlementRow) {
  selectedSeq.value = row.seq
  victimFilter.value = {
    typeCode: row.victimCode,
    illusion: false,
    label: row.victimName || row.victimCode || formatAddr(row.victim),
  }
}

function clearVictimFilter() {
  victimFilter.value = null
}

watch(
  [
    () => props.sessionId,
    () => props.query,
    () => victimFilter.value?.typeCode,
    () => victimFilter.value?.illusion,
  ],
  () => sendPage(true, 180),
  { immediate: true },
)

watch(
  () => props.settlementRevision,
  value => {
    if (!value || page.value !== 0) return
    if ((scrollElement.value?.scrollTop ?? 0) < 50) sendPage(false, 250)
  },
)

watch(
  () => props.settlementPage.page,
  value => {
    if (!props.loading) page.value = value
  },
)

onBeforeUnmount(() => {
  if (requestTimer) clearTimeout(requestTimer)
})
</script>

<template>
  <section class="death-panel">
    <div class="table-card settlement-table-card">
      <div class="table-viewport">
        <div ref="scrollElement" class="table-scroll settlement-scroll">
          <table class="data-table settlement-table">
          <thead>
            <tr>
              <th>{{ t('columns.time') }}</th>
              <th class="table-filter-head">
                <span>{{ t('columns.victim') }}</span>
                <span v-if="victimFilter" class="column-filter">
                  <span :title="victimFilter.label">{{ victimFilter.label }}</span>
                  <button :aria-label="t('common.closeVictimFilter')" @click="clearVictimFilter">×</button>
                </span>
              </th>
              <th>{{ t('columns.typeCode') }}</th>
              <th>{{ t('columns.instanceId') }}</th>
              <th>{{ t('columns.player') }}</th>
              <th>{{ t('columns.result') }}</th>
              <th>{{ t('columns.instance') }}</th>
              <th>{{ t('columns.hits') }}</th>
              <th>{{ t('columns.totalDamage') }}</th>
              <th>{{ t('columns.maxHit') }}</th>
              <th>{{ t('columns.worstSecond') }}</th>
              <th>{{ t('columns.dps') }}</th>
              <th>{{ t('columns.aliveSeconds') }}</th>
              <th>{{ t('columns.combatSeconds') }}</th>
            </tr>
          </thead>
          <colgroup>
            <col v-for="index in 14" :key="index" />
          </colgroup>
          <tbody>
            <tr
              v-for="row in rows"
              :key="row.seq"
              :class="{ selected: selected?.seq === row.seq }"
              @click="selectRow(row)"
            >
              <td class="mono muted">{{ row.diedAt }}</td>
              <td class="name-cell">
                <button type="button" class="unit-filter-link" :title="t('common.filterByUnit')"
                        @click.stop="filterByVictim(row)">
                  {{ row.victimName || row.victimCode }}
                </button>
              </td>
              <td class="mono accent">{{ row.victimCode }}</td>
              <td class="mono muted">{{ formatAddr(row.victim) }}</td>
              <td class="player-cell" :title="t('playerChart.hint')"
                  @dblclick.stop="emit('open-player-chart', row.victimOwner)">
                {{ playerText(row.victimOwner) }}
              </td>
              <td>{{ row.kind === '死亡' ? t('kind.death') : row.kind }}</td>
              <td>{{ row.instanceIndex }}</td>
              <td>{{ row.hits }}</td>
              <td class="number strong">{{ formatFixed(row.totalDamage, 2) }}</td>
              <td class="number">{{ formatFixed(row.maxHit, 2) }}</td>
              <td class="number">{{ formatFixed(row.peak1s, 2) }}</td>
              <td class="number">{{ formatFixed(row.dps, 2) }}</td>
              <td class="number">{{ formatFixed(row.lifetimeSeconds, 1) }}</td>
              <td class="number">{{ formatFixed(row.combatSeconds, 1) }}</td>
            </tr>
          </tbody>
          </table>
        </div>
        <div v-if="rows.length === 0" class="table-empty-overlay">
          <div class="table-empty-message">
            <strong>{{ t(loading ? 'deaths.loading' : 'deaths.empty') }}</strong>
            <span>{{ error || t('deaths.emptyDescription') }}</span>
          </div>
        </div>
      </div>
      <footer class="table-footer">
        <span :title="error">
          {{ loading
            ? t('deaths.refreshing')
            : t('paging.summary', { total: settlementPage.total, pageSize }) }}
        </span>
        <div class="pager">
          <button :disabled="page <= 0" @click="changePage(-1)">{{ t('paging.previous') }}</button>
          <span>{{ page + 1 }} / {{ pageCount }}</span>
          <button :disabled="page >= pageCount - 1" @click="changePage(1)">{{ t('paging.next') }}</button>
        </div>
      </footer>
    </div>

    <div class="detail-grid">
      <div class="table-card breakdown-card">
        <div class="section-heading compact-heading">
          <div>
            <span class="eyebrow">{{ t('breakdown.eyebrow') }}</span>
            <h2>{{ t('breakdown.title') }}</h2>
          </div>
          <span class="selection-label" v-if="selected">
            {{ unitLabel(selected.victimName, selected.victimCode, selected.victim) }}
          </span>
          <span class="selection-label" v-else>{{ t('breakdown.allEvents') }}</span>
        </div>

        <div class="breakdown-body">
          <div class="table-viewport">
            <div class="table-scroll source-table-wrap">
              <table class="data-table breakdown-table">
              <thead>
                <tr>
                  <th>{{ t('columns.source') }}</th>
                  <th>{{ t('columns.isAttack') }}</th>
                  <th>{{ t('columns.isRanged') }}</th>
                  <th>{{ t('columns.attackType') }}</th>
                  <th>{{ t('columns.damageType') }}</th>
                  <th>{{ t('columns.count') }}</th>
                  <th class="sortable" :class="{ active: sortKey === 'raw' }" @click="toggleSort('raw')">
                    {{ t('columns.rawDamage') }}<span class="sort-arrow">{{ sortArrow('raw') }}</span>
                  </th>
                  <th class="sortable" :class="{ active: sortKey === 'engine' }" @click="toggleSort('engine')">
                    {{ t('columns.engineDamage') }}<span class="sort-arrow">{{ sortArrow('engine') }}</span>
                  </th>
                  <th class="sortable" :class="{ active: sortKey === 'effective' }" @click="toggleSort('effective')">
                    {{ t('columns.mapDamage') }}<span class="sort-arrow">{{ sortArrow('effective') }}</span>
                  </th>
                  <th class="sortable" :class="{ active: sortKey === 'net' }" @click="toggleSort('net')">
                    {{ t('columns.netDamage') }}<span class="sort-arrow">{{ sortArrow('net') }}</span>
                  </th>
                  <th class="sortable" :class="{ active: sortKey === 'percent' }" @click="toggleSort('percent')">
                    {{ t('columns.percent') }}<span class="sort-arrow">{{ sortArrow('percent') }}</span>
                  </th>
                </tr>
              </thead>
              <colgroup>
                <col v-for="index in 11" :key="index" />
              </colgroup>
              <tbody>
                <tr
                  v-for="item in breakdownDisplayRows"
                  :key="item.key"
                  :class="{
                    'summary-row': item.row.summary,
                    'player-row': item.level === 'player',
                    'selected': item.level === 'player' && item.expanded,
                    'child-row': item.level !== 'player',
                    'combo-row': item.level === 'combo',
                  }"
                  @click="item.level === 'player' && togglePlayer(item.ownerSlot!)"
                >
                  <td class="name-cell">
                    <span v-if="item.level === 'player'" class="expand-arrow">
                      {{ item.expanded ? '▾' : '▸' }}
                    </span>{{ item.row.source }}
                  </td>
                  <td>{{ item.row.isAttack }}</td>
                  <td>{{ item.row.isRanged }}</td>
                  <td>{{ item.row.attackType }}</td>
                  <td>{{ item.row.damageType }}</td>
                  <td class="number">{{ item.row.count }}</td>
                  <td class="number">{{ item.row.count > 0 ? formatFixed(item.row.raw, 2) : '?' }}</td>
                  <td class="number">{{ item.row.engineValid ? formatFixed(item.row.engine, 2) : '?' }}</td>
                  <td class="number">{{ item.row.effectiveValid ? formatFixed(item.row.effective, 2) : '?' }}</td>
                  <td class="number strong">{{ item.row.netValid ? formatFixed(item.row.net, 2) : '?' }}</td>
                  <td class="number percent-cell">{{ formatFixed(item.row.percent, 1) }}%</td>
                </tr>
              </tbody>
              </table>
            </div>
            <div v-if="breakdownDisplayRows.length === 0" class="table-empty-overlay compact">
              <div class="table-empty-message">
                <span>
                  {{
                    detailLoading
                      ? t('breakdown.loading')
                      : detailError || t('breakdown.empty')
                  }}
                </span>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  </section>
</template>
