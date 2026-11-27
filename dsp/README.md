# ITG Whammy DSP

<!--
  This README is the project's page in Creator Lab. Resona Lab uploads it with every
  release, so write it for players, not developers (developer notes go in DEVELOPING.md).
  Keep it current: when controls or behaviour change, update "How to use it" and "Controls".
  Images: put them in images/ and add a Markdown image link to a relative path such as images/screen.png.
  Comments like this one are not shown on the page.
-->

![ITG Whammy DSP screen](images/screen.png)

A low-latency monophonic pitch-bend DSP module (`UP +1 OCT`, `UP +2 OCT`, `DN -1 OCT`, `DN -2 OCT`) with attack-transient stabilization and octave-guard pitch tracking. Pair it with the **ITG Whammy** app for virtual pedal sweeps (`AUTO`, `TOGGLE`, `MOMENT`), quick presets, and MIDI CC UI, or adjust it directly in the factory chain screen.

## Companion Box App

- **ITG Whammy** `0.5.0` (`org.itg.whammy-box`) — recommended for footswitch/encoder virtual pedal control and `RISE`/`FALL` transition sweeps.

> **Important:** Pitch tracking is monophonic. Play clean single notes for stable bends; polyphonic chords may produce tracking glitches. Make sure only one version of `org.itg.whammy-dsp` is installed on the Box.

## Encoder controls (standalone module UI)

When opened directly as a standalone sound module without **ITG Whammy**:

| Mode | Turn upper | Press upper | Hold upper | Turn lower | Press lower | Hold lower |
| --- | --- | --- | --- | --- | --- | --- |
| **MODULE** | Select knob (`PEDAL`, `MODE`, `MIX`) | Switch page (1 page total) | — | Adjust selected parameter | Activate/toggle control | Reset selected parameter to default |

## Parameters

| Index | Parameter | Range | Default | Description |
| --- | --- | --- | --- | --- |
| `0` | **PEDAL** | `0` – `127` | `0` | Virtual pedal / expression position. Effect bypasses below `2.5` (`0–2`) and engages from `2.5` to `127`. |
| `1` | **MODE** | `0` – `3` | `0` | Pitch range: `0 = UP +1 OCT`, `1 = UP +2 OCT`, `2 = DN -1 OCT`, `3 = DN -2 OCT`. |
| `2` | **MIX** | `0` – `100 %` | `100 %` | Dry/Wet balance (`0%` = dry, `50%` = 50/50 blend, `100%` = 100% pitch-shifted wet). |

## Changes

- 0.5.0: Pre-release with attack-transient stabilization and octave-guard pitch detection.
