/*
 * Clean-room FM Signaling Engine: MDC1200 (1200-baud MSK) & Quick Call II (Two-Tone)
 *
 * Implements public over-the-air MDC1200 packet framing (40-bit sync + rate-1/2
 * convolutional FEC + 16x7 interleaver + CRC-16) and Quick Call II two-tone /
 * long-tone paging (Goertzel RX detector + phase-continuous sine TX generator).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

// ======================= MDC1200 =======================

enum {
	MDC_PTT_OFF  = 0,
	MDC_PTT_PRE  = 1,	// BOT (Beginning of Transmission)
	MDC_PTT_POST = 2,	// EOT (End of Transmission)
	MDC_PTT_BOTH = 3,
};

enum {
	MDC_EMG_OFF     = 0,
	MDC_EMG_AUDIBLE = 1,
	MDC_EMG_SILENT  = 2,
};

// Standard public MDC1200 opcodes
#define MDC_OP_EMG        0x00u
#define MDC_OP_PTT_ID     0x01u
#define MDC_OP_ACK        0x20u
#define MDC_OP_STATUS     0x22u
#define MDC_OP_STUN       0x2Au
#define MDC_OP_SELCALL    0x2Bu
#define MDC_OP_CALL_ALERT 0x35u
#define MDC_OP_RADIO_CHK  0x63u

#define MDC_ARG_BOT       0x80u
#define MDC_ARG_EOT       0x00u
#define MDC_ARG_STUN      0x00u
#define MDC_ARG_REVIVE    0x0Cu

typedef struct {
	uint8_t  op;
	uint8_t  arg;
	uint16_t id;
} mdc_pkt_t;

// ======================= Quick Call II (Two-Tone) =======================

enum {
	QCII_FMT_1_3   = 0,	// Two-Tone 1/2 (Tone 1 -> Gap -> Tone 2)
	QCII_FMT_FAST  = 1,	// Long 1 (Preset) / Fast 0.4+0.8s (Global)
	QCII_FMT_LONG  = 2,	// Long 2 (Preset) / Long Tone (Global)
};

// Preset-level format choices (1/2, Long 1, Long 2)
enum {
	QCII_PFMT_1_2   = 0,	// Tone 1 (a_ms) -> Gap (gap_ms) -> Tone 2 (b_ms)
	QCII_PFMT_LONG1 = 1,	// Tone 1 continuously (a_ms)
	QCII_PFMT_LONG2 = 2,	// Tone 2 continuously (b_ms)
};

typedef struct {
	bool     valid;
	uint16_t id;
	uint8_t  op;
	uint8_t  arg;
	uint32_t ms;
} fm_sig_rx_state_t;

enum {
	QCII_RX_OFF    = 0,
	QCII_RX_ALERT  = 1,	// Normal speaker; beep + banner on tone match
	QCII_RX_PAGER  = 2,	// Pager Mute: silent until tone match, then alert + unmute
};

enum {
	QCII_RST_MANUAL = 0,
	QCII_RST_15S    = 1,
	QCII_RST_30S    = 2,
};

#define QCII_PRESETS_MAX 10u

typedef struct {
	char     name[12];
	uint16_t tone_a_dhz;	// Tone A in 0.1 Hz (e.g. 6009 = 600.9 Hz)
	uint16_t tone_b_dhz;	// Tone B in 0.1 Hz (0 = Long Tone using tone_a_dhz)
	uint16_t a_ms;		// Tone A length in ms (default 1000)
	uint16_t gap_ms;	// Gap between Tone A and Tone B in ms (default 0)
	uint16_t b_ms;		// Tone B length in ms (default 3000)
	uint16_t long_ms;	// Long Tone length in ms (default 4000)
	uint8_t  fmt;		// QCII_FMT_*
} qcii_preset_t;

// ======================= Combined Configuration =======================

enum {
	FM_SIG_MODE_OFF  = 0,
	FM_SIG_MODE_MDC  = 1,
	FM_SIG_MODE_QCII = 2,
	FM_SIG_MODE_BOTH = 3,
};

typedef struct {
	// Radio-wide MDC1200 settings
	uint16_t mdc_own_id;		// 0x0001..0xFFFE (default 0x1001)
	uint8_t  mdc_ptt_id;		// MDC_PTT_*
	bool     mdc_rx_decode;		// decode incoming MDC1200
	bool     mdc_dos_mute;		// mute data burst on RX (Data Operated Squelch)
	uint8_t  mdc_emg_mode;		// MDC_EMG_*
	bool     mdc_respond;		// auto-ACK Radio Check / ring on Call Alert
	bool     mdc_stunned;		// true if remotely inhibited by Stun command

	// Radio-wide Quick Call II settings
	uint8_t  qcii_fmt;		// QCII_FMT_*
	uint16_t qcii_a_ms;		// Tone A duration in ms (default 1000)
	uint16_t qcii_gap_ms;		// Gap between A and B in ms (default 0)
	uint16_t qcii_b_ms;		// Tone B duration in ms (default 3000)
	uint16_t qcii_long_ms;		// Long Tone duration in ms (default 4000)
	uint16_t qcii_rx_a_dhz;		// RX Tone A in 0.1 Hz (default 6009 = 600.9 Hz)
	uint16_t qcii_rx_b_dhz;		// RX Tone B in 0.1 Hz (default 9281 = 928.1 Hz)
	uint16_t qcii_rx_grp_dhz;	// RX Long-Tone Group/All-Call in 0.1 Hz (default 10069 = 1006.9 Hz)
	uint8_t  qcii_rx_mode;		// QCII_RX_*
	uint8_t  qcii_reset;		// QCII_RST_*

	// Per-radio default FM signaling mode (also selectable per channel)
	uint8_t  fm_sig_mode;		// FM_SIG_MODE_*
} fm_sig_cfg_t;

// ======================= Event Log =======================

#define FM_SIG_LOG_MAX 12u

enum {
	FM_LOG_MDC_RX  = 0,
	FM_LOG_MDC_TX  = 1,
	FM_LOG_QCII_RX = 2,
	FM_LOG_QCII_TX = 3,
};

typedef struct {
	uint8_t  kind;		// FM_LOG_*
	uint8_t  op;		// MDC opcode (or QCII_FMT_* for QCII)
	uint8_t  arg;		// MDC arg (status, BOT/EOT, stun/revive)
	uint16_t id;		// MDC 4-hex ID (or Tone A dHz for QCII)
	uint16_t extra;		// Tone B dHz for QCII
	uint32_t ms;		// timestamp
} fm_sig_log_t;

// ======================= Public API =======================

void fm_sig_init(void);
fm_sig_cfg_t *fm_sig_cfg(void);
uint8_t fm_sig_qcii_preset_count(void);
void fm_sig_qcii_preset_set_count(uint8_t n);
const qcii_preset_t *fm_sig_qcii_presets(void);
qcii_preset_t *fm_sig_qcii_preset_mut(uint8_t idx);
bool fm_sig_qcii_preset_add(const qcii_preset_t *p);
bool fm_sig_qcii_preset_delete(uint8_t idx);

// Live MDC RX state (for MDC1200 Console display)
const fm_sig_rx_state_t *fm_sig_rx_state(void);
void fm_sig_rx_record(uint8_t op, uint8_t arg, uint16_t id, uint32_t now_ms);
void fm_sig_rx_clear(void);

// Log access
uint8_t fm_sig_log_count(void);
const fm_sig_log_t *fm_sig_log_get(uint8_t idx);
void fm_sig_log_clear(void);
void fm_sig_log_add(uint8_t kind, uint8_t op, uint8_t arg, uint16_t id, uint16_t extra, uint32_t now_ms);

// MDC1200 packet encode/decode (112-bit FEC + 40-bit sync = 152 bits, plus 32-bit bit-sync = 184 bits)
uint16_t fm_sig_mdc_crc16(const uint8_t *data, size_t len);
size_t fm_sig_mdc_encode_bits(const mdc_pkt_t *pkt, uint8_t *bits_out, size_t max_bits);
bool fm_sig_mdc_decode_bits(const uint8_t *bits_112, mdc_pkt_t *pkt_out);

// 8 kHz PCM MSK TX generator for MDC1200
typedef struct {
	uint8_t  bits[200];
	uint16_t bit_count;
	uint16_t bit_idx;
	uint32_t sample_in_bit;
	uint32_t phase_acc;		// Q32 phase accumulator
	bool     active;
} fm_sig_mdc_tx_t;

void fm_sig_mdc_tx_start(fm_sig_mdc_tx_t *tx, const mdc_pkt_t *pkt);
size_t fm_sig_mdc_tx_samples(fm_sig_mdc_tx_t *tx, int16_t *pcm_out, size_t max_samples);

// 8 kHz PCM sine TX generator for Quick Call II
typedef struct {
	uint16_t tone_a_dhz;
	uint16_t tone_b_dhz;
	uint32_t samples_a;
	uint32_t samples_gap;
	uint32_t samples_b;
	uint32_t pos;
	uint32_t phase_acc;
	bool     active;
} fm_sig_qcii_tx_t;

void fm_sig_qcii_tx_start(fm_sig_qcii_tx_t *tx, uint16_t tone_a_dhz, uint16_t tone_b_dhz,
			  uint16_t a_ms, uint16_t gap_ms, uint16_t b_ms, uint16_t long_ms, uint8_t fmt);
size_t fm_sig_qcii_tx_samples(fm_sig_qcii_tx_t *tx, int16_t *pcm_out, size_t max_samples);

// 8 kHz PCM Goertzel RX detector for Quick Call II
typedef struct {
	uint8_t  state;		// 0=idle, 1=toneA, 2=toneB, 3=matched
	uint16_t hit_frames;
	uint32_t unmute_until_ms;
	bool     unmuted;
} fm_sig_qcii_rx_t;

void fm_sig_qcii_rx_reset(fm_sig_qcii_rx_t *rx);
bool fm_sig_qcii_rx_block(fm_sig_qcii_rx_t *rx, const int16_t *pcm, size_t n, uint32_t now_ms);

// Human-readable MDC opcode label
const char *fm_sig_mdc_op_name(uint8_t op, uint8_t arg);
