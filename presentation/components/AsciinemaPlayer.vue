<script setup lang="ts">
import { useIsSlideActive, useSlideContext } from '@slidev/client'
import * as AsciinemaPlayer from 'asciinema-player'
import type { Marker, Options, Player } from 'asciinema-player'
import 'asciinema-player/dist/bundle/asciinema-player.css'
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue'

interface ClickStep {
  markerIndex: number
  label: string
  overlay: boolean
}

export interface OverlayState {
  index: number
  label: string
}

const props = withDefaults(
  defineProps<{
    src: string
    cols?: number
    rows?: number
    autoPlay?: boolean
    preload?: boolean
    loop?: boolean | number
    startAt?: number | string
    speed?: number
    idleTimeLimit?: number
    theme?: string
    poster?: string
    fit?: Options['fit']
    controls?: Options['controls']
    markers?: Marker[]
    pauseOnMarkers?: boolean
    syncWithClicks?: boolean
    overlayOnExtraClick?: boolean
    overlayMarkers?: Array<number | string>
    terminalFontSize?: Options['terminalFontSize']
    terminalFontFamily?: string
    terminalLineHeight?: number
    options?: Options
  }>(),
  {
    autoPlay: false,
    preload: true,
    fit: 'width',
    controls: 'auto',
    pauseOnMarkers: false,
    syncWithClicks: false,
    overlayOnExtraClick: false,
    terminalFontFamily: "'JetBrains Mono', ui-monospace, SFMono-Regular, Menlo, monospace",
  },
)

const container = ref<HTMLElement | null>(null)
const termEl = ref<HTMLElement | null>(null)
const activeOverlay = ref<OverlayState | null>(null)
const isSlideActive = useIsSlideActive()
const { $clicks, $clicksContext } = useSlideContext()

let player: Player | null = null
let lastReachedMarker = -1
let syncGeneration = 0
let clickSteps: ClickStep[] = []
const clickToken = Symbol('asciinema-clicks')

const resolvedSrc = computed(() => {
  if (props.src.startsWith('/') && !props.src.startsWith('//')) {
    return `${import.meta.env.BASE_URL}${props.src.slice(1)}`
  }
  return props.src
})

const playerOptions = computed<Options>(() => ({
  cols: props.cols,
  rows: props.rows,
  preload: props.preload,
  loop: props.loop,
  startAt: props.startAt,
  speed: props.speed,
  idleTimeLimit: props.idleTimeLimit,
  theme: props.theme,
  poster: props.poster,
  fit: props.fit,
  controls: props.controls,
  markers: props.markers,
  pauseOnMarkers: props.pauseOnMarkers || props.syncWithClicks,
  terminalFontSize: props.terminalFontSize,
  terminalFontFamily: props.terminalFontFamily,
  terminalLineHeight: props.terminalLineHeight,
  ...props.options,
  // Controlled via Slidev's active-slide / click state so recordings don't play off-screen.
  autoPlay: false,
}))

function hasOverlayFor(index: number, label: string): boolean {
  if (!props.overlayOnExtraClick)
    return false
  if (!props.overlayMarkers)
    return true
  return props.overlayMarkers.includes(index) || props.overlayMarkers.includes(label)
}

function buildClickSteps(rawMarkers: unknown[]): ClickStep[] {
  const steps: ClickStep[] = []
  rawMarkers.forEach((entry, index) => {
    const label = Array.isArray(entry) && typeof entry[1] === 'string' ? entry[1] : ''
    steps.push({ markerIndex: index, label, overlay: false })
    if (hasOverlayFor(index, label)) {
      steps.push({ markerIndex: index, label, overlay: true })
    }
  })
  return steps
}

function registerClickSteps(steps: ClickStep[]) {
  clickSteps = steps
  if (!props.syncWithClicks) {
    $clicksContext.maxMap.delete(clickToken)
    return
  }
  const totalClicks = Math.max(0, steps.length - 1)
  if (totalClicks > 0) {
    $clicksContext.maxMap.set(clickToken, totalClicks)
  }
  else {
    $clicksContext.maxMap.delete(clickToken)
  }
}

function resolveStep(click: number): ClickStep {
  if (clickSteps.length > 0) {
    return clickSteps[Math.min(Math.max(click, 0), clickSteps.length - 1)]
  }
  if (props.overlayOnExtraClick) {
    return { markerIndex: Math.floor(click / 2), label: '', overlay: click % 2 === 1 }
  }
  return { markerIndex: click, label: '', overlay: false }
}

async function safeSeekMarker(target: Player, markerIndex: number): Promise<boolean> {
  try {
    await target.seek({ marker: markerIndex })
    return true
  }
  catch {
    return false
  }
}

async function syncToClick(click: number, prevClick: number | null) {
  const current = player
  if (!current || !isSlideActive.value)
    return

  const gen = ++syncGeneration
  const target = resolveStep(click)
  const prev = prevClick !== null ? resolveStep(prevClick) : null

  activeOverlay.value = target.overlay
    ? { index: target.markerIndex, label: target.label }
    : null

  // Entering the slide.
  if (prev === null) {
    if (click === 0) {
      lastReachedMarker = -1
      await current.seek(0)
      if (gen !== syncGeneration || !isSlideActive.value)
        return
      if (props.autoPlay) {
        await current.play()
      }
      return
    }

    await current.pause()
    if (gen !== syncGeneration)
      return
    if (await safeSeekMarker(current, target.markerIndex)) {
      lastReachedMarker = target.markerIndex
    }
    return
  }

  // Same marker (e.g. toggling overlay on extra click or stepping back from it).
  if (target.markerIndex === prev.markerIndex) {
    if (lastReachedMarker !== target.markerIndex) {
      await current.pause()
      if (gen !== syncGeneration)
        return
      if (await safeSeekMarker(current, target.markerIndex)) {
        lastReachedMarker = target.markerIndex
      }
    }
    return
  }

  // Advancing to the next command segment: resume smoothly from the previous marker.
  if (click === prevClick + 1 && target.markerIndex === prev.markerIndex + 1 && !target.overlay) {
    if (lastReachedMarker !== prev.markerIndex) {
      await current.pause()
      if (gen !== syncGeneration)
        return
      if (await safeSeekMarker(current, prev.markerIndex)) {
        lastReachedMarker = prev.markerIndex
      }
      if (gen !== syncGeneration || !isSlideActive.value)
        return
    }
    await current.play()
    return
  }

  // Stepping backward across markers or jumping clicks: pause at the target marker.
  await current.pause()
  if (gen !== syncGeneration)
    return
  if (await safeSeekMarker(current, target.markerIndex)) {
    lastReachedMarker = target.markerIndex
  }
}

function mountPlayer() {
  if (!container.value)
    return

  termEl.value = null
  player?.dispose()
  lastReachedMarker = -1
  activeOverlay.value = null
  clickSteps = []
  player = AsciinemaPlayer.create(resolvedSrc.value, container.value, playerOptions.value)
  termEl.value = container.value.querySelector<HTMLElement>('.ap-term')

  player.addEventListener('marker', (event) => {
    lastReachedMarker = event.index
  })

  // Automatically register the recording's marker / overlay steps with Slidev's click context.
  ;(player.addEventListener as (
    eventName: string,
    handler: (event: { markers?: unknown[] }) => void,
  ) => void)('metadata', (event) => {
    const rawMarkers = Array.isArray(event?.markers) ? event.markers : []
    registerClickSteps(buildClickSteps(rawMarkers))
    if (props.syncWithClicks && isSlideActive.value && $clicks.value > 0) {
      const target = resolveStep($clicks.value)
      activeOverlay.value = target.overlay
        ? { index: target.markerIndex, label: target.label }
        : null
    }
  })

  if (isSlideActive.value) {
    if (props.syncWithClicks) {
      void syncToClick($clicks.value, null)
    }
    else if (props.autoPlay) {
      void player.play()
    }
  }
}

onMounted(() => {
  mountPlayer()
})

watch(
  [resolvedSrc, playerOptions, () => props.overlayOnExtraClick, () => props.overlayMarkers],
  () => {
    mountPlayer()
  },
)

watch(isSlideActive, (active) => {
  if (!player)
    return

  if (active) {
    if (props.syncWithClicks) {
      void syncToClick($clicks.value, null)
    }
    else if (props.autoPlay) {
      void player.play()
    }
  }
  else {
    syncGeneration++
    activeOverlay.value = null
    void player.pause()
  }
})

watch($clicks, (nextClick, prevClick) => {
  if (!props.syncWithClicks || !isSlideActive.value)
    return
  void syncToClick(nextClick, prevClick)
})

onBeforeUnmount(() => {
  syncGeneration++
  termEl.value = null
  $clicksContext.maxMap.delete(clickToken)
  player?.dispose()
  player = null
})

const PLAYER_KEYS = new Set([' ', 'ArrowLeft', 'ArrowRight', '.', ',', '[', ']', 'f'])

function onKeydown(event: KeyboardEvent) {
  if (!props.syncWithClicks && PLAYER_KEYS.has(event.key)) {
    event.stopPropagation()
  }
}

function onFocusin(event: FocusEvent) {
  // Prevent asciinema-player's own Space/Arrow shortcuts from colliding with Slidev clicks.
  if (props.syncWithClicks && event.target instanceof HTMLElement) {
    event.target.blur()
  }
}
</script>

<template>
  <div
    class="asciinema-player-container"
    @keydown="onKeydown"
    @focusin="onFocusin"
  >
    <div ref="container" class="asciinema-player-mount" />
    <Teleport v-if="termEl" :to="termEl">
      <div v-if="activeOverlay" class="asciinema-overlay">
        <slot name="overlay" :marker="activeOverlay.label" :index="activeOverlay.index" />
      </div>
    </Teleport>
  </div>
</template>

<style scoped>
.asciinema-player-container {
  position: relative;
  width: 100%;
  height: 100%;
  min-height: 0;
}

.asciinema-player-mount {
  width: 100%;
  height: 100%;
}

.asciinema-overlay {
  position: absolute;
  inset: var(--pad-y) auto auto var(--pad-x);
  width: calc(var(--term-cols) * 1ch);
  height: calc(var(--term-rows) * var(--term-line-height));
  z-index: 10;
  pointer-events: none;
}

.asciinema-overlay :deep(> *) {
  pointer-events: auto;
}
</style>
