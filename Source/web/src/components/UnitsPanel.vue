<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import { formatAddr, formatCompact, formatFixed, playerText, unitIdentity } from '../format'
import { t } from '../i18n'
import type { UnitDetail, UnitRow } from '../types'

const ATTACK_SPEED_FREQUENCY_CAP = 5

const props = defineProps<{
  units: UnitRow[]
  query: string
  sessionId: string
  detail: UnitDetail | null
  detailLoading: boolean
  detailError: string
}>()
const emit = defineEmits<{
  'select-unit': [value: {
    sessionId: string
    typeCode: string
    illusion: boolean
    ownerSlot: number
  }]
  'open-player-chart': [ownerSlot: number]
}>()

const filtered = computed(() => {
  const term = props.query.trim().toLocaleLowerCase()
  const illusionCodes = new Set(
    props.units.filter(row => row.illusion).map(row => row.typeCode.toUpperCase()),
  )
  return props.units
    .filter(row => !(row.ownerSlot >= 12))
    .filter(row => row.illusion || !row.locust || illusionCodes.has(row.typeCode.toUpperCase()))
    .filter(row => {
      if (!term) return true
      return [row.name, row.title, row.typeCode, formatAddr(row.addr)]
        .some(value => value.toLocaleLowerCase().includes(term))
    })
})

function unitKey(row: UnitRow): string {
  return `${row.typeCode.trim().toUpperCase()}|${row.illusion ? 1 : 0}`
}

const selectedKey = ref<string | null>(null)

watch(
  filtered,
  rows => {
    if (selectedKey.value && rows.some(row => unitKey(row) === selectedKey.value)) return
    selectedKey.value = rows[0] ? unitKey(rows[0]) : null
  },
  { immediate: true },
)

const selected = computed(() =>
  filtered.value.find(row => unitKey(row) === selectedKey.value) ?? null,
)

const breakdownRows = computed(() => {
  const row = selected.value
  const detail = props.detail
  if (!row || !detail) return []
  if (detail.sessionId !== props.sessionId) return []
  if (detail.typeCode.trim().toLowerCase() !== row.typeCode.trim().toLowerCase()) return []
  if (detail.illusion !== row.illusion) return []
  return detail.rows
})

watch(
  [
    () => props.sessionId,
    selectedKey,
    () => selected.value?.totalDamage ?? null,
  ],
  ([, key]) => {
    const row = selected.value
    if (!key || !row) return
    emit('select-unit', {
      sessionId: props.sessionId,
      typeCode: row.typeCode,
      illusion: row.illusion,
      ownerSlot: row.ownerSlot,
    })
  },
  { immediate: true },
)

function selectRow(row: UnitRow) {
  selectedKey.value = unitKey(row)
}

function positive(value: number): string {
  return value > 0 ? formatCompact(value) : '?'
}

function damageValue(row: UnitRow, value: number): string {
  return row.damageMin > 0 || row.damageMax > 0 ? formatCompact(value) : '?'
}

function frequency(row: UnitRow): string {
  if (row.attackSpeed <= 0 || row.attackInterval <= 0) return '?'
  const cappedAttackSpeed = Math.min(row.attackSpeed, ATTACK_SPEED_FREQUENCY_CAP)
  return formatCompact(cappedAttackSpeed / row.attackInterval)
}
</script>

<template>
  <section class="units-panel">
    <div class="table-card fill-card units-card">
      <div class="table-viewport">
        <div class="table-scroll units-scroll">
          <table class="data-table units-table">
          <thead>
            <tr>
              <th>{{ t('columns.typeCode') }}</th>
              <th>{{ t('columns.unitIdentity') }}</th>
              <th>{{ t('columns.damageMin') }}</th>
              <th>{{ t('columns.damageMax') }}</th>
              <th>{{ t('columns.attackRange') }}</th>
              <th>{{ t('columns.armor') }}</th>
              <th>{{ t('columns.attackSpeed') }}</th>
              <th>{{ t('columns.attackInterval') }}</th>
              <th>{{ t('columns.attackFrequency') }}</th>
              <th>{{ t('columns.unitTotalDamage') }}</th>
              <th>{{ t('columns.locust') }}</th>
              <th>{{ t('columns.illusion') }}</th>
              <th>{{ t('columns.player') }}</th>
              <th>{{ t('columns.address') }}</th>
            </tr>
          </thead>
          <colgroup>
            <col v-for="index in 14" :key="index" />
          </colgroup>
          <tbody>
            <tr
              v-for="row in filtered"
              :key="`${row.addr}-${row.typeCode}-${row.illusion ? 1 : 0}`"
              :class="{ selected: selected && unitKey(row) === unitKey(selected) }"
              @click="selectRow(row)"
            >
              <td class="mono accent">{{ row.typeCode }}</td>
              <td class="identity-cell">{{ unitIdentity(row.name, row.title, row.typeCode, row.illusion) }}</td>
              <td class="number">{{ damageValue(row, row.damageMin) }}</td>
              <td class="number">{{ damageValue(row, row.damageMax) }}</td>
              <td class="number">{{ positive(row.attackRange) }}</td>
              <td class="number">{{ formatCompact(row.armor) }}</td>
              <td class="number">{{ positive(row.attackSpeed) }}</td>
              <td class="number">{{ positive(row.attackInterval) }}</td>
              <td class="number">{{ frequency(row) }}</td>
              <td class="number strong">{{ formatCompact(row.totalDamage) }}</td>
              <td>{{ t(row.locust ? 'common.yes' : 'common.no') }}</td>
              <td>{{ t(row.illusion ? 'common.yes' : 'common.no') }}</td>
              <td class="player-cell" :title="t('playerChart.hint')"
                  @dblclick.stop="emit('open-player-chart', row.ownerSlot)">
                {{ playerText(row.ownerSlot) }}
              </td>
              <td class="mono muted">{{ formatAddr(row.addr) }}</td>
            </tr>
          </tbody>
          </table>
        </div>
        <div v-if="filtered.length === 0" class="table-empty-overlay">
          <div class="table-empty-message">
            <strong>{{ t('units.empty') }}</strong>
            <span>{{ t('units.emptyDescription') }}</span>
          </div>
        </div>
      </div>
    </div>

    <div class="detail-grid">
      <div class="table-card breakdown-card">
        <div class="section-heading compact-heading">
          <div>
            <span class="eyebrow">{{ t('breakdown.eyebrow') }}</span>
            <h2>{{ t('breakdown.title') }}</h2>
          </div>
          <span class="selection-label" v-if="selected">
            {{ unitIdentity(selected.name, selected.title, selected.typeCode, selected.illusion) }}
          </span>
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
                  :key="`${row.source}-${row.isAttack}-${row.isRanged}-${row.attackType}-${row.damageType}-${index}`"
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
                      : detailError || t('units.breakdownEmpty')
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
