const SIZE = 1024
const HALF = SIZE / 2
const window_ = Float32Array.from({ length: SIZE }, (_, i) => 0.5 - 0.5 * Math.cos((2 * Math.PI * i) / SIZE))
const cosine = Float32Array.from({ length: HALF }, (_, i) => Math.cos((2 * Math.PI * i) / SIZE))
const sine = Float32Array.from({ length: HALF }, (_, i) => Math.sin((2 * Math.PI * i) / SIZE))
const real = new Float32Array(SIZE)
const imaginary = new Float32Array(SIZE)

/** In-place FFT of `real`; the input must already be in bit-reversed order. */
function transform() {
  for (let span = 1; span < SIZE; span *= 2) {
    const step = HALF / span
    for (let first = 0; first < SIZE; first += span * 2) {
      for (let i = 0; i < span; i++) {
        const c = cosine[i * step]
        const s = sine[i * step]
        const a = first + i
        const b = a + span
        const re = real[b] * c + imaginary[b] * s
        const im = imaginary[b] * c - real[b] * s
        real[b] = real[a] - re
        imaginary[b] = imaginary[a] - im
        real[a] += re
        imaginary[a] += im
      }
    }
  }
}
const reversed = Uint16Array.from({ length: SIZE }, (_, i) => {
  let value = 0
  for (let bit = 1, out = HALF; bit < SIZE; bit *= 2, out /= 2) if (i & bit) value |= out
  return value
})

const TOP_HZ = 12000
const colors = Array.from({ length: 256 }, (_, i) => {
  const x = i / 255
  return [Math.min(255, 330 * Math.max(0, x - 0.25)), 235 * x ** 1.6, 60 + 170 * Math.sin(Math.PI * Math.min(1, x * 0.9))]
})

/** Draw the spectrum up to 12 kHz; timeAt gives the seconds into the buffer at a column. */
export function drawSpectrum(
  buffer: AudioBuffer, gain: number, width: number, height: number, timeAt: (x: number) => number,
): ImageData {
  const image = new ImageData(width, height)
  const samples = buffer.getChannelData(0)
  const rate = buffer.sampleRate
  for (let x = 0; x < width; x++) {
    const start = Math.round(timeAt(x) * rate) - HALF
    const outside = start + SIZE <= 0 || start >= samples.length
    if (!outside) {
      for (let i = 0; i < SIZE; i++) {
        real[reversed[i]] = (samples[start + i] ?? 0) * window_[i]
        imaginary[i] = 0
      }
      transform()
    }
    for (let y = 0; y < height; y++) {
      const pixel = (y * width + x) * 4
      image.data[pixel + 3] = outside ? 0 : 255
      if (outside) continue
      // Closer to the ear than a linear scale: half of the height is below 3 kHz.
      const bin = Math.min(HALF - 1, Math.round(((1 - y / height) ** 2 * TOP_HZ * SIZE) / rate))
      const power = (real[bin] ** 2 + imaginary[bin] ** 2) * gain * gain
      const level = Math.round(255 * Math.min(1, Math.max(0, (10 * Math.log10(power + 1e-9) + 35) / 75)))
      image.data.set(colors[level], pixel)
    }
  }
  return image
}
