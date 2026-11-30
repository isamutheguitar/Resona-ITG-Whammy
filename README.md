# Resona-ITG-Whammy

<p align="left">
  <img src="box/images/cover.jpg" alt="ITG Whammy Cover" width="220" />
  <img src="box/images/screen.png" alt="ITG Whammy Box App" width="409" />
</p>

Low-latency monophonic pitch-bend and dive-bomb **DSP Sound Module** and **Resona Box App** for the **LIVTRA Resona Box**.

Features full-rate 2-phase YIN pitch detection with attack-transient stabilization, octave-guard tracking, and dual-bank crossfade PSOLA shifting across `UP +1 OCT`, `UP +2 OCT`, `DN -1 OCT`, and `DN -2 OCT`, paired with virtual pedal sweeps (`AUTO`, `TOGGLE`, `MOMENT`), 8 `TOE / HEEL` quick presets, trapezoid pedal bar meter with large CC readout, and MIDI expression pedal override.

---

## Repository Structure

```text
Resona-ITG-Whammy/
├── dsp/       # Sound Module (org.itg.whammy-dsp v0.5.0)
├── box/       # Companion Box App (org.itg.whammy-box v0.5.2)
└── LICENSE    # GNU General Public License v3.0
```

- **DSP Sound Module (`dsp/`)**: See [`dsp/README.md`](dsp/README.md) for standalone module controls and parameter details (`PEDAL`, `MODE`, `MIX`).
- **Box App (`box/`)**: See [`box/README.md`](box/README.md) for encoder controls, virtual pedal switch modes, `TOE / HEEL` quick presets, and MIDI CC configuration.

---

## Building from Source

Requires **LIVTRA Creator Lab (`resona-lab`)** with SDK Platform API 1 (`RBX1` target):

```powershell
# 1. Build DSP Sound Module (.rpk)
cd dsp
resona-lab build .
resona-lab pack build .

# 2. Build Companion Box App (.rpk)
cd ../box
resona-lab app build .
```

Install `org-itg-whammy-dsp.rpk` onto your Resona Box alongside `org-itg-whammy-box.rpk`.

---

## License

This project is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [`LICENSE`](LICENSE) for the complete license text.
Built against the [Resona SDK](https://github.com/LIVTRA-Audio/resona-sdk) (GPL-3.0).
