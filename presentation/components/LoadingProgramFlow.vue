<script setup lang="ts">
import FlowDiagram from './FlowDiagram.vue'

defineProps<{ phase: number }>()

const steps = [
  'IMG1\nvalidation',
  'Directory entry\nsearch',
  'ELF search\nand validation',
  'Copying\nin RAM',
  'Applying\nrelocations',
  'MPU\nconfiguration',
  'Task start',
]
</script>

<template>
  <FlowDiagram
    label="Loading program phases"
    :steps="steps"
    :active-step="steps[phase - 1]"
    direction="serpentine"
    :columns="4"
  />
</template>
