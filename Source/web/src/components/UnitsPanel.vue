<script setup lang="ts">
import { computed } from 'vue'
import { formatAddr, formatCompact, playerText, unitIdentity } from '../format'
import { t } from '../i18n'
import type { UnitRow } from '../types'

const ATTACK_SPEED_FREQUENCY_CAP = 5

const props = defineProps<{
  units: UnitRow[]
  query: string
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
              <th>{{ t('columns.locust') }}</th>
              <th>{{ t('columns.illusion') }}</th>
              <th>{{ t('columns.player') }}</th>
              <th>{{ t('columns.address') }}</th>
            </tr>
          </thead>
          <colgroup>
            <col v-for="index in 13" :key="index" />
          </colgroup>
          <tbody>
            <tr v-for="row in filtered" :key="`${row.addr}-${row.typeCode}`">
              <td class="mono accent">{{ row.typeCode }}</td>
              <td class="identity-cell">{{ unitIdentity(row.name, row.title, row.typeCode, row.illusion) }}</td>
              <td class="number">{{ damageValue(row, row.damageMin) }}</td>
              <td class="number">{{ damageValue(row, row.damageMax) }}</td>
              <td class="number">{{ positive(row.attackRange) }}</td>
              <td class="number">{{ formatCompact(row.armor) }}</td>
              <td class="number">{{ positive(row.attackSpeed) }}</td>
              <td class="number">{{ positive(row.attackInterval) }}</td>
              <td class="number">{{ frequency(row) }}</td>
              <td>{{ t(row.locust ? 'common.yes' : 'common.no') }}</td>
              <td>{{ t(row.illusion ? 'common.yes' : 'common.no') }}</td>
              <td>{{ playerText(row.ownerSlot) }}</td>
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
  </section>
</template>
