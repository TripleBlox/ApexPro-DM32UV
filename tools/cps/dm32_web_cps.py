#!/usr/bin/env python3
"""
DM32-APX Web CPS Server (http://127.0.0.1:8740)
Native RadioFoundry OpenFW Codeplug + DM32-APX Extended RFKV Settings Editor.
"""
import csv
import glob
import io
import json
import os
import subprocess
import sys
import tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(TOOLS_DIR, ".."))
RF_DIR = os.path.join(ROOT_DIR, "RadioFoundry")
CPS_CLIENT = os.path.join(RF_DIR, "tools", "cps_client.py")
HTML_PATH = os.path.join(TOOLS_DIR, "dm32_web_cps.html")

sys.path.insert(0, TOOLS_DIR)
import dm32_cps_codec as codec  # noqa: E402

PORT = int(os.environ.get("DM32_CPS_PORT", "8750"))
STANDALONE_PATH = os.path.join(TOOLS_DIR, "dm32_apx_cps_standalone.html")

STATE = {
    "model": codec.default_model(),
    "base_bytes": None,
    "source": "New Starter Codeplug",
}


def list_serial_ports():
    patterns = [
        "/dev/cu.usbserial*",
        "/dev/cu.usbmodem*",
        "/dev/cu.SLAB_USBtoUART*",
        "/dev/cu.wchusbserial*",
        "/dev/cu.CP210*",
        "/dev/ttyUSB*",
        "/dev/ttyACM*",
    ]
    seen = set()
    found = []
    for pat in patterns:
        for p in sorted(glob.glob(pat)):
            if p not in seen:
                seen.add(p)
                found.append(p)
    return found


def run_cps_client(args, timeout=180):
    if not os.path.exists(CPS_CLIENT):
        return False, f"cps_client.py not found at {CPS_CLIENT}"
    cmd = [sys.executable, CPS_CLIENT] + args
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, cwd=RF_DIR)
        out = (proc.stdout or "") + ("\n" + proc.stderr if proc.stderr else "")
        return proc.returncode == 0, out.strip()
    except subprocess.TimeoutExpired:
        return False, "Timed out waiting for radio."
    except Exception as exc:
        return False, str(exc)


def channels_to_csv(channels):
    buf = io.StringIO()
    cols = [
        "number", "name", "mode", "rx_mhz", "tx_mhz", "bw", "power",
        "rx_tone", "tx_tone", "tot_s", "color_code", "timeslot",
        "contact", "listen_list", "dmr_id", "rx_only", "dmo",
        "scan_skip", "vox", "no_beep", "no_eco", "tone_burst",
        "alias_ts1", "alias_ts2",
    ]
    w = csv.DictWriter(buf, fieldnames=cols)
    w.writeheader()
    for ch in channels:
        w.writerow({k: ch.get(k, "") for k in cols})
    return buf.getvalue()


def csv_to_channels(text):
    r = csv.DictReader(io.StringIO(text))
    out = []
    def as_bool(v):
        return str(v).strip().lower() in ("1", "true", "yes", "on")
    for idx, row in enumerate(r, start=1):
        try:
            num = int(row.get("number") or idx)
            rx = float(row.get("rx_mhz") or 446.0)
            tx = float(row.get("tx_mhz") or rx)
        except ValueError:
            continue
        out.append({
            "number": max(1, min(1024, num)),
            "name": (row.get("name") or f"CH {num}")[:16],
            "mode": "DMR" if str(row.get("mode", "FM")).strip().upper() == "DMR" else "FM",
            "rx_mhz": round(rx, 5),
            "tx_mhz": round(tx, 5),
            "bw": "25k" if str(row.get("bw", "12.5k")).strip() == "25k" else "12.5k",
            "power": max(0, min(9, int(row.get("power") or 0))),
            "rx_tone": (row.get("rx_tone") or "None").strip(),
            "tx_tone": (row.get("tx_tone") or "None").strip(),
            "tot_s": max(0, int(row.get("tot_s") or 60)),
            "color_code": max(0, min(15, int(row.get("color_code") or 1))),
            "timeslot": 2 if int(row.get("timeslot") or 1) == 2 else 1,
            "contact": max(0, min(1024, int(row.get("contact") or 0))),
            "listen_list": max(0, min(76, int(row.get("listen_list") or 0))),
            "dmr_id": max(0, int(row.get("dmr_id") or 0)),
            "rx_only": as_bool(row.get("rx_only", "")),
            "dmo": as_bool(row.get("dmo", "")),
            "scan_skip": as_bool(row.get("scan_skip", "")),
            "vox": as_bool(row.get("vox", "")),
            "no_beep": as_bool(row.get("no_beep", "")),
            "no_eco": as_bool(row.get("no_eco", "")),
            "tone_burst": as_bool(row.get("tone_burst", "")),
            "alias_ts1": as_bool(row.get("alias_ts1", "")),
            "alias_ts2": as_bool(row.get("alias_ts2", "")),
        })
    return out


def _parse_int_list(s):
    out = []
    for tok in str(s or "").replace(";", ",").replace(" ", ",").split(","):
        tok = tok.strip()
        if tok.isdigit():
            out.append(int(tok))
    return out


def zones_to_csv(zones):
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["zone_number", "name", "channels"])
    for i, z in enumerate(zones, start=1):
        w.writerow([i, z.get("name", ""), ", ".join(str(c) for c in z.get("channels", []))])
    return buf.getvalue()


def csv_to_zones(text):
    r = csv.DictReader(io.StringIO(text))
    out = []
    for i, row in enumerate(r, start=1):
        name = (row.get("name") or "").strip()[:16]
        if not name:
            continue
        chs = [c for c in _parse_int_list(row.get("channels", "")) if 1 <= c <= 1024][:80]
        out.append({"name": name, "channels": chs})
        if len(out) >= 68:
            break
    return out


def contacts_to_csv(contacts):
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["index", "name", "id", "type", "timeslot"])
    ts_lbl = {0: "Channel", 1: "TS1", 2: "TS2"}
    for c in contacts:
        w.writerow([c.get("index", 1), c.get("name", ""), c.get("id", 1), c.get("type", "Group"), ts_lbl.get(int(c.get("timeslot", 0)), "Channel")])
    return buf.getvalue()


def csv_to_contacts(text):
    r = csv.DictReader(io.StringIO(text))
    out = []
    for i, row in enumerate(r, start=1):
        name = (row.get("name") or "").strip()[:16]
        if not name:
            continue
        try:
            idx = max(1, min(960, int(row.get("index") or i)))
            cid = max(1, min(16777215, int(row.get("id") or 1)))
        except ValueError:
            continue
        t_raw = str(row.get("type", "Group")).strip().lower()
        ctype = "Private" if t_raw.startswith("p") else ("All Call" if t_raw.startswith("a") else "Group")
        ts_raw = str(row.get("timeslot", "0")).strip().upper()
        ts = 1 if ts_raw in ("1", "TS1", "TS 1") else (2 if ts_raw in ("2", "TS2", "TS 2") else 0)
        out.append({"index": idx, "name": name, "id": cid, "type": ctype, "timeslot": ts})
    return out


def mdc_contacts_to_csv(mdc_contacts):
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["name", "id"])
    for c in mdc_contacts:
        digits = "".join(ch for ch in str(c.get("id", "1001")) if ch.isdigit())[:4]
        cid = max(1, min(9999, int(digits or "1001")))
        w.writerow([c.get("name", ""), f"{cid:04d}"])
    return buf.getvalue()


def csv_to_mdc_contacts(text):
    r = csv.DictReader(io.StringIO(text))
    out = []
    for row in r:
        name = (row.get("name") or row.get("Name") or "").strip()[:16]
        raw_id = str(row.get("id") or row.get("ID") or row.get("mdc_id") or "").strip()
        digits = "".join(ch for ch in raw_id if ch.isdigit())[:4]
        if not name or not digits:
            continue
        cid = max(1, min(9999, int(digits)))
        out.append({"name": name, "id": f"{cid:04d}"})
        if len(out) >= 64:
            break
    return out


def lists_to_csv(lists):
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["index", "name", "contacts"])
    for l in lists:
        w.writerow([l.get("index", 1), l.get("name", ""), ", ".join(str(c) for c in l.get("contacts", []))])
    return buf.getvalue()


def csv_to_lists(text):
    r = csv.DictReader(io.StringIO(text))
    out = []
    for i, row in enumerate(r, start=1):
        name = (row.get("name") or "").strip()[:16]
        if not name:
            continue
        try:
            idx = max(1, min(76, int(row.get("index") or i)))
        except ValueError:
            idx = i
        cts = [c for c in _parse_int_list(row.get("contacts", "")) if 1 <= c <= 1024][:32]
        out.append({"index": idx, "name": name, "contacts": cts})
        if len(out) >= 76:
            break
    return out


# ---------- All-Other-Settings Key/Value Spreadsheet (Column 1 = Setting, Column 2 = Value, Column 3 = Notes) ----------

_THEMES   = ["Dark", "Light", "High Contrast", "Night"]
_PROFILES = ["Default", "Mid Boost", "Treble Boost", "Bass Boost"]
_MAXVOLS  = ["Level 8", "Level 7", "Level 6", "Level 5", "Level 4", "Level 3", "Level 2", "Level 1", "Indoor", "Earpiece"]
_FMSIG    = ["Off", "MDC1200", "QCII", "Both"]
_PTTID    = ["Off", "Pre (BOT)", "Post (EOT)", "Both"]
_MDCEMG   = ["Off", "Audible", "Silent"]
_QCIIFMT  = ["1+3s (Moto)", "0.4+0.8s (Fast)", "Long Tone"]
_QCIIPFMT = ["1/2", "Long 1", "Long 2"]
_QCIIRX   = ["Off", "Alert Only", "Pager Mute"]
_QCIIRST  = ["Manual", "15s", "30s"]


def _bool_str(v):
    return "On" if v else "Off"


def _parse_bool(v, default=False):
    s = str(v).strip().lower()
    if s in ("on", "true", "1", "yes", "y", "enabled"):
        return True
    if s in ("off", "false", "0", "no", "n", "disabled"):
        return False
    return default


def _parse_enum(v, choices, default=0):
    s = str(v).strip().lower()
    if s.isdigit():
        idx = int(s)
        return idx if 0 <= idx < len(choices) else default
    for i, c in enumerate(choices):
        if s == c.lower() or s == c.lower().split("(")[0].strip():
            return i
    for i, c in enumerate(choices):
        if s and s in c.lower():
            return i
    return default


def settings_to_csv(model):
    g = model.get("general", {})
    u = model.get("apx_ui", {})
    a = model.get("apx_audio", {})
    ip = model.get("apx_idiot", {})
    m = model.get("apx_mdc", {})
    q = model.get("apx_qcii", {})
    presets = model.get("apx_qcii_presets", codec.DEFAULT_QCII_PRESETS)

    rows = [
        # General & Boot
        ("Callsign", g.get("callsign", ""), "General | max 8 ASCII chars"),
        ("Own DMR ID", g.get("dmr_id", 0), "General | 1-16776415"),
        ("Boot Line 1", g.get("boot_line1", ""), "General | max 16 chars"),
        ("Boot Line 2", g.get("boot_line2", ""), "General | max 16 chars"),
        ("ARS Server ID", g.get("ars_server", 0), "General | DMR ID (0 = Off)"),
        ("IP Gateway ID", g.get("ip_gateway", 0), "General | DMR ID (0 = Off)"),
        ("Call End Tone", _bool_str(g.get("call_end_tone", True)), "General | On / Off"),
        ("TOT Warning Tone", _bool_str(g.get("tot_warn_tone", True)), "General | On / Off"),
        ("Battery Alert Tone", _bool_str(g.get("battery_tone", True)), "General | On / Off"),
        ("TX Deny Bonk Tone", _bool_str(g.get("tx_deny_tone", True)), "General | On / Off"),
        # Display, Clock & RX/TX Indicators
        ("Color Theme", _THEMES[int(u.get("theme", 0)) & 3], "Display | Dark, Light, High Contrast, Night"),
        ("Backlight Brightness", u.get("brightness", 80), "Display | 10-100 (step 10)"),
        ("Low Battery Alert %", u.get("low_batt_pct", 20), "Display | 0 (Off), 10-90 (step 10)"),
        ("Battery Icon Mode", "Icon" if u.get("batt_icon_only") else "Percent", "Display | Percent / Icon"),
        ("Menu Large Text", _bool_str(u.get("menu_large", False)), "Display | On (6 rows) / Off (Quick access)"),
        ("Home Large Text", _bool_str(u.get("home_large_text", False)), "Display | On / Off"),
        ("RX/TX FM Banner", _bool_str(u.get("ind_fm_banner", True)), "RX/TX Indicators | On / Off"),
        ("RX/TX Icon Bar", _bool_str(u.get("ind_icon_bar", False)), "RX/TX Indicators | On / Off"),
        ("RX/TX Titles", _bool_str(u.get("ind_titles", False)), "RX/TX Indicators | On / Off"),
        ("Clock GPS Sync", _bool_str(u.get("dt_gps_fix", True)), "Clock | On / Off"),
        ("Clock Format", "12-hour" if u.get("dt_12h", True) else "24-hour", "Clock | 12-hour / 24-hour"),
        ("UTC Offset", u.get("dt_tz_offset", -8), "Clock | -12 to +14 (e.g. -8 PST, -7 PDT)"),
        # Audio & Talk/Listen
        ("RX Profile", _PROFILES[int(a.get("rx_profile", 0)) & 3], "Audio | Default, Mid Boost, Treble Boost, Bass Boost"),
        ("RX Leveling", _bool_str(a.get("rx_leveling", True)), "Audio | On / Off"),
        ("Max Volume", _MAXVOLS[min(9, int(a.get("max_vol_att", 0)))], "Audio | Earpiece, Indoor, Level 1..Level 8"),
        ("Keep Amp Warm", _bool_str(a.get("keep_amp_warm", False)), "Audio | On / Off (anti-pop for K1 mic)"),
        ("Mic Gain", a.get("mic_gain", 3), "Audio | 0-10 (recommended 2-3)"),
        ("Tone Volume", a.get("tone_volume", 60), "Audio | 0-100 (step 10)"),
        ("Key Tones", _bool_str(a.get("key_tones", True)), "Audio | On / Off"),
        ("Talk Permit Tones", _bool_str(a.get("talk_permit", True)), "Audio | On / Off"),
        # Idiot-Proof Mode
        ("Idiot-Proof PIN", ip.get("pin", ""), "Idiot-Proof | 4 digits (blank = unprogrammed)"),
        ("Idiot-Proof Lock Channel Knob", _bool_str(ip.get("lock_chan", True)), "Idiot-Proof | On / Off"),
        ("Idiot-Proof Unlock Side Keys", _bool_str(ip.get("unlock_side", False)), "Idiot-Proof | On / Off"),
        ("Idiot-Proof Unlock Menu Bar", _bool_str(ip.get("unlock_menubar", False)), "Idiot-Proof | On / Off"),
        ("Idiot-Proof Unlock P1/P2", _bool_str(ip.get("unlock_p1p2", False)), "Idiot-Proof | On / Off"),
        ("Idiot-Proof Lock Emergency", _bool_str(ip.get("lock_emerg", False)), "Idiot-Proof | On / Off"),
        # MDC1200
        ("FM Signaling Mode", _FMSIG[int(m.get("fm_sig_mode", 0)) & 3], "MDC1200 | Off, MDC1200, QCII, Both"),
        ("MDC1200 Own ID", m.get("own_id", "1001"), "MDC1200 | 4-digit number (0001-9999, digits only)"),
        ("MDC1200 PTT ID", _PTTID[int(m.get("ptt_id", 0)) & 3], "MDC1200 | Off, Pre (BOT), Post (EOT), Both"),
        ("MDC1200 RX Decode", _bool_str(m.get("rx_decode", True)), "MDC1200 | On / Off"),
        ("MDC1200 DOS Mute", _bool_str(m.get("dos_mute", True)), "MDC1200 | On / Off"),
        ("MDC1200 Emergency", _MDCEMG[min(2, int(m.get("emg_mode", 0)))], "MDC1200 | Off, Audible, Silent"),
        ("MDC1200 Auto-ACK", _bool_str(m.get("respond", True)), "MDC1200 | On / Off"),
        ("MDC1200 Sidetone", _bool_str(m.get("sidetone", True)), "MDC1200 | On / Off (LACoFD APX BOT chirp)"),
        ("MDC1200 TX Pretime ms", m.get("pretime_ms", 250), "MDC1200 | 0-1000 ms (default 250)"),
        ("MDC1200 Bit Sync bits", m.get("bitsync_bits", 56), "MDC1200 | 24-80 bits (default 56)"),
        ("MDC1200 PTT Pause ms", m.get("ptt_pause_ms", 0), "MDC1200 | 0-1000 ms (default 0)"),
        ("MDC1200 Auto Reset s", m.get("auto_reset_s", 10), "MDC1200 | 0=Manual, 5-60 s (default 10)"),
        ("MDC1200 TX Level", m.get("tx_level", 55), "MDC1200 | 20-90 (default 55)"),
        ("Show Frequency", _bool_str(not u.get("hide_freq", False)), "Display | On / Off"),
        ("Lone Worker min", u.get("lone_worker_min", 0), "Emergency | 0=Off, 5, 15, 30, 60 min"),
        # Quick Call II
        ("QCII Format", _QCIIFMT[min(2, int(q.get("fmt", 0)))], "QCII | 1+3s (Moto), 0.4+0.8s (Fast), Long Tone"),
        ("QCII Tone A ms", q.get("a_ms", 1000), "QCII | milliseconds (default 1000)"),
        ("QCII Gap ms", q.get("gap_ms", 0), "QCII | milliseconds between A & B (default 0)"),
        ("QCII Tone B ms", q.get("b_ms", 3000), "QCII | milliseconds (default 3000)"),
        ("QCII Long Tone ms", q.get("long_ms", 4000), "QCII | milliseconds (default 4000)"),
        ("QCII RX Tone A Hz", q.get("rx_a_hz", 600.9), "QCII | Hz (0.1 Hz precision)"),
        ("QCII RX Tone B Hz", q.get("rx_b_hz", 928.1), "QCII | Hz (0.1 Hz precision)"),
        ("QCII RX Group Tone Hz", q.get("rx_grp_hz", 1006.9), "QCII | Long-Tone Group Hz (0 = Off)"),
        ("QCII RX Mode", _QCIIRX[min(2, int(q.get("rx_mode", 0)))], "QCII | Off, Alert Only, Pager Mute"),
        ("QCII Auto Reset", _QCIIRST[min(2, int(q.get("reset", 0)))], "QCII | Manual, 15s, 30s"),
    ]
    # QCII Presets 1-9 (Key 0 is permanently Add a preset)
    for i, p in enumerate(presets[:9], start=1):
        rows.extend([
            (f"QCII Preset {i} Name", p.get("name", f"Preset {i}"), f"QCII Key {i} | max 11 chars"),
            (f"QCII Preset {i} Format", _QCIIPFMT[min(2, int(p.get("fmt", 0)))], f"QCII Key {i} | 1/2, Long 1, Long 2"),
            (f"QCII Preset {i} Tone 1 Hz", p.get("tone_a_hz", 600.9), f"QCII Key {i} | Hz"),
            (f"QCII Preset {i} Tone 1 ms", p.get("a_ms", 1000), f"QCII Key {i} | ms"),
            (f"QCII Preset {i} Tone 2 Hz", p.get("tone_b_hz", 0.0), f"QCII Key {i} | Hz"),
            (f"QCII Preset {i} Tone 2 ms", p.get("b_ms", 3000), f"QCII Key {i} | ms"),
            (f"QCII Preset {i} Gap ms", p.get("gap_ms", 0), f"QCII Key {i} | ms"),
        ])

    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["Setting", "Value", "Section / Allowed Values"])
    for row in rows:
        w.writerow(row)
    return buf.getvalue()


def apply_settings_csv(model, text):
    r = csv.reader(io.StringIO(text))
    g = model["general"]
    u = model["apx_ui"]
    a = model["apx_audio"]
    ip = model["apx_idiot"]
    m = model["apx_mdc"]
    q = model["apx_qcii"]
    presets = model["apx_qcii_presets"]
    applied = 0

    for row in r:
        if len(row) < 2:
            continue
        k = row[0].strip().lower()
        v = row[1].strip()
        if not k or k in ("setting", "entry", "name", "parameter"):
            continue
        applied += 1
        if k == "callsign": g["callsign"] = v[:8]
        elif k == "own dmr id": g["dmr_id"] = max(0, min(16776415, int(float(v or 0))))
        elif k == "boot line 1": g["boot_line1"] = v[:16]
        elif k == "boot line 2": g["boot_line2"] = v[:16]
        elif k == "ars server id": g["ars_server"] = max(0, int(float(v or 0)))
        elif k == "ip gateway id": g["ip_gateway"] = max(0, int(float(v or 0)))
        elif k == "call end tone": g["call_end_tone"] = _parse_bool(v, True)
        elif k == "tot warning tone": g["tot_warn_tone"] = _parse_bool(v, True)
        elif k == "battery alert tone": g["battery_tone"] = _parse_bool(v, True)
        elif k == "tx deny bonk tone": g["tx_deny_tone"] = _parse_bool(v, True)
        # Display
        elif k == "color theme": u["theme"] = _parse_enum(v, _THEMES, 0)
        elif k == "backlight brightness": u["brightness"] = max(10, min(100, (int(float(v or 80)) // 10) * 10))
        elif k == "low battery alert %": u["low_batt_pct"] = max(0, min(90, (int(float(v or 0)) // 10) * 10))
        elif k == "battery icon mode": u["batt_icon_only"] = v.lower().startswith("i") or _parse_bool(v, False)
        elif k == "menu large text": u["menu_large"] = _parse_bool(v, False)
        elif k == "home large text": u["home_large_text"] = _parse_bool(v, False)
        elif k == "rx/tx fm banner": u["ind_fm_banner"] = _parse_bool(v, True)
        elif k == "rx/tx icon bar": u["ind_icon_bar"] = _parse_bool(v, False)
        elif k == "rx/tx titles": u["ind_titles"] = _parse_bool(v, False)
        elif k == "clock gps sync": u["dt_gps_fix"] = _parse_bool(v, True)
        elif k == "clock format": u["dt_12h"] = "12" in v or _parse_bool(v, True)
        elif k == "utc offset": u["dt_tz_offset"] = max(-12, min(14, int(float(v or 0))))
        # Audio
        elif k == "rx profile": a["rx_profile"] = _parse_enum(v, _PROFILES, 0)
        elif k == "rx leveling": a["rx_leveling"] = _parse_bool(v, True)
        elif k == "max volume": a["max_vol_att"] = _parse_enum(v, _MAXVOLS, 0)
        elif k == "keep amp warm": a["keep_amp_warm"] = _parse_bool(v, False)
        elif k == "mic gain": a["mic_gain"] = max(0, min(10, int(float(v or 3))))
        elif k == "tone volume": a["tone_volume"] = max(0, min(100, (int(float(v or 60)) // 10) * 10))
        elif k == "key tones": a["key_tones"] = _parse_bool(v, True)
        elif k == "talk permit tones": a["talk_permit"] = _parse_bool(v, True)
        # Idiot-Proof
        elif k == "idiot-proof pin": ip["pin"] = "".join(ch for ch in v if ch.isdigit())[:4]
        elif k == "idiot-proof lock channel knob": ip["lock_chan"] = _parse_bool(v, True)
        elif k == "idiot-proof unlock side keys": ip["unlock_side"] = _parse_bool(v, False)
        elif k == "idiot-proof unlock menu bar": ip["unlock_menubar"] = _parse_bool(v, False)
        elif k == "idiot-proof unlock p1/p2": ip["unlock_p1p2"] = _parse_bool(v, False)
        elif k == "idiot-proof lock emergency": ip["lock_emerg"] = _parse_bool(v, False)
        # MDC1200
        elif k == "fm signaling mode": m["fm_sig_mode"] = _parse_enum(v, _FMSIG, 0)
        elif k == "mdc1200 own id":
            d = "".join(ch for ch in v if ch.isdigit())[:4]
            m["own_id"] = f"{max(1, min(9999, int(d or '1001'))):04d}"
        elif k == "mdc1200 ptt id": m["ptt_id"] = _parse_enum(v, _PTTID, 0)
        elif k == "mdc1200 rx decode": m["rx_decode"] = _parse_bool(v, True)
        elif k == "mdc1200 dos mute": m["dos_mute"] = _parse_bool(v, True)
        elif k == "mdc1200 emergency": m["emg_mode"] = _parse_enum(v, _MDCEMG, 0)
        elif k == "mdc1200 auto-ack": m["respond"] = _parse_bool(v, True)
        elif k == "mdc1200 sidetone": m["sidetone"] = _parse_bool(v, True)
        elif k == "mdc1200 tx pretime ms": m["pretime_ms"] = max(0, min(1000, int(float(v or 250))))
        elif k == "mdc1200 bit sync bits": m["bitsync_bits"] = max(24, min(80, int(float(v or 56))))
        elif k == "mdc1200 ptt pause ms": m["ptt_pause_ms"] = max(0, min(1000, int(float(v or 0))))
        elif k == "mdc1200 auto reset s": m["auto_reset_s"] = max(0, min(60, int(float(v or 10))))
        elif k == "mdc1200 tx level": m["tx_level"] = max(20, min(90, int(float(v or 55))))
        elif k == "show frequency": u["hide_freq"] = not _parse_bool(v, True)
        elif k == "lone worker min": u["lone_worker_min"] = max(0, min(60, int(float(v or 0))))
        # QCII
        elif k == "qcii format": q["fmt"] = _parse_enum(v, _QCIIFMT, 0)
        elif k == "qcii tone a ms": q["a_ms"] = max(100, min(10000, int(float(v or 1000))))
        elif k == "qcii gap ms": q["gap_ms"] = max(0, min(5000, int(float(v or 0))))
        elif k == "qcii tone b ms": q["b_ms"] = max(100, min(10000, int(float(v or 3000))))
        elif k == "qcii long tone ms": q["long_ms"] = max(500, min(12000, int(float(v or 4000))))
        elif k == "qcii rx tone a hz": q["rx_a_hz"] = round(float(v or 0), 1)
        elif k == "qcii rx tone b hz": q["rx_b_hz"] = round(float(v or 0), 1)
        elif k == "qcii rx group tone hz": q["rx_grp_hz"] = round(float(v or 0), 1)
        elif k == "qcii rx mode": q["rx_mode"] = _parse_enum(v, _QCIIRX, 0)
        elif k == "qcii auto reset": q["reset"] = _parse_enum(v, _QCIIRST, 0)
        elif k.startswith("qcii preset "):
            parts = k.split()
            if len(parts) >= 4 and parts[2].isdigit():
                idx = int(parts[2]) - 1
                if 0 <= idx < 9:
                    while len(presets) <= idx:
                        presets.append({"name": f"Preset {len(presets)+1}", "tone_a_hz": 600.9, "tone_b_hz": 928.1, "a_ms": 1000, "gap_ms": 0, "b_ms": 3000, "long_ms": 4000, "fmt": 0})
                    field = " ".join(parts[3:])
                    p = presets[idx]
                    if field == "name": p["name"] = v[:11]
                    elif field == "format": p["fmt"] = _parse_enum(v, _QCIIPFMT, 0)
                    elif field in ("tone 1 hz", "tone a hz"): p["tone_a_hz"] = round(float(v or 0), 1)
                    elif field in ("tone 2 hz", "tone b hz"): p["tone_b_hz"] = round(float(v or 0), 1)
                    elif field in ("tone 1 ms", "tone a ms"): p["a_ms"] = max(100, min(10000, int(float(v or 1000))))
                    elif field == "gap ms": p["gap_ms"] = max(0, min(5000, int(float(v or 0))))
                    elif field in ("tone 2 ms", "tone b ms"): p["b_ms"] = max(100, min(10000, int(float(v or 3000))))
                    elif field == "long ms": p["long_ms"] = max(500, min(12000, int(float(v or 4000))))
        else:
            applied -= 1
    return applied


class CpsHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _send_json(self, obj, code=200):
        data = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def _read_body(self):
        ln = int(self.headers.get("Content-Length", "0"))
        return self.rfile.read(ln) if ln > 0 else b""

    def do_GET(self):
        path = urlparse(self.path).path
        if path in ("/", "/index.html"):
            with open(HTML_PATH, "rb") as f:
                data = f.read()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        if path == "/api/ports":
            self._send_json({"ports": list_serial_ports()})
            return
        if path == "/api/model":
            self._send_json({"model": STATE["model"], "source": STATE["source"], "has_base": STATE["base_bytes"] is not None})
            return
        if path == "/api/download/standalone":
            src = STANDALONE_PATH if os.path.exists(STANDALONE_PATH) else HTML_PATH
            with open(src, "rb") as f:
                raw = f.read()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_cps.html"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path == "/api/export/bin":
            try:
                raw = codec.encode_image(STATE["model"], STATE["base_bytes"])
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_codeplug.bin"')
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 500)
            return
        if path == "/api/export/json":
            raw = json.dumps(STATE["model"], indent=2).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_codeplug.json"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path in ("/api/export/csv", "/api/export/csv/channels"):
            raw = channels_to_csv(STATE["model"].get("channels", [])).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_channels.csv"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path == "/api/export/csv/zones":
            raw = zones_to_csv(STATE["model"].get("zones", [])).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_zones.csv"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path == "/api/export/csv/contacts":
            raw = contacts_to_csv(STATE["model"].get("contacts", [])).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_contacts.csv"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path == "/api/export/csv/mdc_contacts":
            raw = mdc_contacts_to_csv(STATE["model"].get("mdc_contacts", [])).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_mdc_contacts.csv"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path == "/api/export/csv/rx_groups":
            raw = lists_to_csv(STATE["model"].get("lists", [])).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_rx_groups.csv"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        if path == "/api/export/csv/settings":
            raw = settings_to_csv(STATE["model"]).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv; charset=utf-8")
            self.send_header("Content-Disposition", 'attachment; filename="dm32_apx_settings.csv"')
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return
        self._send_json({"error": "Not found"}, 404)

    def do_POST(self):
        path = urlparse(self.path).path
        body = self._read_body()
        if path == "/api/model":
            try:
                data = json.loads(body.decode("utf-8"))
                # Validate by encoding in-memory
                codec.encode_image(data, STATE["base_bytes"])
                STATE["model"] = data
                self._send_json({"ok": True})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/new":
            STATE["model"] = codec.default_model()
            STATE["base_bytes"] = None
            STATE["source"] = "New Starter Codeplug"
            self._send_json({"ok": True, "model": STATE["model"], "source": STATE["source"]})
            return
        if path == "/api/import/bin":
            try:
                if len(body) < 0x10000:
                    raise ValueError(f"File too small ({len(body)} bytes) for an OpenFW codeplug .bin")
                model = codec.decode_image(body)
                STATE["model"] = model
                STATE["base_bytes"] = body
                STATE["source"] = f"Imported .bin ({len(body):,} bytes)"
                self._send_json({"ok": True, "model": model, "source": STATE["source"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/import/json":
            try:
                data = json.loads(body.decode("utf-8"))
                codec.encode_image(data, STATE["base_bytes"])
                STATE["model"] = data
                STATE["source"] = "Imported JSON Project"
                self._send_json({"ok": True, "model": data, "source": STATE["source"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path in ("/api/import/csv", "/api/import/csv/channels"):
            try:
                chs = csv_to_channels(body.decode("utf-8", errors="replace"))
                if not chs:
                    raise ValueError("No valid channel rows found in CSV")
                STATE["model"]["channels"] = chs
                self._send_json({"ok": True, "count": len(chs), "model": STATE["model"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/import/csv/zones":
            try:
                zns = csv_to_zones(body.decode("utf-8", errors="replace"))
                STATE["model"]["zones"] = zns
                self._send_json({"ok": True, "count": len(zns), "model": STATE["model"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/import/csv/contacts":
            try:
                cts = csv_to_contacts(body.decode("utf-8", errors="replace"))
                STATE["model"]["contacts"] = cts
                self._send_json({"ok": True, "count": len(cts), "model": STATE["model"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/import/csv/mdc_contacts":
            try:
                mcts = csv_to_mdc_contacts(body.decode("utf-8", errors="replace"))
                STATE["model"]["mdc_contacts"] = mcts
                self._send_json({"ok": True, "count": len(mcts), "model": STATE["model"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/import/csv/rx_groups":
            try:
                gls = csv_to_lists(body.decode("utf-8", errors="replace"))
                STATE["model"]["lists"] = gls
                self._send_json({"ok": True, "count": len(gls), "model": STATE["model"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/import/csv/settings":
            try:
                n = apply_settings_csv(STATE["model"], body.decode("utf-8", errors="replace"))
                if n == 0:
                    raise ValueError("No recognized setting rows found in CSV")
                codec.encode_image(STATE["model"], STATE["base_bytes"])
                self._send_json({"ok": True, "count": n, "model": STATE["model"]})
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 400)
            return
        if path == "/api/radio/info":
            req = json.loads(body.decode("utf-8") or "{}")
            port = req.get("port", "").strip()
            if not port:
                self._send_json({"ok": False, "error": "Select a USB serial port first"}, 400)
                return
            ok, out = run_cps_client(["--port", port, "info"], timeout=20)
            self._send_json({"ok": ok, "output": out})
            return
        if path == "/api/radio/read":
            req = json.loads(body.decode("utf-8") or "{}")
            port = req.get("port", "").strip()
            if not port:
                self._send_json({"ok": False, "error": "Select a USB serial port first"}, 400)
                return
            with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as tf:
                tmp_path = tf.name
            try:
                ok, out = run_cps_client(
                    ["--port", port, "--offset", "0x700000", "--board", "dm32", "read", tmp_path],
                    timeout=180,
                )
                if not ok:
                    self._send_json({"ok": False, "error": out or "Radio read failed"}, 500)
                    return
                with open(tmp_path, "rb") as f:
                    raw = f.read()
                model = codec.decode_image(raw)
                STATE["model"] = model
                STATE["base_bytes"] = raw
                STATE["source"] = f"Live Radio ({port})"
                self._send_json({"ok": True, "model": model, "source": STATE["source"], "output": out})
            finally:
                if os.path.exists(tmp_path):
                    os.unlink(tmp_path)
            return
        if path == "/api/radio/write":
            req = json.loads(body.decode("utf-8") or "{}")
            port = req.get("port", "").strip()
            if not port:
                self._send_json({"ok": False, "error": "Select a USB serial port first"}, 400)
                return
            if "model" in req:
                STATE["model"] = req["model"]
            with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as tf:
                tmp_path = tf.name
            try:
                raw = codec.encode_image(STATE["model"], STATE["base_bytes"])
                with open(tmp_path, "wb") as f:
                    f.write(raw)
                ok, out = run_cps_client(
                    ["--port", port, "--offset", "0x700000", "--board", "dm32", "write", tmp_path],
                    timeout=180,
                )
                self._send_json({"ok": ok, "output": out, "error": "" if ok else out})
            finally:
                if os.path.exists(tmp_path):
                    os.unlink(tmp_path)
            return
        self._send_json({"error": "Not found"}, 404)


def main():
    srv = ThreadingHTTPServer(("127.0.0.1", PORT), CpsHandler)
    print(f"DM32-APX Web CPS running at http://127.0.0.1:{PORT}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
