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

const breakdownRows = computed(() => {
  return props.detail && props.detail.seq === selected.value?.seq ? props.detail.rows : []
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
                  <th>{{ t('columns.rawDamage') }}</th>
                  <th>{{ t('columns.engineDamage') }}</th>
                  <th>{{ t('columns.mapDamage') }}</th>
                  <th>{{ t('columns.netDamage') }}</th>
                  <th>{{ t('columns.percent') }}</th>
                </tr>
              </thead>
              <colgroup>
                <col v-for="index in 11" :key="index" />
              </colgroup>
              <tbody>
                <tr
                  v-for="(row, index) in breakdownRows"
                  :key="`${row.source}-${row.isAttack}-${row.attackType}-${row.damageType}-${index}`"
                  :class="{ 'summary-row': row.summary }"
                >
                  <td class="name-cell">{{ row.source }}</td>
                  <td>{{ row.isAttack }}</td>
                  <td>{{ row.isRanged }}</td>
                  <td>{{ row.attackType }}</td>
                  <td>{{ row.damageType }}</td>
                  <td class="number">{{ row.count }}</td>
                  <td class="number">{{ row.count > 0 ? formatFixed(row.raw, 2) : '?' }}</td>
                  <td class="number">{{ row.engineValid ? formatFixed(row.engine, 2) : '?' }}</td>
                  <td class="number">{{ row.effectiveValid ? formatFixed(row.effective, 2) : '?' }}</td>
                  <td class="number strong">{{ row.netValid ? formatFixed(row.net, 2) : '?' }}</td>
                  <td class="number percent-cell">{{ formatFixed(row.percent, 1) }}%</td>
                </tr>
              </tbody>
              </table>
            </div>
            <div v-if="breakdownRows.length === 0" class="table-empty-overlay compact">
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
