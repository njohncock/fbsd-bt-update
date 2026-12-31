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
 * A libFuzzer target for what LE devices in range broadcast (task H2e,
 * D546): the real LE engine, le.c with hci.c underneath, scans against
 * fuzz_adapter.c's fake adapter, and the input is turned into LE
 * Advertising Reports (Core v7.0, Vol 4, Part E, 7.7.65.2) and LE
 * Extended Advertising Reports (7.7.65.13), laid out as hci.c and le.c
 * read them (K136): each field for all reports in turn.
 *
 * Input:
 *   octet 0	bit 0: reports described (below), else raw; bit 1: the
 *		adapter has LE Extended Advertising, so the engine scans
 *		with the extended commands
 *   then records, each starting with an octet s, by s modulo 8:
 *	0-2, 7	an LE Advertising Report
 *	3, 4	an LE Extended Advertising Report
 *	5	the scan turned off, or on again
 *	6	the clock moved on by (next octet) x 100 ms
 *   A raw report is a length octet and that many octets, after the
 *   subevent code.  A described one is a count octet, then for each
 *   report: (extended only: two octets of Event_Type, else one) an
 *   Address_Type octet, an octet that varies the address, RSSI, a data
 *   length octet and the data; the target lays them out with every
 *   count and length right, as many as fit in one event.
 *
 * abort() (a finding) if: a device is found while not scanning, with an
 * address type over 1, as Classic, with a name longer than any report's
 * data, or more often than reports were sent; or an allocation is left.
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

#include "clock.h"
#include "engine.h"
#include "hci.h"
#include "le.h"
#include "fuzz_adapter.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

#define	OP_LE_FEATURES	NG_HCI_OPCODE(NG_HCI_OGF_LE, 0x0003)	/* 7.8.3 */
#define	LEEV_EXT_ADV	0x0d				/* 7.7.65.13 */
#define	LEGACY_MAX	0x19	/* Num_Reports, 7.7.65.2 */
#define	LEGACY_DATA	31
#define	EXT_MAX		10	/* as hci.c */
#define	EXT_DATA	229
#define	EXT_FIXED	24	/* octets of each report but its data */

static const uint8_t local[6] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 };

static uint64_t now_ms;
static uint64_t fake_clock(void) { return (now_ms); }
static time_t fake_time(void) { return ((time_t)(now_ms / 1000)); }

static bool ext;		/* the adapter has bit 12 (7.8.3) */
static int k_ext;		/* the kernel's setting (F6c1) */
static bool k_auto;

/* The kernel's ioctls, as le_test.c's stubs. */
static int
fake_ioctl(int fd __unused, unsigned long req, void *data)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect *a = data;
	struct ng_btsocket_hci_raw_node_le_extended *x = data;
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
	case SIOC_HCI_RAW_NODE_GET_LE_EXTENDED:
		if (!ext)
			break;
		x->le_extended = k_ext;
		return (0);
	case SIOC_HCI_RAW_NODE_SET_LE_EXTENDED:
		if (!ext)
			break;
		k_ext = x->le_extended;
		return (0);
	case SIOC_HCI_RAW_NODE_GET_CON_LIST:
		cl->num_connections = 0;
		return (0);
	}
	errno = EINVAL;
	return (-1);
}

/* No channels are opened while scanning. */
static int
no_l2cap(const uint8_t *s __unused, const uint8_t *p __unused,
    int t __unused, int c __unused, bool e __unused, int *sock __unused)
{
	return (EPERM);
}

static int
no_sockerror(int fd __unused)
{
	return (EPERM);
}

static ssize_t
no_send(int fd __unused, const void *b __unused, size_t l __unused,
    int f __unused)
{
	errno = EPERM;
	return (-1);
}

/* Every LE command used is answered by Command Complete. */
static void
answer(uint16_t op, const uint8_t *params __unused, size_t plen __unused,
    struct fa_reply *r)
{
	if (op == OP_LE_FEATURES) {
		/* LE_Features: bit 12, LE Extended Advertising, if ext */
		memset(r->ret, 0, 8);
		r->ret[0] = 0xff;
		if (ext)
			r->ret[1] = 0x10;
		r->len = 8;
	}
}

static void
run(void *l)
{
	le_run(l);
}

/* --- The engine's events --- */

static bool started, scanning;
static uint32_t start_error;
static long allowed, nfound;

static void
on_event(void *arg __unused, const struct engine_event *e)
{
	if (e->kind == ENGINE_DONE && e->req == 1) {
		started = true;
		start_error = (uint32_t)e->error;
	}
	if (e->kind != ENGINE_FOUND)
		return;
	if (!scanning || e->found.classic || e->found.addr_type > 1 ||
	    e->found.name_len > EXT_DATA || ++nfound > allowed)
		abort();
}

/* --- The input --- */

struct in {
	const uint8_t	*p;
	size_t		 left;
};

static bool
get(struct in *in, uint8_t *v)
{
	if (in->left == 0)
		return (false);
	*v = *in->p++;
	in->left--;
	return (true);
}

static void
send_le(const uint8_t *p, size_t len)
{
	fa_event(NG_HCI_EVENT_LE, p, len);
}

/* A raw report: the subevent code, then the input's octets. */
static void
raw(struct le *l, struct in *in, uint8_t sub)
{
	uint8_t b[255], n;

	if (!get(in, &n))
		return;
	if (n > 254)
		n = 254;
	if (n > in->left)
		n = (uint8_t)in->left;
	b[0] = sub;
	memcpy(b + 1, in->p, n);
	in->p += n;
	in->left -= n;
	allowed += n > 0 ? b[1] : 0;
	send_le(b, 1 + (size_t)n);
	fa_pump(run, l, answer);
}

struct rep {
	uint16_t	type;
	uint8_t		atype, addr, rssi, dlen;
	const uint8_t	*data;
};

/* The reports of a described record: as many as fit in size octets. */
static size_t
reports(struct in *in, struct rep *r, size_t max, size_t fixed,
    size_t dmax, size_t size, bool two)
{
	uint8_t v, lo, hi = 0;
	size_t n, i, used = 0;

	if (!get(in, &v))
		return (0);
	n = v % max + 1;
	for (i = 0; i < n; i++) {
		if (!get(in, &lo) || (two && !get(in, &hi)) ||
		    !get(in, &r[i].atype) || !get(in, &r[i].addr) ||
		    !get(in, &r[i].rssi) || !get(in, &v))
			break;
		r[i].type = (uint16_t)(lo | hi << 8);
		v = (uint8_t)(v % (dmax + 1));
		if (v > in->left)
			v = (uint8_t)in->left;
		if (used + fixed + v > size)
			break;
		used += fixed + v;
		r[i].dlen = v;
		r[i].data = in->p;
		in->p += v;
		in->left -= v;
	}
	return (i);
}

/* 7.7.65.2, field by field: Event_Type, Address_Type, Address, ... */
static void
legacy(struct le *l, struct in *in)
{
	struct rep r[LEGACY_MAX];
	uint8_t b[255], *q;
	size_t n, i;

	/* 254 octets after the subevent code, 1 of them Num_Reports */
	if ((n = reports(in, r, LEGACY_MAX, 10, LEGACY_DATA, 253,
	    false)) == 0)
		return;
	q = b;
	*q++ = NG_HCI_LEEV_ADVREP;
	*q++ = (uint8_t)n;
	for (i = 0; i < n; i++)
		*q++ = (uint8_t)r[i].type;
	for (i = 0; i < n; i++)
		*q++ = r[i].atype;
	for (i = 0; i < n; i++, q += 6)
		memcpy(q, (const uint8_t []){ r[i].addr, 1, 2, 3, 4, 5 }, 6);
	for (i = 0; i < n; i++)
		*q++ = r[i].dlen;
	for (i = 0; i < n; q += r[i].dlen, i++)
		memcpy(q, r[i].data, r[i].dlen);
	for (i = 0; i < n; i++)
		*q++ = r[i].rssi;
	allowed += (long)n;
	send_le(b, (size_t)(q - b));
	fa_pump(run, l, answer);
}

/* 7.7.65.13, field by field, as hci.c's ext_adv() reads it. */
static void
extended(struct le *l, struct in *in)
{
	struct rep r[EXT_MAX];
	uint8_t b[255], *q;
	size_t n, i;

	if ((n = reports(in, r, EXT_MAX, EXT_FIXED, EXT_DATA, 253,
	    true)) == 0)
		return;
	q = b;
	*q++ = LEEV_EXT_ADV;
	*q++ = (uint8_t)n;
	for (i = 0; i < n; i++, q += 2)
		le16enc(q, r[i].type);
	for (i = 0; i < n; i++)
		*q++ = r[i].atype;
	for (i = 0; i < n; i++, q += 6)
		memcpy(q, (const uint8_t []){ r[i].addr, 1, 2, 3, 4, 5 }, 6);
	/* Primary_PHY 1M, Secondary_PHY none, SID, TX_Power unknown */
	for (i = 0; i < n; i++)
		*q++ = 0x01;
	for (i = 0; i < n; i++)
		*q++ = 0x00;
	for (i = 0; i < n; i++)
		*q++ = 0xff;
	for (i = 0; i < n; i++)
		*q++ = 0x7f;
	for (i = 0; i < n; i++)
		*q++ = r[i].rssi;
	/* Periodic_Advertising_Interval, Direct_Address_Type, Address */
	memset(q, 0, 2 * n + n + 6 * n);
	q += 9 * n;
	for (i = 0; i < n; i++)
		*q++ = r[i].dlen;
	for (i = 0; i < n; q += r[i].dlen, i++)
		memcpy(q, r[i].data, r[i].dlen);
	allowed += (long)n;
	send_le(b, (size_t)(q - b));
	fa_pump(run, l, answer);
}

static uint32_t next_req;

static void
scan(struct le *l, bool on)
{
	/* Off: nothing found from the call on; on: from the call. */
	scanning = on;
	(void)le_scan(l, next_req++, on);
	fa_pump(run, l, answer);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct in in = { data, size };
	struct le *l;
	uint8_t mode = 0, s, v;

	(void)get(&in, &mode);
	ext = (mode & 2) != 0;
	k_ext = 0;
	k_auto = false;
	now_ms = 5000;
	started = scanning = false;
	allowed = nfound = 0;
	next_req = 2;
	hci_setsockopt = fa_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	clock_s_fn = fake_time;
	le_attach = fa_attach;
	le_l2cap = no_l2cap;
	le_sockerror = no_sockerror;
	le_send = no_send;

	fa_count_start();
	if ((l = le_new("ubt0", 1, on_event, NULL)) == NULL)
		abort();
	fa_pump(run, l, answer);
	if (!started || start_error != 0)
		abort();		/* the harness, not the engine */
	scan(l, true);
	while (get(&in, &s)) {
		switch (s % 8) {
		case 3:
		case 4:
			if (mode & 1)
				extended(l, &in);
			else
				raw(l, &in, LEEV_EXT_ADV);
			break;
		case 5:
			scan(l, !scanning);
			break;
		case 6:
			if (get(&in, &v)) {
				now_ms += (uint64_t)v * 100;
				fa_pump(run, l, answer);
			}
			break;
		default:
			if (mode & 1)
				legacy(l, &in);
			else
				raw(l, &in, NG_HCI_LEEV_ADVREP);
			break;
		}
	}
	le_free(l);
	fa_close();
	fa_count_end();
	return (0);
}
