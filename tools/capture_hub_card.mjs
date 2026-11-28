// Capture the Firmware Hub card from the real firmware: drives the foma
// emulator wasm headless (same exports as web/worklet.js), sets the
// canonical state (RANDOM, MINOR, seed 42, density up, PLAY, playhead
// mid-roll) and dumps the 240x240 RGB565 framebuffer as PNGs.
// Usage: node tools/capture_hub_card.mjs [firmware.wasm]
//   default wasm: build/emu-review/firmware.wasm
// Writes docs/design/hub-card-screen-native.png (240) and
//        docs/design/hub-card-screen.png (960, nearest-neighbour).
import { readFileSync, writeFileSync } from 'fs'
import { deflateSync } from 'zlib'

const wasmPath = process.argv[2] || 'build/emu-review/firmware.wasm'
const wasm = readFileSync(wasmPath)
const env = new Proxy({}, { get: () => () => 0 })
const { instance } = await WebAssembly.instantiate(wasm, { env })
const ex = instance.exports
ex.web_master(700)
ex.web_boot()
let calls = 0
const run = (n) => { for (let i = 0; i < n; i++) { ex.web_render(128); calls++ } }
const press = (b) => { ex.web_buttons(1 << b); run(3); ex.web_buttons(0); run(3) }
run(120)
ex.web_encoder(0, 1); run(5)   // dismiss splash; EUCLID -> CONTOUR
ex.web_encoder(0, 1); run(5)   // CONTOUR -> RANDOM
ex.web_encoder(2, 24); run(5)  // KNOB1 density up (shows 99)
press(12)                      // PLAY
run(1000)                      // ~2.9 s in: playhead mid-roll
// foma's web framebuffer is byte-swapped per pixel
const mem = new Uint8Array(instance.exports.memory.buffer, ex.web_fb(), 240 * 240 * 2)
const rgb = new Uint8Array(240 * 240 * 3)
for (let i = 0; i < 240 * 240; i++) {
  const v = (mem[2 * i] << 8) | mem[2 * i + 1]
  rgb[3 * i] = ((v >> 11) & 31) * 255 / 31
  rgb[3 * i + 1] = ((v >> 5) & 63) * 255 / 63
  rgb[3 * i + 2] = (v & 31) * 255 / 31
}
const CRC = (() => { const t = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c } return (buf) => { let c = 0xffffffff; for (const b of buf) c = t[(c ^ b) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0 } })()
function png(scale) {
  const W = 240 * scale, H = 240 * scale
  const rows = []
  for (let y = 0; y < H; y++) {
    const row = Buffer.alloc(1 + W * 3)
    for (let x = 0; x < W; x++) {
      const s = ((y / scale | 0) * 240 + (x / scale | 0)) * 3
      row[1 + x * 3] = rgb[s]; row[2 + x * 3] = rgb[s + 1]; row[3 + x * 3] = rgb[s + 2]
    }
    rows.push(row)
  }
  const chunk = (type, data) => {
    const len = Buffer.alloc(4); len.writeUInt32BE(data.length)
    const body = Buffer.concat([Buffer.from(type), data])
    const crc = Buffer.alloc(4); crc.writeUInt32BE(CRC(body))
    return Buffer.concat([len, body, crc])
  }
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(240 * scale, 0); ihdr.writeUInt32BE(240 * scale, 4); ihdr[8] = 8; ihdr[9] = 2
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(Buffer.concat(rows), { level: 6 })), chunk('IEND', Buffer.alloc(0))])
}
writeFileSync('docs/design/hub-card-screen-native.png', png(1))
writeFileSync('docs/design/hub-card-screen.png', png(4))
console.log('hub card captured from', wasmPath, 'at device ms', ex.web_now())
