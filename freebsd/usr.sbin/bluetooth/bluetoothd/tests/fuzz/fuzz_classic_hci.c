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
 * A libFuzzer target for the Classic engine's HCI events and the answers
 * to its commands (task H2f, D551): classic.c, classic_pair.c and
 * classic_hid.c, with hci.c underneath, run against fuzz_adapter.c's fake
 * adapter, and the input makes calls on them, sends events, and chooses
 * how the next commands are answered.  Events are laid out as Core v7.0,
 * Vol 4, Part E, 7.7 says, and as classic.c reads them.  An L2CAP channel
 * the engine opens is a socket pair whose far end stays silent: what
 * travels on channels was H2a's.  Of four invented devices, 1 has a link
 * key and a HID record, 2 a key only, 3 a record only, 4 neither.
 *
 * Input: records, each starting with an octet s, by s modulo 8:
 *   0	a call, by the next octet c modulo 8, on the device of the octet
 *	after (modulo 4): 0 pair (bit 7 of c: a display); 1 answer the
 *	pairing (bit 7: yes); 2 a PIN for it (bit 7: "0000", else none);
 *	3 cancel it; 4 connect; 5 disconnect; 6 unplug; 7 the scan turned
 *	off, or on, or with bit 7 a window for a pairing the device starts
 *	(G14: 31 to 60 s by that octet; bit 6 of c: a display)
 *   1, 7	an event laid out by the target, by the next octet e modulo
 *	15: Connection Complete (7.7.3), Disconnection Complete (7.7.5),
 *	Authentication Complete (7.7.6), Encryption Change (7.7.8),
 *	Encryption Key Refresh Complete (7.7.39), Link Key Request
 *	(7.7.23), Link Key Notification (7.7.24), IO Capability Request
 *	(7.7.40), IO Capability Response (7.7.41), User Confirmation
 *	Request (7.7.42), User Passkey Request (7.7.43), User Passkey
 *	Notification (7.7.48), PIN Code Request (7.7.22), Remote OOB Data
 *	Request (7.7.44), Simple Pairing Complete (7.7.45); then octets for
 *	the device, the handle (0x0001 plus modulo 4), the status and one
 *	more: encryption on (bit 0), the reason, the key type, or the IO
 *	capability and authentication requirements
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
 * a device is reported connected unless a link to its address had a key
 * size of 16 or more read, as the adapter gave it for that link (H1,
 * D501); an event names a device not of the four; or an allocation or a
 * descriptor is left after the engine is freed.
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
#include <unistd.h>

#include "classic.h"
#include "clock.h"
#include "engine.h"
#include "hci.h"
#include "sdp.h"
#include "fuzz_adapter.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

/* As classic_test.c's own copies */
#define	OP(g, c)	((uint16_t)(((g) << 10) | (c)))
#define	OP_INQUIRY	OP(0x01, 0x0001)	/* 7.1.1 */
#define	OP_CONNECT	OP(0x01, 0x0005)	/* 7.1.5 */
#define	OP_DISCONNECT	OP(0x01, 0x0006)	/* 7.1.6 */
#define	OP_AUTH		OP(0x01, 0x0011)	/* 7.1.15 */
#define	OP_ENCRYPT	OP(0x01, 0x0013)	/* 7.1.16 */
#define	OP_NAME		OP(0x01, 0x0019)	/* 7.1.19 */
#define	OP_SSP_READ	OP(0x03, 0x0055)	/* 7.3.58 */
#define	OP_SCAN_READ	OP(0x03, 0x0019)	/* 7.3.17 */
#define	OP_KEY_SIZE	OP(0x05, 0x0008)	/* 7.5.7 */
#define	OP_COD_READ	OP(0x03, 0x0023)	/* 7.3.25, G14 */
#define	OP_NIAC_READ	OP(0x03, 0x0038)	/* 7.3.43 */
#define	OP_IAC_READ	OP(0x03, 0x0039)	/* 7.3.44 */
#define	EV_CONN		0x03			/* 7.7.3 */
#define	EV_DISCONN	0x05			/* 7.7.5 */
#define	EV_AUTH		0x06			/* 7.7.6 */
#define	EV_ENC		0x08			/* 7.7.8 */
#define	EV_PIN		0x16			/* 7.7.22 */
#define	EV_KEY_REQ	0x17			/* 7.7.23 */
#define	EV_KEY		0x18			/* 7.7.24 */
#define	EV_REFRESH	0x30			/* 7.7.39 */
#define	EV_IO_REQ	0x31			/* 7.7.40 */
#define	EV_IO_RESP	0x32			/* 7.7.41 */
#define	EV_CONFIRM	0x33			/* 7.7.42 */
#define	EV_PASSKEY	0x34			/* 7.7.43 */
#define	EV_OOB		0x35			/* 7.7.44 */
#define	EV_SSP_DONE	0x36			/* 7.7.45 */
#define	EV_PASSKEY_NOTE	0x3b			/* 7.7.48 */
#define	NDEVS		4
#define	REQS_MAX	256
#define	CHANS_MAX	64
#define	LINKS_MAX	4

static const uint8_t local[6] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 };
static const uint8_t addrs[NDEVS][6] = {
	{ 0x01, 0x02, 0x03, 0x04, 0x05, 0x06 },
	{ 0x11, 0x12, 0x13, 0x14, 0x15, 0x16 },
	{ 0x21, 0x22, 0x23, 0x24, 0x25, 0x26 },
	{ 0x31, 0x32, 0x33, 0x34, 0x35, 0x36 },
};

/*
 * A HID record's saved form, for devices 1 and 3, with a mouse's Report
 * descriptor: ../hid_maps.h's MOUSE, copied.
 */
static const uint8_t mouse_map[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x05,
	0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03,
	0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01, 0x05,
	0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7f,
	0x75, 0x08, 0x95, 0x03, 0x81, 0x06, 0xc0, 0xc0,
};
static uint8_t record[1024];
static size_t record_len;

/* --- priv.h's stubs --- */

static int
no_ioctl(int fd __unused, unsigned long req __unused, void *data __unused)
{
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

/* Devices connecting to us: not in this target. */
static int
no_listen(const uint8_t *s __unused, int c __unused, int *sock __unused)
{
	return (EPERM);
}

static int
no_accept(int fd __unused, int *sock __unused, uint8_t *peer __unused)
{
	return (EPERM);
}

static void
close_far(void)
{
	while (nfar > 0)
		(void)close(far[--nfar]);
}

/* --- Links, as the target sent them, and their key sizes --- */

static struct link {
	bool		up;
	uint8_t		addr[6];
	int		key_size;	/* as answered; 0 if not, or failed */
} links[LINKS_MAX];

/* A Connection Complete or Disconnection Complete sent. */
static void
link_event(uint8_t code, const uint8_t *p, size_t len)
{
	uint16_t h;

	if (code == EV_CONN && len == 11 && p[0] == 0 && p[9] == 0x01) {
		h = le16dec(p + 1) & 0x0fff;
		if (h >= 1 && h <= LINKS_MAX) {
			links[h - 1].up = true;
			memcpy(links[h - 1].addr, p + 3, 6);
			links[h - 1].key_size = 0;
		}
	} else if (code == EV_DISCONN && len == 4 && p[0] == 0) {
		h = le16dec(p + 1) & 0x0fff;
		if (h >= 1 && h <= LINKS_MAX)
			links[h - 1].up = false;
	}
}

static bool
secure(const uint8_t *addr)
{
	int i;

	for (i = 0; i < LINKS_MAX; i++)
		if (links[i].up && memcmp(links[i].addr, addr, 6) == 0 &&
		    links[i].key_size >= 16)
			return (true);
	return (false);
}

/* --- The adapter's answers --- */

static void
answer(uint16_t op, const uint8_t *params, size_t plen, struct fa_reply *r)
{
	uint16_t h = 0;

	switch (op) {
	case OP_INQUIRY:
	case OP_CONNECT:
	case OP_DISCONNECT:
	case OP_AUTH:
	case OP_ENCRYPT:
	case OP_NAME:
		r->kind = FA_STATUS;
		break;
	case OP_SSP_READ:
	case OP_SCAN_READ:
		r->ret[0] = 0;		/* the mode, or no scans: off */
		r->len = 1;
		break;
	case OP_COD_READ:		/* a laptop's Class of Device */
		r->ret[0] = 0x0c;
		r->ret[1] = 0x01;
		r->ret[2] = 0x5a;
		r->len = 3;
		break;
	case OP_NIAC_READ:
		r->ret[0] = 2;
		r->len = 1;
		break;
	case OP_IAC_READ:		/* the GIAC */
		r->ret[0] = 1;
		r->ret[1] = 0x33;
		r->ret[2] = 0x8b;
		r->ret[3] = 0x9e;
		r->len = 4;
		break;
	case OP_KEY_SIZE:
		/* Connection_Handle, Key_Size (7.5.7) */
		if (plen >= 2)
			h = le16dec(params) & 0x0fff;
		le16enc(r->ret, h);
		r->ret[2] = 16;
		r->len = 3;
		break;
	}
	fa_plan_apply(r);
	if (op == OP_KEY_SIZE && h >= 1 && h <= LINKS_MAX)
		links[h - 1].key_size = r->kind == FA_COMPLETE &&
		    r->status == 0 && r->len >= 3 &&
		    (le16dec(r->ret) & 0x0fff) == h ? r->ret[2] : 0;
}

static void
run(void *c)
{
	(void)classic_run(c);
}

/* --- The engine's events --- */

static int in_call, ndone[REQS_MAX];
static bool expect[REQS_MAX];
static uint32_t next_req, pair_req;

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
	case ENGINE_CONNECTED:
		if (e->dev < 1 || e->dev > NDEVS || !secure(addrs[e->dev - 1]))
			abort();
		break;
	case ENGINE_DISCONNECTED:
	case ENGINE_SDP:
	case ENGINE_UNPLUGGED:
		if (e->dev < 1 || e->dev > NDEVS)
			abort();
		break;
	default:
		break;
	}
}

static void
made(uint32_t req, int error)
{
	if (req < REQS_MAX && error == 0)
		expect[req] = true;
}

#define	CALL(x)	do { in_call++; x; in_call--; } while (0)

static bool scanning;

static void
call(struct classic *c, struct fa_in *in)
{
	uint8_t o, v;
	uint32_t req, dev;
	const uint8_t *a;
	int error;

	if (!fa_get(in, &o) || !fa_get(in, &v))
		return;
	if ((req = next_req) >= REQS_MAX)
		return;
	dev = (uint32_t)(v % NDEVS) + 1;
	a = addrs[dev - 1];
	switch (o % 8) {
	case 0:
		CALL(error = classic_pair(c, req, dev, a, (o & 0x80) != 0));
		made(req, error);
		pair_req = req;
		next_req++;
		break;
	case 1:
		CALL((void)classic_answer(c, pair_req, (o & 0x80) != 0));
		break;
	case 2:
		CALL((void)classic_pin(c, pair_req, (o & 0x80) ? "0000" : NULL,
		    (o & 0x80) ? 4 : 0));
		break;
	case 3:
		CALL((void)classic_cancel(c, pair_req));
		break;
	case 4:
		CALL(error = classic_connect(c, req, dev, a));
		made(req, error);
		next_req++;
		break;
	case 5:
		CALL(error = classic_disconnect(c, req, dev));
		made(req, error);
		next_req++;
		break;
	case 6:
		CALL(error = classic_unplug(c, req, dev));
		made(req, error);
		next_req++;
		break;
	default:
		if ((o & 0x80) != 0) {
			CALL(error = classic_pair_incoming(c, req,
			    INCOMING_MIN + v % (INCOMING_MAX - INCOMING_MIN + 1),
			    (o & 0x40) != 0));
			made(req, error);
			pair_req = req;
			next_req++;
			break;
		}
		scanning = !scanning;
		CALL(error = classic_scan(c, req, scanning));
		made(req, error);
		next_req++;
		break;
	}
	fa_pump(run, c, answer);
}

static void
send_ev(struct classic *c, uint8_t code, const uint8_t *p, size_t len)
{
	link_event(code, p, len);
	fa_event(code, p, len);
	fa_pump(run, c, answer);
}

/* The event e modulo 15, laid out with a device's address and a handle. */
static void
event(struct classic *c, struct fa_in *in, bool ok)
{
	static const uint8_t addr_only[] = { EV_KEY_REQ, EV_IO_REQ,
	    EV_PASSKEY, EV_PIN, EV_OOB };
	uint8_t b[23], e, dv, h, st, x;
	const uint8_t *a;
	uint16_t handle;

	if (!fa_get(in, &e) || !fa_get(in, &dv) || !fa_get(in, &h) ||
	    !fa_get(in, &st) || !fa_get(in, &x))
		return;
	if (ok)
		st = 0;
	a = addrs[dv % NDEVS];
	handle = (uint16_t)(1 + h % LINKS_MAX);
	memset(b, 0, sizeof(b));
	switch (e % 15) {
	case 0:
		/* Status, Handle, BD_ADDR, Link_Type ACL, Encryption */
		b[0] = st;
		le16enc(b + 1, handle);
		memcpy(b + 3, a, 6);
		b[9] = 0x01;
		b[10] = x & 1;
		send_ev(c, EV_CONN, b, 11);
		break;
	case 1:
		b[0] = st;
		le16enc(b + 1, handle);
		b[3] = x;
		send_ev(c, EV_DISCONN, b, 4);
		break;
	case 2:
		b[0] = st;
		le16enc(b + 1, handle);
		send_ev(c, EV_AUTH, b, 3);
		break;
	case 3:
		b[0] = st;
		le16enc(b + 1, handle);
		b[3] = x & 1;
		send_ev(c, EV_ENC, b, 4);
		break;
	case 4:
		b[0] = st;
		le16enc(b + 1, handle);
		send_ev(c, EV_REFRESH, b, 3);
		break;
	case 5:
		/* BD_ADDR, Link_Key, Key_Type */
		memcpy(b, a, 6);
		memset(b + 6, 0x5a, 16);
		b[22] = x % 9;
		send_ev(c, EV_KEY, b, 23);
		break;
	case 6:
		/* BD_ADDR, IO_Capability, OOB_Data_Present, Auth_Req */
		memcpy(b, a, 6);
		b[6] = x % 4;
		b[8] = (uint8_t)(x >> 2) % 6;
		send_ev(c, EV_IO_RESP, b, 9);
		break;
	case 7:
	case 8:
		/* BD_ADDR, Numeric_Value or Passkey (4 octets) */
		memcpy(b, a, 6);
		le32enc(b + 6, 123456 + x);
		send_ev(c, e % 15 == 7 ? EV_CONFIRM : EV_PASSKEY_NOTE, b, 10);
		break;
	case 9:
		b[0] = st;
		memcpy(b + 1, a, 6);
		send_ev(c, EV_SSP_DONE, b, 7);
		break;
	default:
		memcpy(b, a, 6);
		send_ev(c, addr_only[e % 15 - 10], b, 6);
		break;
	}
}

static void
raw(struct classic *c, struct fa_in *in)
{
	uint8_t b[255], code, n;
	size_t len;

	if (!fa_get(in, &code) || !fa_get(in, &n))
		return;
	len = fa_take(in, b, n);
	send_ev(c, code, b, len);
}

static void
setup(void)
{
	struct sdp_hid h;

	if (record_len != 0)
		return;
	/* As daemon_test.c's, with VirtualCable TRUE for the unplug */
	memset(&h, 0, sizeof(h));
	h.control_psm = 0x0011;
	h.interrupt_psm = 0x0013;
	h.virtual_cable = 1;
	h.reconnect_initiate = h.battery_power = -1;
	h.normally_connectable = h.boot_device = -1;
	h.descriptor = mouse_map;
	h.descriptor_len = sizeof(mouse_map);
	if ((record_len = sdp_hid_save(&h, record, sizeof(record))) == 0)
		abort();
}

static void
one(const uint8_t *data, size_t size)
{
	struct fa_in in = { data, size };
	struct classic_key k[2];
	struct classic *c;
	uint8_t s, v;
	int fds, i;

	setup();
	fa_reset();
	open_fails = sock_fails = scanning = false;
	nfar = 0;
	memset(links, 0, sizeof(links));
	memset(ndone, 0, sizeof(ndone));
	memset(expect, 0, sizeof(expect));
	expect[1] = true;
	next_req = 2;
	pair_req = 0;
	hci_setsockopt = fa_setsockopt;
	hci_ioctl = no_ioctl;
	clock_ms_fn = fa_clock;
	classic_attach = fa_attach;
	classic_l2cap = fake_l2cap;
	classic_sockerror = fake_sockerror;
	classic_listen = no_listen;
	classic_accept = no_accept;

	fds = fa_fds();
	fa_count_start();
	CALL(c = classic_new("ubt0", 1, on_event, NULL));
	if (c == NULL)
		abort();
	CALL(classic_local(c, local));
	memset(k, 0, sizeof(k));
	for (i = 0; i < 2; i++) {
		k[i].dev = (uint32_t)i + 1;
		memcpy(k[i].addr, addrs[i], 6);
		memset(k[i].key, 0x5a + i, sizeof(k[i].key));
		k[i].sc = i == 1;	/* G13: an E0 link refused */
	}
	CALL(classic_keys(c, k, 2));
	CALL(i = classic_sdp_set(c, 1, addrs[0], record, record_len, NULL));
	if (i != 0)
		abort();
	CALL(i = classic_sdp_set(c, 3, addrs[2], record, record_len, NULL));
	if (i != 0)
		abort();
	fa_pump(run, c, answer);
	if (ndone[1] != 1)
		abort();		/* the harness, not the engine */
	while (fa_get(&in, &s)) {
		switch (s % 8) {
		case 0:
			call(c, &in);
			break;
		case 2:
			event(c, &in, true);
			break;
		case 3:
			raw(c, &in);
			break;
		case 4:
			fa_plan(&in);
			break;
		case 5:
			if (fa_get(&in, &v)) {
				fa_now_ms += (uint64_t)v * 100;
				fa_pump(run, c, answer);
			}
			break;
		case 6:
			if (fa_get(&in, &v)) {
				open_fails = (v & 1) != 0;
				sock_fails = (v & 2) != 0;
				if (v & 4)
					close_far();
				fa_pump(run, c, answer);
			}
			break;
		default:
			event(c, &in, false);
			break;
		}
	}
	classic_free(c);
	close_far();
	fa_close();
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
	static const uint8_t warm[] = { 0x00 };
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
