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
 * A libFuzzer target for the LE engine's HCI events and the answers to
 * its commands (task H2f, D551): le.c, with hci.c underneath, runs
 * against fuzz_adapter.c's fake adapter, and the input makes calls on
 * it, sends events, and chooses how the next commands are answered.
 * Events are laid out as Core v7.0, Vol 4, Part E, 7.7 says, and as
 * hci.c reads them.  An L2CAP channel the engine opens is a socket pair
 * whose far end stays silent: what travels on channels was H2c's and
 * H2d's.
 *
 * Input: records, each starting with an octet s, by s modulo 8:
 *   0	a call, by the next octet c modulo 8, on the device of the octet
 *	after (modulo 4, of the four invented devices below): 0 connect;
 *	1 pair (bit 7 of c: a code can be shown); 2 answer the last
 *	pairing (bit 7: yes); 3 cancel the last request; 4 disconnect;
 *	5 the reconnect list, the devices of that octet's low four bits;
 *	6 the scan turned off, or on; 7 connect
 *   1, 7	an event laid out by the target, by the next octet e modulo 5:
 *	LE Connection Complete (7.7.65.1), LE Enhanced Connection Complete
 *	(7.7.65.10), Disconnection Complete (7.7.5), Encryption Change
 *	(7.7.8), Encryption Key Refresh Complete (7.7.39); then octets for
 *	the device, the handle (0x0040 plus modulo 4), the status and one
 *	more: the role and address type's bit 1, the reason, or encryption
 *	on (bit 0)
 *   2	the same, with the status 0
 *   3	a raw event: its code, a length octet and that many octets
 *   4	how the next commands are answered: fa_plan()
 *   5	the clock moved on by (next octet) x 100 ms
 *   6	channels, from the next octet: bit 0, opening fails; bit 1, a
 *	channel being opened fails once writable; bit 2, the far ends
 *	of those open closed now
 *
 * abort() (a finding) if: a request is not answered by exactly one
 * ENGINE_DONE, by the engine's free at the latest, or one never made is;
 * an event is given inside a call; a command is malformed (fa_pump());
 * a device is reported secured with a key size other than 16, or an
 * event names a device that is not one of the four; or an allocation or
 * a descriptor is left after the engine is freed.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <openssl/err.h>

#include "clock.h"
#include "engine.h"
#include "hci.h"
#include "le.h"
#include "fuzz_adapter.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

#define	OP_ENC		NG_HCI_OPCODE(NG_HCI_OGF_LE, \
			    NG_HCI_OCF_LE_START_ENCRYPTION)	/* 7.8.24 */
#define	OP_CREATE	NG_HCI_OPCODE(NG_HCI_OGF_LE, \
			    NG_HCI_OCF_LE_CREATE_CONNECTION)	/* 7.8.12 */
#define	OP_DISCON	NG_HCI_OPCODE(NG_HCI_OGF_LINK_CONTROL, \
			    NG_HCI_OCF_DISCON)			/* 7.1.6 */
#define	NDEVS		4
#define	REQS_MAX	256
#define	CHANS_MAX	64

static const uint8_t local[6] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 };

/* Invented devices: keys of 16 octets, or none. */
static const struct engine_device devs[NDEVS] = {
	{ 1, ENGINE_ADDR_RANDOM, { 1, 2, 3, 4, 5, 0xc6 },
	    { true, { 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8,
	    0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf }, 0x1234,
	    { 1, 2, 3, 4, 5, 6, 7, 8 }, 16, true, false }, false, { 0 } },
	{ 2, ENGINE_ADDR_RANDOM, { 6, 7, 8, 9, 10, 0xc7 }, { 0 }, false,
	    { 0 } },
	{ 3, ENGINE_ADDR_PUBLIC, { 0x11, 0x12, 0x13, 0x14, 0x15, 0x16 },
	    { true, { 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8,
	    0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf }, 0, { 0 }, 16, true,
	    true }, false, { 0 } },
	{ 4, ENGINE_ADDR_RANDOM, { 0x21, 0x22, 0x23, 0x24, 0x25, 0x46 },
	    { true, { 0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8,
	    0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf }, 0, { 0 }, 16, false,
	    true }, true, { 0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7,
	    0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf } },
};

/* --- The kernel and priv.h --- */

static time_t fake_time(void) { return ((time_t)(fa_now_ms / 1000)); }

static bool k_auto;

/* The kernel's ioctls, as le_test.c's stubs; no extended advertising. */
static int
fake_ioctl(int fd __unused, unsigned long req, void *data)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect *a = data;
	struct ng_btsocket_hci_raw_con_list *cl = data;
	struct ng_btsocket_hci_raw_node_bdaddr *b = data;

	switch (req) {
	case SIOC_HCI_RAW_NODE_GET_BDADDR:
		memcpy(&b->bdaddr, local, 6);
		return (0);
	case SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT:
		a->le_autoconnect = k_auto;
		return (0);
	case SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT:
		k_auto = a->le_autoconnect != 0;
		return (0);
	case SIOC_HCI_RAW_NODE_GET_CON_LIST:
		cl->num_connections = 0;
		return (0);
	}
	errno = EINVAL;
	return (-1);
}

static int far[CHANS_MAX], nfar;
static bool open_fails, sock_fails;

static int
fake_l2cap(const uint8_t *source __unused, const uint8_t *peer __unused,
    int type __unused, int channel __unused, bool enc __unused, int *sock)
{
	int sv[2];

	if (open_fails || nfar == CHANS_MAX)
		return (ECONNREFUSED);
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) != 0)
		abort();
	far[nfar++] = sv[1];
	*sock = sv[0];
	return (0);
}

static int
fake_sockerror(int fd __unused)
{
	return (sock_fails ? ECONNREFUSED : 0);
}

static void
close_far(void)
{
	while (nfar > 0)
		(void)close(far[--nfar]);
}

/* --- The adapter's answers --- */

static void
answer(uint16_t op, const uint8_t *params __unused, size_t plen __unused,
    struct fa_reply *r)
{
	if (op == OP_ENC || op == OP_CREATE || op == OP_DISCON)
		r->kind = FA_STATUS;
	fa_plan_apply(r);
}

static void
run(void *l)
{
	le_run(l);
}

/* --- The engine's events --- */

static int in_call, ndone[REQS_MAX];
static bool expect[REQS_MAX];
static uint32_t next_req, last_req, pair_req;

static void
on_event(void *arg __unused, const struct engine_event *e)
{
	if (in_call > 0)
		abort();
	switch (e->kind) {
	case ENGINE_DONE:
		if (e->req >= REQS_MAX || !expect[e->req] ||
		    ++ndone[e->req] > 1)
			abort();
		break;
	case ENGINE_SECURED:
		if (e->key_size != 16)
			abort();
		/* FALLTHROUGH */
	case ENGINE_CONNECTED:
	case ENGINE_DISCONNECTED:
	case ENGINE_KEY_REFUSED:
		if (e->dev < 1 || e->dev > NDEVS)
			abort();
		break;
	default:
		break;
	}
}

/* A request made: its done expected if the call gave 0. */
static void
made(uint32_t req, int error)
{
	if (req < REQS_MAX && error == 0)
		expect[req] = true;
}

#define	CALL(x)	do { in_call++; x; in_call--; } while (0)

static bool scanning;

static void
call(struct le *l, struct fa_in *in)
{
	struct engine_device list[NDEVS];
	uint8_t c, v;
	uint32_t req;
	size_t n, i;
	int error;

	if (!fa_get(in, &c) || !fa_get(in, &v))
		return;
	if ((req = next_req) >= REQS_MAX)
		return;
	switch (c % 8) {
	case 1:
		CALL(error = le_pair(l, req, &devs[v % NDEVS],
		    (c & 0x80) != 0));
		made(req, error);
		pair_req = last_req = req;
		next_req++;
		break;
	case 2:
		CALL((void)le_answer(l, pair_req, (c & 0x80) != 0));
		break;
	case 3:
		CALL((void)le_cancel(l, last_req));
		break;
	case 4:
		CALL(error = le_disconnect(l, req, devs[v % NDEVS].dev));
		made(req, error);
		next_req++;
		break;
	case 5:
		for (i = n = 0; i < NDEVS; i++)
			if (v & (1 << i))
				list[n++] = devs[i];
		CALL(error = le_reconnect_set(l, req, list, n));
		made(req, error);
		next_req++;
		break;
	case 6:
		scanning = !scanning;
		CALL(error = le_scan(l, req, scanning));
		made(req, error);
		next_req++;
		break;
	default:
		CALL(error = le_connect(l, req, &devs[v % NDEVS]));
		made(req, error);
		last_req = req;
		next_req++;
		break;
	}
	fa_pump(run, l, answer);
}

/* The event e modulo 5, laid out with a device's address and a handle. */
static void
event(struct le *l, struct fa_in *in, bool ok)
{
	const struct engine_device *d;
	uint8_t b[31], e, dv, h, st, x;
	uint16_t handle;

	if (!fa_get(in, &e) || !fa_get(in, &dv) || !fa_get(in, &h) ||
	    !fa_get(in, &st) || !fa_get(in, &x))
		return;
	if (ok)
		st = 0;
	d = &devs[dv % NDEVS];
	handle = (uint16_t)(0x0040 + h % 4);
	memset(b, 0, sizeof(b));
	switch (e % 5) {
	case 0:
		/* Subevent, Status, Handle, Role, Peer type and address, */
		/* Interval, Latency, Supervision_Timeout, Clock_Accuracy */
		b[0] = NG_HCI_LEEV_CON_COMPL;
		b[1] = st;
		le16enc(b + 2, handle);
		b[4] = x & 1;
		b[5] = d->addr_type;
		memcpy(b + 6, d->addr, 6);
		le16enc(b + 12, 0x18);
		le16enc(b + 16, 0x190);
		fa_event(NG_HCI_EVENT_LE, b, 19);
		break;
	case 1:
		/* The same, with two RPAs after the address (v1) */
		b[0] = NG_HCI_LEEV_ENH_CONN_COMPL;
		b[1] = st;
		le16enc(b + 2, handle);
		b[4] = x & 1;
		b[5] = (uint8_t)(d->addr_type | (x & 2));
		memcpy(b + 6, d->addr, 6);
		le16enc(b + 24, 0x18);
		le16enc(b + 28, 0x190);
		fa_event(NG_HCI_EVENT_LE, b, 31);
		break;
	case 2:
		b[0] = st;
		le16enc(b + 1, handle);
		b[3] = x;
		fa_event(NG_HCI_EVENT_DISCON_COMPL, b, 4);
		break;
	case 3:
		b[0] = st;
		le16enc(b + 1, handle);
		b[3] = x & 1;
		fa_event(NG_HCI_EVENT_ENCRYPTION_CHANGE, b, 4);
		break;
	case 4:
		b[0] = st;
		le16enc(b + 1, handle);
		fa_event(NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL, b, 3);
		break;
	}
	fa_pump(run, l, answer);
}

static void
raw(struct le *l, struct fa_in *in)
{
	uint8_t b[255], code, n;
	size_t len;

	if (!fa_get(in, &code) || !fa_get(in, &n))
		return;
	len = fa_take(in, b, n);
	fa_event(code, b, len);
	fa_pump(run, l, answer);
}

static void
one(const uint8_t *data, size_t size)
{
	struct fa_in in = { data, size };
	struct le *l;
	uint8_t s, v;
	int fds, i;

	fa_reset();
	k_auto = false;
	open_fails = sock_fails = scanning = false;
	nfar = 0;
	memset(ndone, 0, sizeof(ndone));
	memset(expect, 0, sizeof(expect));
	expect[1] = true;
	next_req = 2;
	last_req = pair_req = 0;
	hci_setsockopt = fa_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fa_clock;
	clock_s_fn = fake_time;
	le_attach = fa_attach;
	le_l2cap = fake_l2cap;
	le_sockerror = fake_sockerror;
	le_send = send;

	fds = fa_fds();
	fa_count_start();
	CALL(l = le_new("ubt0", 1, on_event, NULL));
	if (l == NULL)
		abort();
	fa_pump(run, l, answer);
	if (ndone[1] != 1)
		abort();		/* the harness, not the engine */
	while (fa_get(&in, &s)) {
		switch (s % 8) {
		case 0:
			call(l, &in);
			break;
		case 2:
			event(l, &in, true);
			break;
		case 3:
			raw(l, &in);
			break;
		case 4:
			fa_plan(&in);
			break;
		case 5:
			if (fa_get(&in, &v)) {
				fa_now_ms += (uint64_t)v * 100;
				fa_pump(run, l, answer);
			}
			break;
		case 6:
			if (fa_get(&in, &v)) {
				open_fails = (v & 1) != 0;
				sock_fails = (v & 2) != 0;
				if (v & 4)
					close_far();
				fa_pump(run, l, answer);
			}
			break;
		default:
			event(l, &in, false);
			break;
		}
	}
	le_free(l);
	close_far();
	fa_close();
	ERR_clear_error();		/* OpenSSL's per-thread queue (K536) */
	fa_count_end();
	for (i = 1; i < REQS_MAX; i++)
		if (expect[i] && ndone[i] != 1)
			abort();
	if (fa_fds() != fds)
		abort();
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* Pairings with devices 1 and 3: OpenSSL set up */
	static const uint8_t warm[] = { 0x00, 0x01, 0x00, 0x00, 0x01, 0x02,
	    0x05, 0xff };
	static _Thread_local bool warmed;

	/*
	 * First, uncounted, on this thread: what libc and OpenSSL make
	 * once a thread, strerror()'s buffer among them (K536).
	 */
	if (!warmed) {
		warmed = true;
		fa_counting = false;
		(void)strerror(EIO);
		one(warm, sizeof(warm));
		fa_counting = true;
	}
	one(data, size);
	return (0);
}
