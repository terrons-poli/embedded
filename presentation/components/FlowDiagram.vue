<script setup lang="ts">
import { computed } from 'vue'

const props = withDefaults(
  defineProps<{
    label: string
    steps: string[]
    activeStep?: string
    direction?: 'horizontal' | 'vertical' | 'serpentine'
    columns?: number
  }>(),
  {
    direction: 'horizontal',
    columns: 4,
  },
)

const serpentineRows = computed(() => {
  const rows: string[][] = []
  const size = Math.max(1, props.columns)
  for (let i = 0; i < props.steps.length; i += size) {
    rows.push(props.steps.slice(i, i + size))
  }
  return rows
})
</script>

<template>
  <div
    v-if="direction === 'serpentine'"
    class="flow-diagram-serpentine"
    role="list"
    :aria-label="label"
  >
    <template v-for="(row, rowIndex) in serpentineRows" :key="rowIndex">
      <div
        v-if="rowIndex > 0"
        class="serpentine-turn"
        :class="rowIndex % 2 === 1 ? 'serpentine-turn--right' : 'serpentine-turn--left'"
        aria-hidden="true"
      >
        <template v-for="col in serpentineRows[rowIndex - 1].length" :key="col">
          <span v-if="col > 1" class="arrow arrow--spacer">→</span>
          <span class="turn-slot">
            <span
              v-if="
                (rowIndex % 2 === 1 && col === serpentineRows[rowIndex - 1].length)
                  || (rowIndex % 2 === 0 && col === 1)
              "
              class="arrow arrow--turn"
            >↓</span>
          </span>
        </template>
      </div>

      <ol
        class="serpentine-row"
        :class="{ 'serpentine-row--rtl': rowIndex % 2 === 1 }"
      >
        <template v-for="(step, colIndex) in row" :key="step">
          <li
            v-if="colIndex > 0"
            class="serpentine-arrow"
            aria-hidden="true"
          >
            {{ rowIndex % 2 === 1 ? '←' : '→' }}
          </li>
          <li class="serpentine-item">
            <span class="phase" :aria-current="step === activeStep ? 'step' : undefined">
              {{ step }}
            </span>
          </li>
        </template>
      </ol>
    </template>
  </div>

  <ol
    v-else
    class="flow-diagram"
    :class="`flow-diagram--${direction}`"
    :aria-label="label"
  >
    <li v-for="(step, index) in steps" :key="step">
      <span v-if="index > 0" class="arrow" aria-hidden="true">{{ direction === 'vertical' ? '↓' : '→' }}</span>
      <span class="phase" :aria-current="step === activeStep ? 'step' : undefined">
        {{ step }}
      </span>
    </li>
  </ol>
</template>

<style scoped>
.flow-diagram {
  display: flex;
  justify-content: center;
  align-items: center;
  gap: 0.75rem;
  margin: 0;
  padding: 0;
  list-style: none;
}

.flow-diagram li {
  display: flex;
  align-items: center;
  gap: 0.75rem;
  margin: 0;
}

.flow-diagram--vertical {
  flex-direction: column;
  align-items: stretch;
}

.flow-diagram--vertical li {
  flex-direction: column;
  align-items: center;
}

.flow-diagram--vertical .phase {
  width: 100%;
  box-sizing: border-box;
}

.flow-diagram-serpentine {
  display: flex;
  flex-direction: column;
  justify-content: center;
  width: 100%;
  height: 100%;
  min-height: 0;
  gap: 1.25rem;
}

.serpentine-row {
  display: flex;
  align-items: stretch;
  gap: 0.75rem;
  margin: 0;
  padding: 0;
  list-style: none;
}

.serpentine-row--rtl {
  flex-direction: row-reverse;
}

.serpentine-item {
  flex: 1 1 0;
  min-width: 0;
  display: flex;
  align-items: stretch;
  margin: 0;
}

.serpentine-arrow {
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  font-size: 1.25rem;
  margin: 0;
}

.serpentine-item .phase {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  min-height: 5.25rem;
  padding: 0.85rem 0.9rem;
  font-size: 1.05rem;
  line-height: 1.3;
  border-width: 1.5px;
}

.serpentine-turn {
  display: flex;
  align-items: center;
  gap: 0.75rem;
  flex-shrink: 0;
}

.turn-slot {
  flex: 1 1 0;
  display: flex;
  justify-content: center;
  align-items: center;
}

.arrow--spacer {
  visibility: hidden;
  font-size: 1.25rem;
  flex-shrink: 0;
}

.arrow--turn {
  font-size: 1.4rem;
  line-height: 1;
}

.phase {
  border: 1px solid var(--slidev-theme-primary);
  padding: 0.4rem 0.9rem;
  text-align: center;
  white-space: pre-line;
}

.phase[aria-current='step'] {
  background: var(--slidev-theme-primary);
  color: white;
}
</style>
