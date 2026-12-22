<script setup lang="ts">
import FlowDiagram from './FlowDiagram.vue'

defineProps<{ phase: number }>()

const steps = [
  'IMG1 validation',
  'ELF search and validation',
  'Copying in RAM',
  'Applying relocations',
  'MPU configuration',
  'Task start',
]
</script>

<template>
  <FlowDiagram
    label="Loading program phases"
    :steps="steps"
    :active-step="steps[phase - 1]"
    direction="serpentine"
    :columns="3"
  />
</template>
