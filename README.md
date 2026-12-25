# ApexPro-DM32UV

**ApexPro-DM32UV** (formerly *DM32-APX*) is a Motorola APX 7000XE–inspired firmware fork of **[RadioFoundry](https://github.com/RadioFoundry/RadioFoundry)**, focused **exclusively on the Baofeng DM-32UV**.

> **Target Radio:** **Baofeng DM-32UV only** (hardware Rev A & Rev B auto-detected). Upstream RadioFoundry's other board directories are kept untouched in the tree to simplify future upstream merges, but this fork only develops, tests, and releases firmware for the **DM-32UV**.
>
> **Upstream Credit:** Built on **[RadioFoundry](https://github.com/RadioFoundry/RadioFoundry)** (`98d9b57a`). All base RF drivers, DMR/FM/P25/NXDN/YSF protocol stacks, and build tooling belong to the RadioFoundry Authors.

---

## Key Features (V3.10)

- **APX Portrait UI & Accessibility:**
  - Centered Zone / Channel / Talkgroup layout with scrollable 2-slot bottom hotbar.
  - **4 Themes** (`Dark`, `Light`, `High Contrast`, `Night`) + **Large Text** mode (6 rows/page, thickened scrollbar, full sub-page pickers).
  - **RX/TX Indicators** (`FM Banner`, `Icon Bar`, `Titles`) and **`Settings → Display → Show Frequency`** (`On`/`Off` on any analog or digital channel).
  - **Idiot-Proof Mode** with PIN unlock and granular lock settings.
- **Clean-Room MDC1200 & Quick Call II (Two-Tone) Signaling:**
  - Dedicated **`Settings → MDC1200`** (*General* + *Timing*: TX Pretime, Bit Sync, PTT ID Pause, Auto Reset, Sidetone) and **`Settings → Quick Call II`** (*TX Timing* + *RX Pager*).
  - **Tools → Dispatch:** Live **MDC1200 Console** (Contact Picker, live RX ID/Status card, Call Alert, Radio Check, SelCall, Emergency ACK, Status, Stun/Revive) and **QCII Pager** (keys `1–9` presets + `0` Add Preset).
  - Home screen displays DMR-style **Caller Name + Caller Number** on MDC PTT IDs, green banner on SelCall / Call Alert / QCII Page, and orange banner on Emergency.
- **Audio & Emergency Enhancements:**
  - **RX Profile** (`Default`, `Mid Boost`, `Treble Boost`, `Bass Boost`), **RX Leveling**, **AnyTone-style Max Volume** (`Earpiece`, `Indoor`, `Level 1–8`), and **Keep Amp Warm**.
  - Unified Motorola-style **`Settings → Talk & Listen → Emergency`** (*Normal/Silent*, *Hot Mic / Manual Call / Alarm Only*, *Hot Mic Time 5–30 s*, *Retries*, *RX Alert Tone*).
  - Full persistence across power-off (`settings_t` + `RFKV` kept in sync on every keypad edit).
- **Web CPS & Operator Manual Included:**
  - **Web CPS (`tools/cps/`):** Dark & Light mode, 6-CSV spreadsheet workflow (Channels, Zones, DMR Contacts, MDC1200 Contacts, RX Groups, Settings), live USB serial Read/Write (`dm32_web_cps.py`), plus offline standalone HTML (`dm32_apx_cps_standalone.html`).
  - **Operator Manual (`docs/dm32_apx_manual.html`):** Self-contained, offline-ready, PDF-exportable V3.10 manual with 17 embedded 240×320 simulator screenshots.

---

## Building & Flashing (DM-32UV)

Build the codec-free DM-32UV image using RadioFoundry's toolchain (see upstream [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry) for Docker setup):

```bash
make BOARD=dm32 all stack-check
```

Flash to your DM-32UV over USB serial:

```bash
python3 tools/serial_loader.py --model dm32 build/dm32/rfoundry_dm32.bin
```

---

## Clean-Room Policy & License

- **Strict Clean-Room:** Following [RadioFoundry's clean-room rules](https://github.com/RadioFoundry/RadioFoundry), this repository **never** distributes proprietary AMBE+2 codec binaries (`*_codec.bin`) or stock firmware images.
- **Changelog:** See [CHANGELOG.md](CHANGELOG.md) for the full dated version history.
- **License:** Original upstream RadioFoundry files retain their MIT license; ApexPro-DM32UV additions are licensed under **GNU GPL v3.0 or later** (`GPL-3.0-or-later`, https://www.gnu.org/licenses/gpl-3.0.txt).
