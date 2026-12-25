// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The ui_svc.h emergency calls on core/dmr/dmr_emergency.h (dmr-ext, docs/spec/dmr-emergency.md): the emergency key
// starts or cancels the emergency, and each new alert heard (an alarm, or a call with the emergency service option)
// becomes UI_EV_EMERGENCY. Built only with CONFIG_DMR_EMERGENCY; otherwise the weak stubs say "not set up".
#include "config.h"

#if CONFIG_DMR_EMERGENCY
#include <string.h>
#include "ui_svc.h"
#include "dmr/dmr_emergency.h"
#include "codeplug/codeplug.h"
#include "radio/radio.h"
#include "radio/fm_sig.h"
#include "hal_time.h"

// Motorola-style MDC1200 FM Emergency TX state (retries every 3.5 s until ACK or cancel, drives orange banner)
static bool     mdc_emg_active;
static bool     mdc_emg_acked;
static uint8_t  mdc_emg_retries;
static uint32_t mdc_emg_next_ms;
static uint32_t mdc_emg_ack_seen;
#define MDC_EMG_RETRY_MS  3500u
#define MDC_EMG_MAX_RETRY 10u

uint32_t ui_svc_feat_ext(void)
{
	return UI_FEAT_EMERGENCY;
}

// on: start (true also when one is running already); off: cancel. The outcome (alarm sent, hot mic, a channel we
// can't transmit on) follows in dmr_emergency_state()
bool ui_svc_emergency(bool on)
{
	// V3.19: On FM channels with MDC Emergency enabled, run Motorola-style retry loop + orange banner
	radio_get_view(&ui_svc_view);
	if (ui_svc_view.ch.mode == RADIO_MODE_FM && fm_sig_cfg()->mdc_emg_mode != MDC_EMG_OFF) {
		if (on) {
			bool silent = (fm_sig_cfg()->mdc_emg_mode == MDC_EMG_SILENT);
			mdc_emg_active   = true;
			mdc_emg_acked    = false;
			mdc_emg_retries  = 0u;
			mdc_emg_ack_seen = fm_sig_mdc_emg_ack_serial();
			mdc_emg_next_ms  = hal_millis() + MDC_EMG_RETRY_MS;
			ui_svc_fm_sig_send_mdc(MDC_OP_EMG, silent ? 0x81u : 0x80u, fm_sig_cfg()->mdc_own_id);
			return true;
		}
		mdc_emg_active = false;
		mdc_emg_acked  = false;
		ui_svc_fm_sig_send_mdc(MDC_OP_EMG, 0x00u, fm_sig_cfg()->mdc_own_id);
		return true;
	}
	if (!on) {
		mdc_emg_active = false;
		mdc_emg_acked  = false;
		dmr_emergency_cancel();
		return true;
	}
	if (dmr_emergency_start()) {
		return true;
	}
	dmr_emergency_state_t st = dmr_emergency_state();
	return st == DMR_EMERGENCY_ALARM || st == DMR_EMERGENCY_HOT_MIC || st == DMR_EMERGENCY_ACTIVE;
}

bool ui_svc_emergency_active(void)
{
	if (mdc_emg_active)
		return true;
	dmr_emergency_state_t st = dmr_emergency_state();
	return st == DMR_EMERGENCY_ALARM || st == DMR_EMERGENCY_HOT_MIC || st == DMR_EMERGENCY_ACTIVE;
}

bool ui_svc_emergency_silent(void)
{
	if (mdc_emg_active)
		return fm_sig_cfg()->mdc_emg_mode == MDC_EMG_SILENT;
	radio_get_view(&ui_svc_view);
	if (ui_svc_view.ch.mode == RADIO_MODE_FM && fm_sig_cfg()->mdc_emg_mode == MDC_EMG_SILENT)
		return true;
	return dmr_emergency_silent();
}

void ui_svc_emergency_dismiss(void)
{
	dmr_emergency_dismiss();
}

void ui_svc_emergency_poll(void)
{
	// V3.19: Drive Motorola-style MDC1200 Emergency retries until Emergency ACK (0x20) arrives or cancelled
	if (mdc_emg_active) {
		uint32_t ack_s = fm_sig_mdc_emg_ack_serial();
		if (ack_s != mdc_emg_ack_seen) {
			mdc_emg_ack_seen = ack_s;
			mdc_emg_acked = true;
		} else if (!mdc_emg_acked && mdc_emg_retries < MDC_EMG_MAX_RETRY) {
			uint32_t now = hal_millis();
			if ((int32_t)(now - mdc_emg_next_ms) >= 0) {
				radio_get_view(&ui_svc_view);
				if (ui_svc_view.ch.mode != RADIO_MODE_FM) {
					mdc_emg_active = false;
				} else if (ui_svc_view.state == RS_IDLE) {
					bool silent = (fm_sig_cfg()->mdc_emg_mode == MDC_EMG_SILENT);
					if (ui_svc_fm_sig_send_mdc(MDC_OP_EMG, silent ? 0x81u : 0x80u, fm_sig_cfg()->mdc_own_id)) {
						mdc_emg_retries++;
						mdc_emg_next_ms = now + MDC_EMG_RETRY_MS;
					} else {
						mdc_emg_next_ms = now + 500u;
					}
				}
			}
		}
	}
	static uint32_t seen;
	dmr_emergency_alert_t a;
	bool active = dmr_emergency_alert(&a);
	if (a.serial == seen) {
		return;
	}
	seen = a.serial;
	if (!active) {
		return;
	}
	ui_event_t ev;
	memset(&ev, 0, sizeof ev);
	ev.kind = UI_EV_EMERGENCY;
	ev.id = a.src;
	ev.ok = a.kind == DMR_EMERGENCY_ALERT_ALARM;	// an alarm (else a voice call)
	contact_t c;
	if (codeplug_contact_find(a.src, false, &c)) {
		strncpy(ev.name, c.name, sizeof ev.name - 1);
	}
	ui_notify(&ev);
}

#endif
