// Generate the narrator's lines with ElevenLabs, then give them a retro
// arcade-speech treatment with ffmpeg. Only changed or missing lines are made.
//
//   ELEVENLABS_API_KEY=... node tools/voices.mjs            all lines
//   ELEVENLABS_API_KEY=... node tools/voices.mjs rod start  just these
//
// VOICE_ID picks the ElevenLabs voice (default: the narrator the user chose,
// elevenlabs.io/voices/bFrjFL4nlpeYNwNRhXxq).
// MODEL_ID picks the model (default eleven_multilingual_v2).
// RAW=1 skips the cabinet-speaker filter.
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LINES } from '../src/lines.js';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const out = join(root, 'assets', 'voice');
const key = process.env.ELEVENLABS_API_KEY;
const voice = process.env.VOICE_ID || 'bFrjFL4nlpeYNwNRhXxq';
const model = process.env.MODEL_ID || 'eleven_multilingual_v2';
if (!key) {
  console.error('Set ELEVENLABS_API_KEY.');
  process.exit(1);
}
mkdirSync(out, { recursive: true });
const manifestPath = join(out, 'manifest.json');
const manifest = existsSync(manifestPath) ? JSON.parse(readFileSync(manifestPath, 'utf8')) : {};
const only = process.argv.slice(2);
// A gentle cabinet-speaker colour; the earlier bitcrush made voices sound cheap.
const retro = 'highpass=f=110,lowpass=f=7500,acompressor=threshold=0.2:ratio=2.5:attack=5:release=120';

for (const [id, line] of Object.entries(LINES)) {
  if (!line.say || (only.length && !only.includes(id))) continue;
  const hash = createHash('sha1').update([voice, model, line.say, process.env.RAW ? 'raw' : retro].join('|')).digest('hex').slice(0, 12);
  const file = join(out, `${id}.mp3`);
  if (manifest[id] === hash && existsSync(file)) continue;
  process.stdout.write(`${id}: ${line.say} ... `);
  const res = await fetch(`https://api.elevenlabs.io/v1/text-to-speech/${voice}?output_format=mp3_44100_128`, {
    method: 'POST',
    headers: { 'xi-api-key': key, 'Content-Type': 'application/json', Accept: 'audio/mpeg' },
    body: JSON.stringify({ text: line.say, model_id: model, voice_settings: { stability: 0.55, similarity_boost: 0.75, style: 0.35 } }),
  });
  if (!res.ok) {
    console.log(`failed (${res.status}) ${await res.text()}`);
    continue;
  }
  const raw = join(out, `${id}.raw.mp3`);
  writeFileSync(raw, Buffer.from(await res.arrayBuffer()));
  if (process.env.RAW) execFileSync('cp', [raw, file]);
  else execFileSync('ffmpeg', ['-y', '-loglevel', 'error', '-i', raw, '-af', retro, '-ac', '1', '-b:a', '64k', file]);
  rmSync(raw);
  manifest[id] = hash;
  writeFileSync(manifestPath, JSON.stringify(manifest, null, 2));
  console.log('ok');
}
console.log(`${Object.keys(manifest).length} lines in ${out}`);
