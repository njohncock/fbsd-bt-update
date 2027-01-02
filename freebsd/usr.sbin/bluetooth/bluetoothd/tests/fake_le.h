/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 fbsd-bt-update contributors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */


/*
 * A fake LE engine for the daemon's tests: it implements le.h, records
 * every call, and gives the events a test queues with fake_event() from
 * le_run(), in the order queued.
 */
#ifndef _FAKE_LE_H_
#define	_FAKE_LE_H_

#include <stdbool.h>
#include <stdint.h>

#include "engine.h"

#define	FAKE_MAX	64

struct fake_send {
	uint32_t	req, dev;
	int		index;
	size_t		len;
	uint8_t		data[ENGINE_HID_MAX];
};

struct fake {
	bool			live;
	uint8_t			addr[ENGINE_ADDR_SIZE];
	uint32_t		start_req;
	/* The adapter's graph (task E4b) */
	int			nnew, nfree;
	int			new_error;	/* le_new fails with it */
	uint32_t		node_id;	/* given to le_new */
	uint32_t		now_id;		/* le_adapter_id's answer */
	int			id_error;	/* or this */
	int			nid;		/* le_adapter_id calls */
	bool			reset;		/* le_ready: not set up (G11) */
	int			ready_error;	/* or this */
	int			nready;		/* le_ready calls */
	char			name[ENGINE_NAME_MAX + 1];
	/* le_reconnect_set: the calls and the last list */
	int			nreconnect;
	uint32_t		reconnect_req;
	size_t			nlist;
	struct engine_device	list[32];
	/* le_scan */
	int			nscan;
	uint32_t		scan_req;
	bool			scan_on;
	/* le_pair */
	int			npair;
	uint32_t		pair_req;
	struct engine_device	pair_dev;
	bool			pair_can_show;
	int			pair_error;	/* returned by le_pair */
	/* le_answer, le_cancel */
	int			nanswer;
	uint32_t		answer_req;
	bool			answer_yes;
	int			ncancel;
	uint32_t		cancel_req;
	/* le_connect (task E6a) */
	int			nconnect;
	uint32_t		connect_req;
	struct engine_device	connect_dev;
	int			connect_error;	/* returned by le_connect */
	/* le_disconnect */
	int			ndisconnect;
	uint32_t		disconnect_req, disconnect_dev;
	/* le_hid_send */
	int			nsend;
	struct fake_send	send[FAKE_MAX];
	/* GATT caches the daemon gave (task F4b) */
	struct {
		uint32_t	dev;
		size_t		len;
		uint8_t		buf[ENGINE_CACHE_MAX];
	}			caches[8];
	int			ncache_set;
	/* The Classic engine (task G2a): its events go through fake_event */
	bool			classic_live;
	int			nclassic_new, nclassic_free;
	int			classic_new_error;
	bool			classic_hold;	/* else its start ends at once */
	uint32_t		classic_start_req;
	int			nclassic_scan;
	uint32_t		classic_scan_req;
	bool			classic_scan_on;
	/* G2b2a */
	int			nclassic_pair;
	uint32_t		classic_pair_req, classic_pair_dev;
	uint8_t			classic_pair_addr[6];
	bool			classic_pair_can_show;	/* G2b2c */
	int			nclassic_incoming;	/* G14 */
	int			classic_incoming_seconds;
	int			nclassic_answer;
	bool			classic_answer_yes;
	int			nclassic_pin;		/* G2b2b */
	char			classic_pin[17];	/* "" if refused */
	int			classic_ssp;	/* -1 not said, 0, 1 */
	int			nclassic_cancel;
	int			nclassic_keys;
	size_t			classic_nkeys;
	/* G7b part 4a */
	uint8_t			classic_local[6];
	int			nclassic_local;
	uint8_t			classic_sdp[8192];	/* classic_sdp_get */
	size_t			classic_sdp_len;	/* 0: ENOENT */
	struct engine_pnp	classic_pnp;
	/* G7b part 4b */
	int			nclassic_send;
	uint32_t		classic_send_req, classic_send_dev;
	uint8_t			classic_send[1024];
	size_t			classic_send_len;
	int			nclassic_ask;
	uint32_t		classic_ask_req, classic_ask_dev;
	bool			classic_ask_get;
	uint8_t			classic_ask_type, classic_ask_id;
	uint8_t			classic_ask_data[1024];
	size_t			classic_ask_len;
	int			classic_ask_error;	/* returned */
	/* G7b part 4c */
	int			nclassic_connect;
	uint32_t		classic_connect_req, classic_connect_dev;
	uint8_t			classic_connect_addr[6];
	int			nclassic_disconnect;
	uint32_t		classic_disconnect_req, classic_disconnect_dev;
	/* G7d */
	int			nclassic_unplug;
	uint32_t		classic_unplug_req, classic_unplug_dev;
	int			nclassic_sdp_set;
	uint32_t		classic_sdp_set_dev;
	size_t			classic_sdp_set_len;
	uint8_t			classic_sdp_set_addr[6];
	struct engine_pnp	classic_sdp_set_pnp;
	uint8_t			classic_key_addr[6];	/* the first */
	uint8_t			classic_key[16];
	/* GATT for clients (task F6b1): the layout a test sets */
	int			ngatt_list;
	uint32_t		gatt_list_req, gatt_list_dev;
	struct engine_attr	attrs[20];
	size_t			nattrs;
	uint32_t		gen;	/* 0: no layout */
	int			ngatt_read;
	uint32_t		gatt_read_req, gatt_read_dev, gatt_read_gen;
	uint16_t		gatt_read_handle;
	int			ngatt_write;
	uint32_t		gatt_write_req, gatt_write_dev, gatt_write_gen;
	uint16_t		gatt_write_handle;
	uint8_t			gatt_write_value[600];
	size_t			gatt_write_len;
	bool			gatt_write_response;
	/* le_gatt_watch() (F6b2b): counts, the last call, and its answer */
	int			ngatt_watch_on, ngatt_watch_off;
	uint32_t		gatt_watch_req, gatt_watch_dev, gatt_watch_gen;
	uint16_t		gatt_watch_handle;
	int			gatt_watch_ret;	/* returned by an on */
};

extern struct fake	fake;

void	fake_reset(void);
void	fake_event(const struct engine_event *ev);

#endif /* !_FAKE_LE_H_ */
