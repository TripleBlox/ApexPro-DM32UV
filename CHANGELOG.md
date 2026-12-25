# Changelog — ApexPro-DM32UV

All notable changes to **ApexPro-DM32UV** (built on [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry)).

---

## V3.10 — 2026-12-24
- **MDC1200 TX Interop:** Switched TX bit-sync preamble to standard Motorola `0xAA` alternating NRZ (`1800 Hz` MSK, 180° phase flip per bit) so Motorola R7 coherent MSK PLLs lock cleanly; verified 6/6 opcodes (`syndrome = 0`, CRC-16 OK).
- **MDC1200 Home RX Display:** Normal MDC PTT IDs now show **Caller Name + Caller Number** in the Home activity area (like DMR, no popup banner); SelCall shows the green RX banner; Call Alert & Emergency keep their dedicated banners.
- **Display → Show Frequency (`On`/`Off`):** New persisted setting to show or hide frequency numbers on any memory channel regardless of mode (FM, DMR, P25, NXDN, YSF, and Dual Watch).
- **Sidetone Polish:** Lowered MDC confirmation sidetone from `1800 Hz` to a cleaner `910 Hz`.

## V3.9 — 2026-12-24
- **MDC1200 Protocol Fix:** Fixed 7×16 interleaver orientation and convolutional FEC polynomial (`0x65`) for real Motorola R7 interoperability.
- **New MDC1200 Settings:** Added **TX Pretime** (`0–1000 ms`), **Bit Sync** (`24–80 bits`), **PTT ID Pause** (`0–1000 ms`), **Auto Reset** (`Manual` / `5–60 s`), **PTT ID Decode**, and **Sidetone**.
- **Split Signaling Menus:** Split `Settings → MDC & QCII` into two dedicated pages with sub-pages: **`Settings → MDC1200`** (*General*, *Timing*) and **`Settings → Quick Call II`** (*TX Timing*, *RX Pager*).

## V3.8 — 2026-12-22
- **Bugfix — Settings Persistence:** Synced keypad edits to `RFKV` (`CODEPLUG_KEY_APX_UI`, `APX_AUDIO`, `APX_IDIOT`) so RX/TX Indicators and all other settings survive power-off without reverting.

## V3.7 — 2026-12-22
- **Bugfix — DMR Emergency Alarm RX:** Fixed Motorola R7 EA-only alarm reception (`handleEmergencyAlarm` accepts target match regardless of `csbk[2]` bit 7; post-dismiss dedup reduced from 30 s to 3 s).
- **RSSI Signal Bar Rework:** Squelch-gated 0–5 bar scale (`-122 / -112 / -102 / -90 / -78 dBm`) eliminates phantom 4/5 bars on idle VHF channels.
- **Audit Fixes:** Suppressed TX/Emergency LEDs and FM toast during Silent Emergency; tuned EA TX to 6 CSBK preambles + 1 `0x27` CSBK (`dmrDataChainTest` & `dmrCallTest` passed).
- **Web CPS:** Added dedicated **MDC1200 Contacts** tab/CSV sheet, **Light Mode** toggle, and fixed full-128-channel bank-0 decode.

## V3.6 — 2026-12-21
- **DMR Emergency Alarm TX:** Added 6 CSBK preambles ahead of `0x27` Emergency Alarm CSBK for Motorola R7 EA activation.
- **Unified Emergency Settings:** Added `Settings → Talk & Listen → Emergency` (*Alarm Mode Normal/Silent*, *TX Type Hot Mic / Manual Call / Alarm Only*, *Hot Mic Time 5–30 s*, *Alarm Retries 1–5*, *RX Alert Tone*).
- **MDC1200 RX Demodulator Upgrade:** Added 2-stage 700 Hz HPF, per-tone peak-tracking de-emphasis compensation, 5 staggered timing phases, and auto-listen while MDC Console is open.

## V3.5 — 2026-12-21
- **Bugfix — FM & DMR RX Reliability:** Fixed FM squelch and restored DMR AF gain calibration; fixed DMR Emergency RX tone and task stack headroom; wired hardware QCII & MDC TX.

## V3.4 — 2026-12-21
- **Real FM Signaling Pipeline:** Wired DM-32UV FM TX/RX hardware pipeline for MDC1200 and Quick Call II.

## V3.3 — 2026-12-20
- **MDC Console & QCII Pager Revamp:** Added Contact Picker for MDC Target ID, live RX ID/Status card, `1–9` QCII presets + `0` Add Preset, repeating Call Alert banner on QCII RX, strict numeric keypad validation, and Web CPS `RFKV` auto-loader.
- **Operator Manual:** Launched self-contained, PDF-exportable `dm32_apx_manual.html` with embedded simulator screenshots.

## V3.2 — 2026-12-20
- **RX/TX Indicators:** Added `Settings → Display → RX/TX indicators` (*FM Banner*, *Icon Bar*, *Titles*).
- **Large Text Overhaul:** 6 rows/page, thickened scrollbar, full sub-page pickers for every setting.
- **Dispatch & Controls:** Initial MDC1200 & QCII Dispatch console, P1/P2 text cursor movement, louder bonk tone, `*` Quick Settings / FPP shortcut.

## V3.1 — 2026-12-19
- **FM Adjacent-Channel Rejection:** Added FD6818 glitch-counter (`0x6A`) splatter gating, 2-poll FM squelch open confirmation, and smoother multipath close.

## V3.0 — 2026-12-19
- **RadioFoundry V3 Rebase:** Rebased all DM32-APX features (APX UI, Idiot-Proof Mode, RX Profile, RX Leveling, Max Volume, Keep Amp Warm, Low Battery Alert) onto upstream RadioFoundry `98d9b57a`.
