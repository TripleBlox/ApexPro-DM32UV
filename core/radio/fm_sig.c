/*
 * Clean-room FM Signaling Engine: MDC1200 (1200-baud MSK) & Quick Call II (Two-Tone)
 */
#include "radio/fm_sig.h"
#include <string.h>

static fm_sig_cfg_t g_cfg;
static fm_sig_log_t g_log[FM_SIG_LOG_MAX];
static uint8_t g_log_n;
static fm_sig_rx_state_t g_rx_state;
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

const fm_sig_rx_state_t *fm_sig_rx_state(void) { return &g_rx_state; }

void fm_sig_rx_record(uint8_t op, uint8_t arg, uint16_t id, uint32_t now_ms)
{
	g_rx_state.valid = true;
	g_rx_state.op    = op;
	g_rx_state.arg   = arg;
	g_rx_state.id    = id;
	g_rx_state.ms    = now_ms;
	fm_sig_log_add(FM_LOG_MDC_RX, op, arg, id, 0, now_ms);
}

void fm_sig_rx_clear(void)
{
	memset(&g_rx_state, 0, sizeof g_rx_state);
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

// ======================= MDC1200 CRC-16 (CCITT-reversed, poly 0x8408) =======================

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
	return crc;
}

// ======================= MDC1200 FEC + 16x7 Interleaver =======================
// Public MDC1200 frame:
//   32-bit bit-sync (alternating 1010...) + 40-bit sync word (0x07 0x09 0x2A 0x44 0x6F)
//   + 112-bit FEC payload (56 raw bits: [op, arg, id_hi, id_lo, crc_lo, crc_hi, 0x00])
//   Rate-1/2 convolutional code (G1 = 0xE3, G2 = 0x91), interleaved 16 cols x 7 rows.

size_t fm_sig_mdc_encode_bits(const mdc_pkt_t *pkt, uint8_t *bits_out, size_t max_bits)
{
	if (max_bits < 184u)
		return 0;
	uint8_t raw[7];
	raw[0] = pkt->op;
	raw[1] = pkt->arg;
	raw[2] = (uint8_t)(pkt->id >> 8);
	raw[3] = (uint8_t)(pkt->id & 0xFFu);
	uint16_t crc = fm_sig_mdc_crc16(raw, 4u);
	raw[4] = (uint8_t)(crc & 0xFFu);
	raw[5] = (uint8_t)(crc >> 8);
	raw[6] = 0x00u;

	// Rate-1/2 systematic + parity FEC (56 data bits -> 112 coded bits)
	uint8_t coded[112];
	uint8_t sr = 0;
	for (int i = 0; i < 56; i++) {
		uint8_t bit = (raw[i / 8] >> (i & 7)) & 1u;
		sr = (uint8_t)(((sr << 1) | bit) & 0xFFu);
		uint8_t p = (uint8_t)(__builtin_parity(sr & 0xE3u));
		coded[i]      = bit;
		coded[56 + i] = p;
	}

	size_t out = 0;
	// 32-bit alternating preamble
	for (int i = 0; i < 32; i++)
		bits_out[out++] = (uint8_t)(i & 1);
	// 40-bit MDC1200 sync word (LSB first per byte)
	static const uint8_t sync[5] = { 0x07u, 0x09u, 0x2Au, 0x44u, 0x6Fu };
	for (int i = 0; i < 40; i++)
		bits_out[out++] = (sync[i / 8] >> (i & 7)) & 1u;
	// 16x7 interleaver (112 bits)
	for (int col = 0; col < 16; col++) {
		for (int row = 0; row < 7; row++) {
			bits_out[out++] = coded[row * 16 + col];
		}
	}
	return out;
}

bool fm_sig_mdc_decode_bits(const uint8_t *bits_112, mdc_pkt_t *pkt_out)
{
	uint8_t coded[112];
	size_t idx = 0;
	for (int col = 0; col < 16; col++) {
		for (int row = 0; row < 7; row++) {
			coded[row * 16 + col] = bits_112[idx++] & 1u;
		}
	}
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
	pkt_out->id  = (uint16_t)((uint16_t)raw[2] << 8) | raw[3];
	return true;
}

// ======================= 64-entry Quarter-Wave Sine LUT =======================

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
	uint32_t idx = phase >> 24;	// 0..255
	uint32_t q   = idx >> 6;	// quadrant 0..3
	uint32_t p   = idx & 63u;
	int16_t v = (q & 1u) ? qsin[64u - p] : qsin[p];
	return (q & 2u) ? (int16_t)-v : v;
}

// ======================= MDC1200 1200-baud MSK PCM TX (8 kHz) =======================

void fm_sig_mdc_tx_start(fm_sig_mdc_tx_t *tx, const mdc_pkt_t *pkt)
{
	memset(tx, 0, sizeof *tx);
	tx->bit_count = (uint16_t)fm_sig_mdc_encode_bits(pkt, tx->bits, sizeof tx->bits);
	tx->active = tx->bit_count > 0;
}

size_t fm_sig_mdc_tx_samples(fm_sig_mdc_tx_t *tx, int16_t *pcm_out, size_t max_samples)
{
	if (!tx->active)
		return 0;
	// 1200 Hz -> step = (1200 / 8000) * 2^32 = 644245094
	// 1800 Hz -> step = (1800 / 8000) * 2^32 = 966367641
	// Samples per bit = 8000 / 1200 = 6.6667 (tracked via fixed-point 3x accumulator: 20/3)
	size_t n = 0;
	while (n < max_samples && tx->bit_idx < tx->bit_count) {
		uint32_t step = tx->bits[tx->bit_idx] ? 966367641u : 644245094u;
		pcm_out[n++] = (int16_t)(sin_q32(tx->phase_acc) >> 1);	// -6 dBFS modulation headroom
		tx->phase_acc += step;
		tx->sample_in_bit += 3u;
		if (tx->sample_in_bit >= 20u) {
			tx->sample_in_bit -= 20u;
			tx->bit_idx++;
		}
	}
	if (tx->bit_idx >= tx->bit_count)
		tx->active = false;
	return n;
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
	tx->active = tx->tone_a_dhz > 0;
}

static uint32_t dhz_to_q32_step(uint16_t dhz)
{
	// step = (dhz / 80000.0) * 2^32 = (dhz * 53687.0912)
	return (uint32_t)(((uint64_t)dhz << 32) / 80000u);
}

size_t fm_sig_qcii_tx_samples(fm_sig_qcii_tx_t *tx, int16_t *pcm_out, size_t max_samples)
{
	if (!tx->active)
		return 0;
	uint32_t end_gap = tx->samples_a + tx->samples_gap;
	uint32_t total   = end_gap + tx->samples_b;
	uint32_t step_a  = dhz_to_q32_step(tx->tone_a_dhz);
	uint32_t step_b  = dhz_to_q32_step(tx->tone_b_dhz);
	size_t n = 0;
	while (n < max_samples && tx->pos < total) {
		if (tx->pos < tx->samples_a) {
			pcm_out[n++] = (int16_t)(sin_q32(tx->phase_acc) >> 1);
			tx->phase_acc += step_a;
		} else if (tx->pos < end_gap) {
			pcm_out[n++] = 0;
		} else {
			pcm_out[n++] = (int16_t)(sin_q32(tx->phase_acc) >> 1);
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
	// 2 * cos(2*pi*f/fs) in Q14
	uint32_t step = dhz_to_q32_step(dhz);
	int32_t c = sin_q32(step + 0x40000000u);	// cos in Q15 (-32768..32767)
	int32_t coeff = c;				// 2*cos in Q14
	int32_t s1 = 0, s2 = 0;
	for (size_t i = 0; i < n; i++) {
		int32_t s0 = (int32_t)(pcm[i] >> 4) + (int32_t)(((int64_t)coeff * s1) >> 14) - s2;
		s2 = s1;
		s1 = s0;
	}
	return (int64_t)s1 * s1 + (int64_t)s2 * s2 - (((int64_t)coeff * s1 * s2) >> 14);
}

bool fm_sig_qcii_rx_block(fm_sig_qcii_rx_t *rx, const int16_t *pcm, size_t n, uint32_t now_ms)
{
	if (g_cfg.qcii_rx_mode == QCII_RX_OFF || n == 0)
		return false;
	// Auto-reset timer for Pager Mute
	if (rx->unmuted && rx->unmute_until_ms != 0 && (int32_t)(now_ms - rx->unmute_until_ms) >= 0) {
		rx->unmuted = false;
		rx->unmute_until_ms = 0;
		rx->state = 0;
		rx->hit_frames = 0;
	}
	int64_t e_tot = 0;
	for (size_t i = 0; i < n; i++) {
		int32_t v = pcm[i] >> 4;
		e_tot += (int64_t)v * v;
	}
	if (e_tot < 20000)
		return false;

	int64_t pa = goertzel_power(pcm, n, g_cfg.qcii_rx_a_dhz);
	int64_t pb = goertzel_power(pcm, n, g_cfg.qcii_rx_b_dhz);
	int64_t pg = goertzel_power(pcm, n, g_cfg.qcii_rx_grp_dhz);
	int64_t thresh = (e_tot * (int64_t)n) >> 3;

	bool hit_a = pa > thresh && pa > pb;
	bool hit_b = pb > thresh && pb > pa;
	bool hit_g = g_cfg.qcii_rx_grp_dhz != 0 && pg > thresh;

	if (hit_g) {
		rx->hit_frames++;
		if (rx->hit_frames >= 20u) {
			rx->state = 3;
			rx->unmuted = true;
			rx->hit_frames = 0;
			if (g_cfg.qcii_reset == QCII_RST_15S) rx->unmute_until_ms = now_ms + 15000u;
			else if (g_cfg.qcii_reset == QCII_RST_30S) rx->unmute_until_ms = now_ms + 30000u;
			fm_sig_log_add(FM_LOG_QCII_RX, QCII_FMT_LONG, 0, g_cfg.qcii_rx_grp_dhz, 0, now_ms);
			return true;
		}
		return false;
	}
	if (rx->state == 0 && hit_a) {
		rx->hit_frames++;
		if (rx->hit_frames >= 4u) {
			rx->state = 1;
			rx->hit_frames = 0;
		}
	} else if (rx->state == 1 && hit_b) {
		rx->hit_frames++;
		if (rx->hit_frames >= 6u) {
			rx->state = 3;
			rx->unmuted = true;
			rx->hit_frames = 0;
			if (g_cfg.qcii_reset == QCII_RST_15S) rx->unmute_until_ms = now_ms + 15000u;
			else if (g_cfg.qcii_reset == QCII_RST_30S) rx->unmute_until_ms = now_ms + 30000u;
			fm_sig_log_add(FM_LOG_QCII_RX, QCII_FMT_1_3, 0, g_cfg.qcii_rx_a_dhz, g_cfg.qcii_rx_b_dhz, now_ms);
			return true;
		}
	} else if (!hit_a && !hit_b) {
		rx->hit_frames = 0;
		if (rx->state == 1)
			rx->state = 0;
	}
	return false;
}

const char *fm_sig_mdc_op_name(uint8_t op, uint8_t arg)
{
	switch (op) {
	case MDC_OP_EMG:        return (arg & 0x80u) ? "Emergency" : "Emg Cancel";
	case MDC_OP_PTT_ID:     return (arg & 0x80u) ? "PTT ID (Pre)" : "PTT ID (Post)";
	case MDC_OP_ACK:        return "ACK";
	case MDC_OP_STATUS:     return "Status";
	case MDC_OP_STUN:       return (arg == MDC_ARG_REVIVE) ? "Revive" : "Stun";
	case MDC_OP_SELCALL:    return "SelCall";
	case MDC_OP_CALL_ALERT: return "Call Alert";
	case MDC_OP_RADIO_CHK:  return "Radio Check";
	default:                return "MDC Pkt";
	}
}
