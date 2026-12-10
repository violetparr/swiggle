<p align="center">
  <a href="https://github.com/violetparr/swiggle/releases/download/latest/Swiggle.cia">
    <img src="qr.png" alt="Swiggle install QR code: scan with FBI on your 3DS" width="420">
  </a>
</p>

<h3 align="center">
  <a href="https://github.com/violetparr/swiggle/releases/download/latest/Swiggle.cia">Download .cia</a>
  &nbsp;·&nbsp;
  <a href="https://github.com/violetparr/swiggle/releases/download/latest/Swiggle.3dsx">Download .3dsx</a>
</h3>

---

# Swiggle 🎨🎵

Draw on the 3DS touch screen, press play, and your doodle turns into music.

- Every separate line you draw is its own instrument: lead, bass, pluck, pad (repeating).
- Higher on the screen = higher notes. Every note snaps onto the current chord, so everything fits together.
- Loops count: if the bar crosses a squiggle three times, all three crossings play.
- A bar sweeps across. Lines light up in pastel colours as it passes, then fade back to black behind it.
- A generative soundscape plays underneath: an evolving pad, wandering mallets and slow swells of air. No two loops sound quite the same.
- The top screen shows a glowing mirror of your drawing with floating stars, hearts, drops or sparkles.

## Installing
**With the QR code:** on your 3DS, open **FBI**, choose **Remote Install → Scan QR Code**, and scan the code above. Swiggle appears on your HOME Menu.

**Without the QR code:** download `Swiggle.cia` and install it from FBI. Or copy `Swiggle.3dsx` to `/3ds/` on your SD card and open it from the Homebrew Launcher.

**Sound:** 3DS homebrew audio needs the DSP firmware dump. If you don't hear anything, run the **DSP1** homebrew app once.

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
| SELECT | Soundscape on / off |
| B | Undo last line |
| Y | Clear |
| L / R | Switch vibe |
| START | Quit |

## Building
GitHub Actions builds `Swiggle.3dsx` and `Swiggle.cia` on every push and publishes them on the [latest release](https://github.com/violetparr/swiggle/releases/tag/latest). The QR code always points at the newest build.

Local build: install devkitPro (`3ds-dev`), then run `make`.
