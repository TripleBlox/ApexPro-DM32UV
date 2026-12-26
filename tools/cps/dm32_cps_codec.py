#!/usr/bin/env python3
"""
DM32-APX Codeplug & RFKV Binary Codec
Exact byte-for-byte encoder/decoder for RadioFoundry OpenFW flat codeplug images (0x120000 bytes)
plus DM32-APX extended RFKV keys (0x0F01-0x0F06) in sector 0x0E000-0x0F000.
"""
import copy
import struct
import zlib

IMAGE_SIZE = 0x120000
EE_BASE = 0x000000
FL_BASE = 0x020000

# General settings
GEN_CALLSIGN = EE_BASE + 0x00E0
GEN_DMR_ID   = EE_BASE + 0x00E8
BOOT_TEXT    = EE_BASE + 0x7540

# Channels
CH_MAX       = 1024
CH_PER_BANK  = 128
CH_BANKS     = 8
CH_SIZE      = 56
BANK0_BITMAP = EE_BASE + 0x3780
BANK1_BITMAP = FL_BASE + 0x7B1B0
BANK_STRIDE  = 16 + CH_PER_BANK * CH_SIZE

# Zones
ZONE_MAX     = 68
ZONE_BITMAP  = EE_BASE + 0x8010
ZONE_DATA    = EE_BASE + 0x8030
ZONE_LAYOUT  = EE_BASE + 0x806F
ZONE_REC_80  = 16 + 2 * 80

# Contacts & RX Group Lists
CONTACT_BASE  = FL_BASE + 0x87620
CONTACT_SIZE  = 24
CONTACT_MAX   = 1024
LIST_COUNTS   = FL_BASE + 0x8D620
LIST_BASE     = FL_BASE + 0x8D6A0
LIST_SIZE     = 80
LIST_MAX      = 76

# RFKV Settings Sector
KV_ADDR       = EE_BASE + 0x0E000
KV_SECTOR_SZ  = 4096
KV_MAGIC      = 0x564B4652  # "RFKV"
KV_VERSION    = 1
KV_HDR_LEN    = 16

# Standard RFKV keys
KEY_ARS_SERVER     = 0x0001
KEY_IP_GATEWAY     = 0x0002
KEY_CALL_END_TONE  = 0x0003
KEY_TOT_WARN_TONE  = 0x0004
KEY_BATTERY_TONE   = 0x0005
KEY_TX_DENY_TONE   = 0x0006

# DM32-APX extended RFKV keys
KEY_APX_UI           = 0x0F01
KEY_APX_AUDIO        = 0x0F02
KEY_APX_IDIOT        = 0x0F03
KEY_APX_MDC          = 0x0F04
KEY_APX_QCII         = 0x0F05
KEY_APX_QCII_PRESETS = 0x0F06

DEFAULT_QCII_PRESETS = [
    {"name": "All Staff", "tone_a_hz": 1006.9, "tone_b_hz": 0.0,   "a_ms": 4000, "gap_ms": 0, "b_ms": 3000, "long_ms": 4000, "fmt": 1},
    {"name": "Safety",    "tone_a_hz": 600.9,  "tone_b_hz": 928.1, "a_ms": 1000, "gap_ms": 0, "b_ms": 3000, "long_ms": 4000, "fmt": 0},
]


def default_model():
    return {
        "general": {
            "callsign": "DM32APX",
            "dmr_id": 1234567,
            "boot_line1": "DM32-APX V3.2",
            "boot_line2": "RadioFoundry",
            "ars_server": 0,
            "ip_gateway": 0,
            "call_end_tone": True,
            "tot_warn_tone": True,
            "battery_tone": True,
            "tx_deny_tone": True,
        },
        "apx_ui": {
            "theme": 0,            # 0=Dark, 1=Light, 2=High Contrast, 3=Night
            "brightness": 80,      # 10..100
            "batt_icon_only": False,
            "menu_large": False,
            "home_large_text": False,
            "dt_gps_fix": True,
            "dt_12h": True,
            "dt_tz_offset": -8,
            "low_batt_pct": 20,
            "ind_fm_banner": True,
            "ind_icon_bar": False,
            "ind_titles": False,
        },
        "apx_audio": {
            "rx_profile": 0,       # 0=Default, 1=Mid, 2=Treble, 3=Bass
            "rx_leveling": True,
            "max_vol_att": 0,      # 0=Level 8 .. 7=Level 1, 8=Indoor, 9=Earpiece
            "keep_amp_warm": False,
            "mic_gain": 3,
            "tone_volume": 60,
            "key_tones": True,
            "talk_permit": True,
        },
        "apx_idiot": {
            "pin": "1234",
            "lock_chan": True,
            "unlock_side": False,
            "unlock_menubar": False,
            "unlock_p1p2": False,
            "lock_emerg": False,
        },
        "apx_mdc": {
            "fm_sig_mode": 0,      # 0=Off, 1=MDC1200, 2=QCII, 3=Both
            "own_id": "1001",
            "ptt_id": 0,           # 0=Off, 1=Pre(BOT), 2=Post(EOT), 3=Both
            "rx_decode": True,
            "dos_mute": True,
            "emg_mode": 0,         # 0=Off, 1=Audible, 2=Silent
            "respond": True,
        },
        "apx_qcii": {
            "fmt": 0,              # 0=1+3s Moto, 1=0.4+0.8s Fast, 2=Long
            "a_ms": 1000,
            "gap_ms": 0,
            "b_ms": 3000,
            "long_ms": 4000,
            "rx_a_hz": 600.9,
            "rx_b_hz": 928.1,
            "rx_grp_hz": 1006.9,
            "rx_mode": 0,          # 0=Off, 1=Alert Only, 2=Pager Mute
            "reset": 0,            # 0=Manual, 1=15s, 2=30s
        },
        "apx_qcii_presets": copy.deepcopy(DEFAULT_QCII_PRESETS),
        "channels": [
            {
                "number": 1, "name": "Ops FM 1", "mode": "FM",
                "rx_mhz": 462.5625, "tx_mhz": 462.5625, "bw": "12.5k", "power": 0,
                "rx_tone": "None", "tx_tone": "None", "rx_only": False, "scan_skip": False,
                "vox": False, "tot_s": 60, "color_code": 1, "timeslot": 1,
                "contact": 0, "listen_list": 0, "dmr_id": 0, "dmo": False,
                "no_beep": False, "no_eco": False, "tone_burst": False,
                "alias_ts1": False, "alias_ts2": False,
            },
            {
                "number": 2, "name": "Ops DMR 1", "mode": "DMR",
                "rx_mhz": 446.0750, "tx_mhz": 446.0750, "bw": "12.5k", "power": 0,
                "rx_tone": "None", "tx_tone": "None", "rx_only": False, "scan_skip": False,
                "vox": False, "tot_s": 60, "color_code": 1, "timeslot": 1,
                "contact": 1, "listen_list": 1, "dmr_id": 0, "dmo": True,
                "no_beep": False, "no_eco": False, "tone_burst": False,
                "alias_ts1": True, "alias_ts2": False,
            },
        ],
        "contacts": [
            {"index": 1, "name": "Ops Group", "id": 99, "type": "Group", "timeslot": 0},
            {"index": 2, "name": "Command", "id": 3100001, "type": "Private", "timeslot": 0},
        ],
        "mdc_contacts": [
            {"name": "Dispatch", "id": "1001"},
            {"name": "Unit 2", "id": "1002"},
        ],
        "lists": [
            {"index": 1, "name": "All Ops", "contacts": [1]},
        ],
        "zones": [
            {"name": "Event Ops", "channels": [1, 2]},
        ],
    }


# ---------- BCD, Tone, and String Helpers ----------

def _from_bcd(word, digits):
    v = 0
    for i in range(digits - 1, -1, -1):
        d = (word >> (4 * i)) & 0xF
        if d > 9:
            return None
        v = v * 10 + d
    return v


def _to_bcd(v, digits):
    v = max(0, int(v))
    w = 0
    for i in range(digits):
        w |= (v % 10) << (4 * i)
        v //= 10
    return w


def _get_name(buf):
    out = []
    for b in buf:
        if b in (0x00, 0xFF):
            break
        out.append(chr(b) if 32 <= b < 127 else "?")
    return "".join(out)


def _put_name(text, length, pad=0xFF):
    raw = (text or "").encode("ascii", errors="replace")[:length]
    raw = bytes(b if b != 0xFF else ord("?") for b in raw)
    return raw + bytes([pad]) * (length - len(raw))


def _decode_tone(word):
    if word in (0, 0xFFFF):
        return "None"
    if word & 0x8000:
        d2 = (word >> 8) & 0xF
        d1 = (word >> 4) & 0xF
        d0 = word & 0xF
        if d2 > 7 or d1 > 7 or d0 > 7:
            return "None"
        inv = "I" if (word & 0x4000) else "N"
        return f"D{d2}{d1}{d0}{inv}"
    if (word & 0x4000) == 0:
        t = _from_bcd(word, 4)
        if t is not None and 300 <= t <= 3000:
            return f"{t / 10.0:.1f}"
    return "None"


def _encode_tone(s):
    s = (s or "").strip().upper()
    if not s or s in ("NONE", "OFF", "0"):
        return 0xFFFF
    if s.startswith("D") and len(s) >= 4:
        inv = s.endswith("I")
        digits = s[1:4]
        if len(digits) == 3 and all(ch in "01234567" for ch in digits):
            v = (int(digits[0]) << 8) | (int(digits[1]) << 4) | int(digits[2])
            return v | 0x8000 | (0x4000 if inv else 0)
    try:
        hz = float(s.replace("HZ", "").strip())
        tenths = int(round(hz * 10))
        if 300 <= tenths <= 3000:
            return _to_bcd(tenths, 4)
    except ValueError:
        pass
    return 0xFFFF


def _bank_bitmap_addr(bank):
    return BANK0_BITMAP if bank == 0 else BANK1_BITMAP + (bank - 1) * BANK_STRIDE


def _channel_addr(num):
    bank = (num - 1) // CH_PER_BANK
    slot = (num - 1) % CH_PER_BANK
    return _bank_bitmap_addr(bank) + 16 + slot * CH_SIZE


# ---------- RFKV Sector Codec ----------

def decode_rfkv(img):
    """Returns dict {key: bytes} from sector 0x0E000-0x0F000 (empty dict if blank/invalid)."""
    sec = img[KV_ADDR:KV_ADDR + KV_SECTOR_SZ]
    if len(sec) < KV_HDR_LEN:
        return {}
    magic, ver, hdr_len, data_len, crc = struct.unpack_from("<IBBHI", sec, 0)
    if magic != KV_MAGIC or ver != KV_VERSION or hdr_len < KV_HDR_LEN or hdr_len + data_len > KV_SECTOR_SZ:
        return {}
    payload = bytes(sec[hdr_len:hdr_len + data_len])
    if (zlib.crc32(payload) & 0xFFFFFFFF) != crc:
        return {}
    kv = {}
    at = 0
    while at + 4 <= len(payload):
        k, ln = struct.unpack_from("<HH", payload, at)
        at += 4
        if at + ln > len(payload):
            break
        kv[k] = payload[at:at + ln]
        at += ln
    return kv


def encode_rfkv(kv_dict):
    """Packs {key: bytes} into a valid 4096-byte RFKV sector with IEEE CRC-32."""
    parts = []
    for k in sorted(kv_dict.keys()):
        val = bytes(kv_dict[k])
        parts.append(struct.pack("<HH", k & 0xFFFF, len(val)) + val)
    payload = b"".join(parts)
    if KV_HDR_LEN + len(payload) > KV_SECTOR_SZ:
        raise ValueError("RFKV sector overflow (> 4080 bytes)")
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    hdr = struct.pack("<IBBHII", KV_MAGIC, KV_VERSION, KV_HDR_LEN, len(payload), crc, 0)
    sec = bytearray(b"\xFF" * KV_SECTOR_SZ)
    sec[0:KV_HDR_LEN] = hdr
    sec[KV_HDR_LEN:KV_HDR_LEN + len(payload)] = payload
    return bytes(sec)


# ---------- Full Image Decode ----------

def decode_image(raw_bytes):
    img = bytearray(raw_bytes)
    if len(img) < IMAGE_SIZE:
        img.extend(b"\xFF" * (IMAGE_SIZE - len(img)))
    m = default_model()

    # General
    cs = _get_name(img[GEN_CALLSIGN:GEN_CALLSIGN + 8])
    if cs:
        m["general"]["callsign"] = cs
    dmr_word = struct.unpack_from(">I", img, GEN_DMR_ID)[0]
    dmr_id = _from_bcd(dmr_word, 8)
    if dmr_id is not None and dmr_id <= 0xFFFFFF:
        m["general"]["dmr_id"] = dmr_id
    b1 = _get_name(img[BOOT_TEXT:BOOT_TEXT + 16])
    b2 = _get_name(img[BOOT_TEXT + 16:BOOT_TEXT + 32])
    if b1 or b2:
        m["general"]["boot_line1"] = b1
        m["general"]["boot_line2"] = b2

    # Channels
    channels = []
    for num in range(1, CH_MAX + 1):
        bank = (num - 1) // CH_PER_BANK
        slot = (num - 1) % CH_PER_BANK
        bm_addr = _bank_bitmap_addr(bank)
        bm_byte = img[bm_addr + (slot // 8)]
        if not (bm_byte & (1 << (slot & 7))):
            continue
        r = img[_channel_addr(num):_channel_addr(num) + CH_SIZE]
        if r[0] == 0xFF and r[0x10] == 0xFF:
            continue
        rx_v = _from_bcd(struct.unpack_from("<I", r, 0x10)[0], 8)
        tx_v = _from_bcd(struct.unpack_from("<I", r, 0x14)[0], 8)
        if not rx_v or not tx_v:
            continue
        lflag1 = r[0x26]
        flag1 = r[0x30]
        flag2 = r[0x31]
        flag4 = r[0x33]
        sfr_b = r[0x2A]
        ch_dmr_id = ((r[0x27] << 16) | (r[0x28] << 8) | r[0x29]) if (lflag1 & 0x80) else 0
        channels.append({
            "number": num,
            "name": _get_name(r[0:16]),
            "mode": "DMR" if r[0x18] == 1 else "FM",
            "rx_mhz": round((rx_v * 10) / 1e6, 5),
            "tx_mhz": round((tx_v * 10) / 1e6, 5),
            "bw": "25k" if (flag4 & 0x02) else "12.5k",
            "power": int(r[0x19]),
            "rx_tone": _decode_tone(struct.unpack_from("<H", r, 0x20)[0]),
            "tx_tone": _decode_tone(struct.unpack_from("<H", r, 0x22)[0]),
            "rx_only": bool(flag4 & 0x04),
            "scan_skip": bool(flag4 & 0x20),
            "vox": bool(flag4 & 0x40),
            "tot_s": int(r[0x1B]) * 15,
            "color_code": int(r[0x2C] & 0x0F),
            "timeslot": 2 if (flag2 & 0x40) else 1,
            "contact": struct.unpack_from("<H", r, 0x2E)[0],
            "listen_list": int(r[0x2B]),
            "dmr_id": ch_dmr_id,
            "dmo": bool(lflag1 & 0x04),
            "no_beep": bool(lflag1 & 0x40),
            "no_eco": bool(lflag1 & 0x20),
            "tone_burst": (sfr_b != 0xFF) and bool(sfr_b & 0x40),
            "alias_ts1": bool(flag1 & 0x02),
            "alias_ts2": bool(flag1 & 0x08),
        })
    m["channels"] = channels

    # Contacts: slots 1..960 = DMR Contacts, slots 961..1024 = dedicated MDC1200 Contacts
    contacts = []
    mdc_contacts = []
    for idx in range(1, CONTACT_MAX + 1):
        r = img[CONTACT_BASE + (idx - 1) * CONTACT_SIZE:CONTACT_BASE + idx * CONTACT_SIZE]
        if r[0] == 0xFF or r[0x14] > 2:
            continue
        ctype = r[0x14]
        cid = 0xFFFFFF if ctype == 2 else _from_bcd(struct.unpack_from(">I", r, 0x10)[0], 8)
        if not cid:
            continue
        ts = 0
        if r[0x17] != 0xFF and (r[0x17] & 0x01) == 0:
            ts = 2 if (r[0x17] & 0x02) else 1
        if idx > 960 and 1 <= cid <= 9999:
            mdc_contacts.append({
                "name": _get_name(r[0:16]),
                "id": f"{cid:04d}",
            })
        else:
            contacts.append({
                "index": idx,
                "name": _get_name(r[0:16]),
                "id": cid,
                "type": ["Group", "Private", "All Call"][ctype],
                "timeslot": ts,
            })
    m["contacts"] = contacts
    m["mdc_contacts"] = mdc_contacts

    # RX Group Lists
    lists = []
    for idx in range(1, LIST_MAX + 1):
        cnt = img[LIST_COUNTS + idx - 1]
        if cnt in (0, 0xFF):
            continue
        r = img[LIST_BASE + (idx - 1) * LIST_SIZE:LIST_BASE + idx * LIST_SIZE]
        members = []
        for k in range(min(cnt - 1, 32)):
            c = struct.unpack_from("<H", r, 16 + 2 * k)[0]
            if c == 0 or c > CONTACT_MAX:
                break
            members.append(c)
        lists.append({"index": idx, "name": _get_name(r[0:16]), "contacts": members})
    m["lists"] = lists

    # Zones
    zones = []
    zlayout = img[ZONE_LAYOUT]
    zch_max = 80 if zlayout <= 4 else 16
    zrec_sz = 16 + 2 * zch_max
    zbm = img[ZONE_BITMAP:ZONE_BITMAP + 32]
    if not all(b == 0xFF for b in zbm):
        for z in range(ZONE_MAX):
            if not (zbm[z // 8] & (1 << (z & 7))):
                continue
            r = img[ZONE_DATA + z * zrec_sz:ZONE_DATA + (z + 1) * zrec_sz]
            zname = _get_name(r[0:16])
            zchs = []
            for k in range(zch_max):
                c = struct.unpack_from("<H", r, 16 + 2 * k)[0]
                if c == 0:
                    break
                if 1 <= c <= CH_MAX:
                    zchs.append(c)
            zones.append({"name": zname, "channels": zchs})
    m["zones"] = zones

    # RFKV Keys (Standard + DM32-APX)
    kv = decode_rfkv(img)
    if KEY_ARS_SERVER in kv and len(kv[KEY_ARS_SERVER]) >= 1:
        m["general"]["ars_server"] = int.from_bytes(kv[KEY_ARS_SERVER][:4], "little")
    if KEY_IP_GATEWAY in kv and len(kv[KEY_IP_GATEWAY]) >= 1:
        m["general"]["ip_gateway"] = int.from_bytes(kv[KEY_IP_GATEWAY][:4], "little")
    if KEY_CALL_END_TONE in kv and kv[KEY_CALL_END_TONE]:
        m["general"]["call_end_tone"] = bool(kv[KEY_CALL_END_TONE][0])
    if KEY_TOT_WARN_TONE in kv and kv[KEY_TOT_WARN_TONE]:
        m["general"]["tot_warn_tone"] = bool(kv[KEY_TOT_WARN_TONE][0])
    if KEY_BATTERY_TONE in kv and kv[KEY_BATTERY_TONE]:
        m["general"]["battery_tone"] = bool(kv[KEY_BATTERY_TONE][0])
    if KEY_TX_DENY_TONE in kv and kv[KEY_TX_DENY_TONE]:
        m["general"]["tx_deny_tone"] = bool(kv[KEY_TX_DENY_TONE][0])

    if KEY_APX_UI in kv and len(kv[KEY_APX_UI]) >= 5:
        f, tz, theme, bri, lowb = struct.unpack_from("<BbBBB", kv[KEY_APX_UI], 0)
        m["apx_ui"].update({
            "batt_icon_only": bool(f & 0x01),
            "menu_large": bool(f & 0x02),
            "dt_gps_fix": bool(f & 0x04),
            "dt_12h": bool(f & 0x08),
            "ind_fm_banner": bool(f & 0x10),
            "ind_icon_bar": bool(f & 0x20),
            "ind_titles": bool(f & 0x40),
            "home_large_text": bool(f & 0x80),
            "dt_tz_offset": int(tz),
            "theme": int(theme) & 3,
            "brightness": int(bri),
            "low_batt_pct": int(lowb),
            "hide_freq": bool(kv[KEY_APX_UI][5] & 0x01) if len(kv[KEY_APX_UI]) >= 6 else False,
            "lone_worker_min": int(kv[KEY_APX_UI][6]) if len(kv[KEY_APX_UI]) >= 7 and kv[KEY_APX_UI][6] <= 60 else 0,
        })
    if KEY_APX_AUDIO in kv and len(kv[KEY_APX_AUDIO]) >= 5:
        rp, f, mv, mg, tv = struct.unpack_from("<BBBBB", kv[KEY_APX_AUDIO], 0)
        m["apx_audio"].update({
            "rx_profile": int(rp) & 3,
            "rx_leveling": bool(f & 0x01),
            "keep_amp_warm": bool(f & 0x02),
            "key_tones": bool(f & 0x04),
            "talk_permit": bool(f & 0x08),
            "max_vol_att": min(9, int(mv)),
            "mic_gain": min(10, int(mg)),
            "tone_volume": min(100, int(tv)),
        })
    if KEY_APX_IDIOT in kv and len(kv[KEY_APX_IDIOT]) >= 5:
        ip = kv[KEY_APX_IDIOT][0]
        pin_b = kv[KEY_APX_IDIOT][1:5]
        pin = "".join(chr(b) for b in pin_b if 48 <= b <= 57)
        m["apx_idiot"].update({
            "lock_chan": bool(ip & 0x01),
            "unlock_side": bool(ip & 0x02),
            "unlock_menubar": bool(ip & 0x04),
            "unlock_p1p2": bool(ip & 0x08),
            "lock_emerg": bool(ip & 0x10),
            "pin": pin,
        })
    if KEY_APX_MDC in kv and len(kv[KEY_APX_MDC]) >= 6:
        own_id, fms, ptt, f, emg = struct.unpack_from("<HBBBB", kv[KEY_APX_MDC], 0)
        own_id = max(1, min(9999, int(own_id)))
        mdc_d = {
            "own_id": f"{own_id:04d}",
            "fm_sig_mode": int(fms) & 3,
            "ptt_id": int(ptt) & 3,
            "rx_decode": bool(f & 0x01),
            "dos_mute": bool(f & 0x02),
            "respond": bool(f & 0x04),
            "sidetone": bool(f & 0x08) if len(kv[KEY_APX_MDC]) >= 14 else True,
            "emg_mode": min(2, int(emg)),
        }
        if len(kv[KEY_APX_MDC]) >= 14:
            pre, pause, bs, ar, txl = struct.unpack_from("<HHBBB", kv[KEY_APX_MDC], 6)
            mdc_d.update({
                "pretime_ms": pre if pre <= 1000 else 250,
                "ptt_pause_ms": pause if pause <= 1000 else 0,
                "bitsync_bits": bs if 24 <= bs <= 80 else 56,
                "auto_reset_s": ar if ar <= 60 else 10,
                "tx_level": txl if 20 <= txl <= 90 else 55,
            })
        m["apx_mdc"].update(mdc_d)
    if KEY_APX_QCII in kv and len(kv[KEY_APX_QCII]) >= 18:
        fmt, rxm, rst, _r, ams, gms, bms, lms, rxa, rxb, rxg = struct.unpack_from("<BBBBHHHHHHH", kv[KEY_APX_QCII], 0)
        m["apx_qcii"].update({
            "fmt": min(2, int(fmt)),
            "rx_mode": min(2, int(rxm)),
            "reset": min(2, int(rst)),
            "a_ms": int(ams),
            "gap_ms": int(gms),
            "b_ms": int(bms),
            "long_ms": int(lms),
            "rx_a_hz": round(rxa / 10.0, 1),
            "rx_b_hz": round(rxb / 10.0, 1),
            "rx_grp_hz": round(rxg / 10.0, 1),
        })
    if KEY_APX_QCII_PRESETS in kv and len(kv[KEY_APX_QCII_PRESETS]) >= 260:
        presets = []
        raw_p = kv[KEY_APX_QCII_PRESETS]
        for i in range(9):
            off = i * 26
            name = _get_name(raw_p[off:off + 12])
            ta, tb, ams, gms, bms, lms, fmt, _r = struct.unpack_from("<HHHHHHBB", raw_p, off + 12)
            if not name and ta == 0 and tb == 0:
                continue
            presets.append({
                "name": name or f"Preset {i + 1}",
                "tone_a_hz": round(ta / 10.0, 1),
                "tone_b_hz": round(tb / 10.0, 1),
                "a_ms": int(ams),
                "gap_ms": int(gms),
                "b_ms": int(bms),
                "long_ms": int(lms),
                "fmt": min(2, int(fmt)),
            })
        m["apx_qcii_presets"] = presets

    return m


# ---------- Full Image Encode ----------

def encode_image(model, base_bytes=None):
    """Encodes model into a 0x120000-byte OpenFW flat codeplug image, preserving non-owned bytes if base_bytes given."""
    if base_bytes is not None:
        img = bytearray(base_bytes)
        if len(img) < IMAGE_SIZE:
            img.extend(b"\xFF" * (IMAGE_SIZE - len(img)))
    else:
        img = bytearray(b"\xFF" * IMAGE_SIZE)

    # Preserve any existing unknown RFKV keys
    kv = decode_rfkv(img)

    # General
    g = model.get("general", {})
    img[GEN_CALLSIGN:GEN_CALLSIGN + 8] = _put_name(g.get("callsign", ""), 8, pad=0xFF)
    struct.pack_into(">I", img, GEN_DMR_ID, _to_bcd(int(g.get("dmr_id", 0)), 8))
    img[BOOT_TEXT:BOOT_TEXT + 16] = _put_name(g.get("boot_line1", ""), 16, pad=0xFF)
    img[BOOT_TEXT + 16:BOOT_TEXT + 32] = _put_name(g.get("boot_line2", ""), 16, pad=0xFF)

    # Clear channel bitmaps first
    for bank in range(CH_BANKS):
        bm = _bank_bitmap_addr(bank)
        img[bm:bm + 16] = b"\x00" * 16

    # Encode channels
    for ch in model.get("channels", []):
        num = int(ch.get("number", 0))
        if not (1 <= num <= CH_MAX):
            continue
        bank = (num - 1) // CH_PER_BANK
        slot = (num - 1) % CH_PER_BANK
        bm = _bank_bitmap_addr(bank)
        img[bm + (slot // 8)] |= (1 << (slot & 7))
        addr = _channel_addr(num)
        r = bytearray(CH_SIZE)
        r[0:16] = _put_name(ch.get("name", ""), 16, pad=0xFF)
        rx_hz = int(round(float(ch.get("rx_mhz", 446.0)) * 1e6))
        tx_hz = int(round(float(ch.get("tx_mhz", rx_hz / 1e6)) * 1e6))
        struct.pack_into("<I", r, 0x10, _to_bcd(rx_hz // 10, 8))
        struct.pack_into("<I", r, 0x14, _to_bcd(tx_hz // 10, 8))
        r[0x18] = 1 if str(ch.get("mode", "FM")).upper() == "DMR" else 0
        r[0x19] = max(0, min(9, int(ch.get("power", 0))))
        r[0x1B] = min(255, (max(0, int(ch.get("tot_s", 0))) + 14) // 15)
        struct.pack_into("<H", r, 0x20, _encode_tone(ch.get("rx_tone", "None")))
        struct.pack_into("<H", r, 0x22, _encode_tone(ch.get("tx_tone", "None")))
        dmr_id = int(ch.get("dmr_id", 0))
        lflag1 = 0
        if dmr_id > 0:
            lflag1 |= 0x80
            r[0x27] = (dmr_id >> 16) & 0xFF
            r[0x28] = (dmr_id >> 8) & 0xFF
            r[0x29] = dmr_id & 0xFF
        else:
            r[0x28] = 0x16
        if ch.get("no_beep"): lflag1 |= 0x40
        if ch.get("no_eco"):  lflag1 |= 0x20
        if ch.get("dmo"):     lflag1 |= 0x04
        r[0x26] = lflag1
        r[0x2A] = 0x40 if ch.get("tone_burst") else 0x00
        r[0x2B] = max(0, min(LIST_MAX, int(ch.get("listen_list", 0))))
        r[0x2C] = max(0, min(15, int(ch.get("color_code", 1))))
        struct.pack_into("<H", r, 0x2E, max(0, min(CONTACT_MAX, int(ch.get("contact", 0)))))
        flag1 = (0x02 if ch.get("alias_ts1") else 0) | (0x08 if ch.get("alias_ts2") else 0)
        r[0x30] = flag1
        r[0x31] = 0x40 if int(ch.get("timeslot", 1)) == 2 else 0x00
        flag4 = (
            (0x40 if ch.get("vox") else 0)
            | (0x20 if ch.get("scan_skip") else 0)
            | (0x04 if ch.get("rx_only") else 0)
            | (0x02 if str(ch.get("bw", "12.5k")) == "25k" else 0)
        )
        r[0x33] = flag4
        img[addr:addr + CH_SIZE] = r

    # Contacts: clear then write DMR (1..960) and dedicated MDC1200 contacts (961..1024)
    img[CONTACT_BASE:CONTACT_BASE + CONTACT_MAX * CONTACT_SIZE] = b"\xFF" * (CONTACT_MAX * CONTACT_SIZE)
    for ct in model.get("contacts", []):
        idx = int(ct.get("index", 0))
        if not (1 <= idx <= 960):
            continue
        tmap = {"GROUP": 0, "PRIVATE": 1, "ALL CALL": 2}
        ctype = tmap.get(str(ct.get("type", "Group")).upper(), 0)
        cid = 0xFFFFFF if ctype == 2 else max(1, min(0xFFFFFF, int(ct.get("id", 1))))
        ts = int(ct.get("timeslot", 0))
        r = bytearray(CONTACT_SIZE)
        r[0:16] = _put_name(ct.get("name", ""), 16, pad=0xFF)
        struct.pack_into(">I", r, 0x10, _to_bcd(cid, 8))
        r[0x14] = ctype
        r[0x17] = 0x01 if ts == 0 else ((ts - 1) << 1)
        off = CONTACT_BASE + (idx - 1) * CONTACT_SIZE
        img[off:off + CONTACT_SIZE] = r
    for m_i, mc in enumerate(model.get("mdc_contacts", [])[:64]):
        digits = "".join(ch for ch in str(mc.get("id", "")) if ch.isdigit())[:4]
        if not digits:
            continue
        cid = max(1, min(9999, int(digits)))
        idx = 961 + m_i
        r = bytearray(CONTACT_SIZE)
        r[0:16] = _put_name(mc.get("name", f"MDC {cid:04d}"), 16, pad=0xFF)
        struct.pack_into(">I", r, 0x10, _to_bcd(cid, 8))
        r[0x14] = 1  # Private
        r[0x17] = 0x01
        off = CONTACT_BASE + (idx - 1) * CONTACT_SIZE
        img[off:off + CONTACT_SIZE] = r

    # RX Group Lists
    img[LIST_COUNTS:LIST_COUNTS + LIST_MAX] = b"\xFF" * LIST_MAX
    for gl in model.get("lists", []):
        idx = int(gl.get("index", 0))
        if not (1 <= idx <= LIST_MAX):
            continue
        members = [int(c) for c in gl.get("contacts", []) if 1 <= int(c) <= CONTACT_MAX][:32]
        img[LIST_COUNTS + idx - 1] = len(members) + 1
        r = bytearray(LIST_SIZE)
        r[0:16] = _put_name(gl.get("name", ""), 16, pad=0xFF)
        for k, c in enumerate(members):
            struct.pack_into("<H", r, 16 + 2 * k, c)
        off = LIST_BASE + (idx - 1) * LIST_SIZE
        img[off:off + LIST_SIZE] = r

    # Zones (80-channel OpenFW layout)
    img[ZONE_BITMAP:ZONE_BITMAP + 32] = b"\x00" * 32
    img[ZONE_LAYOUT] = 0x00
    for z, zn in enumerate(model.get("zones", [])[:ZONE_MAX]):
        img[ZONE_BITMAP + (z // 8)] |= (1 << (z & 7))
        r = bytearray(ZONE_REC_80)
        r[0:16] = _put_name(zn.get("name", f"Zone {z + 1}"), 16, pad=0xFF)
        zchs = [int(c) for c in zn.get("channels", []) if 1 <= int(c) <= CH_MAX][:80]
        for k, c in enumerate(zchs):
            struct.pack_into("<H", r, 16 + 2 * k, c)
        off = ZONE_DATA + z * ZONE_REC_80
        img[off:off + ZONE_REC_80] = r

    # Standard RFKV keys
    kv[KEY_ARS_SERVER] = struct.pack("<I", int(g.get("ars_server", 0)))
    kv[KEY_IP_GATEWAY] = struct.pack("<I", int(g.get("ip_gateway", 0)))
    kv[KEY_CALL_END_TONE] = bytes([1 if g.get("call_end_tone", True) else 0])
    kv[KEY_TOT_WARN_TONE] = bytes([1 if g.get("tot_warn_tone", True) else 0])
    kv[KEY_BATTERY_TONE] = bytes([1 if g.get("battery_tone", True) else 0])
    kv[KEY_TX_DENY_TONE] = bytes([1 if g.get("tx_deny_tone", True) else 0])

    # DM32-APX UI (0x0F01)
    u = model.get("apx_ui", {})
    uf = (
        (0x01 if u.get("batt_icon_only") else 0)
        | (0x02 if u.get("menu_large") else 0)
        | (0x04 if u.get("dt_gps_fix", True) else 0)
        | (0x08 if u.get("dt_12h", True) else 0)
        | (0x10 if u.get("ind_fm_banner") else 0)
        | (0x20 if u.get("ind_icon_bar") else 0)
        | (0x40 if u.get("ind_titles") else 0)
        | (0x80 if u.get("home_large_text") else 0)
    )
    kv[KEY_APX_UI] = struct.pack(
        "<BbBBBBBB",
        uf,
        max(-12, min(14, int(u.get("dt_tz_offset", -8)))),
        int(u.get("theme", 0)) & 3,
        max(10, min(100, int(u.get("brightness", 80)))),
        max(0, min(90, int(u.get("low_batt_pct", 20)))),
        0x01 if u.get("hide_freq") else 0,
        max(0, min(60, int(u.get("lone_worker_min", 0)))),
        0,
    )

    # DM32-APX Audio (0x0F02)
    a = model.get("apx_audio", {})
    af = (
        (0x01 if a.get("rx_leveling") else 0)
        | (0x02 if a.get("keep_amp_warm") else 0)
        | (0x04 if a.get("key_tones", True) else 0)
        | (0x08 if a.get("talk_permit", True) else 0)
    )
    kv[KEY_APX_AUDIO] = struct.pack(
        "<BBBBBBBB",
        int(a.get("rx_profile", 0)) & 3,
        af,
        max(0, min(9, int(a.get("max_vol_att", 0)))),
        max(0, min(10, int(a.get("mic_gain", 3)))),
        max(0, min(100, int(a.get("tone_volume", 60)))),
        0, 0, 0,
    )

    # DM32-APX Idiot-Proof (0x0F03)
    ip = model.get("apx_idiot", {})
    ipf = (
        (0x01 if ip.get("lock_chan") else 0)
        | (0x02 if ip.get("unlock_side") else 0)
        | (0x04 if ip.get("unlock_menubar") else 0)
        | (0x08 if ip.get("unlock_p1p2") else 0)
        | (0x10 if ip.get("lock_emerg") else 0)
    )
    pin_str = "".join(ch for ch in str(ip.get("pin", "")) if ch.isdigit())[:4]
    pin_bytes = pin_str.encode("ascii") if len(pin_str) == 4 else b"\x00\x00\x00\x00"
    kv[KEY_APX_IDIOT] = bytes([ipf]) + pin_bytes + b"\x00\x00\x00"

    # DM32-APX MDC1200 (0x0F04) — strict numeric 0001..9999
    mdc = model.get("apx_mdc", {})
    digits = "".join(ch for ch in str(mdc.get("own_id", "1001")) if ch.isdigit())
    own_id = max(1, min(9999, int(digits or "1001")))
    mdcf = (
        (0x01 if mdc.get("rx_decode", True) else 0)
        | (0x02 if mdc.get("dos_mute", True) else 0)
        | (0x04 if mdc.get("respond", True) else 0)
        | (0x08 if mdc.get("sidetone", True) else 0)
    )
    kv[KEY_APX_MDC] = struct.pack(
        "<HBBBBHHBBBBBB",
        own_id,
        int(mdc.get("fm_sig_mode", 0)) & 3,
        int(mdc.get("ptt_id", 0)) & 3,
        mdcf,
        max(0, min(2, int(mdc.get("emg_mode", 0)))),
        max(0, min(1000, int(mdc.get("pretime_ms", 250)))),
        max(0, min(1000, int(mdc.get("ptt_pause_ms", 0)))),
        max(24, min(80, int(mdc.get("bitsync_bits", 56)))),
        max(0, min(60, int(mdc.get("auto_reset_s", 10)))),
        max(20, min(90, int(mdc.get("tx_level", 55)))),
        0, 0, 0,
    )

    # DM32-APX QCII (0x0F05)
    q = model.get("apx_qcii", {})
    kv[KEY_APX_QCII] = struct.pack(
        "<BBBBHHHHHHH",
        max(0, min(2, int(q.get("fmt", 0)))),
        max(0, min(2, int(q.get("rx_mode", 0)))),
        max(0, min(2, int(q.get("reset", 0)))),
        0,
        max(100, min(10000, int(q.get("a_ms", 1000)))),
        max(0, min(5000, int(q.get("gap_ms", 0)))),
        max(100, min(10000, int(q.get("b_ms", 3000)))),
        max(500, min(12000, int(q.get("long_ms", 4000)))),
        max(0, min(40000, int(round(float(q.get("rx_a_hz", 600.9)) * 10)))),
        max(0, min(40000, int(round(float(q.get("rx_b_hz", 928.1)) * 10)))),
        max(0, min(40000, int(round(float(q.get("rx_grp_hz", 1006.9)) * 10)))),
    )

    # DM32-APX QCII Presets 1-9 (0x0F06, 10 fixed 26-byte slots, unused slots zeroed)
    presets = model.get("apx_qcii_presets", DEFAULT_QCII_PRESETS)[:9]
    pbuf = bytearray()
    for i in range(10):
        if i < len(presets):
            p = presets[i]
            name_b = _put_name(p.get("name", f"Preset {i + 1}"), 12, pad=0x00)
            pbuf.extend(name_b)
            pbuf.extend(struct.pack(
                "<HHHHHHBB",
                max(0, min(40000, int(round(float(p.get("tone_a_hz", 600.9)) * 10)))),
                max(0, min(40000, int(round(float(p.get("tone_b_hz", 0.0)) * 10)))),
                max(100, min(10000, int(p.get("a_ms", 1000)))),
                max(0, min(5000, int(p.get("gap_ms", 0)))),
                max(100, min(10000, int(p.get("b_ms", 3000)))),
                max(500, min(12000, int(p.get("long_ms", 4000)))),
                max(0, min(2, int(p.get("fmt", 0)))),
                0,
            ))
        else:
            pbuf.extend(b"\x00" * 26)
    kv[KEY_APX_QCII_PRESETS] = bytes(pbuf)

    img[KV_ADDR:KV_ADDR + KV_SECTOR_SZ] = encode_rfkv(kv)
    return bytes(img)


if __name__ == "__main__":
    # Built-in round-trip self-test
    m0 = default_model()
    raw = encode_image(m0)
    assert len(raw) == IMAGE_SIZE
    m1 = decode_image(raw)
    assert m1["general"] == m0["general"], (m1["general"], m0["general"])
    assert m1["apx_ui"] == m0["apx_ui"], (m1["apx_ui"], m0["apx_ui"])
    assert m1["apx_audio"] == m0["apx_audio"], (m1["apx_audio"], m0["apx_audio"])
    assert m1["apx_idiot"] == m0["apx_idiot"], (m1["apx_idiot"], m0["apx_idiot"])
    assert m1["apx_mdc"] == m0["apx_mdc"], (m1["apx_mdc"], m0["apx_mdc"])
    assert m1["apx_qcii"] == m0["apx_qcii"], (m1["apx_qcii"], m0["apx_qcii"])
    assert m1["apx_qcii_presets"] == m0["apx_qcii_presets"]
    assert m1["channels"] == m0["channels"], (m1["channels"], m0["channels"])
    assert m1["contacts"] == m0["contacts"], (m1["contacts"], m0["contacts"])
    assert m1["lists"] == m0["lists"], (m1["lists"], m0["lists"])
    assert m1["zones"] == m0["zones"], (m1["zones"], m0["zones"])
    print("dm32_cps_codec.py: 100% round-trip self-test PASSED!")
