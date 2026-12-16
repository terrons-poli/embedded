<script setup lang="ts">
defineProps<{
  label: string
  steps: string[]
  activeStep?: string
}>()
</script>

<template>
  <ol class="flow-diagram" :aria-label="label">
    <li v-for="(step, index) in steps" :key="step">
      <span v-if="index > 0" aria-hidden="true">→</span>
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
