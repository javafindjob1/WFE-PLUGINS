<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted } from 'vue'
import { compactNumber, formatFixed, playerText } from '../format'
import { t } from '../i18n'
import type { PlayerChart, PlayerChartPlayer } from '../types'

const props = defineProps<{
  chart: PlayerChart | null
  loading: boolean
  error: string
  ownerSlot: number
}>()
const emit = defineEmits<{ close: [] }>()

// Warcraft III player color slots 0..11:
// red, blue, teal, purple, yellow, orange, green, pink, gray, light blue,
// dark green, brown.
const PLAYER_COLORS = [
  '#ff0303', '#0042ff', '#1ce6b9', '#540081', '#fffc01', '#fe8a0e',
  '#20c000', '#e55bb0', '#959697', '#7ebff1', '#106246', '#4e2a04',
]

const VIEW_W = 920
const VIEW_H = 420
const PAD_L = 72
const PAD_R = 22
const PAD_T = 18
const PAD_B = 38
const PLOT_W = VIEW_W - PAD_L - PAD_R
const PLOT_H = VIEW_H - PAD_T - PAD_B

function colorOf(index: number): string {
  const n = PLAYER_COLORS.length
  return PLAYER_COLORS[((index % n) + n) % n]
}

function niceMax(value: number): number {
  if (!Number.isFinite(value) || value <= 0) return 1
  const exp = Math.floor(Math.log10(value))
  const base = 10 ** exp
  const fraction = value / base
  const nice = fraction <= 1 ? 1 : fraction <= 2 ? 2 : fraction <= 2.5 ? 2.5 : fraction <= 5 ? 5 : 10
  return nice * base
}

function formatTime(seconds: number): string {
  const total = Math.max(0, Math.round(seconds))
  const h = Math.floor(total / 3600)
  const m = Math.floor((total % 3600) / 60)
  const s = total % 60
  const mm = String(m).padStart(2, '0')
  const ss = String(s).padStart(2, '0')
  return h > 0 ? `${h}:${mm}:${ss}` : `${mm}:${ss}`
}

const players = computed<PlayerChartPlayer[]>(() => props.chart?.players ?? [])

const sortedPlayers = computed(() =>
  [...players.value].sort((a, b) => b.total - a.total || a.slot - b.slot),
)

const duration = computed(() => {
  let max = props.chart?.durationSeconds ?? 0
  for (const player of players.value) {
    for (const point of player.points) max = Math.max(max, point.t)
  }
  return max > 0 ? max : 1
})

const totalMax = computed(() => {
  let max = 0
  for (const player of players.value) max = Math.max(max, player.total)
  return max
})

const yMax = computed(() => niceMax(totalMax.value))
const yTicks = computed(() =>
  Array.from({ length: 5 }, (_, index) => (yMax.value * index) / 4),
)
const xTicks = computed(() =>
  Array.from({ length: 5 }, (_, index) => (duration.value * index) / 4),
)

const hasData = computed(() => players.value.length > 0 && totalMax.value > 0)

const metaText = computed(() => {
  const chart = props.chart
  const parts: string[] = []
  if (chart?.factionKnown && chart.team >= 0) {
    parts.push(t('playerChart.team', { team: String(chart.team + 1) }))
  } else if (chart && !chart.factionKnown) {
    parts.push(t('playerChart.fallback'))
  }
  if (chart && chart.durationSeconds > 0) {
    parts.push(t('playerChart.duration', { duration: formatTime(chart.durationSeconds) }))
  }
  return parts.join(' · ')
})

function x(tSeconds: number): number {
  const ratio = duration.value > 0 ? tSeconds / duration.value : 0
  return PAD_L + Math.max(0, Math.min(1, ratio)) * PLOT_W
}

function y(value: number): number {
  const ratio = yMax.value > 0 ? value / yMax.value : 0
  return PAD_T + PLOT_H - Math.max(0, Math.min(1, ratio)) * PLOT_H
}

function linePath(player: PlayerChartPlayer): string {
  const points = player.points
  if (points.length === 0) return ''
  let path = `M ${x(points[0].t).toFixed(1)} ${y(points[0].total).toFixed(1)}`
  for (let i = 1; i < points.length; i++) {
    path += ` H ${x(points[i].t).toFixed(1)} V ${y(points[i].total).toFixed(1)}`
  }
  return path
}

function xAnchor(index: number): 'start' | 'middle' | 'end' {
  if (index === 0) return 'start'
  if (index === xTicks.value.length - 1) return 'end'
  return 'middle'
}

function onKeydown(event: KeyboardEvent) {
  if (event.key === 'Escape') emit('close')
}

onMounted(() => window.addEventListener('keydown', onKeydown))
onBeforeUnmount(() => window.removeEventListener('keydown', onKeydown))
</script>

<template>
  <div class="player-chart-backdrop" @click="emit('close')">
    <section
      class="player-chart-dialog"
      role="dialog"
      aria-modal="true"
      aria-labelledby="player-chart-title"
      @click.stop
    >
      <header class="player-chart-heading">
        <div>
          <span class="eyebrow">DAMAGE TREND</span>
          <h2 id="player-chart-title">
            {{ t('playerChart.title') }} · {{ playerText(ownerSlot) }}
          </h2>
        </div>
        <button :aria-label="t('playerChart.close')" :title="t('playerChart.close')"
                @click="emit('close')">
          ×
        </button>
      </header>

      <div v-if="metaText" class="player-chart-meta">{{ metaText }}</div>

      <div class="player-chart-body">
        <div v-if="loading && !chart" class="player-chart-state">
          {{ t('playerChart.loading') }}
        </div>
        <div v-else-if="error" class="player-chart-state error">{{ error }}</div>
        <template v-else-if="chart && hasData">
          <div class="player-chart-canvas">
            <svg
              class="player-chart-svg"
              :viewBox="`0 0 ${VIEW_W} ${VIEW_H}`"
              preserveAspectRatio="xMidYMid meet"
              role="img"
              :aria-label="t('playerChart.title')"
            >
              <g class="player-chart-grid">
                <template v-for="(tick, index) in yTicks" :key="`y-${index}`">
                  <line
                    :x1="PAD_L"
                    :x2="VIEW_W - PAD_R"
                    :y1="y(tick)"
                    :y2="y(tick)"
                  />
                  <text :x="PAD_L - 8" :y="y(tick) + 4" text-anchor="end">
                    {{ compactNumber(tick) }}
                  </text>
                </template>
                <template v-for="(tick, index) in xTicks" :key="`x-${index}`">
                  <line
                    :x1="x(tick)"
                    :x2="x(tick)"
                    :y1="PAD_T"
                    :y2="VIEW_H - PAD_B"
                    class="vertical"
                  />
                  <text
                    :x="x(tick)"
                    :y="VIEW_H - PAD_B + 20"
                    :text-anchor="xAnchor(index)"
                  >
                    {{ formatTime(tick) }}
                  </text>
                </template>
              </g>
              <g class="player-chart-lines">
                <path
                  v-for="player in players"
                  :key="player.slot"
                  :d="linePath(player)"
                  :stroke="colorOf(player.color)"
                  fill="none"
                />
              </g>
              <text :x="12" :y="PAD_T + PLOT_H / 2" class="player-chart-axis-label"
                    text-anchor="middle"
                    :transform="`rotate(-90 12 ${PAD_T + PLOT_H / 2})`">
                {{ t('playerChart.axisDamage') }}
              </text>
              <text :x="PAD_L + PLOT_W / 2" :y="VIEW_H - 6" class="player-chart-axis-label"
                    text-anchor="middle">
                {{ t('playerChart.axisTime') }}
              </text>
            </svg>
          </div>
          <div class="player-chart-legend">
            <div
              v-for="player in sortedPlayers"
              :key="player.slot"
              class="player-chart-legend-item"
            >
              <i :style="{ background: colorOf(player.color) }" />
              <span class="player-chart-legend-name">{{ playerText(player.slot) }}</span>
              <span class="player-chart-legend-total">{{ formatFixed(player.total, 2) }}</span>
            </div>
          </div>
        </template>
        <div v-else class="player-chart-state">
          {{ t('playerChart.empty') }}
        </div>
      </div>
    </section>
  </div>
</template>
