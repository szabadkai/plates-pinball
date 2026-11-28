// brick/data/scene.bin without the meshes, textures and environment maps: the 3DS only
// needs the names and animated values scene.cpp updates (its pixels come from table.bin).
import fs from 'node:fs';
const [src = '../brick/data/scene.bin', dst = 'data/scene.bin'] = process.argv.slice(2);
const b = fs.readFileSync(src);
let o = 0;
const u32 = () => { const v = b.readUInt32LE(o); o += 4; return v; };
const skip = (n) => (o += n);
const u8s = () => { const n = u32(); skip(Math.ceil(n / 4) * 4); };
const f32s = () => skip(u32() * 4);
const out = [];
const keep = (from) => out.push(b.subarray(from, o));
const w32 = (...v) => { const x = Buffer.alloc(v.length * 4); v.forEach((n, i) => x.writeUInt32LE(n >>> 0, i * 4)); out.push(x); };
const wi32 = (...v) => { const x = Buffer.alloc(v.length * 4); v.forEach((n, i) => x.writeInt32LE(n, i * 4)); out.push(x); };
if (u32() !== 0x314e4950) throw new Error('not a PIN1 scene');
w32(0x314e4950);
const nt = u32();
for (let i = 0; i < nt; i++) { skip(12); u8s(); }
w32(0); // textures
const nm = u32();
w32(nm);
for (let i = 0; i < nm; i++) {
  let s = o; skip(10 * 4 + 4); keep(s); // colour, emissive, ei, rough, metal, env, flags
  skip(8); wi32(-1, -1);                // map, emap
  s = o; skip(12 * 4); u8s(); keep(s);  // uv matrices, name
}
let s = o;
const nn = u32();
for (let i = 0; i < nn; i++) { u8s(); skip(4 + 16 * 4 + 9 * 4); }
keep(s);
const nmesh = u32();
for (let i = 0; i < nmesh; i++) { skip(4 * 3 + 16 * 4); f32s(); f32s(); f32s(); f32s(); }
w32(0); // meshes
s = o;
const nl = u32();
for (let i = 0; i < nl; i++) { skip(4); u8s(); skip((3 + 1 + 3 + 3 + 3 + 2) * 4 + 4 + (6 + 1 + 2) * 4); }
f32s(); skip(4 * 4); // stars, star colour + size
const ni = u32();
for (let i = 0; i < ni; i++) { u8s(); skip(12); }
keep(s);
w32(0, 0, 0); // no environment levels
fs.writeFileSync(dst, Buffer.concat(out));
console.log(`${dst}: ${fs.statSync(dst).size} bytes (from ${b.length})`);
