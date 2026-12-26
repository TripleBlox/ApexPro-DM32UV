/*
 * Clean-room FM Signaling Engine: MDC1200 (1200-baud MSK) & Quick Call II (Two-Tone)
 */
#include "radio/fm_sig.h"
#include <string.h>

static fm_sig_cfg_t g_cfg = {
	.mdc_own_id       = 1001u,
	.mdc_pretime_ms   = 250u,
	.mdc_bitsync_bits = 40u,
	.mdc_ptt_pause_ms = 0u,
	.mdc_auto_reset_s = 10u,
	.mdc_sidetone     = true,
	.qcii_a_ms        = 1000u,
	.qcii_b_ms        = 3000u,
	.qcii_long_ms     = 4000u,
	.qcii_rx_a_dhz    = 6009u,
	.qcii_rx_b_dhz    = 9281u,
	.qcii_rx_grp_dhz  = 10069u,
};
static fm_sig_log_t g_log[FM_SIG_LOG_MAX];
static uint8_t g_log_n;
static fm_sig_rx_state_t g_rx_state;
static volatile fm_sig_ui_ev_t g_ui_ev;
static volatile bool g_qcii_req_armed;
static volatile bool g_console_open;
static volatile uint8_t g_mdc_tx_inv;	// auto-locks to RX polarity (0: 0=1200/1=1800, 1: 0=1800/1=1200)
static volatile uint8_t g_mdc_last_inv;
static volatile uint8_t g_mdc_last_flip;
static volatile uint8_t g_mdc_last_fec;
static volatile uint32_t g_mdc_emg_ack_serial;
static fm_sig_qcii_req_t g_qcii_req;
static uint8_t g_preset_count = 2u;

static qcii_preset_t g_presets[QCII_PRESETS_MAX] = {
	{ "All Staff",   10069u,    0u, 4000u, 0u, 3000u, 4000u, QCII_PFMT_LONG1 },
	{ "Safety",       6009u, 9281u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 3",     7073u, 9537u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 4",     5691u, 8325u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 5",     6345u, 8810u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 6",     6699u, 9032u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 7",     7468u, 9799u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 8",     5848u, 8555u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 9",     6174u, 9032u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
	{ "Preset 10",    6009u, 9281u, 1000u, 0u, 3000u, 4000u, QCII_PFMT_1_2   },
};

void fm_sig_init(void)
{
	if (g_cfg.mdc_own_id == 0 || g_cfg.mdc_own_id > 9999u)
		g_cfg.mdc_own_id = 1001u;
	if (g_cfg.mdc_pretime_ms > 1000u)
		g_cfg.mdc_pretime_ms = 250u;
	if (g_cfg.mdc_bitsync_bits < 24u || g_cfg.mdc_bitsync_bits > 80u)
		g_cfg.mdc_bitsync_bits = 56u;
	if (g_cfg.mdc_ptt_pause_ms > 1000u)
		g_cfg.mdc_ptt_pause_ms = 0u;
	if (g_cfg.mdc_auto_reset_s > 60u)
		g_cfg.mdc_auto_reset_s = 10u;
	if (g_cfg.mdc_tx_level < 20u || g_cfg.mdc_tx_level > 90u)
		g_cfg.mdc_tx_level = 55u;
	if (g_cfg.qcii_a_ms == 0)
		g_cfg.qcii_a_ms = 1000u;
	if (g_cfg.qcii_b_ms == 0)
		g_cfg.qcii_b_ms = 3000u;
	if (g_cfg.qcii_long_ms == 0)
		g_cfg.qcii_long_ms = 4000u;
	if (g_cfg.qcii_rx_a_dhz == 0)
		g_cfg.qcii_rx_a_dhz = 6009u;
	if (g_cfg.qcii_rx_b_dhz == 0)
		g_cfg.qcii_rx_b_dhz = 9281u;
	if (g_cfg.qcii_rx_grp_dhz == 0)
		g_cfg.qcii_rx_grp_dhz = 10069u;
}

fm_sig_cfg_t *fm_sig_cfg(void) { return &g_cfg; }
uint8_t fm_sig_qcii_preset_count(void) { return g_preset_count; }
void fm_sig_qcii_preset_set_count(uint8_t n) { g_preset_count = n <= QCII_PRESETS_MAX ? n : QCII_PRESETS_MAX; }
const qcii_preset_t *fm_sig_qcii_presets(void) { return g_presets; }
qcii_preset_t *fm_sig_qcii_preset_mut(uint8_t idx)
{
	return &g_presets[idx < QCII_PRESETS_MAX ? idx : 0u];
}

bool fm_sig_qcii_preset_add(const qcii_preset_t *p)
{
	if (p == NULL || g_preset_count >= QCII_PRESETS_MAX)
		return false;
	g_presets[g_preset_count++] = *p;
	return true;
}

bool fm_sig_qcii_preset_delete(uint8_t idx)
{
	if (idx >= g_preset_count)
		return false;
	if (idx + 1u < g_preset_count)
		memmove(&g_presets[idx], &g_presets[idx + 1u], (size_t)(g_preset_count - idx - 1u) * sizeof g_presets[0]);
	g_preset_count--;
	return true;
}

uint16_t fm_sig_mdc_dec_to_bcd(uint16_t dec)
{
	if (dec > 9999u)
		return dec;
	uint16_t d3 = (uint16_t)((dec / 1000u) % 10u);
	uint16_t d2 = (uint16_t)((dec / 100u) % 10u);
	uint16_t d1 = (uint16_t)((dec / 10u) % 10u);
	uint16_t d0 = (uint16_t)(dec % 10u);
	return (uint16_t)((d3 << 12) | (d2 << 8) | (d1 << 4) | d0);
}

uint16_t fm_sig_mdc_bcd_to_dec(uint16_t bcd)
{
	uint16_t n3 = (bcd >> 12) & 0xFu;
	uint16_t n2 = (bcd >> 8) & 0xFu;
	uint16_t n1 = (bcd >> 4) & 0xFu;
	uint16_t n0 = bcd & 0xFu;
	if (n3 <= 9u && n2 <= 9u && n1 <= 9u && n0 <= 9u)
		return (uint16_t)(n3 * 1000u + n2 * 100u + n1 * 10u + n0);
	return bcd;
}

const fm_sig_rx_state_t *fm_sig_rx_state(void) { return &g_rx_state; }

void fm_sig_rx_record(uint8_t op, uint8_t arg, uint16_t id, uint32_t now_ms)
{
	g_rx_state.valid      = true;
	g_rx_state.op         = op;
	g_rx_state.arg        = arg;
	g_rx_state.id         = id;
	g_rx_state.rx_inv     = g_mdc_last_inv;
	g_rx_state.rx_flip    = g_mdc_last_flip;
	g_rx_state.rx_bad_fec = g_mdc_last_fec;
	g_rx_state.ms         = now_ms;
	fm_sig_log_add(FM_LOG_MDC_RX, op, arg, id, 0, now_ms);
}

void fm_sig_rx_clear(void)
{
	memset(&g_rx_state, 0, sizeof g_rx_state);
}

void fm_sig_set_console_open(bool open)
{
	g_console_open = open;
}

bool fm_sig_console_open(void)
{
	return g_console_open;
}

void fm_sig_mdc_emg_ack_note(uint16_t id)
{
	(void)id;
	g_mdc_emg_ack_serial = g_mdc_emg_ack_serial + 1u;
}

uint32_t fm_sig_mdc_emg_ack_serial(void)
{
	return g_mdc_emg_ack_serial;
}

void fm_sig_post_ui_ev(uint8_t kind, uint8_t op, uint8_t arg, uint16_t id, uint16_t extra)
{
	g_ui_ev.kind  = kind;
	g_ui_ev.op    = op;
	g_ui_ev.arg   = arg;
	g_ui_ev.id    = id;
	g_ui_ev.extra = extra;
	__sync_synchronize();
	g_ui_ev.serial = g_ui_ev.serial + 1u;
}

void fm_sig_get_ui_ev(fm_sig_ui_ev_t *out)
{
	if (out == NULL)
		return;
	uint32_t s = g_ui_ev.serial;
	__sync_synchronize();
	out->kind   = g_ui_ev.kind;
	out->op     = g_ui_ev.op;
	out->arg    = g_ui_ev.arg;
	out->id     = g_ui_ev.id;
	out->extra  = g_ui_ev.extra;
	out->serial = s;
}

void fm_sig_qcii_arm_req(const fm_sig_qcii_req_t *req)
{
	if (req == NULL)
		return;
	g_qcii_req = *req;
	__sync_synchronize();
	g_qcii_req_armed = true;
}

bool fm_sig_qcii_take_req(fm_sig_qcii_req_t *out)
{
	if (!g_qcii_req_armed)
		return false;
	if (out != NULL)
		*out = g_qcii_req;
	g_qcii_req_armed = false;
	return true;
}

uint8_t fm_sig_log_count(void) { return g_log_n; }

const fm_sig_log_t *fm_sig_log_get(uint8_t idx)
{
	if (idx >= g_log_n)
		return NULL;
	return &g_log[idx];
}

void fm_sig_log_clear(void) { g_log_n = 0; }

void fm_sig_log_add(uint8_t kind, uint8_t op, uint8_t arg, uint16_t id, uint16_t extra, uint32_t now_ms)
{
	if (g_log_n < FM_SIG_LOG_MAX)
		g_log_n++;
	if (g_log_n > 1u)
		memmove(&g_log[1], &g_log[0], (size_t)(g_log_n - 1u) * sizeof g_log[0]);
	g_log[0].kind  = kind;
	g_log[0].op    = op;
	g_log[0].arg   = arg;
	g_log[0].id    = id;
	g_log[0].extra = extra;
	g_log[0].ms    = now_ms;
}

// ======================= MDC1200 CRC-16 (CCITT-reversed, poly 0x8408, XorOut 0xFFFF) =======================

uint16_t fm_sig_mdc_crc16(const uint8_t *data, size_t len)
{
	uint16_t crc = 0;
	for (size_t i = 0; i < len; i++) {
		crc ^= data[i];
		for (int b = 0; b < 8; b++) {
			if (crc & 1u)
				crc = (uint16_t)((crc >> 1) ^ 0x8408u);
			else
				crc >>= 1;
		}
	}
	return (uint16_t)(crc ^ 0xFFFFu);
}

// ======================= MDC1200 FEC + 7x16 Interleaver + XOR Precoding =======================
// Standard public MDC1200 frame (Motorola US4635299):
//   Configurable bit-sync preamble (default 40 bits of 0 -> continuous 1200 Hz after XOR precoding)
//   + 40-bit sync word (0x07 0x09 0x2A 0x44 0x6F MSB-first -> 0x048DBF6658 after XOR precoding)
//   + 112-bit FEC payload (56 raw bits: [op, arg, id_hi, id_lo, crc_lo, crc_hi, 0x00])
//   Rate-1/2 systematic + parity FEC (csr[0]^csr[2]^csr[5]^csr[6], mask 0x65),
//   interleaved on_air[row * 16 + col] = coded[col * 7 + row], XOR-precoded into MSK symbols.

static void mdc_encode_block(uint8_t op, uint8_t arg, uint16_t id, uint8_t *out_112)
{
	uint16_t wire_id = fm_sig_mdc_dec_to_bcd(id);
	uint8_t raw[7];
	raw[0] = op;
	raw[1] = arg;
	raw[2] = (uint8_t)(wire_id >> 8);
	raw[3] = (uint8_t)(wire_id & 0xFFu);
	uint16_t crc = fm_sig_mdc_crc16(raw, 4u);
	raw[4] = (uint8_t)(crc & 0xFFu);
	raw[5] = (uint8_t)(crc >> 8);
	raw[6] = 0x00u;

	// Rate-1/2 systematic + parity FEC (56 data bits -> 112 coded bits)
	// Standard MDC1200 7-bit shift register parity: csr[0] ^ csr[2] ^ csr[5] ^ csr[6] (mask 0x65)
	uint8_t coded[112];
	uint8_t sr = 0;
	for (int i = 0; i < 56; i++) {
		uint8_t bit = (raw[i / 8] >> (i & 7)) & 1u;
		sr = (uint8_t)(((sr << 1) | bit) & 0x7Fu);
		uint8_t p = (uint8_t)(__builtin_parity(sr & 0x65u));
		coded[i]      = bit;
		coded[56 + i] = p;
	}

	// Standard MDC1200 interleaver: on_air[row * 16 + col] = coded[col * 7 + row]
	size_t idx = 0;
	for (int row = 0; row < 7; row++) {
		for (int col = 0; col < 16; col++) {
			out_112[idx++] = coded[col * 7 + row];
		}
	}
}

size_t fm_sig_mdc_encode_bits(const mdc_pkt_t *pkt, uint8_t *bits_out, size_t max_bits)
{
	uint8_t bs = g_cfg.mdc_bitsync_bits;
	if (bs < 24u || bs > 80u)
		bs = 40u;
	bs = (uint8_t)(bs & ~3u);	// multiple of 4 so bit-sync ends cleanly with prev=0
	size_t payload_bits = pkt->is_double ? 224u : 112u;
	size_t total = (size_t)bs + 40u + payload_bits;
	if (max_bits < total)
		return 0;

	uint8_t data_bits[360];
	size_t out = 0;
	// Standard Motorola MDC1200 bit-sync leader matching Kaufman mdc_encode.c (7 x 0x55 = 56 bits):
	// Alternating 0,1,0,1... (0x55 bytes) pre-XOR -> continuous 1800 Hz MSK on air, ending on bit=1
	// so 0x07092A446F XORs to exact 0x848DBF6658 (first sync bit = 1800 Hz, matching Motorola/mdc_encode.c).
	for (uint8_t i = 0; i < bs; i++)
		data_bits[out++] = (uint8_t)(i & 1u);
	// 40-bit MDC1200 sync word (MSB-first per byte: 0x07092A446F -> 0x848DBF6658 after XOR from prev=1)
	static const uint8_t sync[5] = { 0x07u, 0x09u, 0x2Au, 0x44u, 0x6Fu };
	for (int i = 0; i < 40; i++)
		data_bits[out++] = (sync[i / 8] >> (7 - (i & 7))) & 1u;
	// Block 1 (112 bits)
	mdc_encode_block(pkt->op, pkt->arg, pkt->id, &data_bits[out]);
	out += 112u;
	// Optional Block 2 (112 bits) for double-packet commands (Call Alert 0x35/0x89, SelCall 0x35/0x80)
	if (pkt->is_double) {
		mdc_encode_block(pkt->op2, pkt->arg2, pkt->id2, &data_bits[out]);
		out += 112u;
	}

	// Differential XOR precoding (starting from prev=1 so bit 0 of 0x55 -> 0^1 = 1 = 1800 Hz)
	uint8_t prev = 1;
	for (size_t i = 0; i < out; i++) {
		bits_out[i] = (uint8_t)(data_bits[i] ^ prev);
		prev = data_bits[i];
	}
	return out;
}

static bool mdc_check_raw(const uint8_t coded[112], mdc_pkt_t *pkt_out)
{
	uint8_t raw[7] = { 0 };
	for (int i = 0; i < 56; i++) {
		if (coded[i])
			raw[i / 8] |= (uint8_t)(1u << (i & 7));
	}
	uint16_t rx_crc = (uint16_t)raw[4] | ((uint16_t)raw[5] << 8);
	if (rx_crc != fm_sig_mdc_crc16(raw, 4u))
		return false;
	pkt_out->op  = raw[0];
	pkt_out->arg = raw[1];
	uint16_t wire_id = (uint16_t)((uint16_t)raw[2] << 8) | raw[3];
	pkt_out->id = fm_sig_mdc_bcd_to_dec(wire_id);
	return true;
}

static bool mdc_decode_coded(uint8_t coded[112], mdc_pkt_t *pkt_out)
{
	if (mdc_check_raw(coded, pkt_out))
		return true;

	// Single-bit FEC-assisted error correction on the 48 data+CRC bits
	for (int flip = 0; flip < 48; flip++) {
		coded[flip] ^= 1u;
		if (mdc_check_raw(coded, pkt_out)) {
			// Verify parity consistency (csr[0]^csr[2]^csr[5]^csr[6], mask 0x65)
			uint8_t sr = 0;
			int bad_p = 0;
			for (int i = 0; i < 56; i++) {
				sr = (uint8_t)(((sr << 1) | coded[i]) & 0x7Fu);
				if ((uint8_t)__builtin_parity(sr & 0x65u) != coded[56 + i])
					bad_p++;
			}
			if (bad_p <= 4)
				return true;
		}
		coded[flip] ^= 1u;
	}
	return false;
}

static uint8_t mdc_count_bad_fec(const uint8_t coded[112])
{
	uint8_t sr = 0, bad = 0;
	for (int i = 0; i < 56; i++) {
		sr = (uint8_t)(((sr << 1) | coded[i]) & 0x7Fu);
		if ((uint8_t)__builtin_parity(sr & 0x65u) != coded[56 + i])
			bad++;
	}
	return bad;
}

bool fm_sig_mdc_decode_bits(const uint8_t *bits_112, mdc_pkt_t *pkt_out)
{
	uint8_t coded[112];
	// Standard MDC1200 deinterleaver: coded[col * 7 + row] = on_air[row * 16 + col]
	for (int col = 0; col < 16; col++) {
		for (int row = 0; row < 7; row++) {
			coded[col * 7 + row] = bits_112[row * 16 + col] & 1u;
		}
	}
	if (mdc_decode_coded(coded, pkt_out)) {
		g_mdc_last_flip = 0u;
		g_mdc_last_fec  = mdc_count_bad_fec(coded);
		return true;
	}
	// Fallback: try bit-inverted payload in case sync started from inverted XOR polarity
	for (int i = 0; i < 112; i++)
		coded[i] ^= 1u;
	if (mdc_decode_coded(coded, pkt_out)) {
		g_mdc_last_flip = 1u;
		g_mdc_last_fec  = mdc_count_bad_fec(coded);
		return true;
	}
	return false;
}

// ======================= Interpolated 64-entry Quarter-Wave Sine LUT (15-bit) =======================

static int16_t sin_q32(uint32_t phase)
{
	static const int16_t qsin[65] = {
		    0,   804,  1608,  2410,  3212,  4011,  4808,  5602,
		 6393,  7179,  7962,  8739,  9512, 10278, 11039, 11793,
		12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530,
		18204, 18868, 19519, 20159, 20787, 21403, 22005, 22594,
		23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790,
		27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956,
		30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971,
		32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757,
		32767
	};
	uint32_t q    = phase >> 30;			// quadrant 0..3
	uint32_t pos  = (phase & 0x3FFFFFFFu);		// 0 .. 2^30 - 1 within quadrant
	if (q & 1u)
		pos = 0x40000000u - pos;		// mirror descending quadrant
	uint32_t p    = pos >> 24;			// 0..64
	int32_t v;
	if (p >= 64u) {
		v = qsin[64];
	} else {
		uint32_t frac = (pos >> 16) & 0xFFu;	// 8-bit linear interpolation
		v = qsin[p] + (((int32_t)(qsin[p + 1u] - qsin[p]) * (int32_t)frac) >> 8);
	}
	return (q & 2u) ? (int16_t)-v : (int16_t)v;
}

// ======================= MDC1200 1200-baud MSK PCM TX (8 kHz) =======================

void fm_sig_mdc_tx_start(fm_sig_mdc_tx_t *tx, const mdc_pkt_t *pkt)
{
	memset(tx, 0, sizeof *tx);
	tx->bit_count    = (uint16_t)fm_sig_mdc_encode_bits(pkt, tx->bits, sizeof tx->bits);
	tx->lead_samples = 320u;	// 40 ms clean muted lead-in before bit-sync (strips EOT mic/feedback tail)
	tx->tail_samples = 480u;	// 60 ms silent carrier hold after last bit (prevents squelch crash clipping tail)
	tx->amp          = 16383;
	tx->active       = tx->bit_count > 0;
}

size_t fm_sig_mdc_tx_samples(fm_sig_mdc_tx_t *tx, int16_t *pcm_out, size_t max_samples)
{
	if (!tx->active)
		return 0;
	int32_t amp = tx->amp > 0 ? tx->amp : 16383;
	// Exact analytical coherent MSK at 8000 Hz (20/3 samples per 1200-baud bit):
	//   sample_in_bit tracks exact fractional bit position rem/20 (rem = 0..19).
	//   phase_acc holds exact bit-boundary carrier phase (0x00000000 = 0 deg, 0x80000000 = 180 deg).
	//   1200 Hz (sym 0): 1.0 cycle/bit -> rem * (2^32 / 20)       = rem * 214748365u, boundary += 0 deg
	//   1800 Hz (sym 1): 1.5 cycle/bit -> rem * (1.5 * 2^32 / 20) = rem * 322122547u, boundary ^= 180 deg
	// Eliminates the +/-144 deg quantized-step phase drift that broke coherent Motorola/stock MSK receivers.
	uint8_t inv = g_mdc_tx_inv & 1u;
	// Equal amplitude on both 1200 Hz and 1800 Hz (matches Motorola / Kaufman mdc_encode.c)
	size_t n = 0;
	while (n < max_samples && tx->lead_samples > 0u) {
		pcm_out[n++] = 0;
		tx->lead_samples--;
	}
	while (n < max_samples && tx->bit_idx < tx->bit_count) {
		bool is18 = ((tx->bits[tx->bit_idx] ^ inv) != 0u);
		uint32_t p = tx->phase_acc + tx->sample_in_bit * (is18 ? 322122547u : 214748365u);
		pcm_out[n++] = (int16_t)(((int32_t)sin_q32(p) * amp) >> 15);
		tx->sample_in_bit += 3u;
		if (tx->sample_in_bit >= 20u) {
			tx->sample_in_bit -= 20u;
			if (is18)
				tx->phase_acc ^= 0x80000000u;
			tx->bit_idx++;
		}
	}
	if (tx->bit_idx >= tx->bit_count) {
		while (n < max_samples && tx->tail_samples > 0u) {
			pcm_out[n++] = 0;
			tx->tail_samples--;
		}
		if (tx->tail_samples == 0u)
			tx->active = false;
	}
	return n;
}

// ======================= MDC1200 1200-baud MSK PCM RX Demodulator (8 kHz) =======================

// 7-sample quadrature matched filters at 8000 Hz (Q10: scale = 1024):
// 1200 Hz: cos/sin(2*pi*1200*k/8000), k = 0..6
// 1800 Hz: cos/sin(2*pi*1800*k/8000), k = 0..6
static const int16_t k_c12[7] = {  1024,   602,  -316,  -974,  -828,     0,   828 };
static const int16_t k_s12[7] = {     0,   828,   974,   316,  -602, -1024,  -602 };
static const int16_t k_c18[7] = {  1024,   160,  -974,  -465,   828,   724,  -602 };
static const int16_t k_s18[7] = {     0,  1011,   316,  -912,  -602,   724,   828 };

// XOR-precoded 40-bit sync word for 0x07092A446F (preceded by 0): 0x048DBF6658
#define MDC_SYNC_XOR  0x048DBF6658ULL
#define MDC_SYNC_MASK 0xFFFFFFFFFFULL

void fm_sig_mdc_rx_reset(fm_sig_mdc_rx_t *rx)
{
	memset(rx, 0, sizeof *rx);
	// Stagger the 5 bit-timing phases evenly across the 20-unit (6.67 sample) bit period
	for (uint32_t p = 0; p < FM_SIG_MDC_PHASES; p++)
		rx->ph[p].frac = p * 4u;
}

static uint8_t popcount40(uint64_t x)
{
	return (uint8_t)__builtin_popcountll(x & MDC_SYNC_MASK);
}

static uint32_t mdc_mag(int32_t i, int32_t q)
{
	uint32_t a = (uint32_t)(i < 0 ? -i : i), b = (uint32_t)(q < 0 ? -q : q);
	uint32_t hi = a > b ? a : b, lo = a > b ? b : a;
	uint32_t m = hi - (hi >> 3) + (lo >> 1);
	return m > hi ? m : hi;
}

bool fm_sig_mdc_rx_block(fm_sig_mdc_rx_t *rx, const int16_t *pcm, size_t n, uint32_t now_ms, mdc_pkt_t *pkt_out)
{
	if (rx == NULL || pcm == NULL || n == 0)
		return false;
	if (rx->ph[1].frac == 0u && rx->ph[2].frac == 0u) {
		for (uint32_t p = 0; p < FM_SIG_MDC_PHASES; p++)
			rx->ph[p].frac = p * 4u;
	}

	bool found = false;
	for (size_t i = 0; i < n; i++) {
		// 2-stage 700 Hz high-pass filter (hp_a = 21130 in Q15 @ 8 kHz): strips DC offset & CTCSS
		int32_t x = pcm[i];
		for (int k = 0; k < 2; k++) {
			int32_t y = (int32_t)(((int64_t)21130 * (rx->hp_y[k] + x - rx->hp_x[k])) >> 15);
			rx->hp_x[k] = x;
			rx->hp_y[k] = y;
			x = y;
		}
		if (x > 32767) x = 32767;
		else if (x < -32768) x = -32768;

		rx->win[rx->win_pos] = (int16_t)x;
		rx->win_pos = (uint8_t)((rx->win_pos + 1u) % 7u);
		if (rx->win_fill < 7u) {
			rx->win_fill++;
			continue;
		}

		// Check if any of the 5 timing phases triggers on this sample
		bool need_corr = false;
		for (uint32_t p = 0; p < FM_SIG_MDC_PHASES; p++) {
			rx->ph[p].frac += 3u;
			if (rx->ph[p].frac >= 20u)
				need_corr = true;
		}
		if (!need_corr)
			continue;

		// Compute 1200 Hz vs 1800 Hz quadrature magnitudes on the 7-sample window
		int32_t i12 = 0, q12 = 0, i18 = 0, q18 = 0;
		uint8_t idx = rx->win_pos;	// oldest sample in window
		for (int k = 0; k < 7; k++) {
			int32_t s = rx->win[idx] >> 3;
			i12 += s * k_c12[k];
			q12 += s * k_s12[k];
			i18 += s * k_c18[k];
			q18 += s * k_s18[k];
			idx = (uint8_t)(idx + 1u);
			if (idx >= 7u) idx = 0u;
		}
		i12 >>= 10; q12 >>= 10; i18 >>= 10; q18 >>= 10;
		uint32_t m12 = mdc_mag(i12, q12);
		uint32_t m18 = mdc_mag(i18, q18);

		// Per-tone peak tracking normalizes FM RX de-emphasis tilt (1800 Hz weaker than 1200 Hz)
		rx->peak12 -= rx->peak12 >> 7;
		if (m12 > rx->peak12) rx->peak12 = m12;
		rx->peak18 -= rx->peak18 >> 7;
		if (m18 > rx->peak18) rx->peak18 = m18;
		uint32_t p12 = rx->peak12;
		uint32_t p18 = rx->peak18;
		if (p12 < p18 / 3u) p12 = p18 / 3u;
		if (p18 < p12 / 3u) p18 = p12 / 3u;
		if (p12 < 16u) p12 = 16u;
		if (p18 < 16u) p18 = 16u;
		uint8_t sym = ((uint64_t)m18 * p12 > (uint64_t)m12 * p18) ? 1u : 0u;

		for (uint32_t p = 0; p < FM_SIG_MDC_PHASES; p++) {
			fm_sig_mdc_rx_phase_t *ph = &rx->ph[p];
			if (ph->frac < 20u)
				continue;
			ph->frac -= 20u;

			if (ph->state == 0u) {
				ph->sync_sr = ((ph->sync_sr << 1) | sym) & MDC_SYNC_MASK;
				// Check both direct and inverted symbol polarity, plus bit-0 ambiguity
				uint64_t inv_sync = (~MDC_SYNC_XOR) & MDC_SYNC_MASK;
				uint8_t d0 = popcount40(ph->sync_sr ^ MDC_SYNC_XOR);
				uint8_t d1 = popcount40(ph->sync_sr ^ (MDC_SYNC_XOR ^ (1ULL << 39)));
				uint8_t i0 = popcount40(ph->sync_sr ^ inv_sync);
				uint8_t i1 = popcount40(ph->sync_sr ^ (inv_sync ^ (1ULL << 39)));
				if (d0 <= 4u || d1 <= 4u) {
					ph->state    = 1u;
					ph->inv      = 0u;
					ph->bit_idx  = 0u;
					ph->prev_bit = 1u;	// last bit of 0x6F (0110 1111) is 1
					memset(ph->bits, 0, sizeof ph->bits);
				} else if (i0 <= 4u || i1 <= 4u) {
					ph->state    = 1u;
					ph->inv      = 1u;
					ph->bit_idx  = 0u;
					ph->prev_bit = 1u;
					memset(ph->bits, 0, sizeof ph->bits);
				}
			} else {
				uint8_t s = (uint8_t)(sym ^ ph->inv);
				uint8_t bit = (uint8_t)(ph->prev_bit ^ s);
				ph->prev_bit = bit;
				if (bit)
					ph->bits[ph->bit_idx >> 3] |= (uint8_t)(1u << (ph->bit_idx & 7u));
				ph->bit_idx++;
				if (ph->bit_idx >= 112u) {
					uint8_t unpacked[112];
					for (int b = 0; b < 112; b++)
						unpacked[b] = (ph->bits[b >> 3] >> (b & 7)) & 1u;
					mdc_pkt_t pkt;
					memset(&pkt, 0, sizeof pkt);
					if (ph->state == 1u) {
						if (fm_sig_mdc_decode_bits(unpacked, &pkt)) {
							g_mdc_tx_inv   = ph->inv;	// auto-lock TX polarity to real peer radio
							g_mdc_last_inv = ph->inv;
							if (pkt.op == MDC_OP_CALL_ALERT) {
								// Double-packet command (Call Alert / SelCall): collect Block 2
								ph->blk1    = pkt;
								ph->state   = 2u;
								ph->bit_idx = 0u;
								memset(ph->bits, 0, sizeof ph->bits);
								continue;
							}
							ph->state   = 0u;
							ph->sync_sr = 0u;
							uint32_t sig = ((uint32_t)pkt.op << 24) | ((uint32_t)pkt.arg << 16) | pkt.id;
							if (sig != rx->last_sig || (uint32_t)(now_ms - rx->last_rx_ms) >= 250u) {
								rx->last_sig   = sig;
								rx->last_rx_ms = now_ms;
								if (pkt_out != NULL)
									*pkt_out = pkt;
								found = true;
								for (uint32_t q = 0; q < FM_SIG_MDC_PHASES; q++) {
									rx->ph[q].state   = 0u;
									rx->ph[q].sync_sr = 0u;
								}
							}
						} else {
							ph->state   = 0u;
							ph->sync_sr = 0u;
						}
					} else {
						// Block 2 of double-packet command
						ph->state   = 0u;
						ph->sync_sr = 0u;
						mdc_pkt_t out = ph->blk1;
						if (fm_sig_mdc_decode_bits(unpacked, &pkt)) {
							out.is_double = true;
							out.op2  = pkt.op;
							out.arg2 = pkt.arg;
							out.id2  = pkt.id;
						}
						uint32_t sig = ((uint32_t)out.op << 24) | ((uint32_t)out.arg << 16) | out.id;
						if (sig != rx->last_sig || (uint32_t)(now_ms - rx->last_rx_ms) >= 250u) {
							rx->last_sig   = sig;
							rx->last_rx_ms = now_ms;
							if (pkt_out != NULL)
								*pkt_out = out;
							found = true;
							for (uint32_t q = 0; q < FM_SIG_MDC_PHASES; q++) {
								rx->ph[q].state   = 0u;
								rx->ph[q].sync_sr = 0u;
							}
						}
					}
				}
			}
		}
	}
	return found;
}

// ======================= Quick Call II Sine PCM TX (8 kHz) =======================

void fm_sig_qcii_tx_start(fm_sig_qcii_tx_t *tx, uint16_t tone_a_dhz, uint16_t tone_b_dhz,
			  uint16_t a_ms, uint16_t gap_ms, uint16_t b_ms, uint16_t long_ms, uint8_t fmt)
{
	memset(tx, 0, sizeof *tx);
	if (fmt == QCII_PFMT_LONG1) {
		uint32_t lms = a_ms > 0 ? a_ms : (long_ms > 0 ? long_ms : 4000u);
		tx->tone_a_dhz  = tone_a_dhz;
		tx->tone_b_dhz  = 0u;
		tx->samples_a   = lms * 8u;
		tx->samples_gap = 0u;
		tx->samples_b   = 0u;
	} else if (fmt == QCII_PFMT_LONG2) {
		uint32_t lms = b_ms > 0 ? b_ms : (long_ms > 0 ? long_ms : 4000u);
		tx->tone_a_dhz  = tone_b_dhz != 0 ? tone_b_dhz : tone_a_dhz;
		tx->tone_b_dhz  = 0u;
		tx->samples_a   = lms * 8u;
		tx->samples_gap = 0u;
		tx->samples_b   = 0u;
	} else {
		uint32_t ams = a_ms > 0 ? a_ms : 1000u;
		uint32_t bms = b_ms > 0 ? b_ms : 3000u;
		tx->tone_a_dhz  = tone_a_dhz;
		tx->tone_b_dhz  = tone_b_dhz;
		tx->samples_a   = ams * 8u;
		tx->samples_gap = (uint32_t)gap_ms * 8u;
		tx->samples_b   = tone_b_dhz != 0 ? (bms * 8u) : 0u;
	}
	tx->amp    = 16383;
	tx->active = tx->tone_a_dhz > 0;
}

static uint32_t dhz_to_q32_step(uint16_t dhz)
{
	return (uint32_t)(((uint64_t)dhz << 32) / 80000u);
}

size_t fm_sig_qcii_tx_samples(fm_sig_qcii_tx_t *tx, int16_t *pcm_out, size_t max_samples)
{
	if (!tx->active)
		return 0;
	int32_t amp = tx->amp > 0 ? tx->amp : 16383;
	uint32_t end_gap = tx->samples_a + tx->samples_gap;
	uint32_t total   = end_gap + tx->samples_b;
	uint32_t step_a  = dhz_to_q32_step(tx->tone_a_dhz);
	uint32_t step_b  = dhz_to_q32_step(tx->tone_b_dhz);
	size_t n = 0;
	while (n < max_samples && tx->pos < total) {
		if (tx->pos < tx->samples_a) {
			pcm_out[n++] = (int16_t)(((int32_t)sin_q32(tx->phase_acc) * amp) >> 15);
			tx->phase_acc += step_a;
		} else if (tx->pos < end_gap) {
			pcm_out[n++] = 0;
		} else {
			pcm_out[n++] = (int16_t)(((int32_t)sin_q32(tx->phase_acc) * amp) >> 15);
			tx->phase_acc += step_b;
		}
		tx->pos++;
	}
	if (tx->pos >= total)
		tx->active = false;
	return n;
}

// ======================= Quick Call II Goertzel RX Detector =======================

void fm_sig_qcii_rx_reset(fm_sig_qcii_rx_t *rx)
{
	memset(rx, 0, sizeof *rx);
}

static int64_t goertzel_power(const int16_t *pcm, size_t n, uint16_t dhz)
{
	if (dhz == 0 || n == 0)
		return 0;
	// 2 * cos(2*pi*f/fs) in Q14 (sin_q32 returns Q15 cos -> same numerical value as 2*cos in Q14!)
	uint32_t step = dhz_to_q32_step(dhz);
	int32_t coeff = sin_q32(step + 0x40000000u);
	int32_t s1 = 0, s2 = 0;
	for (size_t i = 0; i < n; i++) {
		int32_t s0 = (int32_t)(pcm[i] >> 4) + (int32_t)(((int64_t)coeff * s1) >> 14) - s2;
		s2 = s1;
		s1 = s0;
	}
	return (int64_t)s1 * s1 + (int64_t)s2 * s2 - (((int64_t)coeff * s1 * s2) >> 14);
}

static uint8_t qcii_eval_frame(fm_sig_qcii_rx_t *rx, const int16_t *pcm, uint32_t now_ms)
{
	// Auto-reset timer for Pager Mute
	if (rx->unmuted && rx->unmute_until_ms != 0 && (int32_t)(now_ms - rx->unmute_until_ms) >= 0) {
		rx->unmuted = false;
		rx->unmute_until_ms = 0;
		rx->state = 0;
		rx->hit_a = rx->hit_b = rx->hit_g = rx->gap_frames = 0;
	}
	if (rx->cooldown_until_ms != 0 && (int32_t)(now_ms - rx->cooldown_until_ms) < 0)
		return QCII_HIT_NONE;

	int64_t e_tot = 0;
	for (size_t i = 0; i < QCII_RX_FRAME_N; i++) {
		int32_t v = pcm[i] >> 4;
		e_tot += (int64_t)v * v;
	}
	if (e_tot < 2000) {
		// Silence / gap between Tone A and Tone B
		rx->hit_g = 0;
		if (rx->state == 1u) {
			if (++rx->gap_frames > 18u) {	// up to ~576 ms gap tolerated
				rx->state = 0;
				rx->hit_a = rx->hit_b = rx->gap_frames = 0;
			}
		} else {
			rx->hit_a = 0;
		}
		return QCII_HIT_NONE;
	}

	int64_t pa = goertzel_power(pcm, QCII_RX_FRAME_N, g_cfg.qcii_rx_a_dhz);
	int64_t pb = goertzel_power(pcm, QCII_RX_FRAME_N, g_cfg.qcii_rx_b_dhz);
	int64_t pg = goertzel_power(pcm, QCII_RX_FRAME_N, g_cfg.qcii_rx_grp_dhz);
	// Pure sine produces P ~= (N/2) * e_tot; require >= 25% of theoretical pure tone (N/8)
	int64_t thresh = (e_tot * (int64_t)QCII_RX_FRAME_N) >> 3;

	bool hit_a = g_cfg.qcii_rx_a_dhz != 0 && pa > thresh && pa >= pb && pa >= pg;
	bool hit_b = g_cfg.qcii_rx_b_dhz != 0 && pb > thresh && pb > pa && pb >= pg;
	bool hit_g = g_cfg.qcii_rx_grp_dhz != 0 && pg > thresh && pg > pa && pg > pb;

	if (hit_g) {
		rx->hit_g++;
		rx->hit_a = rx->hit_b = 0;
		rx->state = 0;
		// 45 frames * 32 ms = ~1.44 s sustained long tone
		if (rx->hit_g >= 45u) {
			rx->hit_g = 0;
			rx->unmuted = true;
			rx->cooldown_until_ms = now_ms + 3000u;
			if (g_cfg.qcii_reset == QCII_RST_15S) rx->unmute_until_ms = now_ms + 15000u;
			else if (g_cfg.qcii_reset == QCII_RST_30S) rx->unmute_until_ms = now_ms + 30000u;
			fm_sig_log_add(FM_LOG_QCII_RX, QCII_FMT_LONG, 0, g_cfg.qcii_rx_grp_dhz, 0, now_ms);
			return QCII_HIT_GROUP;
		}
		return QCII_HIT_NONE;
	}
	rx->hit_g = 0;

	if (rx->state == 0u) {
		if (hit_a) {
			if (++rx->hit_a >= 6u) {	// ~192 ms Tone A confirmed (works for 400 ms & 1000 ms)
				rx->state = 1u;
				rx->hit_b = 0;
				rx->gap_frames = 0;
			}
		} else {
			rx->hit_a = 0;
		}
	} else if (rx->state == 1u) {
		if (hit_b) {
			rx->gap_frames = 0;
			if (++rx->hit_b >= 10u) {	// ~320 ms Tone B confirmed (works for 800 ms & 3000 ms)
				rx->state = 0u;
				rx->hit_a = rx->hit_b = rx->gap_frames = 0;
				rx->unmuted = true;
				rx->cooldown_until_ms = now_ms + 3000u;
				if (g_cfg.qcii_reset == QCII_RST_15S) rx->unmute_until_ms = now_ms + 15000u;
				else if (g_cfg.qcii_reset == QCII_RST_30S) rx->unmute_until_ms = now_ms + 30000u;
				fm_sig_log_add(FM_LOG_QCII_RX, QCII_FMT_1_3, 0, g_cfg.qcii_rx_a_dhz, g_cfg.qcii_rx_b_dhz, now_ms);
				return QCII_HIT_PAGE;
			}
		} else if (hit_a) {
			// Still inside Tone A
			rx->hit_b = 0;
			rx->gap_frames = 0;
		} else {
			if (++rx->gap_frames > 18u) {
				rx->state = 0u;
				rx->hit_a = rx->hit_b = rx->gap_frames = 0;
			}
		}
	}
	return QCII_HIT_NONE;
}

uint8_t fm_sig_qcii_rx_block(fm_sig_qcii_rx_t *rx, const int16_t *pcm, size_t n, uint32_t now_ms)
{
	if (g_cfg.qcii_rx_mode == QCII_RX_OFF || rx == NULL || pcm == NULL || n == 0)
		return QCII_HIT_NONE;
	uint8_t hit = QCII_HIT_NONE;
	size_t off = 0;
	while (off < n) {
		size_t need = QCII_RX_FRAME_N - rx->fill;
		size_t take = (n - off < need) ? (n - off) : need;
		memcpy(&rx->frame[rx->fill], &pcm[off], take * sizeof(int16_t));
		rx->fill = (uint16_t)(rx->fill + take);
		off += take;
		if (rx->fill >= QCII_RX_FRAME_N) {
			rx->fill = 0;
			uint8_t r = qcii_eval_frame(rx, rx->frame, now_ms);
			if (r != QCII_HIT_NONE)
				hit = r;
		}
	}
	return hit;
}

const char *fm_sig_mdc_op_name(uint8_t op, uint8_t arg)
{
	switch (op) {
	case MDC_OP_EMG:        return (arg & 0x80u) ? "Emergency" : "Emg Cancel";
	case MDC_OP_PTT_ID:     return (arg & 0x80u) ? "PTT ID (Pre)" : "PTT ID (Post)";
	case MDC_OP_ACK:        return (arg == 0x89u) ? "Call Alert ACK" : "ACK";
	case MDC_OP_STATUS:     return "Status";
	case MDC_OP_STUN:       return (arg == MDC_ARG_REVIVE) ? "Revive" : "Stun";
	case MDC_OP_CALL_ALERT: return (arg == MDC_ARG_SELCALL) ? "SelCall" : "Call Alert";
	case MDC_OP_RADIO_CHK:  return "Radio Check";
	default:                return "MDC Pkt";
	}
}
