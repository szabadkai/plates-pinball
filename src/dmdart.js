// Dot-matrix pictures made from the user's concept art and the wanderer sprite:
// a crop is downsampled to the display's height and quantised to 4 brightness
// levels with a contrast stretch.

const CROPS = {
  tree: ['concepts/iron_rod.webp', [330, 60, 720, 430]],
  building: ['concepts/iron_rod.webp', [770, 90, 1020, 330]],
  barge: ['concepts/jaredite_crossing.webp', [215, 130, 345, 245]],
  wave: ['concepts/jaredite_crossing.webp', [330, 40, 720, 300]],
  plates: ['concepts/archive_of_cumorah.webp', [210, 285, 520, 445]],
};

function load(src) {
  return new Promise((ok, bad) => { const i = new Image(); i.onload = () => ok(i); i.onerror = bad; i.src = src; });
}

function toPic(img, box, h = 32) {
  const [x0, y0, x1, y1] = box;
  const w = Math.round((h * (x1 - x0)) / (y1 - y0));
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  const g = c.getContext('2d');
  g.imageSmoothingQuality = 'high';
  g.drawImage(img, x0, y0, x1 - x0, y1 - y0, 0, 0, w, h);
  const d = g.getImageData(0, 0, w, h).data;
  const lum = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) lum[i] = (d[i * 4] * 0.3 + d[i * 4 + 1] * 0.59 + d[i * 4 + 2] * 0.11) / 255;
  const sorted = Array.from(lum).sort((a, b) => a - b);
  const lo = sorted[Math.floor(sorted.length * 0.08)], hi = sorted[Math.floor(sorted.length * 0.97)];
  const px = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) {
    const t = Math.min(1, Math.max(0, (lum[i] - lo) / (hi - lo || 1)));
    px[i] = t < 0.2 ? 0 : t < 0.45 ? 0.35 : t < 0.75 ? 0.65 : 1;
  }
  return { w, h, px };
}

// Hand-drawn pictures (sprites/dmd/*.png, greys #595959 / #a6a6a6 / white on
// transparent) replace the concept crops where they exist.
const DRAWN = ['tree', 'building', 'plates'];
function drawnPic(img) {
  const w = img.naturalWidth, h = img.naturalHeight;
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  const g = c.getContext('2d');
  g.drawImage(img, 0, 0);
  const d = g.getImageData(0, 0, w, h).data;
  const px = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) {
    if (d[i * 4 + 3] < 128) continue;
    const l = d[i * 4] / 255;
    px[i] = l > 0.8 ? 1 : l > 0.5 ? 0.65 : 0.35;
  }
  return { w, h, px };
}

// The wanderer as a lit figure: body dim, rim and lantern bright.
function wandererPic(img) {
  const w = img.naturalWidth, h = img.naturalHeight;
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  const g = c.getContext('2d');
  g.drawImage(img, 0, 0);
  const d = g.getImageData(0, 0, w, h).data;
  const px = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) {
    if (d[i * 4 + 3] < 128) continue;
    const l = (d[i * 4] + d[i * 4 + 1] + d[i * 4 + 2]) / 765;
    px[i] = l > 0.7 ? 1 : l > 0.45 ? 0.85 : l > 0.2 ? 0.65 : 0.35;
  }
  return { w, h, px };
}

export async function loadPictures() {
  const pics = {};
  const imgs = {};
  for (const [name, [src, box]] of Object.entries(CROPS)) {
    try {
      imgs[src] ??= await load(src);
      pics[name] = toPic(imgs[src], box);
    } catch { /* missing art: the scene shows text only */ }
  }
  for (const name of DRAWN) {
    try { pics[name] = drawnPic(await load(`sprites/dmd/${name}.png`)); } catch { /* keep the crop */ }
  }
  try { pics.wanderer = wandererPic(await load('sprites/wanderer/wanderer.png')); } catch { /* text only */ }
  if (pics.wanderer) {
    // Three wanderers side by side for multiball.
    const one = pics.wanderer, gap = -7, w = one.w * 3 + gap * 2;
    const px = new Float32Array(w * one.h);
    for (let k = 0; k < 3; k++) for (let y = 0; y < one.h; y++) for (let x = 0; x < one.w; x++) { const v = one.px[y * one.w + x]; if (v) px[y * w + k * (one.w + gap) + x] = v; }
    pics.three = { w, h: one.h, px };
  }
  return pics;
}
