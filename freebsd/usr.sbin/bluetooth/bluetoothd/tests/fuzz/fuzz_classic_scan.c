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
 * A libFuzzer target for what Classic devices in range answer to an
 * inquiry (task H2e, D546): the real Classic engine, classic.c with
 * hci.c underneath, scans against fuzz_adapter.c's fake adapter, and
 * the input is turned into Inquiry Result with RSSI (Core v7.0, Vol 4,
 * Part E, 7.7.33), Extended Inquiry Result (7.7.38), Remote Name
 * Request Complete (7.7.7) and Inquiry Complete (7.7.1) events.
 *
 * Input:
 *   octet 0	bit 0: events described (below), else raw
 *   then records, each starting with an octet s, by s modulo 8:
 *	0, 4, 7	Inquiry Result with RSSI
 *	1	Extended Inquiry Result
 *	2	Remote Name Request Complete
 *	3	Inquiry Complete
 *	5	the scan turned off, or on again
 *	6	the clock moved on by (next octet) x 100 ms
 *   A raw event is a length octet and that many parameter octets.  A
 *   described one is laid out by the target with every count and length
 *   right, from: for 7.7.33 a count octet, then for each response an
 *   octet that varies the address, Page_Scan_Repetition_Mode, an octet
 *   of the Class of Device, Clock_Offset's low octet and RSSI; for
 *   7.7.38 the address octet, Page_Scan_Repetition_Mode, RSSI, a length
 *   octet and the EIR data; for 7.7.7 Status, the address octet, a
 *   length octet and the name; for 7.7.1 Status.
 *
 * abort() (a finding) if: a device is found by an inquiry result while
 * not scanning, not as Classic, with an address type other than 0 or
 * a name over 248 octets, or more often than results and names were
 * sent; or an allocation is left.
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

#include "classic.h"
#include "clock.h"
#include "engine.h"
#include "hci.h"
#include "fuzz_adapter.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

/* As classic_test.c's own copies */
#define	OP(g, c)	((uint16_t)(((g) << 10) | (c)))
#define	OP_INQUIRY	OP(0x01, 0x0001)	/* 7.1.1 */
#define	OP_NAME		OP(0x01, 0x0019)	/* 7.1.19 */
#define	OP_SSP_READ	OP(0x03, 0x0055)	/* 7.3.58 */
#define	OP_SCAN_READ	OP(0x03, 0x0019)	/* 7.3.17 */
#define	EV_INQ_DONE	0x01			/* 7.7.1 */
#define	EV_NAME		0x07			/* 7.7.7 */
#define	EV_RSSI		0x22			/* 7.7.33 */
#define	EV_EIR		0x2f			/* 7.7.38 */
#define	RSSI_ONE	14	/* octets of each response, 7.7.33 */
#define	RSSI_MAX	18	/* as many as fit in 255 octets */
#define	EIR_SIZE	240
#define	NAME_SIZE	248

static uint64_t now_ms;
static uint64_t fake_clock(void) { return (now_ms); }

static int
no_ioctl(int fd __unused, unsigned long req __unused, void *data __unused)
{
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
answer(uint16_t op, const uint8_t *params __unused, size_t plen __unused,
    struct fa_reply *r)
{
	switch (op) {
	case OP_INQUIRY:
	case OP_NAME:
		r->kind = FA_STATUS;
		break;
	case OP_SSP_READ:
	case OP_SCAN_READ:
		r->ret[0] = 0;		/* the mode, or no scans: off */
		r->len = 1;
		break;
	}
}

static void
run(void *c)
{
	(void)classic_run(c);
}

/* --- The engine's events --- */

static bool started, scanning, by_name;
static int start_error;
static long allowed, nfound;

static void
on_event(void *arg __unused, const struct engine_event *e)
{
	if (e->kind == ENGINE_DONE && e->req == 1) {
		started = true;
		start_error = e->error;
	}
	if (e->kind != ENGINE_FOUND)
		return;
	/* A name asked for may come in after the scan stopped. */
	if ((!scanning && !by_name) || !e->found.classic ||
	    e->found.addr_type != 0 || e->found.name_len > NAME_SIZE ||
	    ++nfound > allowed)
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

/* Up to max octets of the input, at most what is left. */
static size_t
take(struct in *in, uint8_t *to, size_t max)
{
	size_t n = max < in->left ? max : in->left;

	memcpy(to, in->p, n);
	in->p += n;
	in->left -= n;
	return (n);
}

static void
send_ev(struct classic *c, uint8_t code, const uint8_t *p, size_t len,
    long n)
{
	by_name = code == EV_NAME;
	allowed += n;
	fa_event(code, p, len);
	fa_pump(run, c, answer);
	by_name = false;
}

static void
addr(uint8_t *to, uint8_t v)
{
	to[0] = v;
	to[1] = 1, to[2] = 2, to[3] = 3, to[4] = 4, to[5] = 5;
}

static void
raw(struct classic *c, struct in *in, uint8_t code)
{
	uint8_t b[255], n;
	size_t len;

	if (!get(in, &n))
		return;
	len = take(in, b, n);
	send_ev(c, code, b, len, code == EV_RSSI ? (len > 0 ? b[0] : 0) :
	    code == EV_INQ_DONE ? 0 : 1);
}

/* 7.7.33: each parameter for all responses in turn, as classic.c reads */
static void
rssi(struct classic *c, struct in *in)
{
	uint8_t b[255], v[RSSI_MAX][5];
	size_t n, i, j;

	if (!get(in, b))
		return;
	n = b[0] % RSSI_MAX + 1;
	for (i = 0; i < n; i++)
		for (j = 0; j < 5; j++)
			if (!get(in, &v[i][j]))
				goto out;
out:
	if ((n = i) == 0)
		return;
	memset(b, 0, sizeof(b));
	b[0] = (uint8_t)n;
	for (i = 0; i < n; i++) {
		addr(b + 1 + 6 * i, v[i][0]);
		b[1 + 6 * n + i] = v[i][1];		/* PSRM */
		/* Reserved, n octets: zero.  Class of Device, 3 each */
		b[1 + 8 * n + 3 * i] = 0x04;
		b[1 + 8 * n + 3 * i + 1] = v[i][2];
		b[1 + 8 * n + 3 * i + 2] = 0x24;
		b[1 + 11 * n + 2 * i] = v[i][3];	/* Clock_Offset */
		b[1 + 13 * n + i] = v[i][4];		/* RSSI */
	}
	send_ev(c, EV_RSSI, b, 1 + RSSI_ONE * n, (long)n);
}

/* 7.7.38: one response, the EIR data padded with zeros to 240 octets */
static void
eir(struct classic *c, struct in *in)
{
	uint8_t b[255], a, n;

	memset(b, 0, sizeof(b));
	if (!get(in, &a) || !get(in, &b[7]) || !get(in, &b[14]) ||
	    !get(in, &n))
		return;
	b[0] = 1;
	addr(b + 1, a);
	b[9] = 0x04, b[10] = 0x04, b[11] = 0x24;	/* Class of Device */
	(void)take(in, b + 15, n % (EIR_SIZE + 1));
	send_ev(c, EV_EIR, b, sizeof(b), 1);
}

/* 7.7.7: Status, BD_ADDR, Remote_Name of 248 octets */
static void
name(struct classic *c, struct in *in)
{
	uint8_t b[255], a, n;

	memset(b, 0, sizeof(b));
	if (!get(in, &b[0]) || !get(in, &a) || !get(in, &n))
		return;
	addr(b + 1, a);
	(void)take(in, b + 7, n % (NAME_SIZE + 1));
	send_ev(c, EV_NAME, b, sizeof(b), 1);
}

static void
inq_done(struct classic *c, struct in *in)
{
	uint8_t st;

	if (get(in, &st))
		send_ev(c, EV_INQ_DONE, &st, 1, 0);
}

static uint32_t next_req;

static void
scan(struct classic *c, bool on)
{
	/* Off: nothing found by an inquiry from the call on. */
	scanning = on;
	(void)classic_scan(c, next_req++, on);
	fa_pump(run, c, answer);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct in in = { data, size };
	struct classic *c;
	uint8_t mode = 0, s, v;
	bool desc;

	(void)get(&in, &mode);
	desc = (mode & 1) != 0;
	now_ms = 5000;
	started = scanning = by_name = false;
	allowed = nfound = 0;
	next_req = 2;
	hci_setsockopt = fa_setsockopt;
	hci_ioctl = no_ioctl;
	clock_ms_fn = fake_clock;
	classic_attach = fa_attach;
	classic_l2cap = no_l2cap;
	classic_sockerror = no_sockerror;
	classic_listen = no_listen;
	classic_accept = no_accept;

	fa_count_start();
	if ((c = classic_new("ubt0", 1, on_event, NULL)) == NULL)
		abort();
	fa_pump(run, c, answer);
	if (!started || start_error != 0)
		abort();		/* the harness, not the engine */
	scan(c, true);
	while (get(&in, &s)) {
		switch (s % 8) {
		case 1:
			if (desc)
				eir(c, &in);
			else
				raw(c, &in, EV_EIR);
			break;
		case 2:
			if (desc)
				name(c, &in);
			else
				raw(c, &in, EV_NAME);
			break;
		case 3:
			if (desc)
				inq_done(c, &in);
			else
				raw(c, &in, EV_INQ_DONE);
			break;
		case 5:
			scan(c, !scanning);
			break;
		case 6:
			if (get(&in, &v)) {
				now_ms += (uint64_t)v * 100;
				fa_pump(run, c, answer);
			}
			break;
		default:
			if (desc)
				rssi(c, &in);
			else
				raw(c, &in, EV_RSSI);
			break;
		}
	}
	classic_free(c);
	fa_close();
	fa_count_end();
	return (0);
}
