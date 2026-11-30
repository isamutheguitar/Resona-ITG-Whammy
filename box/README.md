# ITG Whammy

<!--
  This README is the project's page in Creator Lab. Resona Lab uploads it with every
  release, so write it for players, not developers (developer notes go in DEVELOPING.md).
  Keep it current: when controls or behaviour change, update "How to use it" and "Controls".
  Images: put them in images/ and add a Markdown image link to a relative path such as images/screen.png.
  Comments like this one are not shown on the page.
-->

![ITG Whammy screen](images/screen.png)

A dedicated monophonic pitch-bend and dive-bomb pedal app for Resona Box (`UP +1 OCT`, `UP +2 OCT`, `DN -1 OCT`, `DN -2 OCT`). Trigger smooth virtual pedal sweeps with the lower encoder or control the bend continuously via an external MIDI expression pedal.

## Included audio algorithm

- **ITG Whammy DSP** `0.5.0` (`org.itg.whammy-dsp`) — **must be installed** on your Resona Box alongside this Box App.

> **Important:** Install **ITG Whammy DSP (`0.5.0`)** before using ITG Whammy. If an older version or duplicate pack is present, the footer displays a warning (`INSTALL ITG WHAMMY DSP`, `UPDATE ITG WHAMMY DSP TO 0.5.0`, or `DUPLICATE DSP! DELETE OLD PACK`). Because pitch tracking is monophonic, single-note playing tracks cleanest; chords may produce tracking artifacts.

## Encoder controls

On Resona Box, **upper** refers to Encoder 1 (`SELECTOR`) and **lower** refers to Encoder 2 (`CUSTOMIZE`) / external footswitch.

| Mode | Turn upper | Press upper | Hold upper | Turn lower | Press lower | Hold lower |
| --- | --- | --- | --- | --- | --- | --- |
| **PLAY** | Move focus (`MODE`, `TOE`, `HEEL`, `MIX`, `SW`, `MIDI CC`) | Enter **EDIT** mode for focused item | Open **ITG WHAMMY SETTINGS** menu | Cycle 8 `TOE / HEEL` quick presets (auto-saved) | Trigger virtual pedal per `SW` mode (`AUTO` / `TOGGLE` / `MOMENT`) | In `MOMENT`, keep pedal up while held and return on release* |
| **EDIT** | Adjust focused value (`MODE`, `TOE`, `HEEL`, `MIX`, `SW`, `MIDI CC`) | Save settings and return to **PLAY** | Open **ITG WHAMMY SETTINGS** menu | Cycle 8 `TOE / HEEL` quick presets (auto-saved) | Trigger virtual pedal per `SW` mode | Same as **PLAY** |
| **MENU** | Select menu row (`SAVE`, `RESET`, `BACK`) | Execute selected menu action | Return to **PLAY** | Cycle 8 `TOE / HEEL` quick presets (auto-saved) | Trigger virtual pedal per `SW` mode | Same as **PLAY** |

*\*`MOMENT` requires hardware key-release (`EV_KEY`) support in the Resona Box firmware. If key-release events are not delivered by the firmware, the footer shows `NO EV_KEY: AUTO FALLBACK` and performs a one-shot `AUTO` sweep instead.*

## Switch modes (`SW`)

| Mode | Behavior |
| --- | --- |
| **AUTO** *(default)* | Pressing lower sweeps the pedal to 100% over `TOE`, holds at peak for 150 ms, then automatically sweeps back to 0% over `HEEL`. |
| **TOGGLE** | Each press alternates between latching ON (sweeping to 100% over `TOE`) and OFF (sweeping back to 0% over `HEEL`). |
| **MOMENT** | Sweeps up while lower is held down and returns to 0% when released. |

## Parameters & quick presets

| Parameter | Values | Default |
| --- | --- | --- |
| **MODE** | `UP +1 OCT` (+12 st), `UP +2 OCT` (+24 st), `DN -1 OCT` (-12 st), `DN -2 OCT` (-24 st) | `UP +1 OCT` |
| **TOE** | `FAST 200` (200 ms), `MID 400` (400 ms), `SLOW 1.0` (1000 ms), `VSLW 1.6` (1600 ms) | `FAST 200` |
| **HEEL** | `INSTANT` (10 ms), `FAST 200` (200 ms), `MID 400` (400 ms), `SLOW 1.0` (1000 ms), `VSLW 1.6` (1600 ms) | `INSTANT` |
| **MIX** | `0%` – `100%` (2% steps) | `100%` |
| **SW** | `TOGGLE`, `MOMENT`, `AUTO` | `AUTO` |
| **MIDI CC** | `CC #0` – `CC #127` (direct continuous pedal override `0..127`; active at `>= 3`) | `CC #68` |

Turning the lower encoder steps through 8 paired `TOE / HEEL` quick presets:
`FAST / INST`, `FAST / FAST`, `MID / INST`, `MID / MID`, `SLOW / INST`, `SLOW / SLOW`, `VSLW / INST`, `VSLW / VSLW`.

## MIDI control

- Sending the configured **MIDI CC** (`CC #68` by default, value `0–127`) immediately overrides the virtual pedal for real-time expression pedal control.
- Values `0–2` keep the CC number and trapezoid pedal meter in dimmed gray (bypassed); at `3` and above (`>= 3`), both turn bright white and engage the pitch shifter.
- Pressing the lower encoder returns control to the virtual pedal.

## Changes

- 0.5.2: Redesigned UI with large trapezoid pedal meter, digital CC value readout (`0–2` dimmed gray / `>= 3` white), centered mode header, and compact 2x3 settings grid (`MODE`, `TOE`, `HEEL`, `MIX`, `SW`, `MIDI CC`).
- 0.5.1: Added custom ITG hardware boot splash logo (`itg_splash.h`).
- 0.5.0: Pre-release with `TOE`/`HEEL` timing options (`200 / 400 / 1000 / 1600 ms`), `MIDI CC` in the lower-right slot, and `TOGGLE` / `MOMENT` / `AUTO` switch modes for `SW`.
