import './chip.mjs';
// Renders assets/music/<name>.mml with the chiptune synth off the main thread.
onmessage = async ({ data: { name } }) => {
  try {
    const res = await fetch(new URL(`../assets/music/${name}.mml`, import.meta.url));
    if (!res.ok) throw new Error(`${res.status} loading ${name}.mml`);
    const { samples, song } = globalThis.Chip.render(await res.text());
    postMessage({ name, samples, rate: globalThis.Chip.SR, tempo: song.tempo }, [samples.buffer]);
  } catch (error) {
    postMessage({ name, error: String(error) });
  }
};
