<script setup lang="ts">
import { useSlideContext } from '@slidev/client'

const colors: Record<number, [string, string]> = {
  1: ['#60a5fa', 'rgba(96, 165, 250, 0.28)'],
  2: ['#34d399', 'rgba(52, 211, 153, 0.28)'],
  3: ['#a78bfa', 'rgba(167, 139, 250, 0.28)'],
  4: ['#f472b6', 'rgba(244, 114, 182, 0.28)'],
  5: ['#fbbf24', 'rgba(251, 191, 36, 0.28)'],
  6: ['#fb923c', 'rgba(251, 146, 60, 0.28)'],
  7: ['#22d3ee', 'rgba(34, 211, 238, 0.28)'],
}

const { $clicks } = useSlideContext()

function spanStyle(id: number) {
  if ($clicks.value < id)
    return undefined
  const [border, bg] = colors[id]
  return {
    backgroundColor: bg,
    boxShadow: $clicks.value === id ? `0 0 0 1.5px ${border}` : undefined,
  }
}
</script>

<template>
  <pre class="img1-pre"><code><span class="hex-addr">00000000: </span><span class="hex-span" :style="spanStyle(1)">494d 4731 0100 0000</span> <span class="hex-span" :style="spanStyle(2)">7896 0000</span> <span class="hex-span" :style="spanStyle(3)">0100 0000</span>  <span class="hex-span" :style="spanStyle(1)">IMG1....</span><span class="hex-span" :style="spanStyle(2)">x...</span><span class="hex-span" :style="spanStyle(3)">....</span>
<span class="hex-addr">00000010: </span><span class="hex-span" :style="spanStyle(4)">1400 0000</span> <span class="hex-span" :style="spanStyle(5)">7465 7374 0000 0000 0000 0000</span>  <span class="hex-span" :style="spanStyle(4)">....</span><span class="hex-span" :style="spanStyle(5)">test........</span>
<span class="hex-addr">00000020: </span><span class="hex-span" :style="spanStyle(5)">0000 0000</span> <span class="hex-span" :style="spanStyle(6)">2c00 0000</span> <span class="hex-span" :style="spanStyle(7)">4c96 0000</span> 7f45 4c46  <span class="hex-span" :style="spanStyle(5)">....</span><span class="hex-span" :style="spanStyle(6)">,...</span><span class="hex-span" :style="spanStyle(7)">L...</span>.ELF</code></pre>
</template>

<style scoped>
.img1-pre {
  margin: 0;
  padding: 0.9rem 1rem;
  border-radius: 0.4rem;
  background: var(--slidev-code-background, #161616);
  border: 1px solid rgba(255, 255, 255, 0.1);
  font-family: 'JetBrains Mono', ui-monospace, SFMono-Regular, Menlo, monospace;
  font-size: 0.78rem;
  line-height: 1.75;
  align-self: start;
  overflow-x: auto;
}

.img1-pre code {
  font-family: inherit;
  font-size: inherit;
  background: transparent;
  padding: 0;
}

.hex-addr {
  opacity: 0.55;
}

.hex-span {
  border-radius: 0.2em;
  padding: 0.08em 0;
}
</style>
