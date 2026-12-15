# Face packages (install without updating the firmware)

Translation of [PACOTES.md](PACOTES.md) at commit 6a4e65c. The Portuguese file is the reference: if they disagree, it wins.

A **package** is a small `.json` file (a few KB) that describes a face in layers. It is installed from the clock panel (*Clock → More faces*) and stored in file memory, alongside the photos. You do not need to flash the firmware again.

### Quick ways to create

1. **Visual, in the clock panel:** *Clock → More faces → Create face* builds a face from ready-made layouts without writing JSON.
2. **With AI (MCP):** the [Pomo Desk MCP](../tools/pomo-desk-mcp/README.md) generates the `.json`, validates firmware limits, and returns a screen preview.
3. **Editing `.json` by hand:** start from the example below or a file in [`faces/`](../faces) and test it directly in the panel (*Install from a file*) or in the simulator.

Ready-made examples: [`faces/`](../faces) (`bebas-gigante.json`, `cafe-pixel.json`, `radar-analogico.json`).

```json
{
  "format": 1,
  "id": "meu-relogio",
  "name": "Meu Relógio",
  "author": "seu-nome",
  "desc": "Uma frase sobre o mostrador",
  "bg": "#000000",
  "sprites": { },
  "layers": [
    { "type": "text", "x": 120, "y": 60, "font": "bebas", "size": 96, "align": "center", "color": "accent", "text": "{HH}:{MM}" },
    { "type": "text", "x": 120, "y": 180, "font": "pixel", "size": 2, "align": "center", "color": "muted", "text": "{WD} {DD} {MON}" }
  ]
}
```

| Field | |
|---|---|
| `format` | `1`, or `2` to use motion, text over the background, more than 8 frames, or more than 6 KB of sprites (see [Format 2](#format-2-firmware-1260)) |
| `id` | file name on the clock (lowercase letters, numbers, `-`, and `_`, up to 23). Installing again with the same `id` replaces it |
| `name`, `author`, `desc` | shown in the gallery |
| `bg` | background color |
| `sprites` | pixel art drawings used by `sprite` layers |
| `layers` | layers, drawn in order (the first one is underneath) |

The screen is **240 × 240** pixels; `x` increases to the right and `y` increases downward.

## Design guidelines

These apply to every face, in every format. Limit numbers (layers, sprites, bytes) are only in [Limits](#limits).

| Topic | Guideline |
|---|---|
| Screen | Small 240 × 240 IPS display, viewed on a desk or shelf. Design for 1 to 2 m, not for a phone. |
| Safe area | Keep anything that must be read at least **12 px** from the edges: the bezel and case corners take up the margin. Backgrounds and decorations may reach the edge. |
| Minimum sizes | Time at **40 px high or more** (`bebas`, `outfit`, `righteous`, `geo`, `dseg` ≥ 40; `pixel` size ≥ 5; `dm` size ≥ 6). Secondary text in `pixel` size 2 or more (12 × 16 px). Use `pixel` size 1 only for decoration. |
| Contrast | Text against the background at about 4,5:1 or better. The time must be the first thing you see from 2 m away. |
| Dark first | Start with a dark `bg`: it is easier on the eyes at night and looks better on the IPS display. A light face is fine, but check it at night. |
| Colors (RGB565) | The screen has 5 red bits, 6 green bits, and 5 blue bits. `#rrggbb` is rounded: red and blue move about 8 by 8, and green 4 by 4. A smooth gradient becomes bands, and two near-blacks (`#101010`, `#141414`) may become the same color. Keep a clear step between adjacent colors and check the preview. |
| At night | The clock can tint the screen amber: **red remains and blue loses up to 45 %** (blue and cool whites turn amber, and grays become warmer). Pure blue text loses brightness and may almost disappear; prefer warm accents or the `accent` color. Test with the tint enabled. |
| Low brightness | At night, the backlight is very dim. Medium-dark grays (`dim`, `card`) disappear; keep the time much lighter than the background. |
| LCD green | Old LCD green is a style used by the built-in retro faces and applied only to them. Do not rely on it in a package; if you want that look, choose the colors in the `.json` itself. |
| Calm animation | No more than **10 fps** (the clock draws 10 times per second). Keep motion small and slow. **Never blink or strobe.** Layers with `{SS}` or a second hand are redrawn every second: keep them small. |
| Focus timer | The Pomodoro timer is the heart of the project. Do not draw over it; leave the center clear during focus or hide full layers with `"when"`. |
| Miniapps | Every miniapp shows the time, even if it is small (the clock rotates it with the other faces). |
| Own identity | Make it your own. Pixel art is very welcome. |
| Rights | Do not use logos, brands, or characters you do not own (games, movies, brands, anime…). Drawing from scratch and being "inspired by" is allowed; copying is not. |
| Remix | Name the original creator in `author`/`desc` and in the post. |

For miniapps (screens with outside data, `{x.campo}`), also see the [miniapp design guidelines](DESIGN-MINIAPPS.md): block color, one focal point, "no data," failure, and the time always visible.

### Full-screen scene

For faces that are a scene (landscape, room, sea floor…), in [format 2](#format-2-firmware-1260).

| Topic | How |
|---|---|
| Full screen | No color strip at the top or bottom and no cards: the scene fills 240 × 240 and the time sits on top of it. |
| One grid | Draw on an 80 × 80 grid and scale everything 3×, without mixing scales. The exception is what is far away (tiny snow or stars at 2×). |
| Renewing a face | Keep the main character of the old face (same sprite, size and place) and improve what is around it. Only redraw it if the author asks. |
| Depth | At least three planes: background (sky bands, hills), middle (trees, house, main object) and front (ground, snow, details). The back plane is darker and has less contrast. |
| Sky and ground | The sky is banded rectangles (a gradient in 6 to 9 small steps; no band may look like a bar behind text) and the ground one color. The rest becomes sprites up to 32 × 32, transparent over plain sky or ground. |
| Palette | Up to 15 colors per sprite and one color family for the whole scene. Dark colored outlines, not pure black. One light source, with the shadow on the opposite side of every object. |
| Time | `outfit` 52 with `"overlay": true` on the sky or a plain wall, plus a dark copy 2 px down and right, also overlay, as a shadow. The date goes right below in `pixel` 2. No strong detail behind them. |
| Focus count | `pixel` 2, discreet, on a plain patch of ground, in a color of the scene. |

#### Scene animation

Calm does not mean little: the scene should have life in every corner, as long as nothing blinks or rushes. The limit is
the drawing cost, not the number of sprites.

| Topic | How |
|---|---|
| Frames that change together | Every sprite with frames changes at the same instant as the others of the same `fps`. Several at 1 fps add up to a spike every second, and the worst frame is what counts. Mix 1, 2, 3 and 4 fps and use small sprites. |
| Sprite slots | There are only 12. Stars, clouds and still objects leave the sprites and become rectangles or part of the still scene; the slot goes to what moves. Reuse one sprite in several layers. |
| Paths (`motion`) | 2 to 6 points, the last at `t` = `period`. To wait off screen, repeat the off-screen position; to start over, the jump to the first point must happen off screen. |
| Direction | Sprites do not rotate: draw a mirrored one for the way back, head first along the path. |
| Real movement | Give each thing its own rhythm: a fish with a 4-frame tail that speeds up and pauses, weed that sways only at the tip, fire with 6 to 8 frames, a waving arm with 8 frames instead of 2. Frames that only swap two drawings look like a wall clock. |
| Rare events | Comet, rocket, school of fish: a long period (30 to 60 s), waiting off screen almost all the time. |
| Breathing light | Stars, lamps and eyes change in staggered frames; nothing turns on and off all at once, and no pixel switches more than 1.5 times a second. |
| Far from the time | Moving sprites stay well away from the overlay text. Stars behind the time are fixed rectangles. |

### Test

1. **Preview on the PC:** put the `.json` in [`faces/`](../faces) and run `sh sim/build.sh` (see [TECHNICAL.md](TECHNICAL.md#building)). It creates `faces/<id>.png` and prints `pack-<id>  ok`, which confirms that redrawing leaves no artifacts.
2. **Install:** in the panel, open *Clock → More faces → Install from a file* (the `.json` and, if present, the `.png`). If it is rejected, the message says what to fix.
3. **Preview on the clock for 15 s:** the panel shows the face on the clock screen for 15 s, then returns to the previous one.
4. Check **day and night** (with tint and low brightness), **rain and no rain** if you used `when`, and **without Wi-Fi** (the `--` must not break the layout). Let it run for a few minutes: nothing should blink or leave marks.

### Share

1. Open [issue #84](https://github.com/davicorrea0/smalltv-pomodoro/issues/84) and attach the **`.json`** and **always an image** (a photo of the clock or the `.png` preview); give its name, what it shows, and the firmware version you tested.
2. **License and credit:** the credit is yours (`author`). By submitting, you agree that the face may be distributed and shown in the gallery under GPL-3.0 (the project license), with credit in `author`. Drawings and images must be yours or free to use.

### Final checklist

1. The time is the first thing you see and is readable from 2 m away.
2. Important text is 12 px or more from the edges; secondary text uses `pixel` size 2 or more.
3. Dark background, or checked at night if it is light.
4. Looks good with the amber tint and low brightness.
5. No color pair merges in RGB565; no unwanted gradient bands.
6. Calm animation: 10 fps at most, no blinking.
7. Does not cover the focus timer.
8. No logos, brands, or characters you do not own; remixes give credit.
9. Installs without errors, works without Wi-Fi, and fits the [limits](#limits).
10. `.json` plus image posted in [#84](https://github.com/davicorrea0/smalltv-pomodoro/issues/84), with your name and the tested firmware.

## Colors

`"#rrggbb"` or a palette name: `accent` (the color selected in the panel), `text`, `muted`, `dim`, `card`, `card2`, `bg`, `work` (tomato red), `short` (green), `long` (blue), `sun`, `cloud`, `rain`, or `none` (does not draw).

## Text variables

| | | | |
|---|---|---|---|
| `{HH}` hour (2 digits, follows 12/24 h) | `{H}` hour without a leading zero | `{MM}` minutes | `{SS}` seconds |
| `{WD}` weekday (`TER`) | `{DD}` day | `{MON}` month (`OUT`) | `{MO}` month (`10`) |
| `{YYYY}` year | `{AMPM}` | `{TEMP}` temperature | `{TMIN}` `{TMAX}` |
| `{HUM}` humidity | `{WX}` weather description | `{CITY}` city | `{IP}` |
| `{FOCOS}` today's focus sessions | `{META}` daily goal | `{STREAK}` consecutive days meeting the goal | `{BEST}` record of consecutive days |
| `{UNIT}` `C` or `F` (1.19.0+) | `{RAIN}` `chuva 15 min` / `chuva logo`, empty when there is no rain in the next hour (1.19.0+) | | |

`{TEMP}`, `{TMIN}`, and `{TMAX}` already use the unit selected in the panel (°C or °F).

You can write `°` directly in the text (`"{TEMP}°"`).

**Outside values** (format 2, firmware 1.26.2+): `{x.campo}` shows a value sent to the clock by Home Assistant or a script
(`POST /api/apps/data`), for example `"{x.temp}°"`. It shows `--` when the value has never arrived, has expired (each
submission has a deadline), or the field does not exist. The name can have up to 8 characters `a-z`, `0-9`, and `_`, and the value up to 15 bytes.
Large numbers look better in the `pixel` font: `outfit`, `bebas`, and `righteous` only have digits, and `--`, `.`, and `%`
disappear in them. For Home Assistant setup and the full contract, see [HOME-ASSISTANT.md](HOME-ASSISTANT.md).

**Text in 3 languages** (firmware 1.10.0+): instead of a string, `text` accepts an object with one version per language, and the clock shows the version for the language selected in the panel. `en` and `es` are optional (without them, `pt` is used):

```json
{ "type": "text", "x": 16, "y": 140, "text": { "pt": "FOCOS", "en": "FOCUS", "es": "FOCOS" } }
```

## Layers

Every layer accepts `"when"` so it appears only under certain conditions: `day`, `night`, `rain`, `dry`, `weather` (weather available), `noweather`, `goal` (daily goal met), `nogoal`, `streak` (a streak of at least 1 day).

**Conditions with outside values** (format 2, firmware 1.26.2+; see [HOME-ASSISTANT.md](HOME-ASSISTANT.md)):

| `when` | Appears when |
|---|---|
| `"x.porta"` | the value has arrived, is still valid, and is neither `""` nor `"0"` |
| `"x.porta=ABERTA"` | the value is exactly `ABERTA` (`"x.porta="` = it arrived empty) |
| `"!x.porta=ABERTA"`, `"!x.porta"` | the opposite (including when the value has not arrived or has expired) |

This lets an icon, color, or text change with the state: for example, one layer with `"when": "x.lv_est=LAVANDO"` and
another with `"when": "x.lv_est=PRONTA"` in the same place. For "no data," use `"!x.campo"`. Up to **8** different references
per package (the same one used in several layers, with or without `!`, counts once).

| `type` | Fields |
|---|---|
| `rect` | `x`, `y`, `w`, `h`, `r` (corners), `color` (fill), `stroke` (outline) |
| `circle` | `x`, `y` (center), `r`, `color`, `stroke` |
| `line` | `x`, `y`, `x2`, `y2`, `size` (thickness), `color` |
| `text` | `x`, `y`, `text`, `font`, `size`, `align` (`left`/`center`/`right`; `x` is the alignment point), `color`, and depending on the font, `off` or `bg`; optional `glow`, `pulse`, `spread`, `base` (see "Pulsing glow") |
| `sprite` | `x`, `y`, `sprite` (name in `sprites`), `size` (integer scale) |
| `mascot` | the project's tomato: `x`, `y`, `size`, `mood`: `auto` (sleeps at night, uses an umbrella in rain, celebrates the goal, wears a scarf in the cold, wears glasses in the heat), `feliz`, `dormindo`, `focado`, `relax`, `comemorando`, `guarda-chuva`, `cachecol`, `oculos` |
| `plant` | the tomato plant, which grows with the streak (seed, sprout, flower, green tomato, ripe tomato, golden tomato with 7+ days): `x`, `y`, `size` (scale of the 16×16 drawing) (requires firmware 1.8.0+) |
| `weather` | weather icon: `x`, `y` (center), `size` (10 = ~40 px) |
| `bar` | `x`, `y`, `w`, `h`, `r`, `value` (`sec`, `min`, `hour`, `focos`, `hum`, or `x.campo` in format 2: the number at the start of the value, from 0 upward; default `max` 100), `max` (optional), `color`, `track` |
| `hand` | hand: `x`, `y` (center), `value` (`hour`, `min`, `sec`), `len`, `tail`, `size` (thickness), `color` |
| `image` | JPEG in `/faces/` on the clock: `x`, `y`, `w`, `h`, `file` |
| `arc` | progress ring with rounded ends, clockwise from the top: `x`, `y` (center), `r` (outer radius), `size` (thickness), `value` (as in `bar`, including `x.campo`), `max` (optional), `color`, `track` (requires firmware 1.6.6+) |
| `ticks` | analog dial marks: `x`, `y` (center), `r` (outer radius), `len`, `count` (12 = hours, 60 = minutes), `size`, `color` (requires firmware 1.6.6+) |

### Fonts (`text`)

| `font` | `size` | Notes |
|---|---|---|
| `pixel` | scale of the 6×8 font (1, 2, 3…) | any text, already draws with a transparent background (no `overlay` needed). Displays Latin accents (Portuguese, Spanish, French, and German: `á à â ã é è ê í ó ô õ ú ç ñ ä ö ü ß Ä Ö Ü`, among others) and Russian letters (`А-Я, а-я, Ё ё`); other Cyrillic letters, such as Ukrainian ones, are ignored |
| `dm` | side of each digit "pixel" (5×7) | digits, `:`, `-`, `.`; transparent background by default (`off` draws the unlit pixels) |
| `geo` | height in px | digits, `:`, and `-` (since 1.27.0); transparent background by default; `w` changes the stroke thickness |
| `dseg` | height in px | 7-segment LCD (digits, `:`, and `-` since 1.27.0); transparent background by default (`off` shows the unlit segments) |
| `bebas` | height in px | smoothed digits, `:`, and `-` (since 1.27.0); `bg` is the smoothing background color (default: package `bg`) or use `"overlay": true` |
| `outfit` | height in px | clean geometric, widget style (Outfit SemiBold); otherwise like `bebas` (requires firmware 1.6.5+) |
| `righteous` | height in px | rounded geometric, Bauhaus/art deco style (Righteous); otherwise like `bebas` (requires firmware 1.6.5+) |

German in the `pixel` font (simulator, sizes 1 and 2; the bottom row is the same without umlauts):

![ÄÖÜäöüß in the pixel font, sizes 1 and 2](img/idiomas/alemao-tamanhos.png)

Russian in the `pixel` font (simulator, sizes 2 and 1):

![Russian alphabet in the pixel font, sizes 2 and 1](img/idiomas/russo-alfabeto.png)

## Sprites

```json
"sprites": {
  "xicara": {
    "pal": { "o": "#3a2a20", "w": "#f5f5f5", "c": "#6f4e37" },
    "px": [
      ".oooooooo.",
      ".occcccco.",
      ".owwwwwwoo",
      "..oooooo.."
    ]
  }
}
```

Each `px` character is one pixel; `.` is transparent and the others come from `pal` (up to 15 colors, one character each). Up to 32×32 and up to 12 sprites per package.

### Animated sprites

Instead of `px`, use `frames`: a list of frames, each in the same format as `px` and with the same `pal`. `fps` (1 to 10, default 4) is the speed.

```json
"sprites": {
  "pisca": {
    "fps": 2,
    "pal": { "o": "#3a2a20", "y": "#ffd166" },
    "frames": [
      ["..oooo..", ".oyyyyo.", ".oyooyo.", ".oyyyyo.", "..oooo.."],
      ["..oooo..", ".oyyyyo.", ".oyyyyo.", ".oyyyyo.", "..oooo.."]
    ]
  }
}
```

The frame comes from the device clock, so the animation advances on its own and only the sprite area is redrawn. A sprite with `px` stays still. Limits: all frames must have the same size (up to 32×32), no more than **8 frames** per sprite and **6 KB** of sprites in the package (in [format 2](#format-2-firmware-1260): **16 frames** and **8 KB**) (each 32×32 frame uses 512 bytes; a 16×16 frame uses 128). See a complete example in [`faces/tomate-pulando.json`](../faces/tomate-pulando.json); other animated examples: [`fogueira`](../faces/fogueira.json) (6-frame flame), [`inverno`](../faces/inverno.json) (one snow sprite repeated at two scales), [`gato-soneca`](../faces/gato-soneca.json), [`pausa-cafe`](../faces/pausa-cafe.json), [`aquario`](../faces/aquario.json), and [`janela`](../faces/janela.json) (rain).

### Pulsing glow

A `text` layer can have a breathing halo behind the letters, like a Nixie tube (requires firmware 1.22.0+; older versions ignore the field and install the package without the glow):

```json
{ "type": "text", "x": 66, "y": 78, "font": "geo", "size": 58, "w": 8, "color": "#4a2d1b", "text": "{HH}", "align": "center",
  "glow": "#ff8a2a", "base": "#1c1e1a", "spread": 3, "pulse": 2400 }
```

- `glow`: halo color (enables the feature);
- `spread`: reach from 1 to 3 px (default 2);
- `pulse`: period in ms, from 400 to 10000 (without it, the glow stays fixed);
- `base`: color of the surface under the halo (default: package `bg`). The halo is a blend of `base` and `glow`, so use the real color behind the text.

The intensity changes across 8 levels, and only the text area is redrawn at each change. In `geo`, the halo is the thicker stroke itself (cheap); in the other fonts, it costs 8 drawings per pixel of reach, so prefer small text. Example: [`faces/nixie.json`](../faces/nixie.json).

## Format 2 (firmware 1.26.0)

With `"format": 2`, the package can use the features below. Firmware 1.26.0 accepts formats 1 and 2; a format 1 package that uses any of them is rejected with "use \"format\": 2". Earlier versions reject format 2 ("formato desconhecido"), so the gallery marks these faces as "requer v1.26.0".

- sprites with up to **16 frames** and up to **8 KB** of sprites in the package (the calculation is the same: 4 + 30 + frames × (width × height + 1) / 2 per sprite); `fps` remains from 1 to 10 because the clock draws 10 times per second;
- file up to **24 KB**;
- `motion` (moving sprite) and `overlay` (time with a smooth edge over the background and sprites), described next.

### Moving sprite (`motion`)

A `sprite` layer can follow a path. Positions are absolute (the layer's `x`/`y` is not used), and the sprite moves in a straight line from one point to the next:

```json
{ "type": "sprite", "sprite": "nave", "size": 5,
  "motion": { "period": 12000, "keys": [
    { "t": 0, "x": -75, "y": 70 }, { "t": 6000, "x": 120, "y": 60 }, { "t": 12000, "x": -75, "y": 70 } ] } }
```

- `period` from 100 to 60000 ms; from 2 to 6 points in `keys`;
- `t` starts at 0, always increases, and the last point has `t` = `period` (to prevent a jump when looping, repeat the first point's position there);
- `x` and `y` from −480 to 480 (off-screen values are valid, so the sprite can enter and leave);
- no more than **12 layers** with `motion` per package.

Examples: [`cena-espacial`](../faces/cena-espacial.json), [`odisseia-estelar`](../faces/odisseia-estelar.json), and [`globo`](../faces/globo.json) (the Earth spinning in 16 frames, with the moon in `motion`).

### Time over the background (`overlay`)

In text using the `bebas`, `outfit`, or `righteous` font, `"overlay": true` draws the digits without a background, with the edge blended into the colors behind them (background, shapes, and sprites). Without it, each digit has a rectangle in the `bg` color (or `color2`).

The `pixel`, `geo`, `dm`, and `dseg` fonts **already draw with a transparent background by default** (no rectangle behind the text), so they do not need `overlay` and the field is rejected on them.

### Memory and performance

With `overlay`, the clock draws the whole screen in off-screen strips, as it does for changing areas. File size does not say how much memory loading uses: check on the clock (Settings → System, `pack` and largest free block) before publishing. A package with `"type": "world3d"` (a 3D scene that existed only in the first test versions of 1.26.0) is rejected with "tipo desconhecido".

## Animation engine

What the engine (`facepack.cpp`) actually does. Read it before drawing the first frame.

| Rule | What it means for the design |
|---|---|
| One clock | A sprite's frame is `time × fps` modulo the number of frames. Sprites with the same `fps` and frame count move together, and there is no per-layer offset. To break the unison, change the `fps` or the number of frames. |
| A repeated frame still redraws | The engine compares the frame number, not the pixels. Holding a pose with repeated frames redraws anyway (the copy takes no extra RAM, but it counts toward the byte limit). |
| Redraw by rectangle | When a frame changes, the clock repaints the whole sprite rectangle (width × `size`, height × `size`), transparent margin included, with every layer under and over it, in order. Trim margins, avoid a large `size` for a small change, and do not stack many large shapes under moving things. |
| `motion` is straight | Straight lines between keys, in whole pixels. No easing, rotation, mirroring or scaling. Fake easing with more keys (up to 6). Anything that turns back needs a second, mirrored drawing. |
| Paths share the clock | Position comes from time modulo `period`. Two layers with the same `period` stay in sync, which gives go-and-return and flocks. Waiting off screen costs almost nothing. |
| Order | Layers are drawn in list order, back to front. |
| Text | Redrawn only when its content changes. `{SS}` changes every second and a pulsing `glow` redraws the text area. |
| `overlay` | Digit edges blend with what is behind, and the full draw happens in strips. |
| Free art | `mascot`, `plant` and `weather` are built-in drawings: no sprite slot or bytes. |

**Budget.** The measure is pixels written per frame (every 100 ms) divided by one full draw, over 300 frames with one minute
change (`sim/custo_miniapp.cpp`). It is not a time in milliseconds. Koi, the busiest face in use, averages 0.115 with a
worst frame near 0.33: treat that as the ceiling.

### Animation recipes

Three small complete packages: copy the technique, not the drawing.

**Different tempos:** the flag at 4 fps and the star at 1 fps do not keep changing together.

```json
{"format":1,"id":"receita-ritmos","name":"Dois ritmos","bg":"#141a3a","sprites":{
 "bandeira":{"fps":4,"pal":{"m":"#8a4a2c","r":"#e2483d","R":"#a82c3c"},"frames":[
  ["mrrr....","mrrrrrr.","mRRrrrrr","m..RRRRr","m.......","m......."],
  ["mrrrr...","mrrrrrrr","mRrrrrrr","m.RRRR..","m.......","m......."],
  ["mrr.....","mrrrrr..","mRRRrrrr","m...RRrr","m.....RR","m......."]]},
 "estrela":{"fps":1,"pal":{"s":"#8d7bb8","S":"#fff0cf"},"frames":[
  [".s.","sSs",".s."],["...",".S.","..."],["...",".s.","..."]]}},
 "layers":[
  {"type":"sprite","sprite":"estrela","x":30,"y":40,"size":4},
  {"type":"sprite","sprite":"bandeira","x":96,"y":150,"size":6},
  {"type":"text","x":120,"y":70,"font":"bebas","size":64,"align":"center","color":"#fff0cf","text":"{HH}:{MM}"}]}
```

**Go and return with a mirrored drawing:** two layers with the same `period`; each waits off screen while the other crosses.

```json
{"format":2,"id":"receita-vai-volta","name":"Vai e volta","bg":"#0f3550","sprites":{
 "peixeDir":{"fps":4,"pal":{"o":"#f08a3c","y":"#ffd47a","k":"#10182c"},"frames":[
  ["....ooo..","oo.ooooo.",".oooooko.","oo.yyyoo.","....yyy.."],[".o..ooo..",".o.ooooo.",".oooooko.",".o.yyyoo.",".o..yyy.."]]},
 "peixeEsq":{"fps":4,"pal":{"o":"#f08a3c","y":"#ffd47a","k":"#10182c"},"frames":[
  ["..ooo....",".ooooo.oo",".okooooo.",".ooyyy.oo","..yyy...."],["..ooo..o.",".ooooo.o.",".okooooo.",".ooyyy.o.","..yyy..o."]]}},
 "layers":[
  {"type":"sprite","sprite":"peixeDir","size":4,"motion":{"period":24000,"keys":[
   {"t":0,"x":-40,"y":150},{"t":10000,"x":240,"y":140},{"t":24000,"x":240,"y":140}]}},
  {"type":"sprite","sprite":"peixeEsq","size":4,"motion":{"period":24000,"keys":[
   {"t":0,"x":240,"y":180},{"t":12000,"x":240,"y":180},{"t":22000,"x":-40,"y":172},{"t":24000,"x":240,"y":180}]}},
  {"type":"text","x":120,"y":50,"font":"bebas","size":64,"align":"center","color":"#fff0cf","text":"{HH}:{MM}"}]}
```

**Time over the scene, with looping snow:** the paths start and end off screen, so the jump back is never seen; the time has a
dark copy 2 px below as its shadow.

```json
{"format":2,"id":"receita-neve","name":"Hora sobre a cena","bg":"#16204a","sprites":{
 "flocos":{"pal":{"n":"#c4d2ee"},"px":["n.......","........","....n...","........",".n......","......n.","........","...n...."]}},
 "layers":[
  {"type":"rect","x":0,"y":150,"w":240,"h":60,"color":"#2a3a6e"},
  {"type":"rect","x":0,"y":210,"w":240,"h":30,"color":"#c4d2ee"},
  {"type":"sprite","sprite":"flocos","size":3,"motion":{"period":9000,"keys":[{"t":0,"x":4,"y":-24},{"t":9000,"x":8,"y":240}]}},
  {"type":"sprite","sprite":"flocos","size":3,"motion":{"period":13000,"keys":[{"t":0,"x":212,"y":-24},{"t":13000,"x":208,"y":240}]}},
  {"type":"text","x":122,"y":38,"font":"outfit","size":52,"align":"center","color":"#070a1c","overlay":true,"text":"{HH}:{MM}"},
  {"type":"text","x":120,"y":36,"font":"outfit","size":52,"align":"center","color":"#fff0cf","overlay":true,"text":"{HH}:{MM}"}]}
```

## Limits

- file up to **16 KB** (format 2: **24 KB**), up to **48 layers**, each text up to **47 bytes**, and up to **1,5 KB** of text in the package;
- the clock redraws only what changes: layers with `{SS}` or a second hand are redrawn every second—prefer small areas for them.

## Test and publish

1. Put the `.json` in [`faces/`](../faces) and run `sim/build.sh`: the simulator draws the package, checks incremental redrawing (`pack-<id>  ok`), saves the preview as `faces/<id>.png`, and updates `faces/catalog.json`.
2. To enter the online gallery, open a pull request with the `.json`, the preview, and the updated catalog. The `quartinho` and `globo` faces are good starting points: the first changes by itself with day, night, and rain (`when`); the second uses all 16 frames and `motion`.
