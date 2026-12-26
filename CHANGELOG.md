# Changelog — ApexPro-DM32UV

All notable changes to **ApexPro-DM32UV** (built on [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry)).

---

## V3.23 — 2026-12-25
- **MDC1200 Sidetone & Original Talk Permit Tones:** MDC BOT/Both sidetone (`1800 Hz 80 ms → 20 ms gap → 1200 Hz 80 ms`) now replaces any configured FM start tone; the same chirp plays on EOT completion (while EOT-only channels keep the configured start tone on key-up). Removed the forced APX triple-beep override so DMR/FM start and talk-permit tones follow RadioFoundry's original **Signaling tones** configuration.

## V3.21–V3.22 — 2026-12-25
- **Full MDC1200 TX & RX Interoperability (Verified on Motorola R7):**
  - Exact zero-drift analytical coherent MSK modulator (`0.000°` bit-boundary phase error), Motorola `7×0x55` 56-bit leader (`0x848DBF6658` XOR sync), 40 ms clean lead-in + 60 ms silent carrier tail, and live configurable **MDC TX Level** (`20–90`, default `55`).
  - **Emergency Auto-ACK & Manual ACK:** Receiving an MDC Emergency auto-sends Emergency ACK (`0x20/0x00` echoing sender ID) when Auto-ACK is ON; pressing **OK** on the Home Emergency popup manually sends Emergency ACK; pressing **Back** hides and snoozes all incoming alert banners for 30 seconds.
  - **Motorola-Style MDC Emergency TX:** Displays orange `EMERGENCY` banner (alternating every 2 s with Last Heard / incoming Caller ID without overlap) and retries every 3.5 s until Emergency ACK arrives or cancelled.
  - **Call Alert ACK Recognition & Console Suppression:** Returning Motorola Call Alert ACKs now show `"Call Alert ACK"` instead of a false incoming Call Alert, and all pop-up banners are suppressed while the MDC or QCII Console is open.
- **Lone Worker Timer:** Added `Settings → Talk & Listen → Emergency → Lone worker` (`Off / 5 / 15 / 30 / 60 min`, persisted in RFKV) with 30 s warning prompt + auto-Emergency trigger.
- **Web CPS Synced:** Added Bulk Channel Edit, `TX Pretime`, `Bit Sync`, `PTT Pause`, `Auto Reset`, `TX Level`, `Sidetone`, `Show Frequency`, and `Lone Worker` across the Web CPS UI, RFKV codec, and Settings CSV.

## V3.12–V3.14 — 2026-12-25
- **Home Screen Layout Polish:** Kept channel frequency visible on both DMR TX and RX (with `↑`/`↓` split indicators on non-simplex channels), pushed FM RSSI dBm down to avoid MDC caller overlap, and removed redundant `"Receiving"` text on FM RX.
- **Keep Amp Warm Fix:** Fixed `boards/dm32/radio_dm32.c` `amp()` so `PIN_AMP_EN` stays warm after TX when Keep Amp Warm is enabled.
- **MDC1200 Double-Packet Commands:** Added full Motorola two-block TX/RX support for Call Alert (`0x35/0x89` + `0x83/0x0D`) and SelCall (`0x35/0x80` + `0x80/0x00`), plus `MDC_OP_STUN` (`0x2B`).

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
