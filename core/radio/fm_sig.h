/*
 * Clean-room FM Signaling Engine: MDC1200 (1200-baud MSK) & Quick Call II (Two-Tone)
 *
 * Implements public over-the-air MDC1200 packet framing (XOR-precoded 1200/1800 Hz MSK,
 * 40-bit sync 0x07092A446F, rate-1/2 convolutional FEC, 16x7 interleaver, CRC-16/0x8408)
 * and Quick Call II two-tone / long-tone paging (interpolated Goertzel RX detector +
 * phase-continuous sine TX generator).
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

// Standard public MDC1200 opcodes (Motorola US4635299 / public signaling table)
#define MDC_OP_EMG        0x00u	// Single: Emergency (arg 0x80=audible, 0x81=silent, 0x00=cancel)
#define MDC_OP_PTT_ID     0x01u	// Single: PTT ID / ANI (arg 0x80=BOT, 0x00=EOT)
#define MDC_OP_ACK        0x20u	// Single: Emergency / Command ACK
#define MDC_OP_STATUS     0x22u	// Single: Status message
#define MDC_OP_STUN       0x2Bu	// Single: Radio Inhibit/Stun (arg 0x00) / Revive (arg 0x0C)
#define MDC_OP_CALL_ALERT 0x35u	// Double: Call Alert (arg 0x89) or Selective Call (arg 0x80)
#define MDC_OP_SELCALL    0x35u	// Double: Selective Call (op=0x35, arg=0x80 + Block 2 op=0x80, id=own_id)
#define MDC_OP_RADIO_CHK  0x63u	// Single: Radio Check (arg 0x85)

#define MDC_ARG_BOT       0x80u
#define MDC_ARG_EOT       0x00u
#define MDC_ARG_SELCALL   0x80u
#define MDC_ARG_CALL_ALRT 0x89u
#define MDC_ARG_RADIO_CHK 0x85u
#define MDC_ARG_STUN      0x00u
#define MDC_ARG_REVIVE    0x0Cu

typedef struct {
	uint8_t  op;
	uint8_t  arg;
	uint16_t id;		// 0001..9999 decimal in UI (encoded on-air as Motorola BCD 0x0001..0x9999)
	bool     is_double;	// true for double-packet commands (Call Alert 0x35/0x89, SelCall 0x35/0x80)
	uint8_t  op2;		// Block 2 opcode (0x83 Call Alert, 0x80 SelCall)
	uint8_t  arg2;		// Block 2 arg (0x0D Call Alert, 0x00 SelCall)
	uint16_t id2;		// Block 2 originating unit ID (own_id)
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
	uint8_t  rx_inv;	// diagnostic: 0=normal (0=1200/1=1800), 1=inverted
	uint8_t  rx_flip;	// diagnostic: 0=normal payload, 1=bit-inverted payload
	uint8_t  rx_bad_fec;	// diagnostic: parity mismatches out of 56 ECC bits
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
	uint8_t  fmt;		// QCII_PFMT_*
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
	uint16_t mdc_own_id;		// 1..9999 (default 1001; sent on-air as Motorola BCD 0x1001)
	uint8_t  mdc_ptt_id;		// MDC_PTT_*
	bool     mdc_rx_decode;		// decode incoming MDC1200 (PTT ID Decode)
	bool     mdc_dos_mute;		// mute data burst on RX (Data Operated Squelch)
	uint8_t  mdc_emg_mode;		// MDC_EMG_*
	bool     mdc_respond;		// auto-ACK Radio Check / Call Alert
	bool     mdc_stunned;		// true if remotely inhibited by Stun command
	uint16_t mdc_pretime_ms;	// carrier key-up pre-time before MDC burst (0..1000 ms, default 250)
	uint8_t  mdc_bitsync_bits;	// preamble bit-sync length (24..80 bits, default 40)
	uint16_t mdc_ptt_pause_ms;	// hold-off pause after BOT PTT ID before voice opens (0..1000 ms, default 0)
	uint8_t  mdc_auto_reset_s;	// auto-clear RX MDC ID/status after N s (0=Manual, 5..60, default 10)
	bool     mdc_sidetone;		// local sidetone chirp when MDC burst completes (default true)
	uint8_t  mdc_tx_level;		// FM TX deviation level (20..90, default 55)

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

	// Per-radio default FM signaling mode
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
	uint16_t id;		// MDC decimal ID (or Tone A dHz for QCII)
	uint16_t extra;		// Tone B dHz for QCII
	uint32_t ms;		// timestamp
} fm_sig_log_t;

// ======================= Radio -> UI Event Mailbox =======================

enum {
	FM_SIG_UI_NONE       = 0,
	FM_SIG_UI_MDC_RX     = 1,
	FM_SIG_UI_QCII_PAGE  = 2,
	FM_SIG_UI_QCII_GROUP = 3,
};

typedef struct {
	uint32_t serial;
	uint8_t  kind;		// FM_SIG_UI_*
	uint8_t  op;		// MDC opcode
	uint8_t  arg;		// MDC arg
	uint16_t id;		// MDC ID or QCII Tone A dHz
	uint16_t extra;		// QCII Tone B dHz
} fm_sig_ui_ev_t;

// Pending autonomous QCII TX request (UI task -> Radio task)
typedef struct {
	uint16_t tone_a_dhz;
	uint16_t tone_b_dhz;
	uint16_t a_ms;
	uint16_t gap_ms;
	uint16_t b_ms;
	uint16_t long_ms;
	uint8_t  fmt;
} fm_sig_qcii_req_t;

// ======================= Public API =======================

void fm_sig_init(void);
fm_sig_cfg_t *fm_sig_cfg(void);
uint8_t fm_sig_qcii_preset_count(void);
void fm_sig_qcii_preset_set_count(uint8_t n);
const qcii_preset_t *fm_sig_qcii_presets(void);
qcii_preset_t *fm_sig_qcii_preset_mut(uint8_t idx);
bool fm_sig_qcii_preset_add(const qcii_preset_t *p);
bool fm_sig_qcii_preset_delete(uint8_t idx);

// Decimal <-> Motorola BCD 4-digit ID helpers (1001 <-> 0x1001)
uint16_t fm_sig_mdc_dec_to_bcd(uint16_t dec);
uint16_t fm_sig_mdc_bcd_to_dec(uint16_t bcd);

// Live MDC RX state (for MDC1200 Console display)
const fm_sig_rx_state_t *fm_sig_rx_state(void);
void fm_sig_rx_record(uint8_t op, uint8_t arg, uint16_t id, uint32_t now_ms);
void fm_sig_rx_clear(void);
void fm_sig_set_console_open(bool open);
bool fm_sig_console_open(void);
void fm_sig_mdc_emg_ack_note(uint16_t id);
uint32_t fm_sig_mdc_emg_ack_serial(void);

// Radio -> UI event mailbox
void fm_sig_post_ui_ev(uint8_t kind, uint8_t op, uint8_t arg, uint16_t id, uint16_t extra);
void fm_sig_get_ui_ev(fm_sig_ui_ev_t *out);
void fm_sig_qcii_arm_req(const fm_sig_qcii_req_t *req);
bool fm_sig_qcii_take_req(fm_sig_qcii_req_t *out);

// Log access
uint8_t fm_sig_log_count(void);
const fm_sig_log_t *fm_sig_log_get(uint8_t idx);
void fm_sig_log_clear(void);
void fm_sig_log_add(uint8_t kind, uint8_t op, uint8_t arg, uint16_t id, uint16_t extra, uint32_t now_ms);

// MDC1200 packet encode/decode (40-bit preamble + 40-bit sync + 112-bit FEC = 192 XOR-precoded MSK symbols)
uint16_t fm_sig_mdc_crc16(const uint8_t *data, size_t len);
size_t fm_sig_mdc_encode_bits(const mdc_pkt_t *pkt, uint8_t *bits_out, size_t max_bits);
bool fm_sig_mdc_decode_bits(const uint8_t *bits_112, mdc_pkt_t *pkt_out);

// 8 kHz PCM MSK TX generator for MDC1200 (supports single & double packets up to 344 bits)
typedef struct {
	uint8_t  bits[360];
	uint16_t bit_count;
	uint16_t bit_idx;
	uint16_t lead_samples;		// 8 kHz silent lead-in samples before bit 0 (40 ms = 320)
	uint16_t tail_samples;		// 8 kHz silent carrier-hold tail samples after last bit (60 ms = 480)
	uint32_t sample_in_bit;
	uint32_t phase_acc;		// Q32 bit-boundary carrier phase (0x00000000 or 0x80000000)
	int16_t  amp;			// peak amplitude (default 16383; HR_C7000 FM TX passes ~250..450)
	bool     active;
} fm_sig_mdc_tx_t;

void fm_sig_mdc_tx_start(fm_sig_mdc_tx_t *tx, const mdc_pkt_t *pkt);
size_t fm_sig_mdc_tx_samples(fm_sig_mdc_tx_t *tx, int16_t *pcm_out, size_t max_samples);

// 8 kHz PCM MSK RX demodulator for MDC1200 (5-phase HPF + peak-normalized 1200/1800 Hz quadrature correlator)
#define FM_SIG_MDC_PHASES 5u

typedef struct {
	uint64_t sync_sr;		// 40-bit shift register of tone decisions
	uint8_t  state;			// 0=hunt sync, 1=collect block 1 (112b), 2=collect block 2 (112b)
	uint8_t  inv;			// 1 if inverted symbol polarity sync matched
	uint8_t  bit_idx;		// 0..111 collected payload bits
	uint8_t  prev_bit;		// running differential XOR state
	uint8_t  bits[14];		// differentially decoded 112 payload bits (packed LSB-first)
	mdc_pkt_t blk1;			// saved Block 1 while collecting Block 2 of a double packet
	uint32_t frac;			// fractional sample accumulator (step 3, threshold 20 => 6.667 samples/bit)
} fm_sig_mdc_rx_phase_t;

typedef struct {
	int32_t  hp_x[2];		// 2-stage 700 Hz high-pass filter state (strips DC + CTCSS)
	int32_t  hp_y[2];
	uint32_t peak12;		// per-tone envelope peak tracker (compensates FM RX de-emphasis)
	uint32_t peak18;
	int16_t  win[7];		// 7-sample sliding window (~1 bit @ 8 kHz)
	uint8_t  win_pos;
	uint8_t  win_fill;
	fm_sig_mdc_rx_phase_t ph[FM_SIG_MDC_PHASES];	// 5 phases spaced by 1.33 samples (1/5 bit)
	uint32_t last_rx_ms;		// duplicate suppression window
	uint32_t last_sig;		// (op << 24) | (arg << 16) | id
} fm_sig_mdc_rx_t;

void fm_sig_mdc_rx_reset(fm_sig_mdc_rx_t *rx);
bool fm_sig_mdc_rx_block(fm_sig_mdc_rx_t *rx, const int16_t *pcm, size_t n, uint32_t now_ms, mdc_pkt_t *pkt_out);

// 8 kHz PCM sine TX generator for Quick Call II
typedef struct {
	uint16_t tone_a_dhz;
	uint16_t tone_b_dhz;
	uint32_t samples_a;
	uint32_t samples_gap;
	uint32_t samples_b;
	uint32_t pos;
	uint32_t phase_acc;
	int16_t  amp;			// peak amplitude (default 16383; HR_C7000 FM TX passes ~250..450)
	bool     active;
} fm_sig_qcii_tx_t;

void fm_sig_qcii_tx_start(fm_sig_qcii_tx_t *tx, uint16_t tone_a_dhz, uint16_t tone_b_dhz,
			  uint16_t a_ms, uint16_t gap_ms, uint16_t b_ms, uint16_t long_ms, uint8_t fmt);
size_t fm_sig_qcii_tx_samples(fm_sig_qcii_tx_t *tx, int16_t *pcm_out, size_t max_samples);

// 8 kHz PCM Goertzel RX detector for Quick Call II (256-sample = 32 ms frames)
#define QCII_RX_FRAME_N 256u

enum {
	QCII_HIT_NONE  = 0,
	QCII_HIT_PAGE  = 1,	// Two-Tone A -> B matched
	QCII_HIT_GROUP = 2,	// Long-Tone Group matched
};

typedef struct {
	int16_t  frame[QCII_RX_FRAME_N];
	uint16_t fill;
	uint8_t  state;			// 0=idle, 1=toneA locked
	uint16_t hit_a;
	uint16_t hit_b;
	uint16_t hit_g;
	uint16_t gap_frames;		// silent/gap frames tolerated between Tone A and Tone B
	uint32_t unmute_until_ms;
	uint32_t cooldown_until_ms;
	bool     unmuted;
} fm_sig_qcii_rx_t;

void fm_sig_qcii_rx_reset(fm_sig_qcii_rx_t *rx);
uint8_t fm_sig_qcii_rx_block(fm_sig_qcii_rx_t *rx, const int16_t *pcm, size_t n, uint32_t now_ms);

// Human-readable MDC opcode label
const char *fm_sig_mdc_op_name(uint8_t op, uint8_t arg);
