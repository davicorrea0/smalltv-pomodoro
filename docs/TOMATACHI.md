# Tomatachi: desk companion face

**Status: prototype, draft for collaboration.** Not in any release yet. The code is here so people can read it, try it
in the simulator and help shape it. Names, states and field formats may still change.

Tomatachi is a native clock face (`THEME_TOMATINHO`, file
[`smalltv-pomodoro/face_tomatinho.cpp`](../smalltv-pomodoro/face_tomatinho.cpp)) that turns the whole screen into a
tomato with a face. It reacts on its own to the time of day, the weather and the Pomodoro, and it can be driven from a
PC, a CI job or Home Assistant through the existing `POST /api/apps/data` endpoint. The name was suggested by
haruzept in [#152](https://github.com/davicorrea0/smalltv-pomodoro/issues/152).

![All 26 states, rendered by the simulator](img/tomatachi-states.png)

## How it is drawn

- **Pure code, no files.** Every shape (calyx, eyes, brows, mouth, accessories) is drawn with the vector helpers of
  `ui_kit.h` (`fillCapsula`, Bézier arcs, thick lines). Nothing is read from LittleFS, so it works with an empty file
  system and costs no download.
- **Per state tables in flash.** Each state is one `MoodSpec` row in `PROGMEM`: background, bar color, cheeks, eye
  shape and size, blink timing, brow angles, calyx pose. Adding a state is mostly adding a row and a case in
  `computeFrame()` for its motion.
- **20 FPS.** While the face is on screen the main loop renders every 50 ms (100 ms for other faces). One animation
  cycle is 40 frames (2 s); sleepy states (`DORMINDO`, `PAUSA`) step at half speed.
- **Strips into the RGB565 offscreen.** A full repaint goes through `uiPaint()`, which draws into the shared offscreen
  buffer in horizontal strips and blits each strip with one SPI transaction, so there is no tearing and no full frame
  buffer in RAM.
- **Dirty boxes.** Between frames of the same state only up to 4 rectangles per state are redrawn
  (`MOOD_DIRTY`, in flash): eyes, mouth, calyx, accessory. The footer (label, clock, progress bar) is redrawn only when
  its text or percentage changes.
- **Smooth transitions.** When the state changes, the last drawn pose is kept (`TomSnap`) and the face morphs to the
  new one over about 400 ms: colors blend, eyes and brows interpolate, the mouth and the accessory cross fade.
- **Footer.** The bottom 26 px show a label on the left (the state name or your `pc_tit`), the clock (or the Pomodoro
  countdown) on the right, and a 3 px progress bar.

## The 26 states

Internally the states are `TM_*` in `face_tomatinho.cpp`. The `pc_st` column is what you send to pick the state from
outside; aliases are accepted too.

| State | `pc_st` (aliases) | What it looks like | When it shows up on its own |
|---|---|---|---|
| VIVO | `OK` (`VIVO`) | Idle, looking around, blinking | Default when nothing else applies |
| FOCO | `FOCO` | Narrowed eyes, firm brows | During a Pomodoro focus phase |
| BRONCA | `DISTR` (`BRONCA`) | Annoyed brows, steam puffs | Only from outside |
| MUSICA | `MUSICA` | Headphones, equalizer, bopping | Only from outside |
| IA | `IA` | Thinking, then golden sparkles on the "aha" | Only from outside |
| FESTA | `FESTA` | Happy arc eyes, confetti | End of a phase, daily goal reached |
| QUENTE | `QUENTE` | Sweat drop, wilted calyx | Weather at or above 31 °C (12 s per minute) |
| DORMINDO | `AFK` (`DORMINDO`) | Dark background, "z" bubbles | Night: the night schedule from the settings, or 22:00 to 06:00 if night mode is off |
| CALL | `CALL` | Headset with a blinking mic | Only from outside |
| PAUSA | `PAUSA` (`CAFE`) | Relaxed, coffee mug | Pomodoro break, or a paused Pomodoro |
| ALERTA | `ALERTA` (`ERRO`, `BUG`) | Wide open eyes, "!" sign | Only from outside |
| CHUVA | `CHUVA` | Rain drops falling on both sides | Rain in the forecast (12 s per minute, 24 s if it is raining now) |
| FRIO | `FRIO` | Scarf, shivering | Snow, or 12 °C and below (12 s per minute) |
| AMOR | `AMOR` (`CARINHO`) | Hearts, rosy cheeks | Only from outside |
| AGUA | `AGUA` (`WATER`, `HIDRATAR`) | Glass of water | Only from outside |
| BUILD | `BUILD` (`DEPLOY`, `COMPILANDO`) | Progress blocks filling up, sparkles | Only from outside |
| OCULOS | `OCULOS` (`COOL`, `SOL`, `PRO`) | Sunglasses | Only from outside |
| SONO | `SONO` (`CANSADO`, `BOCEJO`) | Heavy eyelids, moon and star | Only from outside |
| DUVIDA | `DUVIDA` (`WTF`, `CONFUSO`) | One brow up, "?" | Only from outside |
| SURPRESA | `SURPRESA` (`WOW`, `UAU`) | Big round eyes | Only from outside |
| BUSCA | `BUSCA` (`LUPA`, `SEARCH`) | Magnifying glass | Only from outside |
| ALONGA | `ALONGA` (`POSTURA`, `STRETCH`) | Rising arrows: time to stretch | Only from outside |
| PRONTO_IA | `PRONTO_IA` (`DING`, `RESPOSTA`, `IAPRONT`) | Swinging bell: "answer ready" | Only from outside |
| TROFEU | `TROFEU` (`TROPHY`, `CAMPEAO`) | Trophy | Only from outside |
| PISCADA | `PISCADA` (`WINK`, `BOA`, `JOINHA`) | Wink | 4 s per minute while idle |
| TRISTE | `TRISTE` (`POXA`, `SAD`) | Sad brows, a tear | Only from outside |

So 9 states happen without any outside data (VIVO, FOCO, PAUSA, FESTA, DORMINDO, CHUVA, FRIO, QUENTE, PISCADA) and
all 26 can be set from outside.

### Priority

1. **During a Pomodoro** the timer wins. Focus shows FOCO with the activity name (READING, CODING...), a break shows
   PAUSA, a paused timer shows PAUSA with "PAUSED", the end of a phase shows FESTA. During focus, only these outside
   states break through, because they are worth an interruption: `DISTR`, `ALERTA`, `CALL`, `AGUA`, `BUILD`,
   `ALONGA`, `PRONTO_IA`. During a break, only `AGUA` and `ALONGA`.
2. **Idle, with `pc_st` set**: the outside state wins.
3. **Idle, no outside data**: daily goal reached (FESTA), then night (DORMINDO), then weather (CHUVA, FRIO, QUENTE
   for a few seconds each minute), then the wink, then VIVO.

## Driving it from outside: `/api/apps/data`

Tomatachi reads three fields from the same store that clock face packages use. The full contract (key, headers,
limits, errors) is in [HOME-ASSISTANT.md](HOME-ASSISTANT.md#contrato); in short: create a key in the panel under
**Settings → Home Assistant**, then `POST` JSON with a `ttl` and up to 8 `values`.

| Field | Type | Meaning |
|---|---|---|
| `pc_st` | text, up to 15 bytes | State name from the table above (uppercase). Unknown names are ignored, as if the field were absent |
| `pc_tit` | text, up to 15 bytes | Optional label for the footer (UTF-8; accents fall back to plain letters on the built in font). Without it, the state name in the clock's language is shown |
| `pc_pct` | integer 0..100, or the same as text | Optional progress bar. Without it, the bar shows the daily Pomodoro goal |

`pc_tit` and `pc_pct` are only used while `pc_st` is valid. Other `pc_*` fields (such as `pc_sub`) are ignored for now. When the `ttl` runs out, the fields disappear and the face
goes back to its own states, so a sender that crashes never leaves a stale state on the desk. Keep `ttl` short (60 to
300 s) and resend while the state holds.

### curl

```bash
KEY=YOUR_KEY
curl -i -H "X-SmallTV: 1" -H "Authorization: Bearer $KEY" -H "Content-Type: application/json" \
  -d '{"ttl":120,"values":{"pc_st":"BUILD","pc_tit":"CI #482","pc_pct":40}}' \
  http://smalltv.local/api/apps/data
```

An AI agent waiting for you (haruzept's "?" bubble idea), until you answer:

```bash
curl -s -H "X-SmallTV: 1" -H "Authorization: Bearer $KEY" -H "Content-Type: application/json" \
  -d '{"ttl":600,"values":{"pc_st":"DUVIDA","pc_tit":"AGENT WAITING"}}' \
  http://smalltv.local/api/apps/data
```

Clear it early by sending an unknown state with a short ttl, for example `{"ttl":10,"values":{"pc_st":"-"}}`.

### Home Assistant

With the `rest_command.smalltv_dados` from [HOME-ASSISTANT.md](HOME-ASSISTANT.md):

```yaml
automation:
  - alias: "Tomatachi: someone at the door"
    trigger:
      - platform: state
        entity_id: binary_sensor.doorbell
        to: "on"
    action:
      - service: rest_command.smalltv_dados
        data:
          payload: '{"ttl":60,"values":{"pc_st":"SURPRESA","pc_tit":"DOORBELL"}}'

  - alias: "Tomatachi: homelab CPU hot"
    trigger:
      - platform: numeric_state
        entity_id: sensor.server_cpu_temperature
        above: 80
    action:
      - service: rest_command.smalltv_dados
        data:
          payload: >-
            {"ttl":300,"values":{"pc_st":"QUENTE","pc_tit":"SERVER {{ states('sensor.server_cpu_temperature') | int }}C",
             "pc_pct":{{ states('sensor.server_cpu_temperature') | int }}}}
```

### CI (GitHub Actions)

The clock is on your home network, so the job has to run on a self hosted runner (or anything else inside the LAN):

```yaml
- name: Tomatachi
  if: always()
  run: |
    st=$([ "${{ job.status }}" = success ] && echo TROFEU || echo ALERTA)
    curl -s -H "X-SmallTV: 1" -H "Authorization: Bearer ${{ secrets.SMALLTV_KEY }}" \
      -H "Content-Type: application/json" \
      -d "{\"ttl\":300,\"values\":{\"pc_st\":\"$st\",\"pc_tit\":\"CI ${{ github.run_number }}\"}}" \
      http://smalltv.local/api/apps/data
```

The store holds 18 fields in total for every sender, and Tomatachi uses 3 of them.

## RAM and flash budget

Measured with `compilar.sh` (layout 4M2M) against `main` at the time of this PR:

| | main | with Tomatachi | Difference |
|---|---|---|---|
| Static RAM (data + rodata + bss) | 36,468 B | 36,920 B | +452 B |
| Firmware image | 622,784 B | 658,672 B | +35,888 B (+24,632 B gzipped) |

The firmware limit for static RAM is 39,936 B, so about 3 KB of headroom is left. The image still fits the 4M2M layout (about 376 KB free) but not the old 1 MB OTA window, like every recent build. Where the RAM goes:

- `static` state inside `themeTomatinho()`: two pose snapshots (`TomSnap`, about 170 B each), last label and clock, and a
  few counters. About 400 B in `.bss`.
- `TomFrame` (about 230 B) and one copy during a transition live on the stack only while the face draws.
- Colors, state tables, dirty boxes and strings are `const` in `PROGMEM`.

## What is ready and what is a prototype

Ready to try:

- The 26 states, their motion, transitions and footer, in the simulator and on the device.
- The three `/api/apps/data` fields and the priority rules above.
- Sim tests (`sim/sim.cpp`, `testTomatinho`): every state renders the same incrementally as from scratch (no
  flicker, no leftover pixels), the 2 s loop does not stutter, transitions produce real in between frames, and the
  night mode switch works.

Still a prototype:

- **Names.** State keys are Portuguese (`FOCO`, `BRONCA`, `AGUA`...) with a few English aliases. We may switch to
  English keys and keep the Portuguese ones as aliases.
- **Visual polish.** Some accessories are first passes. Feedback on the face itself is very welcome.
- **No PC companion app in this PR.** Anything that can send HTTP works (curl, Home Assistant, a script).
- **Pomodoro screen takeover.** With Tomatachi selected, the Pomodoro screen is the tomato instead of the usual ring.
  Not sure yet if this should be an option.
- **Footer font.** The built in font has no accents; `ä ö ü` fall back.
- Not tested on hardware for long runs yet (heap, heat at 20 FPS).

## Where to contribute

Good first steps:

1. **Run it in the simulator.** `bash sim/build.sh` writes `sim/out/tomatinho_*.png`, one per state. Set
   `TOMATINHO_DUMP_ANIM=1` to dump every frame.
2. **Tweak a state.** Change its `MoodSpec` row (colors, eyes, brows, calyx) and its case in `computeFrame()`.
3. **Add a state.** Add a `TM_*` value, a `MoodSpec` row, a `MOOD_DIRTY` row, a label in `moodDefLabel()`, a
   `PC_*` value in `ui.h`, its key in `parsePcState()` (`main.cpp`) and a case in `mapPcMood()`. Add it to the
   `CASOS` list in `testTomatinho()` so the sim checks it.
4. **Add a trigger.** Automatic triggers live in `resolveMoodAndFooter()`. Outside triggers need no firmware change:
   an automation or a script that posts `pc_st`.

Ideas from #152 that are open for anyone:

- **"?" bubble while an AI agent waits for you.** `DUVIDA` and `PRONTO_IA` exist; a dedicated bubble accessory and a
  tiny script for agent hooks would make it complete.
- **CI and homelab status.** `BUILD`, `TROFEU`, `ALERTA` and `QUENTE` cover it today; ready to use examples for common
  CI systems and Home Assistant would help a lot.
- **Small clock in a corner.** The footer has the time; a bigger corner clock while idle is open.
- **More languages for the labels.** Labels are in `moodDefLabel()` (pt, en, es); German is welcome.

Open an issue or comment on the PR before big changes, so we do not work on the same thing twice.
