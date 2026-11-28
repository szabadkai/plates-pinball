<div align="center">

# THE THREE WANDERERS

**A gold-on-black pixel pinball table, played in the browser.**

Three wanderers walk the earth. They shall not taste of death.

### [▶ Play it now](https://szabadkai.github.io/plates-pinball/)

<img src="docs/gameplay.gif" width="360" alt="Gameplay: a ball launches, then Translated Multiball starts">

</div>

---

A real 3D table drawn as crisp pixel art. It runs as one portrait screen on a phone: tap the left half for the left flipper and the right half for the right one. Above the table sits a dot-matrix display with pixel pictures, narrated callouts and a chiptune soundtrack.

The table's story comes from the Three Nephites and the Book of Mormon: the iron rod, the Jaredite barges, the tree of life, the great and spacious building.

<table>
  <tr>
    <td align="center"><img src="docs/attract.png" width="260"><br><sub>Attract mode</sub></td>
    <td align="center"><img src="docs/multiball.png" width="260"><br><sub>Translated Multiball</sub></td>
    <td align="center"><img src="docs/flippers.png" width="260"><br><sub>Down at the flippers</sub></td>
  </tr>
</table>

## On the table

| | |
|---|---|
| **Iron Rod ramp** | An aqueduct ramp across the left side. *Hold to the rod.* |
| **Great building** | A trestle ramp up the right, past the mocking crowd. *What folly!* |
| **Crystal bumpers** | Three glowing stones at the centre of the playfield. |
| **Jaredite barges** | Eight barges line the side rails. Clear a drop-target bank to build one and light its stone; light all 8 for **The Crossing**. |
| **Tree of life scoop** | Taste the fruit, and start a journey once the tree is lit. |
| **The wanderers** | Three Nephites wander between stations. Find all three for **Translated Multiball**. |
| **Kickback** | The left outlane gives you one rescue, relit by the left barge bank. |
| **Extra ball** | Your first Crossing of the game earns another ball. |

**Journeys** (timed modes from the tree): *Iron Rod*, *Liahona* (follow the pointer) and *Jaredite Storm* (hit everything). Walk all three and the tree opens **Land Bountiful**, the wizard mode: three balls, every shot lit, each one worth more than the last. There's also a skill shot, combos, jackpots and a super jackpot.

The display's corner cycles through what's left to do: stones, wanderers found and journeys walked. The top five scores are saved on your device with initials, which you enter with the flippers (left steps the letter, right accepts it). Leave the tab and the game pauses.

## Controls

| | Touch | Keyboard |
|---|---|---|
| Start / launch | tap · hold right half in the lane | `Space` / `Enter` / `↓` |
| Left flipper | left half of the screen | `Shift` / `Z` / `←` |
| Right flipper | right half of the screen | `Shift` / `/` / `→` |
| Nudge | | `X` / `.` |
| Palette | `P` button | `P` |

## Palettes

The post pass flattens every frame to a six-tone ramp. Press **P** to cycle through them. The colour palette (the default) keeps the six tones but gives each material its own ramp ([`src/colors.js`](src/colors.js)).

<table>
  <tr>
    <td align="center"><img src="docs/flippers.png" width="200"><br><sub>Gold</sub></td>
    <td align="center"><img src="docs/palette_bone.png" width="200"><br><sub>Bone</sub></td>
    <td align="center"><img src="docs/palette_dither.png" width="200"><br><sub>Gold dither</sub></td>
  </tr>
</table>

## How it's made

- **No build step.** Plain ES modules and [three.js](https://threejs.org) through an import map.
- **Pixel look.** The scene renders into a buffer about 360 px wide. The post pass in [`src/post.js`](src/post.js) quantises it to a palette ramp and adds depth silhouettes, crease highlights, contact shadows and stepped glow. The textures are drawn texel by texel at about 1 texel per mm.
- **Sprites.** The ball and the wanderers are camera-facing pixel sprites snapped to the screen grid ([`src/sprites.js`](src/sprites.js)).
- **One source for the table.** Physics, rules and rendering all read from [`src/table.js`](src/table.js), measured in millimetres.
- **Sound.** Music is MML rendered by a chiptune synth in a worker ([`src/music-worker.js`](src/music-worker.js)). Voice lines are generated from the script in [`src/lines.js`](src/lines.js).
- **Concept art.** The table is built from four concept paintings in [`concepts/`](concepts): Three Wanderers, Archive of Cumorah, Jaredite Crossing and Iron Rod.

## Run it locally

```bash
npm install
python3 tools/serve.py 8796   # no-cache static server → http://localhost:8796
```

Dev tools:

```bash
node tools/sim.mjs 40 1       # headless bot over the real physics + rules; fails on NaN, stuck or escaped balls
node tools/feel.mjs 20 1      # gameplay feel metrics from bot play
ELEVENLABS_API_KEY=... node tools/voices.mjs   # regenerate the voice lines
```

In the page, **G** toggles the raw greyscale render. Use it when tuning light.

Every push to `main` deploys to GitHub Pages via [`.github/workflows/pages.yml`](.github/workflows/pages.yml).
