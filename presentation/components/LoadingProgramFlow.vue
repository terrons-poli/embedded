<script setup lang="ts">
import FlowDiagram from './FlowDiagram.vue'

defineProps<{ phase: number }>()

const steps = [
  'IMG1\nvalidation',
  'ELF\nsearch',
  'ELF\nvalidation',
  'Copying\nin RAM',
  'Relocations',
  'Task start\nand MPU setup',
]
</script>

<template>
  <FlowDiagram label="Loading program phases" :steps="steps" :active-step="steps[phase - 1]" />
</template>
