# Swiggle 🎨🎵

Draw on the 3DS touch screen, press play, and your doodle turns into music.

- Every separate line you draw is its own instrument: lead, bass, pluck, pad (repeating).
- Higher on the screen = higher notes.
- A bar sweeps across. Lines light up in pastel colours as it passes, then fade back to black behind it.
- The top screen shows a glowing mirror of your drawing with floating stars, hearts, drops or sparkles.

## Buttons on the touch screen
- **Swiggle (top-right):** opens the vibe picker
  - ⭐ **Starlight**: sparkly electronic synths
  - ❤️ **Heartstrings**: soft orchestra (strings, cello, harp, flute)
  - 💧 **Raindrop**: plinky plunky water sounds
  - 🌙 **Moonbeam**: sleepy lo-fi with long echoes
- **Play (bottom-right):** start or stop the bar. It loops.

## Hardware buttons
| Button | Action |
|---|---|
| A | Play / stop |
| X | Hide / show the line art (only the glow shows) |
| B | Undo last line |
| Y | Clear |
| L / R | Switch vibe |
| START | Quit |

## Building (no setup needed)
Push this folder to a GitHub repo. GitHub Actions builds it automatically.
Open the **Actions** tab, select the latest run, and download the **Swiggle** artifact. It contains `Swiggle.3dsx`.

Local build: install devkitPro (`3ds-dev`), then run `make`.

## Installing
1. Copy `Swiggle.3dsx` to `/3ds/` on your SD card.
2. Open it from the Homebrew Launcher.

**Sound:** 3DS homebrew audio needs the DSP firmware dump. If you haven't done this, run the **DSP1** homebrew app once. It creates `/3ds/dspfirm.cdc`.
