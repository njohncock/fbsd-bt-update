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
 * Tests of classic.c and classic_pair.c, with hci.c underneath (task
 * G2a): the test plays the adapter over a socket pair.  Packets are laid
 * out as Bluetooth Core v7.0, Vol 4, Part E, sections 7.1, 7.3 and 7.7
 * say, and extended inquiry response data as Vol 3 Part C, section 8.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/socket.h>
#include <sys/event.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "ad.h"
#include "classic.h"
#include "clock.h"
#include "hci.h"
#include "priv.h"
#include "sdp.h"

#include "ds_desc.h"

/*
 * Our own copies of the values, not ng_hci.h's or hci_codes.h's, so that
 * a wrong value there is caught here (review C1).
 */
#define	OP(g, c)	((uint16_t)(((g) << 10) | (c)))
#define	OP_INQUIRY	OP(0x01, 0x0001)	/* 7.1.1 */
#define	OP_CANCEL	OP(0x01, 0x0002)	/* 7.1.2 */
#define	OP_NAME		OP(0x01, 0x0019)	/* 7.1.19 */
#define	OP_INQ_MODE	OP(0x03, 0x0045)	/* 7.3.50 */
#define	OP_SSP_READ	OP(0x03, 0x0055)	/* 7.3.58 */
#define	OP_SSP_WRITE	OP(0x03, 0x0056)	/* 7.3.59 */
#define	OP_SCAN_READ	OP(0x03, 0x0019)	/* 7.3.17 */
#define	OP_SCAN_WRITE	OP(0x03, 0x001a)	/* 7.3.18 */
/* Secure Connections, G13 */
#define	OP_SC_READ	OP(0x03, 0x0079)	/* 7.3.91 */
#define	OP_SC_WRITE	OP(0x03, 0x007a)	/* 7.3.92 */
#define	OP_FEATURES	OP(0x04, 0x0004)	/* 7.4.4 */
#define	EV_COMPL	0x0e			/* 7.7.14 */
#define	EV_STATUS	0x0f			/* 7.7.15 */
#define	EV_INQ_DONE	0x01			/* 7.7.1 */
#define	EV_NAME		0x07			/* 7.7.7 */
#define	EV_RSSI		0x22			/* 7.7.33 */
#define	EV_EIR		0x2f			/* 7.7.38 */
/* Pairing, G2b2a */
#define	OP_CONNECT	OP(0x01, 0x0005)	/* 7.1.5 */
#define	OP_DISCONNECT	OP(0x01, 0x0006)	/* 7.1.6 */
#define	OP_KEY_REPLY	OP(0x01, 0x000b)	/* 7.1.10 */
#define	OP_KEY_NEG	OP(0x01, 0x000c)	/* 7.1.11 */
#define	OP_PIN_REPLY	OP(0x01, 0x000d)	/* 7.1.12 */
#define	OP_PIN_NEG	OP(0x01, 0x000e)	/* 7.1.13 */
#define	OP_AUTH		OP(0x01, 0x0011)	/* 7.1.15 */
#define	OP_IO_REPLY	OP(0x01, 0x002b)	/* 7.1.29 */
#define	OP_CONFIRM	OP(0x01, 0x002c)	/* 7.1.30 */
#define	OP_CONFIRM_NEG	OP(0x01, 0x002d)	/* 7.1.31 */
#define	OP_PASSKEY_NEG	OP(0x01, 0x002f)	/* 7.1.33 */
#define	OP_OOB_NEG	OP(0x01, 0x0033)	/* 7.1.35 */
#define	OP_IO_NEG	OP(0x01, 0x0034)	/* 7.1.36 */
#define	EV_CONN		0x03			/* 7.7.3 */
#define	EV_DISCONN	0x05			/* 7.7.5 */
#define	EV_AUTH		0x06			/* 7.7.6 */
#define	EV_PIN		0x16			/* 7.7.22 */
#define	EV_KEY_REQ	0x17			/* 7.7.23 */
#define	EV_KEY		0x18			/* 7.7.24 */
#define	EV_IO_REQ	0x31			/* 7.7.40 */
#define	EV_CONFIRM	0x33			/* 7.7.42 */
#define	EV_PASSKEY	0x34			/* 7.7.43 */
#define	EV_OOB		0x35			/* 7.7.44 */
#define	EV_SSP_DONE	0x36			/* 7.7.45 */
#define	EV_IO_RESP	0x32			/* 7.7.41 */
#define	EV_CONN_REQ	0x04			/* 7.7.4, G14 */
#define	EV_PASSKEY_NOTE	0x3b			/* 7.7.48 */
/* Links to paired devices, secured (K293) */
#define	OP_ENCRYPT	OP(0x01, 0x0013)	/* 7.1.16 */
#define	EV_ENC		0x08			/* 7.7.8 */
/* Each encrypted link's key size (H1) */
#define	OP_KEY_SIZE	OP(0x05, 0x0008)	/* 7.5.7 */

static uint64_t now_ms = 5000;
static uint64_t fake_clock(void) { return (now_ms); }

static int
fake_setsockopt(int fd __unused, int level __unused, int name __unused,
    const void *val __unused, socklen_t len __unused)
{
	return (0);
}

static int
fake_ioctl(int fd __unused, unsigned long req __unused, void *data __unused)
{
	ATF_CHECK_MSG(false, "no ioctl expected");
	errno = EINVAL;
	return (-1);
}

static int adapter = -1, attach_error;

static int
fake_attach(const char *name, int *hci, bool *created, uint32_t *id)
{
	int sv[2];

	ATF_CHECK_STREQ(name, "ubt0");
	if (attach_error != 0)
		return (attach_error);
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) == 0);
	ATF_REQUIRE(fcntl(sv[1], F_SETFL, O_NONBLOCK) == 0);
	adapter = sv[1];
	*hci = sv[0];
	*created = false;
	*id = 7;
	return (0);
}

static struct engine_event evs[256];
static int nevs, ev_next;

static void
on_event(void *arg __unused, const struct engine_event *e)
{
	ATF_REQUIRE(nevs < (int)nitems(evs));
	evs[nevs++] = *e;
}

static const struct engine_event *
ev(enum engine_event_kind kind)
{
	if (ev_next >= nevs) {
		ATF_CHECK_MSG(false, "no event, want %d", kind);
		return (NULL);
	}
	ATF_CHECK_EQ_MSG(evs[ev_next].kind, kind, "event %d, want %d",
	    evs[ev_next].kind, kind);
	return (&evs[ev_next++]);
}

static void
no_more_events(void)
{
	ATF_CHECK_EQ_MSG(ev_next, nevs, "%d events left", nevs - ev_next);
}

static void
done_ev(uint32_t req, int error)
{
	const struct engine_event *e = ev(ENGINE_DONE);

	if (e != NULL) {
		ATF_CHECK_EQ(e->req, req);
		ATF_CHECK_EQ(e->error, error);
	}
}

static void
event(struct classic *c, uint8_t code, const uint8_t *p, size_t len)
{
	uint8_t b[300];

	ATF_REQUIRE(len <= 255);
	b[0] = NG_HCI_EVENT_PKT;
	b[1] = code;
	b[2] = (uint8_t)len;
	memcpy(b + 3, p, len);
	ATF_REQUIRE_EQ(send(adapter, b, 3 + len, 0), (ssize_t)(3 + len));
	classic_run(c);
	classic_run(c);
}

static void
complete(struct classic *c, uint16_t op, uint8_t status)
{
	uint8_t p[4] = { 1 };

	le16enc(p + 1, op);
	p[3] = status;
	event(c, EV_COMPL, p, 4);
}

/* Command Complete with Status and one more return parameter. */
static void
complete2(struct classic *c, uint16_t op, uint8_t status, uint8_t value)
{
	uint8_t p[5] = { 1 };

	le16enc(p + 1, op);
	p[3] = status;
	p[4] = value;
	event(c, EV_COMPL, p, 5);
}

static void
status_ev(struct classic *c, uint16_t op, uint8_t status)
{
	uint8_t p[4] = { status, 1 };

	le16enc(p + 2, op);
	event(c, EV_STATUS, p, 4);
}

/* The next command classic.c sent: its parameters' length. */
static size_t
cmd(uint16_t want, uint8_t *params)
{
	uint8_t b[300];
	ssize_t r;

	r = recv(adapter, b, sizeof(b), 0);
	if (r < 0) {
		ATF_CHECK_MSG(want == 0, "no command, want %#x", want);
		return (0);
	}
	ATF_REQUIRE(r >= 4);
	ATF_CHECK_EQ_MSG(le16dec(b + 1), want, "command %#x, want %#x",
	    le16dec(b + 1), want);
	if (params != NULL)
		memcpy(params, b + 4, (size_t)r - 4);
	return ((size_t)r - 4);
}

static void
no_command(void)
{
	(void)cmd(0, NULL);
}

static struct classic *
start_only(void)
{
	struct classic *c;
	uint8_t p[8];

	hci_setsockopt = fake_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	classic_attach = fake_attach;
	nevs = ev_next = 0;
	attach_error = 0;
	c = classic_new("ubt0", 1, on_event, NULL);
	ATF_REQUIRE(c != NULL);
	ATF_REQUIRE(classic_fd(c) >= 0);
	/* 7.3.58: read only, no parameters (K279) */
	ATF_CHECK_EQ(cmd(OP_SSP_READ, p), 0);
	return (c);
}

/*
 * Feature page 2 asked for (7.4.4), after the mode was read, and answered:
 * Status, Page_Number, Max_Page_Number, 8 octets, bit 136 (octet 1,
 * bit 0) set if sc.  As the AX201's page 2 (K613), less that bit.
 */
static void
features(struct classic *c, bool sc)
{
	uint8_t p[8], r[14] = { 1 };

	ATF_REQUIRE_EQ(cmd(OP_FEATURES, p), 1);
	ATF_CHECK_EQ(p[0], 0x02);
	le16enc(r + 1, OP_FEATURES);
	r[4] = 2;
	r[5] = 2;
	r[6] = 0x20;
	r[7] = sc ? 0x0b : 0x0a;
	event(c, EV_COMPL, r, sizeof(r));
}

/* The inquiry mode, after the Simple Pairing Mode was read. */
static void
inquiry_mode(struct classic *c)
{
	uint8_t p[8];

	/* 7.3.50: Inquiry_Mode 0x02, with RSSI or extended */
	ATF_CHECK_EQ(cmd(OP_INQ_MODE, p), 1);
	ATF_CHECK_EQ(p[0], 0x02);
	(void)c;
}

/*
 * Read as off: Scan_Enable read, set to 0 if it is not, then the mode
 * written on (G2b1, D155, K284).
 */
static void
ssp_write(struct classic *c, uint8_t scan)
{
	uint8_t p[8];

	complete2(c, OP_SSP_READ, 0, 0x00);
	features(c, false);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, scan);
	if (scan != 0) {
		/* 7.3.18: Scan_Enable 0x00, no scans */
		ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
		ATF_CHECK_EQ(p[0], 0x00);
		complete(c, OP_SCAN_WRITE, 0);
	}
	/* 7.3.59: Simple_Pairing_Mode 0x01, enabled */
	ATF_REQUIRE_EQ(cmd(OP_SSP_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x01);
}

/* Scan_Enable put back as it was. */
static void
scan_back(struct classic *c, uint8_t scan, uint8_t status)
{
	uint8_t p[8];

	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], scan);
	complete(c, OP_SCAN_WRITE, status);
}

/* Set up: Simple Pairing Mode read and written, then the inquiry mode. */
static struct classic *
start(void)
{
	struct classic *c = start_only();
	uint8_t p[8];

	ssp_write(c, 0x02);		/* base: connectable (K284) */
	complete(c, OP_SSP_WRITE, 0);
	scan_back(c, 0x02, 0);
	/* 7.3.50: Inquiry_Mode 0x02, with RSSI or extended */
	ATF_CHECK_EQ(cmd(OP_INQ_MODE, p), 1);
	ATF_CHECK_EQ(p[0], 0x02);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	return (c);
}

static void
scan_on(struct classic *c, uint32_t req)
{
	uint8_t p[8];

	ATF_CHECK_EQ(classic_scan(c, req, true), 0);
	/* 7.1.1: LAP (GIAC 0x9E8B33, LSB first), Inquiry_Length, Num */
	ATF_REQUIRE_EQ(cmd(OP_INQUIRY, p), 5);
	ATF_CHECK(p[0] == 0x33 && p[1] == 0x8b && p[2] == 0x9e);
	ATF_CHECK(p[3] >= 0x01 && p[3] <= 0x30);
	ATF_CHECK_EQ(p[4], 0);
	status_ev(c, OP_INQUIRY, 0);
	done_ev(req, 0);
}

static const uint8_t spk[6] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06 };
static const uint8_t tv[6] = { 0x11, 0x12, 0x13, 0x14, 0x15, 0x16 };
#define	COD_SPEAKER	0x240404	/* as K276's: Audio/Video, headset */

/* 7.7.38, with EIR data from eir, eir_len bytes, the rest zeros. */
static void
eir_ev(struct classic *c, const uint8_t *addr, uint32_t cod, int8_t rssi,
    const uint8_t *eir, size_t eir_len)
{
	uint8_t p[255];

	memset(p, 0, sizeof(p));
	p[0] = 1;
	memcpy(p + 1, addr, 6);
	p[7] = 0x01;			/* R1 */
	p[9] = cod & 0xff;
	p[10] = (cod >> 8) & 0xff;
	p[11] = (cod >> 16) & 0xff;
	le16enc(p + 12, 0x1234);
	p[14] = (uint8_t)rssi;
	memcpy(p + 15, eir, eir_len);
	event(c, EV_EIR, p, sizeof(p));
}

ATF_TC_WITHOUT_HEAD(setup);
ATF_TC_BODY(setup, tc)
{
	struct classic *c = start();

	no_more_events();
	classic_free(c);
	no_more_events();
}

ATF_TC_WITHOUT_HEAD(setup_refused);
ATF_TC_BODY(setup_refused, tc)
{
	struct classic *c = start_only();

	/* The mode not read: only noted, the set-up goes on. */
	complete(c, OP_SSP_READ, 0x01);	/* Unknown HCI Command */
	features(c, false);
	inquiry_mode(c);
	no_more_events();
	/* The inquiry mode refused: no Classic devices. */
	complete(c, OP_INQ_MODE, 0x12);	/* Invalid Parameters */
	done_ev(1, EIO);
	no_command();
	/* Without the set-up, no inquiry. */
	ATF_CHECK_EQ(classic_scan(c, 2, true), 0);
	classic_run(c);
	done_ev(2, ENOTSUP);
	no_command();
	classic_free(c);
	no_more_events();
}

/* The write refused, as with links up (K279): the set-up goes on. */
ATF_TC_WITHOUT_HEAD(setup_ssp_refused);
ATF_TC_BODY(setup_ssp_refused, tc)
{
	struct classic *c = start_only();

	ssp_write(c, 0x02);
	complete(c, OP_SSP_WRITE, 0x0c);	/* Command Disallowed */
	scan_back(c, 0x02, 0);			/* put back all the same */
	inquiry_mode(c);
	no_more_events();
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	/* Scanning works without it. */
	scan_on(c, 2);
	classic_free(c);
	no_more_events();
}

/* Scanning already off: nothing turned off, nothing put back. */
ATF_TC_WITHOUT_HEAD(setup_scan_off);
ATF_TC_BODY(setup_scan_off, tc)
{
	struct classic *c = start_only();

	ssp_write(c, 0x00);
	complete(c, OP_SSP_WRITE, 0);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	classic_free(c);
	no_more_events();
}

/* Scan_Enable not read: the write tried as it is, nothing put back. */
ATF_TC_WITHOUT_HEAD(setup_scan_unread);
ATF_TC_BODY(setup_scan_unread, tc)
{
	struct classic *c = start_only();
	uint8_t p[8];

	complete2(c, OP_SSP_READ, 0, 0x00);
	features(c, false);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, p), 0);
	complete(c, OP_SCAN_READ, 0x01);
	ATF_REQUIRE_EQ(cmd(OP_SSP_WRITE, p), 1);
	complete(c, OP_SSP_WRITE, 0x0c);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	classic_free(c);
	/* A reserved value is not read either. */
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x00);
	features(c, false);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x04);
	ATF_REQUIRE_EQ(cmd(OP_SSP_WRITE, p), 1);
	complete(c, OP_SSP_WRITE, 0);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	classic_free(c);
	no_more_events();
}

/* Scanning not turned off: the write tried, nothing to put back. */
ATF_TC_WITHOUT_HEAD(setup_scan_stays);
ATF_TC_BODY(setup_scan_stays, tc)
{
	struct classic *c = start_only();
	uint8_t p[8];

	complete2(c, OP_SSP_READ, 0, 0x00);
	features(c, false);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x03);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	complete(c, OP_SCAN_WRITE, 0x0c);
	ATF_REQUIRE_EQ(cmd(OP_SSP_WRITE, p), 1);
	complete(c, OP_SSP_WRITE, 0x0c);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	classic_free(c);
	no_more_events();
}

/* Scanning not put back: logged, the set-up still ends well. */
ATF_TC_WITHOUT_HEAD(setup_scan_not_back);
ATF_TC_BODY(setup_scan_not_back, tc)
{
	struct classic *c = start_only();

	ssp_write(c, 0x03);
	complete(c, OP_SSP_WRITE, 0);
	scan_back(c, 0x03, 0x0c);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	classic_free(c);
	no_more_events();
}

/* Already on, or not read: no write. */
ATF_TC_WITHOUT_HEAD(setup_ssp_on);
ATF_TC_BODY(setup_ssp_on, tc)
{
	struct classic *c = start_only();

	complete2(c, OP_SSP_READ, 0, 0x01);
	features(c, false);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	classic_free(c);
	no_more_events();
}

/* A short answer, or a mode not 0 or 1: noted as not read. */
ATF_TC_WITHOUT_HEAD(setup_ssp_odd);
ATF_TC_BODY(setup_ssp_odd, tc)
{
	struct classic *c = start_only();

	complete(c, OP_SSP_READ, 0);		/* no mode at all */
	features(c, false);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	classic_free(c);
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x07);	/* reserved */
	features(c, false);
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
	classic_free(c);
	no_more_events();
}

ATF_TC_WITHOUT_HEAD(attach_fails);
ATF_TC_BODY(attach_fails, tc)
{
	hci_setsockopt = fake_setsockopt;
	clock_ms_fn = fake_clock;
	classic_attach = fake_attach;
	attach_error = ENXIO;
	errno = 0;
	ATF_CHECK(classic_new("ubt0", 1, on_event, NULL) == NULL);
	ATF_CHECK_EQ(errno, ENXIO);
}

ATF_TC_WITHOUT_HEAD(free_cancels);
ATF_TC_BODY(free_cancels, tc)
{
	struct classic *c = start_only();

	classic_free(c);
	done_ev(1, ECANCELED);
	no_more_events();
}

/* A name in the inquiry data: found once, no name asked. */
ATF_TC_WITHOUT_HEAD(scan_eir_name);
ATF_TC_BODY(scan_eir_name, tc)
{
	static const uint8_t eir[] = {
		0x02, 0x01, 0x1a,		/* Flags */
		0x0b, 0x09, 'U', 'E', ' ', 'B', 'O', 'O', 'M', ' ', '2',
		    ' ',			/* Complete Local Name */
	};
	struct classic *c = start();
	const struct engine_event *e;

	scan_on(c, 2);
	eir_ev(c, spk, COD_SPEAKER, -60, eir, sizeof(eir));
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(e->found.classic);
		ATF_CHECK(e->found.has_class);
		ATF_CHECK_EQ(e->found.class_of_device, COD_SPEAKER);
		ATF_CHECK_EQ(e->found.addr_type, 0);
		ATF_CHECK(memcmp(e->found.addr, spk, 6) == 0);
		ATF_CHECK_EQ(e->found.rssi, -60);
		ATF_CHECK_EQ(e->found.name_len, 10);
		ATF_CHECK(memcmp(e->found.name, "UE BOOM 2 ", 10) == 0);
	}
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	/* No name to ask: the next inquiry at once. */
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	no_more_events();
	classic_free(c);
	no_more_events();
}

/*
 * No name in the inquiry data (7.7.33, two responses in one event): each
 * asked once, after the inquiry, then the next inquiry.
 */
ATF_TC_WITHOUT_HEAD(scan_names);
ATF_TC_BODY(scan_names, tc)
{
	struct classic *c = start();
	const struct engine_event *e;
	uint8_t p[255];
	size_t n;

	scan_on(c, 2);
	/* Num_Responses 2, then BD_ADDR[i], PSRM[i], Reserved[i] x2... */
	memset(p, 0, sizeof(p));
	p[0] = 2;
	memcpy(p + 1, spk, 6);
	memcpy(p + 7, tv, 6);
	p[13] = 0x01;
	p[14] = 0x02;			/* PSRM */
	p[17] = 0x04; p[18] = 0x04; p[19] = 0x24;	/* COD_SPEAKER */
	p[20] = 0x14; p[21] = 0x04; p[22] = 0x2c;
	le16enc(p + 23, 0x8123);	/* bit 15 reserved here: cleared */
	le16enc(p + 25, 0x0456);
	p[27] = (uint8_t)-50;
	p[28] = (uint8_t)-70;
	event(c, EV_RSSI, p, 29);
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->found.addr, spk, 6) == 0);
		ATF_CHECK_EQ(e->found.class_of_device, COD_SPEAKER);
		ATF_CHECK_EQ(e->found.rssi, -50);
		ATF_CHECK_EQ(e->found.name_len, 0);
	}
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->found.addr, tv, 6) == 0);
		ATF_CHECK_EQ(e->found.class_of_device, 0x2c0414);
		ATF_CHECK_EQ(e->found.rssi, -70);
	}
	/* Found again in the same inquiry: asked once only. */
	event(c, EV_RSSI, p, 29);
	(void)ev(ENGINE_FOUND);
	(void)ev(ENGINE_FOUND);
	no_command();
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	/* 7.1.19: BD_ADDR, PSRM, Reserved, Clock_Offset with bit 15 set */
	ATF_REQUIRE_EQ(cmd(OP_NAME, p), 10);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(p[6], 0x01);
	ATF_CHECK_EQ(p[7], 0);
	ATF_CHECK_EQ(le16dec(p + 8), 0x8123);
	status_ev(c, OP_NAME, 0);
	/* 7.7.7: Status, BD_ADDR, Remote_Name (248, NUL-terminated) */
	memset(p, 0, sizeof(p));
	memcpy(p + 1, spk, 6);
	memcpy(p + 7, "UE BOOM 2", 9);
	event(c, EV_NAME, p, 255);
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->found.addr, spk, 6) == 0);
		ATF_CHECK(e->found.classic && e->found.has_class);
		ATF_CHECK_EQ(e->found.class_of_device, COD_SPEAKER);
		ATF_CHECK_EQ(e->found.name_len, 9);
		ATF_CHECK(memcmp(e->found.name, "UE BOOM 2", 9) == 0);
		ATF_CHECK_EQ(e->found.rssi, 127);
	}
	n = cmd(OP_NAME, p);
	ATF_CHECK_EQ(n, 10);
	ATF_CHECK(memcmp(p, tv, 6) == 0);
	ATF_CHECK_EQ(le16dec(p + 8), 0x8456);
	/* Page Timeout (0x04): no name, the scan goes on. */
	status_ev(c, OP_NAME, 0);
	memset(p, 0, sizeof(p));
	p[0] = 0x04;
	memcpy(p + 1, tv, 6);
	event(c, EV_NAME, p, 255);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	/* Not asked again in this scan. */
	event(c, EV_RSSI, (uint8_t []){ 1, 0x11, 0x12, 0x13, 0x14, 0x15,
	    0x16, 1, 0, 0x14, 0x04, 0x2c, 0x56, 0x04, 0xb0 }, 15);
	(void)ev(ENGINE_FOUND);
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	no_more_events();
	classic_free(c);
	no_more_events();
}

/* A name request the adapter refuses: the next, then the inquiry. */
ATF_TC_WITHOUT_HEAD(name_refused);
ATF_TC_BODY(name_refused, tc)
{
	struct classic *c = start();

	scan_on(c, 2);
	event(c, EV_RSSI, (uint8_t []){ 1, 0x01, 0x02, 0x03, 0x04, 0x05,
	    0x06, 1, 0, 0x04, 0x04, 0x24, 0x00, 0x00, 0xc4 }, 15);
	(void)ev(ENGINE_FOUND);
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	ATF_CHECK_EQ(cmd(OP_NAME, NULL), 10);
	status_ev(c, OP_NAME, 0x0c);	/* Command Disallowed */
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	no_more_events();
	classic_free(c);
	no_more_events();
}

ATF_TC_WITHOUT_HEAD(scan_off);
ATF_TC_BODY(scan_off, tc)
{
	struct classic *c = start();

	scan_on(c, 2);
	/* Already on: answered at once. */
	ATF_CHECK_EQ(classic_scan(c, 3, true), 0);
	classic_run(c);
	done_ev(3, 0);
	ATF_CHECK_EQ(classic_scan(c, 4, false), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	/* Busy until the cancel ends. */
	ATF_CHECK_EQ(classic_scan(c, 5, true), 0);
	classic_run(c);
	done_ev(5, EBUSY);
	complete(c, OP_CANCEL, 0);
	done_ev(4, 0);
	/* Results after the cancel are not told; no next inquiry. */
	event(c, EV_RSSI, (uint8_t []){ 1, 0x01, 0x02, 0x03, 0x04, 0x05,
	    0x06, 1, 0, 0x04, 0x04, 0x24, 0x00, 0x00, 0xc4 }, 15);
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	no_command();
	no_more_events();
	/* Off when off: answered at once. */
	ATF_CHECK_EQ(classic_scan(c, 6, false), 0);
	classic_run(c);
	done_ev(6, 0);
	classic_free(c);
	no_more_events();
}

ATF_TC_WITHOUT_HEAD(inquiry_refused);
ATF_TC_BODY(inquiry_refused, tc)
{
	struct classic *c = start();

	ATF_CHECK_EQ(classic_scan(c, 2, true), 0);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0x0c);
	done_ev(2, EIO);
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	no_command();
	classic_free(c);
	no_more_events();
}

/* Wrong lengths and counts are dropped, whole. */
ATF_TC_WITHOUT_HEAD(damaged);
ATF_TC_BODY(damaged, tc)
{
	struct classic *c = start();
	uint8_t p[255];
	size_t n;
	int i;

	scan_on(c, 2);
	memset(p, 0, sizeof(p));
	p[0] = 1;
	for (n = 0; n < sizeof(p); n++)
		event(c, EV_EIR, p, n);		/* 254 and less: short */
	p[0] = 2;
	event(c, EV_EIR, p, 255);		/* Num_Responses must be 1 */
	p[0] = 0;
	event(c, EV_RSSI, p, 1);
	for (n = 0; n < 2 * 14 + 1; n++)
		if (n != 15) {
			p[0] = 1;
			event(c, EV_RSSI, p, n);
		}
	event(c, EV_NAME, p, 254);
	no_more_events();
	/* Random events of every kind: never a crash. */
	for (i = 0; i < 2000; i++) {
		n = arc4random_uniform(256);
		arc4random_buf(p, n);
		event(c, (uint8_t []){ EV_EIR, EV_RSSI, EV_NAME,
		    EV_INQ_DONE }[i % 4], p, n);
	}
	classic_free(c);
	ATF_CHECK(nevs < (int)nitems(evs));
}

/* The inquiry data parser on its own (Vol 3 Part C, section 8). */
ATF_TC_WITHOUT_HEAD(eir_parse);
ATF_TC_BODY(eir_parse, tc)
{
	struct engine_found f;
	uint8_t d[240];
	size_t len;
	int i;

	/* Shortened (0x08), then Complete (0x09): the complete one wins. */
	memset(&f, 0, sizeof(f));
	ad_parse((const uint8_t []){ 0x03, 0x08, 'U', 'E', 0x04, 0x09, 'B',
	    'o', 'x', 0x00, 0x05, 0x09, 'z', 'z', 'z', 'z' }, 16, &f);
	ATF_CHECK_EQ(f.name_len, 3);
	ATF_CHECK(memcmp(f.name, "Box", 3) == 0);
	/* A structure running past the end: ignored with what follows. */
	memset(&f, 0, sizeof(f));
	ad_parse((const uint8_t []){ 0x09, 0x09, 'a', 'b' }, 4, &f);
	ATF_CHECK_EQ(f.name_len, 0);
	/* Random data: never past the end, never a name too long. */
	for (i = 0; i < 20000; i++) {
		len = arc4random_uniform(sizeof(d) + 1);
		arc4random_buf(d, len);
		memset(&f, 0, sizeof(f));
		ad_parse(d, len, &f);
		ATF_CHECK(f.name_len <= len);
	}
}

/* --- Pairing (G2b2a, D157) --- */

#define	HANDLE		0x0042
#define	PDEV		9

/* An event that carries only BD_ADDR. */
static void
addr_ev(struct classic *c, uint8_t code, const uint8_t *addr)
{
	event(c, code, addr, 6);
}

/* A reply command: BD_ADDR first; answered with success. */
static void
reply_cmd(struct classic *c, uint16_t op, const uint8_t *addr, size_t len)
{
	uint8_t p[32];

	ATF_REQUIRE_EQ(cmd(op, p), len);
	ATF_CHECK(memcmp(p, addr, 6) == 0);
	complete(c, op, 0);
}

static void
conn_ev(struct classic *c, uint8_t status, const uint8_t *addr)
{
	uint8_t p[11];

	p[0] = status;
	le16enc(p + 1, HANDLE);
	memcpy(p + 3, addr, 6);
	p[9] = 0x01;			/* ACL */
	p[10] = 0x00;
	event(c, EV_CONN, p, sizeof(p));
}

/* Status, handle: Authentication Complete. */
static void
auth_ev(struct classic *c, uint8_t status)
{
	uint8_t p[3];

	p[0] = status;
	le16enc(p + 1, HANDLE);
	event(c, EV_AUTH, p, sizeof(p));
}

static void
disconn_ev(struct classic *c)
{
	uint8_t p[4];

	p[0] = 0;
	le16enc(p + 1, HANDLE);
	p[3] = 0x16;			/* Connection Terminated by Local Host */
	event(c, EV_DISCONN, p, sizeof(p));
}

/* Disconnect (7.1.6) with Remote User Terminated, then its end. */
static void
closed(struct classic *c)
{
	uint8_t p[8];

	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, p), 3);
	ATF_CHECK_EQ(le16dec(p), HANDLE);
	ATF_CHECK_EQ(p[2], 0x13);
	status_ev(c, OP_DISCONNECT, 0);
	disconn_ev(c);
}

/* classic_pair() to Authentication Requested. */
static void
to_auth(struct classic *c, uint32_t req, uint8_t psrm, uint16_t clock)
{
	uint8_t p[16];

	ATF_CHECK_EQ(classic_pair(c, req, PDEV, spk, true), 0);
	ATF_REQUIRE_EQ(cmd(OP_CONNECT, p), 13);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(le16dec(p + 6), 0xcc18);	/* DM1 DH1 DM3 DH3 DM5 DH5 */
	ATF_CHECK_EQ(p[8], psrm);
	ATF_CHECK_EQ(p[9], 0);
	ATF_CHECK_EQ(le16dec(p + 10), clock);
	ATF_CHECK_EQ(p[12], 0x01);		/* role switch allowed */
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0, spk);
	ATF_REQUIRE_EQ(cmd(OP_AUTH, p), 2);
	ATF_CHECK_EQ(le16dec(p), HANDLE);
	status_ev(c, OP_AUTH, 0);
}

/* Link Key Request declined, IO capabilities given, the question. */
static void
to_question(struct classic *c, uint32_t req)
{
	const struct engine_event *e;
	uint8_t p[16];

	addr_ev(c, EV_KEY_REQ, spk);
	reply_cmd(c, OP_KEY_NEG, spk, 6);
	addr_ev(c, EV_IO_REQ, spk);
	ATF_REQUIRE_EQ(cmd(OP_IO_REPLY, p), 9);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(p[6], 0x01);		/* DisplayYesNo */
	ATF_CHECK_EQ(p[7], 0x00);		/* no OOB data */
	ATF_CHECK_EQ(p[8], 0x02);		/* no MITM, dedicated bonding */
	complete(c, OP_IO_REPLY, 0);
	memcpy(p, spk, 6);
	le32enc(p + 6, 123456);
	event(c, EV_CONFIRM, p, 10);
	if ((e = ev(ENGINE_NEEDS_AGREEMENT)) != NULL) {
		ATF_CHECK_EQ(e->req, req);
		ATF_CHECK_EQ(e->dev, PDEV);
		ATF_CHECK(e->seconds > 0 && e->seconds < 30);
	}
}

static void
key_ev(struct classic *c, uint8_t fill, uint8_t type)
{
	uint8_t p[23];

	memcpy(p, spk, 6);
	memset(p + 6, fill, 16);
	p[22] = type;
	event(c, EV_KEY, p, sizeof(p));
}

static void
ssp_done_ev(struct classic *c, uint8_t status)
{
	uint8_t p[7];

	p[0] = status;
	memcpy(p + 1, spk, 6);
	event(c, EV_SSP_DONE, p, sizeof(p));
}

/* Just Works with agreement; the key given; stored keys answered. */
ATF_TC_WITHOUT_HEAD(pair_ok);
ATF_TC_BODY(pair_ok, tc)
{
	struct classic *c = start();
	struct classic_key k = { .dev = 0 };
	const struct engine_event *e;
	uint8_t p[32];

	to_auth(c, 5, 0x01, 0x0000);		/* not seen: R1, no clock */
	to_question(c, 5);
	ATF_CHECK_EQ(classic_answer(c, 5, true), 0);
	reply_cmd(c, OP_CONFIRM, spk, 6);
	ATF_CHECK_EQ(classic_answer(c, 5, true), ENOENT);	/* once */
	ssp_done_ev(c, 0);
	key_ev(c, 0x5a, 0x07);
	if ((e = ev(ENGINE_KEYS)) != NULL) {
		ATF_CHECK_EQ(e->req, 5);
		ATF_CHECK_EQ(e->dev, PDEV);
		ATF_CHECK(e->keys.has_link);
		ATF_CHECK_EQ(e->keys.link[0], 0x5a);
		ATF_CHECK_EQ(e->keys.link[15], 0x5a);
		ATF_CHECK_EQ(e->keys.link_type, 0x07);
		ATF_CHECK(!e->keys.key.present);
	}
	auth_ev(c, 0);
	no_more_events();			/* not before the link is closed */
	closed(c);
	done_ev(5, 0);
	no_command();
	/* Later Link Key Requests: from the store, or declined. */
	memcpy(k.addr, spk, 6);
	memset(k.key, 0x5a, 16);
	classic_keys(c, &k, 1);
	addr_ev(c, EV_KEY_REQ, spk);
	ATF_REQUIRE_EQ(cmd(OP_KEY_REPLY, p), 22);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(p[6], 0x5a);
	ATF_CHECK_EQ(p[21], 0x5a);
	complete(c, OP_KEY_REPLY, 0);
	addr_ev(c, EV_KEY_REQ, tv);
	reply_cmd(c, OP_KEY_NEG, tv, 6);
	classic_keys(c, NULL, 0);
	addr_ev(c, EV_KEY_REQ, spk);
	reply_cmd(c, OP_KEY_NEG, spk, 6);
	/* Outside a pairing: SSP declined. */
	addr_ev(c, EV_IO_REQ, tv);
	ATF_REQUIRE_EQ(cmd(OP_IO_NEG, p), 7);
	ATF_CHECK(memcmp(p, tv, 6) == 0);
	ATF_CHECK_EQ(p[6], 0x18);		/* Pairing Not Allowed */
	complete(c, OP_IO_NEG, 0);
	memcpy(p, tv, 6);
	le32enc(p + 6, 1);
	event(c, EV_CONFIRM, p, 10);
	reply_cmd(c, OP_CONFIRM_NEG, tv, 6);
	addr_ev(c, EV_PIN, tv);
	reply_cmd(c, OP_PIN_NEG, tv, 6);
	no_command();
	no_more_events();
	classic_free(c);
	no_more_events();
}

/* The inquiry pauses for the pairing and goes on after; clock data used. */
ATF_TC_WITHOUT_HEAD(pair_scan_paused);
ATF_TC_BODY(pair_scan_paused, tc)
{
	struct classic *c = start();
	static const uint8_t name[] = { 4, 0x09, 'U', 'E', '2' };

	scan_on(c, 2);
	eir_ev(c, spk, COD_SPEAKER, -50, name, sizeof(name));
	(void)ev(ENGINE_FOUND);
	ATF_CHECK_EQ(classic_pair(c, 5, PDEV, spk, true), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	complete(c, OP_CANCEL, 0);
	/* eir_ev: R1, clock 0x1234, made valid */
	{
		uint8_t p[16];

		ATF_REQUIRE_EQ(cmd(OP_CONNECT, p), 13);
		ATF_CHECK_EQ(p[8], 0x01);
		ATF_CHECK_EQ(le16dec(p + 10), 0x1234 | 0x8000);
	}
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0x04, spk);			/* Page Timeout */
	done_ev(5, ENOTCONN);
	/* The scan goes on. */
	ATF_REQUIRE_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	no_more_events();
	classic_free(c);
	no_more_events();
}

/* The user says no; the device refuses: EPERM, the link closed. */
ATF_TC_WITHOUT_HEAD(pair_user_no);
ATF_TC_BODY(pair_user_no, tc)
{
	struct classic *c = start();

	to_auth(c, 5, 0x01, 0);
	to_question(c, 5);
	ATF_CHECK_EQ(classic_answer(c, 5, false), 0);
	reply_cmd(c, OP_CONFIRM_NEG, spk, 6);
	ssp_done_ev(c, 0x05);
	auth_ev(c, 0x05);
	closed(c);
	done_ev(5, EPERM);
	no_more_events();
	classic_free(c);
}

/*
 * G2b2c: pairing req started (can_show), the Link Key Request declined,
 * the IO Capability Reply checked to be io_ours, then the device's IO
 * Capability Response (7.7.41) with io and auth, unless io is 0xff.
 */
static void
to_io(struct classic *c, uint32_t req, bool can_show, uint8_t io_ours,
    uint8_t io, uint8_t auth)
{
	uint8_t p[16];

	ATF_CHECK_EQ(classic_pair(c, req, PDEV, spk, can_show), 0);
	ATF_REQUIRE_EQ(cmd(OP_CONNECT, p), 13);
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0, spk);
	ATF_REQUIRE_EQ(cmd(OP_AUTH, p), 2);
	status_ev(c, OP_AUTH, 0);
	addr_ev(c, EV_KEY_REQ, spk);
	reply_cmd(c, OP_KEY_NEG, spk, 6);
	addr_ev(c, EV_IO_REQ, spk);
	ATF_REQUIRE_EQ(cmd(OP_IO_REPLY, p), 9);
	ATF_CHECK_EQ(p[6], io_ours);
	ATF_CHECK_EQ(p[8], 0x02);		/* no MITM, dedicated bonding */
	complete(c, OP_IO_REPLY, 0);
	if (io != 0xff) {
		memcpy(p, spk, 6);
		p[6] = io;
		p[7] = 0x00;
		p[8] = auth;
		event(c, EV_IO_RESP, p, 9);
	}
}

static void
value_ev(struct classic *c, uint8_t code, const uint8_t addr[6],
    uint32_t value)
{
	uint8_t p[10];

	memcpy(p, addr, 6);
	le32enc(p + 6, value);
	event(c, code, p, sizeof(p));
}

/* The rest of a pairing that succeeds, with a key of type key_type. */
static void
paired(struct classic *c, uint32_t req, uint8_t key_type)
{
	const struct engine_event *e;

	ssp_done_ev(c, 0);
	key_ev(c, 0x5a, key_type);
	if ((e = ev(ENGINE_KEYS)) != NULL)
		ATF_CHECK_EQ(e->keys.link_type, key_type);
	auth_ev(c, 0);
	closed(c);
	done_ev(req, 0);
}

/*
 * Numeric Comparison (G2b2c, Vol 3 Part C Table 5.7): a device with a
 * display that asks for MITM protection; the number asked, the same.
 */
ATF_TC_WITHOUT_HEAD(pair_compare);
ATF_TC_BODY(pair_compare, tc)
{
	struct classic *c = start();
	const struct engine_event *e;

	to_io(c, 5, true, 0x01, 0x01, 0x03);	/* DisplayYesNo, MITM */
	value_ev(c, EV_CONFIRM, spk, 42917);
	if ((e = ev(ENGINE_QUESTION)) != NULL) {
		ATF_CHECK_EQ(e->req, 5);
		ATF_CHECK_EQ(e->dev, PDEV);
		ATF_CHECK_EQ(e->question, ENGINE_Q_COMPARE);
		ATF_CHECK_EQ(e->code, 42917);
		ATF_CHECK(e->seconds > 0 && e->seconds < 30);
	}
	no_command();				/* waits for the user */
	ATF_CHECK_EQ(classic_answer(c, 4, true), ENOENT);
	ATF_CHECK_EQ(classic_answer(c, 5, true), 0);
	reply_cmd(c, OP_CONFIRM, spk, 6);
	ATF_CHECK_EQ(classic_pin(c, 5, "0000", 4), ENOENT);
	paired(c, 5, 0x08);			/* authenticated, P-256 */
	/* Not the same: refused, EPERM. */
	to_io(c, 6, true, 0x01, 0x01, 0x05);	/* general bonding, MITM */
	value_ev(c, EV_CONFIRM, spk, 0);
	if ((e = ev(ENGINE_QUESTION)) != NULL)
		ATF_CHECK_EQ(e->code, 0);
	ATF_CHECK_EQ(classic_answer(c, 6, false), 0);
	reply_cmd(c, OP_CONFIRM_NEG, spk, 6);
	ssp_done_ev(c, 0x05);
	auth_ev(c, 0x05);
	closed(c);
	done_ev(6, EPERM);
	no_more_events();
	classic_free(c);
}

/*
 * Not a comparison, so agreement is asked: a device without MITM, one
 * without a display, a reserved requirement, no IO Capability Response,
 * one from another device; and a client that cannot show a code, which
 * says NoInputNoOutput.
 */
ATF_TC_WITHOUT_HEAD(pair_compare_not);
ATF_TC_BODY(pair_compare_not, tc)
{
	struct classic *c = start();
	static const struct { bool show; uint8_t ours, io, auth; } m[] = {
		{ true, 0x01, 0x01, 0x02 },	/* no MITM */
		{ true, 0x01, 0x01, 0x00 },
		{ true, 0x01, 0x00, 0x03 },	/* DisplayOnly */
		{ true, 0x01, 0x03, 0x03 },	/* NoInputNoOutput */
		{ true, 0x01, 0x01, 0x07 },	/* reserved */
		{ true, 0x01, 0xff, 0 },	/* no response */
		{ false, 0x03, 0x01, 0x03 },	/* we cannot show */
	};
	const struct engine_event *e;
	uint8_t p[9];
	size_t i;

	for (i = 0; i < nitems(m); i++) {
		to_io(c, 5, m[i].show, m[i].ours, m[i].io, m[i].auth);
		value_ev(c, EV_CONFIRM, spk, 123456);
		if ((e = ev(ENGINE_NEEDS_AGREEMENT)) != NULL)
			ATF_CHECK_EQ(e->req, 5);
		ATF_CHECK_EQ(classic_answer(c, 5, true), 0);
		reply_cmd(c, OP_CONFIRM, spk, 6);
		paired(c, 5, 0x07);
	}
	/* Another device's response is not kept. */
	to_io(c, 5, true, 0x01, 0xff, 0);
	memcpy(p, tv, 6);
	p[6] = 0x01;
	p[7] = 0x00;
	p[8] = 0x03;
	event(c, EV_IO_RESP, p, 9);
	event(c, EV_IO_RESP, p, 8);		/* too short: ignored */
	value_ev(c, EV_CONFIRM, spk, 123456);
	(void)ev(ENGINE_NEEDS_AGREEMENT);
	ATF_CHECK_EQ(classic_answer(c, 5, true), 0);
	reply_cmd(c, OP_CONFIRM, spk, 6);
	paired(c, 5, 0x07);
	no_more_events();
	classic_free(c);
}

/* A number out of range in a comparison: declined, EAUTH. */
ATF_TC_WITHOUT_HEAD(pair_compare_range);
ATF_TC_BODY(pair_compare_range, tc)
{
	struct classic *c = start();

	to_io(c, 5, true, 0x01, 0x01, 0x03);
	value_ev(c, EV_CONFIRM, spk, 1000000);
	reply_cmd(c, OP_CONFIRM_NEG, spk, 6);
	ATF_CHECK_EQ(classic_answer(c, 5, true), ENOENT);
	ssp_done_ev(c, 0x05);
	auth_ev(c, 0x05);
	closed(c);
	done_ev(5, EAUTH);
	no_more_events();
	classic_free(c);
}

/*
 * A keyboard (D210, Table 5.7): User Passkey Notification shown as
 * show-code, nothing answered; out of range, or outside our pairing,
 * ignored.
 */
ATF_TC_WITHOUT_HEAD(pair_passkey_note);
ATF_TC_BODY(pair_passkey_note, tc)
{
	struct classic *c = start();
	const struct engine_event *e;

	to_io(c, 5, true, 0x01, 0x02, 0x03);	/* KeyboardOnly, MITM */
	value_ev(c, EV_PASSKEY_NOTE, tv, 111111);
	value_ev(c, EV_PASSKEY_NOTE, spk, 1000000);
	no_more_events();
	value_ev(c, EV_PASSKEY_NOTE, spk, 4217);
	if ((e = ev(ENGINE_QUESTION)) != NULL) {
		ATF_CHECK_EQ(e->req, 5);
		ATF_CHECK_EQ(e->dev, PDEV);
		ATF_CHECK_EQ(e->question, ENGINE_Q_SHOW_CODE);
		ATF_CHECK_EQ(e->code, 4217);
	}
	no_command();
	ATF_CHECK_EQ(classic_answer(c, 5, true), ENOENT);
	paired(c, 5, 0x08);
	/* Outside a pairing. */
	value_ev(c, EV_PASSKEY_NOTE, spk, 4217);
	no_command();
	no_more_events();
	classic_free(c);
}

/* A PIN, a passkey, OOB data: declined, ENOTSUP. */
ATF_TC_WITHOUT_HEAD(pair_unsupported);
ATF_TC_BODY(pair_unsupported, tc)
{
	struct classic *c = start();
	static const struct { uint8_t code; uint16_t op; } m[] = {
		{ EV_PASSKEY, OP_PASSKEY_NEG },
		{ EV_OOB, OP_OOB_NEG },
	};
	size_t i;

	for (i = 0; i < nitems(m); i++) {
		to_auth(c, 5 + (uint32_t)i, 0x01, 0);
		addr_ev(c, m[i].code, spk);
		reply_cmd(c, m[i].op, spk, 6);
		auth_ev(c, 0x05);
		closed(c);
		done_ev(5 + (uint32_t)i, ENOTSUP);
	}
	no_more_events();
	classic_free(c);
}

/* A debug key is not given and fails the pairing. */
ATF_TC_WITHOUT_HEAD(pair_debug_key);
ATF_TC_BODY(pair_debug_key, tc)
{
	struct classic *c = start();

	to_auth(c, 5, 0x01, 0);
	to_question(c, 5);
	ATF_CHECK_EQ(classic_answer(c, 5, true), 0);
	reply_cmd(c, OP_CONFIRM, spk, 6);
	ssp_done_ev(c, 0);
	key_ev(c, 0x33, 0x03);
	auth_ev(c, 0);
	closed(c);
	done_ev(5, EAUTH);			/* no ENGINE_KEYS before */
	no_more_events();
	/* A success with no key at all: EAUTH too. */
	to_auth(c, 6, 0x01, 0);
	auth_ev(c, 0);
	closed(c);
	done_ev(6, EAUTH);
	no_more_events();
	classic_free(c);
}

/* An unanswered question; a pairing that never ends. */
ATF_TC_WITHOUT_HEAD(pair_timeouts);
ATF_TC_BODY(pair_timeouts, tc)
{
	struct classic *c = start();

	to_auth(c, 5, 0x01, 0);
	to_question(c, 5);
	now_ms += 26000;
	classic_run(c);
	reply_cmd(c, OP_CONFIRM_NEG, spk, 6);
	auth_ev(c, 0x05);
	closed(c);
	done_ev(5, ETIMEDOUT);
	/* Nothing after the link: closed at 60 s, given up 5 s later. */
	to_auth(c, 6, 0x01, 0);
	now_ms += 61000;
	classic_run(c);
	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, NULL), 3);
	status_ev(c, OP_DISCONNECT, 0);
	no_more_events();
	now_ms += 6000;
	classic_run(c);
	done_ev(6, ETIMEDOUT);
	no_more_events();
	classic_free(c);
}

/* Busy, not set up, a link up already, not reached, dropped. */
ATF_TC_WITHOUT_HEAD(pair_errors);
ATF_TC_BODY(pair_errors, tc)
{
	struct classic *c = start_only();

	ATF_CHECK_EQ(classic_pair(c, 4, PDEV, spk, true), 0);
	classic_run(c);
	done_ev(4, ENOTSUP);			/* not set up yet */
	classic_free(c);
	(void)ev(ENGINE_DONE);			/* the start, cancelled */
	c = start();
	ATF_CHECK_EQ(classic_pair(c, 5, PDEV, spk, true), 0);
	ATF_CHECK_EQ(cmd(OP_CONNECT, NULL), 13);
	ATF_CHECK_EQ(classic_pair(c, 6, PDEV, tv, true), 0);
	classic_run(c);
	done_ev(6, EBUSY);
	status_ev(c, OP_CONNECT, 0x0b);		/* Connection Already Exists */
	done_ev(5, EALREADY);
	ATF_CHECK_EQ(classic_pair(c, 7, PDEV, spk, true), 0);
	ATF_CHECK_EQ(cmd(OP_CONNECT, NULL), 13);
	status_ev(c, OP_CONNECT, 0x0c);
	done_ev(7, ENOTCONN);
	/* Dropped during the authentication. */
	to_auth(c, 8, 0x01, 0);
	disconn_ev(c);
	done_ev(8, ENOTCONN);
	/* Another device's connection is not ours. */
	to_auth(c, 9, 0x01, 0);
	{
		uint8_t p[4] = { 0, 0x43, 0x00, 0x13 };

		event(c, EV_DISCONN, p, 4);
	}
	no_more_events();
	auth_ev(c, 0x05);
	closed(c);
	done_ev(9, EAUTH);
	no_more_events();
	classic_free(c);
}

/* Cancelled: closed, or a connection made later let go. */
ATF_TC_WITHOUT_HEAD(pair_cancel);
ATF_TC_BODY(pair_cancel, tc)
{
	struct classic *c = start();

	ATF_CHECK_EQ(classic_cancel(c, 5), ENOENT);
	to_auth(c, 5, 0x01, 0);
	to_question(c, 5);
	ATF_CHECK_EQ(classic_cancel(c, 4), ENOENT);
	ATF_CHECK_EQ(classic_cancel(c, 5), 0);
	reply_cmd(c, OP_CONFIRM_NEG, spk, 6);	/* the question withdrawn */
	closed(c);
	done_ev(5, ECANCELED);
	/* While connecting: ended at once, the link closed when it comes. */
	ATF_CHECK_EQ(classic_pair(c, 6, PDEV, spk, true), 0);
	ATF_CHECK_EQ(cmd(OP_CONNECT, NULL), 13);
	ATF_CHECK_EQ(classic_cancel(c, 6), 0);
	classic_run(c);
	done_ev(6, ECANCELED);
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0, spk);
	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, NULL), 3);
	status_ev(c, OP_DISCONNECT, 0);
	disconn_ev(c);
	no_command();
	/* Freed during a pairing. */
	to_auth(c, 7, 0x01, 0);
	classic_free(c);
	done_ev(7, ECANCELED);
	no_more_events();
}

/* Damaged pairing events during a pairing: no harm. */
ATF_TC_WITHOUT_HEAD(pair_damaged);
ATF_TC_BODY(pair_damaged, tc)
{
	static const uint8_t codes[] = { EV_CONN, EV_DISCONN, EV_AUTH,
	    EV_PIN, EV_KEY_REQ, EV_KEY, EV_IO_REQ, EV_CONFIRM, EV_PASSKEY,
	    EV_OOB, EV_SSP_DONE };
	struct classic *c = start();
	uint8_t p[64], b[300];
	int i;

	to_auth(c, 5, 0x01, 0);
	srandom(4);
	for (i = 0; i < 4000; i++) {
		size_t len = (size_t)(random() % 40);
		size_t j;

		for (j = 0; j < len; j++)
			p[j] = (uint8_t)random();
		if (random() % 2)
			memcpy(p, spk, len < 6 ? len : 6);
		event(c, codes[random() % nitems(codes)], p, len);
		/* Answer whatever was sent, so the queue moves. */
		while (recv(adapter, b, sizeof(b), MSG_DONTWAIT) >= 4)
			complete(c, le16dec(b + 1), 0);
		now_ms += 10;
		classic_run(c);
	}
	classic_free(c);
}

/* Standard error, where log_msg() writes in tests, into a file. */
static int saved_stderr = -1;

static void
log_begin(void)
{
	int fd;

	fflush(stderr);
	ATF_REQUIRE((fd = open("log.txt", O_RDWR | O_CREAT | O_TRUNC,
	    0600)) >= 0);
	ATF_REQUIRE((saved_stderr = dup(STDERR_FILENO)) >= 0);
	ATF_REQUIRE(dup2(fd, STDERR_FILENO) >= 0);
	close(fd);
}

/* Lines logged since log_begin(), into buf; stderr put back. */
static void
log_end(char *buf, size_t size)
{
	ssize_t n;
	int fd;

	fflush(stderr);
	ATF_REQUIRE(dup2(saved_stderr, STDERR_FILENO) >= 0);
	close(saved_stderr);
	ATF_REQUIRE((fd = open("log.txt", O_RDONLY)) >= 0);
	ATF_REQUIRE((n = read(fd, buf, size - 1)) >= 0);
	buf[n] = '\0';
	close(fd);
}

/* Link Key Requests and failed authentications outside a pairing, told. */
ATF_TC_WITHOUT_HEAD(pair_logged);
ATF_TC_BODY(pair_logged, tc)
{
	struct classic *c = start();
	struct classic_key k = { .dev = 0 };
	char buf[2048];

	memcpy(k.addr, spk, 6);
	memset(k.key, 0x5a, 16);
	classic_keys(c, &k, 1);
	log_begin();
	addr_ev(c, EV_KEY_REQ, spk);
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	addr_ev(c, EV_KEY_REQ, tv);
	reply_cmd(c, OP_KEY_NEG, tv, 6);
	auth_ev(c, 0x06);			/* not ours: told only */
	auth_ev(c, 0);				/* success: not told */
	addr_ev(c, EV_IO_REQ, spk);
	ATF_CHECK_EQ(cmd(OP_IO_NEG, NULL), 7);
	complete(c, OP_IO_NEG, 0);
	addr_ev(c, EV_PIN, tv);
	reply_cmd(c, OP_PIN_NEG, tv, 6);
	{
		uint8_t p[10];

		memcpy(p, tv, 6);
		le32enc(p + 6, 1);
		event(c, EV_CONFIRM, p, 10);
		reply_cmd(c, OP_CONFIRM_NEG, tv, 6);
	}
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "a paired device asked to pair outside a "
	    "pairing: declined") != NULL);
	ATF_CHECK(strstr(buf, "an unknown device asked for a PIN outside "
	    "a pairing: declined") != NULL);
	ATF_CHECK(strstr(buf, "a confirmation outside a pairing: "
	    "declined") != NULL);
	ATF_CHECK(strstr(buf, "a paired device asked for its link key: "
	    "given") != NULL);
	ATF_CHECK(strstr(buf, "an unknown device asked for a link key: "
	    "declined") != NULL);
	ATF_CHECK(strstr(buf, "authentication of a link failed (status "
	    "0x6)") != NULL);
	ATF_CHECK(strstr(buf, "status 0)") == NULL);
	/* Neither the address nor the key. */
	ATF_CHECK(strstr(buf, "01:02") == NULL && strstr(buf, "06:05") ==
	    NULL);
	ATF_CHECK(strstr(buf, "5a") == NULL && strstr(buf, "5A") == NULL);
	no_command();
	no_more_events();
	classic_free(c);
}

/* --- Links to paired devices, secured (K293) --- */

static struct classic *
start_keyed(void)
{
	struct classic *c = start();
	struct classic_key k = { .dev = 0 };

	k.dev = 7;
	memcpy(k.addr, spk, 6);
	memset(k.key, 0x5a, 16);
	classic_keys(c, &k, 1);
	return (c);
}

/* Encryption Change: Status, handle, Encryption_Enabled. */
static void
enc_ev(struct classic *c, uint8_t status, uint8_t on)
{
	uint8_t p[4];

	p[0] = status;
	le16enc(p + 1, HANDLE);
	p[3] = on;
	event(c, EV_ENC, p, sizeof(p));
}

/*
 * Read_Encryption_Key_Size on HANDLE (7.5.7), answered by Command
 * Complete: Status, Connection_Handle, Key_Size.
 */
static void
key_size_ev(struct classic *c, uint8_t status, uint8_t size)
{
	uint8_t p[8], r[7] = { 1 };

	ATF_REQUIRE_EQ(cmd(OP_KEY_SIZE, p), 2);
	ATF_CHECK_EQ(le16dec(p), HANDLE);
	le16enc(r + 1, OP_KEY_SIZE);
	r[3] = status;
	le16enc(r + 4, HANDLE);
	r[6] = size;
	event(c, EV_COMPL, r, sizeof(r));
}

/* Authentication Requested on HANDLE, accepted. */
static void
auth_sent(struct classic *c)
{
	uint8_t p[8];

	ATF_REQUIRE_EQ(cmd(OP_AUTH, p), 2);
	ATF_CHECK_EQ(le16dec(p), HANDLE);
	status_ev(c, OP_AUTH, 0);
}

/* A paired device's link, opened by another: authenticated, encrypted. */
ATF_TC_WITHOUT_HEAD(secure_ok);
ATF_TC_BODY(secure_ok, tc)
{
	struct classic *c = start_keyed();
	uint8_t p[8];
	char buf[2048];

	log_begin();
	conn_ev(c, 0, spk);
	auth_sent(c);
	addr_ev(c, EV_KEY_REQ, spk);		/* answered from the keys */
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	auth_ev(c, 0);
	ATF_REQUIRE_EQ(cmd(OP_ENCRYPT, p), 3);
	ATF_CHECK_EQ(le16dec(p), HANDLE);
	ATF_CHECK_EQ(p[2], 0x01);
	status_ev(c, OP_ENCRYPT, 0);
	enc_ev(c, 0, 1);
	enc_ev(c, 0, 1);			/* again: not ours now */
	key_size_ev(c, 0, 16);			/* one read for both */
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "a link to a paired device encrypted") !=
	    NULL);
	ATF_CHECK(strstr(buf, "device 7 encrypted, E0, key size 16") != NULL);
	ATF_CHECK(strstr(buf, "not ") == NULL);
	no_command();
	no_more_events();
	classic_free(c);
}

/*
 * The cipher named in the key size's line (7.7.8): AES-CCM, kept over a
 * key refresh; a reserved value named as unknown.
 */
ATF_TC_WITHOUT_HEAD(cipher_logged);
ATF_TC_BODY(cipher_logged, tc)
{
	struct classic *c = start_keyed();
	uint8_t p[3];
	char buf[2048];

	log_begin();
	conn_ev(c, 0, spk);
	auth_sent(c);
	addr_ev(c, EV_KEY_REQ, spk);
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	auth_ev(c, 0);
	ATF_REQUIRE_EQ(cmd(OP_ENCRYPT, NULL), 3);
	status_ev(c, OP_ENCRYPT, 0);
	enc_ev(c, 0, 0x02);
	key_size_ev(c, 0, 16);
	/* Encryption Key Refresh Complete (7.7.39): Status, handle */
	p[0] = 0;
	le16enc(p + 1, HANDLE);
	event(c, 0x30, p, sizeof(p));
	key_size_ev(c, 0, 16);
	enc_ev(c, 0, 0x07);			/* reserved */
	key_size_ev(c, 0, 16);
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "device 7 encrypted, AES-CCM, key size 16") !=
	    NULL);
	ATF_CHECK(strstr(buf, "E0") == NULL);
	ATF_CHECK(strstr(buf, "device 7 encrypted, cipher unknown, key size "
	    "16") != NULL);
	no_command();
	no_more_events();
	classic_free(c);
}

/* Links to unknown devices, failed links and other links: left alone. */
ATF_TC_WITHOUT_HEAD(secure_none);
ATF_TC_BODY(secure_none, tc)
{
	struct classic *c = start_keyed();
	uint8_t p[11];

	conn_ev(c, 0, tv);			/* not paired */
	conn_ev(c, 0x04, spk);			/* not connected */
	memset(p, 0, sizeof(p));
	le16enc(p + 1, HANDLE);
	memcpy(p + 3, spk, 6);
	p[9] = 0x00;				/* SCO */
	event(c, EV_CONN, p, sizeof(p));
	enc_ev(c, 0, 1);
	key_size_ev(c, 0, 16);			/* read for any link */
	auth_ev(c, 0);
	no_command();
	no_more_events();
	classic_free(c);
}

/* Each failure: told, and the link forgotten; nothing sent after. */
ATF_TC_WITHOUT_HEAD(secure_failed);
ATF_TC_BODY(secure_failed, tc)
{
	struct classic *c = start_keyed();
	char buf[2048];

	log_begin();
	/* Authentication refused at once */
	conn_ev(c, 0, spk);
	ATF_CHECK_EQ(cmd(OP_AUTH, NULL), 2);
	status_ev(c, OP_AUTH, 0x12);		/* 0x0c is retried by hci.c */
	auth_ev(c, 0);
	no_command();
	/* Authentication failed: the link dropped (HIDP 5.4.3.4.3, G7c) */
	conn_ev(c, 0, spk);
	auth_sent(c);
	auth_ev(c, 0x05);
	{
		uint8_t q[8];

		ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, q), 3);
		ATF_CHECK_EQ(le16dec(q), HANDLE);
		ATF_CHECK_EQ(q[2], 0x05);	/* Authentication Failure */
		status_ev(c, OP_DISCONNECT, 0);
	}
	no_command();
	{
		const struct engine_event *e;

		/* The saved key refused (G9b): told, for its device */
		if ((e = ev(ENGINE_KEY_REFUSED)) != NULL)
			ATF_CHECK_EQ(e->dev, 7);
	}
	/* Encryption refused, then failed */
	conn_ev(c, 0, spk);
	auth_sent(c);
	auth_ev(c, 0);
	ATF_CHECK_EQ(cmd(OP_ENCRYPT, NULL), 3);
	status_ev(c, OP_ENCRYPT, 0x12);
	enc_ev(c, 0, 1);
	key_size_ev(c, 0, 16);
	conn_ev(c, 0, spk);
	auth_sent(c);
	auth_ev(c, 0);
	ATF_CHECK_EQ(cmd(OP_ENCRYPT, NULL), 3);
	status_ev(c, OP_ENCRYPT, 0);
	enc_ev(c, 0x25, 0);
	/* Dropped while authenticating: forgotten */
	conn_ev(c, 0, spk);
	auth_sent(c);
	disconn_ev(c);
	auth_ev(c, 0);
	no_command();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "not authenticated (status 0x12)") != NULL);
	ATF_CHECK(strstr(buf, "not authenticated (status 0x5)") != NULL);
	ATF_CHECK(strstr(buf, "not encrypted (status 0x12)") != NULL);
	ATF_CHECK(strstr(buf, "not encrypted (status 0x25)") != NULL);
	ATF_CHECK(strstr(buf, "paired device encrypted") == NULL);
	no_more_events();
	classic_free(c);
}

/* --- Each encrypted link's key size (task H1, D501) --- */

/* spk's link up, authenticated and encrypted; its key size asked for. */
static void
spk_encrypted(struct classic *c)
{
	conn_ev(c, 0, spk);
	auth_sent(c);
	addr_ev(c, EV_KEY_REQ, spk);
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	auth_ev(c, 0);
	ATF_REQUIRE_EQ(cmd(OP_ENCRYPT, NULL), 3);
	status_ev(c, OP_ENCRYPT, 0);
	enc_ev(c, 0, 1);
}

/* The link dropped with Authentication Failure, and gone. */
static void
refused(struct classic *c)
{
	uint8_t q[8];

	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, q), 3);
	ATF_CHECK_EQ(le16dec(q), HANDLE);
	ATF_CHECK_EQ(q[2], 0x05);
	status_ev(c, OP_DISCONNECT, 0);
	disconn_ev(c);
}

/*
 * Keys of 15 and 7 octets, a read refused (Insufficient Security, 0x2F)
 * and one never answered: each link dropped and logged.  A key refresh
 * on a link kept: read again, and a short key then drops it too.
 */
ATF_TC_WITHOUT_HEAD(key_size_refused);
ATF_TC_BODY(key_size_refused, tc)
{
	struct classic *c = start_keyed();
	char buf[8192];

	log_begin();
	spk_encrypted(c);
	key_size_ev(c, 0, 15);
	refused(c);
	spk_encrypted(c);
	key_size_ev(c, 0, 7);
	refused(c);
	spk_encrypted(c);
	key_size_ev(c, 0x2f, 0);
	refused(c);
	spk_encrypted(c);
	ATF_REQUIRE_EQ(cmd(OP_KEY_SIZE, NULL), 2);	/* never answered */
	now_ms += 10000;			/* HCI_CMD_TIMEOUT_MS */
	classic_run(c);
	refused(c);
	/* Kept, then refreshed with a short key */
	spk_encrypted(c);
	key_size_ev(c, 0, 16);
	no_command();
	enc_ev(c, 0, 1);			/* Key Refresh, as 7.7.39 */
	key_size_ev(c, 0, 8);
	refused(c);
	no_command();
	/* Encrypted from its set-up (Encryption_Enabled): checked too */
	{
		uint8_t p[11];

		p[0] = 0;
		le16enc(p + 1, HANDLE);
		memcpy(p + 3, tv, 6);		/* no key for it */
		p[9] = 0x01;
		p[10] = 0x01;
		event(c, EV_CONN, p, sizeof(p));
	}
	key_size_ev(c, 0, 1);
	refused(c);
	no_command();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "device 7 encrypted with a key of 15 octets, "
	    "fewer than 16: disconnected") != NULL);
	ATF_CHECK(strstr(buf, "key of 7 octets") != NULL);
	ATF_CHECK(strstr(buf, "key of 8 octets") != NULL);
	ATF_CHECK(strstr(buf, "device 7: key size not read (answered, "
	    "status 0x2f)") != NULL);
	ATF_CHECK(strstr(buf, "key size not read (Operation timed out")
	    != NULL);
	ATF_CHECK(strstr(buf, "device 7 encrypted, E0, key size 16") != NULL);
	ATF_CHECK(strstr(buf, "a device without a key encrypted with a key "
	    "of 1 octets") != NULL);
	classic_free(c);
}

/* A pairing's own link is not secured twice. */
ATF_TC_WITHOUT_HEAD(secure_not_pairing);
ATF_TC_BODY(secure_not_pairing, tc)
{
	struct classic *c = start_keyed();

	to_auth(c, 5, 0x01, 0);			/* pairing with spk */
	auth_ev(c, 0x05);			/* the pairing's: ends it */
	ATF_CHECK_EQ(cmd(OP_DISCONNECT, NULL), 3);
	classic_free(c);
}

/* --- PIN pairing and the SSP setting (G2b2b, D165) --- */

/* Link Key Request declined, then a PIN Code Request: the question. */
static void
to_pin(struct classic *c, uint32_t req)
{
	const struct engine_event *e;

	addr_ev(c, EV_KEY_REQ, spk);
	reply_cmd(c, OP_KEY_NEG, spk, 6);
	addr_ev(c, EV_PIN, spk);
	if ((e = ev(ENGINE_QUESTION)) != NULL) {
		ATF_CHECK_EQ(e->req, req);
		ATF_CHECK_EQ(e->dev, PDEV);
		ATF_CHECK_EQ(e->question, ENGINE_Q_ENTER_PIN);
		ATF_CHECK(e->seconds > 0 && e->seconds < 30);
	}
	no_command();
}

/* The PIN sent as 7.1.12 says: BD_ADDR, length, 16 octets, padded. */
static void
pin_sent(struct classic *c, const char *pin)
{
	uint8_t p[32];
	size_t n = strlen(pin);

	ATF_REQUIRE_EQ(cmd(OP_PIN_REPLY, p), 23);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(p[6], n);
	ATF_CHECK(memcmp(p + 7, pin, n) == 0);
	for (; n < 16; n++)
		ATF_CHECK_EQ(p[7 + n], 0);
	complete(c, OP_PIN_REPLY, 0);
}

ATF_TC_WITHOUT_HEAD(pin_ok);
ATF_TC_BODY(pin_ok, tc)
{
	struct classic *c = start();
	const struct engine_event *e;

	to_auth(c, 5, 0x01, 0);
	to_pin(c, 5);
	ATF_CHECK_EQ(classic_answer(c, 5, true), ENOENT);  /* not a yes/no */
	ATF_CHECK_EQ(classic_pin(c, 6, "0000", 4), ENOENT);
	ATF_CHECK_EQ(classic_pin(c, 5, "0000", 4), 0);
	pin_sent(c, "0000");
	ATF_CHECK_EQ(classic_pin(c, 5, "0000", 4), ENOENT);	/* once */
	key_ev(c, 0x77, 0x00);			/* a combination key */
	if ((e = ev(ENGINE_KEYS)) != NULL) {
		ATF_CHECK(e->keys.has_link);
		ATF_CHECK_EQ(e->keys.link_type, 0x00);
	}
	auth_ev(c, 0);
	closed(c);
	done_ev(5, 0);
	/* 16 characters, the most */
	to_auth(c, 6, 0x01, 0);
	to_pin(c, 6);
	ATF_CHECK_EQ(classic_pin(c, 6, "0123456789abcdefX", 17), EINVAL);
	ATF_CHECK_EQ(classic_pin(c, 6, "0123456789abcdef", 16), 0);
	pin_sent(c, "0123456789abcdef");
	key_ev(c, 0x77, 0x00);
	(void)ev(ENGINE_KEYS);
	auth_ev(c, 0);
	closed(c);
	done_ev(6, 0);
	no_more_events();
	classic_free(c);
}

/* Refused, not answered in time, cancelled: the Negative Reply. */
ATF_TC_WITHOUT_HEAD(pin_failed);
ATF_TC_BODY(pin_failed, tc)
{
	struct classic *c = start();

	to_auth(c, 5, 0x01, 0);
	to_pin(c, 5);
	ATF_CHECK_EQ(classic_pin(c, 5, NULL, 0), 0);
	reply_cmd(c, OP_PIN_NEG, spk, 6);
	auth_ev(c, 0x05);
	closed(c);
	done_ev(5, EPERM);
	to_auth(c, 6, 0x01, 0);
	to_pin(c, 6);
	now_ms += 26000;
	classic_run(c);
	reply_cmd(c, OP_PIN_NEG, spk, 6);
	auth_ev(c, 0x05);
	closed(c);
	done_ev(6, ETIMEDOUT);
	to_auth(c, 7, 0x01, 0);
	to_pin(c, 7);
	ATF_CHECK_EQ(classic_cancel(c, 7), 0);
	reply_cmd(c, OP_PIN_NEG, spk, 6);	/* the question first */
	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, NULL), 3);
	classic_free(c);
}

/* Set off: not written, read off or on. */
ATF_TC_WITHOUT_HEAD(setup_ssp_unwanted);
ATF_TC_BODY(setup_ssp_unwanted, tc)
{
	struct classic *c;
	char buf[2048];
	int i;

	log_begin();
	for (i = 0; i < 2; i++) {
		c = start_only();
		classic_ssp(c, false);
		complete2(c, OP_SSP_READ, 0, (uint8_t)i);
		inquiry_mode(c);		/* no Scan_Enable, no write */
		complete(c, OP_INQ_MODE, 0);
		done_ev(1, 0);
		no_command();
		classic_free(c);
		no_more_events();
	}
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "left off, as set") != NULL);
	ATF_CHECK(strstr(buf, "until it is reset") != NULL);
}

/* --- Secure Connections (task G13) --- */

/* The host setting read (7.3.91) and answered with value. */
static void
sc_read(struct classic *c, uint8_t status, uint8_t value)
{
	ATF_REQUIRE_EQ(cmd(OP_SC_READ, NULL), 0);
	complete2(c, OP_SC_READ, status, value);
}

/* Secure_Connections_Host_Support 0x01 written (7.3.92), answered. */
static void
sc_write(struct classic *c, uint8_t status)
{
	uint8_t p[8];

	ATF_REQUIRE_EQ(cmd(OP_SC_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x01);
	complete(c, OP_SC_WRITE, status);
}

/* The rest of a set-up: the inquiry mode, and ready. */
static void
setup_end(struct classic *c)
{
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	no_command();
}

/*
 * Both off, the adapter able: Simple Pairing Mode, then Secure Connections,
 * in one pause of Scan_Enable (7.3.92 refuses it while page scanning).
 */
ATF_TC_WITHOUT_HEAD(setup_sc);
ATF_TC_BODY(setup_sc, tc)
{
	struct classic *c;
	uint8_t p[8];
	char buf[2048];

	log_begin();
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x00);
	features(c, true);
	sc_read(c, 0, 0x00);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x02);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x00);
	complete(c, OP_SCAN_WRITE, 0);
	ATF_REQUIRE_EQ(cmd(OP_SSP_WRITE, p), 1);
	complete(c, OP_SSP_WRITE, 0);
	sc_write(c, 0);
	scan_back(c, 0x02, 0);
	setup_end(c);
	classic_free(c);
	no_more_events();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "Secure Simple Pairing turned on") != NULL);
	ATF_CHECK(strstr(buf, "Secure Connections turned on") != NULL);
}

/* Both on already, as after a restart of bluetoothd alone: no writes. */
ATF_TC_WITHOUT_HEAD(setup_sc_on);
ATF_TC_BODY(setup_sc_on, tc)
{
	struct classic *c;
	char buf[2048];

	log_begin();
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x01);
	features(c, true);
	sc_read(c, 0, 0x01);
	setup_end(c);
	classic_free(c);
	no_more_events();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "Secure Connections is on in the adapter") !=
	    NULL);
}

/* Simple Pairing on, Secure Connections off: only it written. */
ATF_TC_WITHOUT_HEAD(setup_sc_only);
ATF_TC_BODY(setup_sc_only, tc)
{
	struct classic *c = start_only();
	uint8_t p[8];

	complete2(c, OP_SSP_READ, 0, 0x01);
	features(c, true);
	sc_read(c, 0, 0x00);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x03);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	complete(c, OP_SCAN_WRITE, 0);
	sc_write(c, 0);				/* no Simple Pairing write */
	scan_back(c, 0x03, 0);
	setup_end(c);
	classic_free(c);
	no_more_events();
}

/*
 * The write refused, as with a link up (7.3.92, 0x0C): logged, Scan_Enable
 * put back, and the set-up ends well.
 */
ATF_TC_WITHOUT_HEAD(setup_sc_refused);
ATF_TC_BODY(setup_sc_refused, tc)
{
	struct classic *c;
	uint8_t p[8];
	char buf[2048];

	log_begin();
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x01);
	features(c, true);
	sc_read(c, 0, 0x00);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x02);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	complete(c, OP_SCAN_WRITE, 0);
	sc_write(c, 0x0c);			/* Command Disallowed */
	scan_back(c, 0x02, 0);
	setup_end(c);
	classic_free(c);
	no_more_events();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "the adapter refused Secure Connections "
	    "(status 0xc)") != NULL);
}

/* Simple Pairing refused: Secure Connections, which needs it, not tried. */
ATF_TC_WITHOUT_HEAD(setup_sc_ssp_refused);
ATF_TC_BODY(setup_sc_ssp_refused, tc)
{
	struct classic *c = start_only();
	uint8_t p[8];

	complete2(c, OP_SSP_READ, 0, 0x00);
	features(c, true);
	sc_read(c, 0, 0x00);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x00);
	ATF_REQUIRE_EQ(cmd(OP_SSP_WRITE, p), 1);
	complete(c, OP_SSP_WRITE, 0x0c);
	setup_end(c);				/* no OP_SC_WRITE */
	classic_free(c);
	no_more_events();
}

/*
 * Not able, or not known: no bit 136, the page not read, a short page,
 * another page, or the setting not read or reserved.  No write, and the
 * set-up ends well.
 */
ATF_TC_WITHOUT_HEAD(setup_sc_not);
ATF_TC_BODY(setup_sc_not, tc)
{
	struct classic *c;
	uint8_t r[14] = { 1 };
	char buf[4096];
	int i;

	log_begin();
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x01);
	features(c, false);
	setup_end(c);
	classic_free(c);
	for (i = 0; i < 3; i++) {
		c = start_only();
		complete2(c, OP_SSP_READ, 0, 0x01);
		ATF_REQUIRE_EQ(cmd(OP_FEATURES, NULL), 1);
		le16enc(r + 1, OP_FEATURES);
		r[3] = i == 0 ? 0x01 : 0;	/* Unknown HCI Command */
		r[4] = i == 2 ? 1 : 2;		/* another page */
		r[7] = 0x01;			/* bit 136 */
		event(c, EV_COMPL, r, i == 1 ? 13 : 14);  /* one short */
		setup_end(c);
		classic_free(c);
	}
	for (i = 0; i < 2; i++) {
		c = start_only();
		complete2(c, OP_SSP_READ, 0, 0x01);
		features(c, true);
		sc_read(c, i == 0 ? 0x01 : 0, i == 0 ? 0 : 0x02);
		setup_end(c);
		classic_free(c);
	}
	no_more_events();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "has no Secure Connections: pairing with "
	    "P-192") != NULL);
	ATF_CHECK(strstr(buf, "feature page 2 not read") != NULL);
	ATF_CHECK(strstr(buf, "Secure Connections setting not read") != NULL);
}

/*
 * A key made by Secure Connections (G13, D617): a link encrypted with E0
 * is refused, as a short key is; with AES-CCM it is kept.  A key made
 * without it keeps an E0 link (secure_ok and the key size tests).
 */
ATF_TC_WITHOUT_HEAD(sc_downgrade);
ATF_TC_BODY(sc_downgrade, tc)
{
	struct classic *c = start();
	struct classic_key k = { .dev = 7, .sc = true };
	char buf[2048];

	memcpy(k.addr, spk, 6);
	memset(k.key, 0x5a, 16);
	classic_keys(c, &k, 1);
	log_begin();
	spk_encrypted(c);			/* E0 */
	key_size_ev(c, 0, 16);
	refused(c);
	conn_ev(c, 0, spk);			/* again, with AES-CCM */
	auth_sent(c);
	addr_ev(c, EV_KEY_REQ, spk);
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	auth_ev(c, 0);
	ATF_REQUIRE_EQ(cmd(OP_ENCRYPT, NULL), 3);
	status_ev(c, OP_ENCRYPT, 0);
	enc_ev(c, 0, 0x02);
	key_size_ev(c, 0, 16);
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "device 7 paired with Secure Connections but "
	    "encrypted with E0: disconnected") != NULL);
	ATF_CHECK(strstr(buf, "device 7 encrypted, AES-CCM, key size 16") !=
	    NULL);
	no_command();
	classic_free(c);
}

/* --- Connections (task G7b, parts 4a and 4b) --- */

static const uint8_t local_addr[6] = { 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6 };
static const uint8_t ds_addr[6] = { 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6 };

#define	NCH	5	/* PRIV_CHANNEL_* up to HID_INTERRUPT */

/* The channels classic_hid.c opened: the test holds the far ends. */
static struct {
	int		n;
	int		error;		/* L2CAP's answer, for fail_ch */
	int		fail_ch;	/* 0: every channel */
	int		sockerror;	/* SO_ERROR when writable, for err_ch */
	int		err_ch;
	bool		unconnected;	/* never writable */
	int		peer_type, channel, order[8];
	bool		encrypted;
	uint8_t		source[6], peer[6];
	int		near[NCH], far[NCH];	/* by channel */
} l2;

#define	FAR_SDP		l2.far[PRIV_CHANNEL_SDP]
#define	FAR_CTL		l2.far[PRIV_CHANNEL_HID_CONTROL]
#define	FAR_INT		l2.far[PRIV_CHANNEL_HID_INTERRUPT]

static int
fake_l2cap(const uint8_t *source, const uint8_t *peer, int peer_type,
    int channel, bool encrypted, int *sock)
{
	int sv[2];

	ATF_REQUIRE(channel > 0 && channel < NCH);
	if (l2.n < (int)nitems(l2.order))
		l2.order[l2.n] = channel;
	l2.n++;
	memcpy(l2.source, source, 6);
	memcpy(l2.peer, peer, 6);
	l2.peer_type = peer_type;
	l2.channel = channel;
	l2.encrypted = encrypted;
	if (l2.error != 0 && (l2.fail_ch == 0 || l2.fail_ch == channel))
		return (l2.error);
	if (l2.unconnected) {
		*sock = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0);
		ATF_REQUIRE(*sock >= 0);
		return (0);
	}
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0,
	    sv) == 0);
	if (l2.far[channel] >= 0)
		close(l2.far[channel]);
	l2.far[channel] = sv[1];
	l2.near[channel] = sv[0];
	*sock = sv[0];
	return (0);
}

static int
fake_sockerror(int fd)
{
	if (l2.err_ch != 0 && l2.near[l2.err_ch] != fd)
		return (0);
	return (l2.sockerror);
}

/*
 * Listening (G7c): each listener a socket pair, made readable by a byte
 * for each channel a device opens; accept takes that channel, queued
 * with its device's address, its other end the device's.
 */
static struct {
	int	 near[2], far[2];	/* 0 Control, 1 Interrupt */
	int	 n, error;
	uint8_t	 source[6];
	struct {
		int	 fd, which;
		uint8_t	 addr[6];
	}	 q[8];
	int	 nq;
} lis;

static int
fake_listen(const uint8_t *source, int channel, int *sock)
{
	int sv[2], w = channel == PRIV_CHANNEL_HID_CONTROL ? 0 : 1;

	ATF_REQUIRE(channel == PRIV_CHANNEL_HID_CONTROL ||
	    channel == PRIV_CHANNEL_HID_INTERRUPT);
	lis.n++;
	memcpy(lis.source, source, 6);
	if (lis.error != 0)
		return (lis.error);
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0,
	    sv) == 0);
	lis.near[w] = sv[0];
	lis.far[w] = sv[1];
	*sock = sv[0];
	return (0);
}

static int
fake_accept(int lfd, int *fd, uint8_t *addr)
{
	int w = lfd == lis.near[0] ? 0 : 1, i;
	char b;

	if (recv(lfd, &b, 1, 0) != 1)
		return (EAGAIN);
	for (i = 0; i < lis.nq; i++)
		if (lis.q[i].which == w)
			break;
	ATF_REQUIRE(i < lis.nq);
	*fd = lis.q[i].fd;
	memcpy(addr, lis.q[i].addr, 6);
	memmove(&lis.q[i], &lis.q[i + 1],
	    (size_t)(lis.nq - i - 1) * sizeof(lis.q[0]));
	lis.nq--;
	return (0);
}

static void	run2(struct classic *);

/* A device at addr opens Control (0) or Interrupt (1): its end. */
static int
incoming(struct classic *c, int which, const uint8_t *addr)
{
	int sv[2];

	ATF_REQUIRE(lis.near[which] >= 0 && lis.nq < 8);
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0,
	    sv) == 0);
	lis.q[lis.nq].fd = sv[0];
	lis.q[lis.nq].which = which;
	memcpy(lis.q[lis.nq].addr, addr, 6);
	lis.nq++;
	ATF_REQUIRE_EQ(send(lis.far[which], "x", 1, 0), 1);
	run2(c);
	return (sv[1]);
}

/* Closed by the engine: the device's end reads end of file. */
static bool
ch_closed(int fd)
{
	uint8_t b[8];

	return (recv(fd, b, sizeof(b), 0) == 0);
}

static time_t
fake_clock_s(void)
{
	return ((time_t)(now_ms / 1000));
}

static void
run2(struct classic *c)
{
	classic_run(c);
	classic_run(c);
}

static void
l2_reset(void)
{
	int i;

	memset(&l2, 0, sizeof(l2));
	for (i = 0; i < NCH; i++)
		l2.far[i] = l2.near[i] = -1;
	classic_l2cap = fake_l2cap;
	classic_sockerror = fake_sockerror;
	clock_s_fn = fake_clock_s;
	memset(&lis, 0, sizeof(lis));
	lis.near[0] = lis.near[1] = lis.far[0] = lis.far[1] = -1;
	classic_listen = fake_listen;
	classic_accept = fake_accept;
}

static void
l2_close(void)
{
	int i;

	for (i = 0; i < NCH; i++)
		if (l2.far[i] >= 0)
			close(l2.far[i]);
	for (i = 0; i < 2; i++)
		if (lis.far[i] >= 0)
			close(lis.far[i]);
	for (i = 0; i < lis.nq; i++)
		close(lis.q[i].fd);
}

static void
give_key(struct classic *c)
{
	struct classic_key k = { .dev = 0 };

	k.dev = 3;
	memcpy(k.addr, ds_addr, 6);
	memset(k.key, 0x5a, 16);
	classic_keys(c, &k, 1);
}

/* Set up, with the hooks, the adapter's address and the device's key. */
static struct classic *
conn_start(void)
{
	struct classic *c;

	l2_reset();
	c = start();
	classic_local(c, local_addr);
	give_key(c);
	return (c);
}

/*
 * A page scan check (G7c) under way, once a record says its device
 * reconnects by itself: answered as on, as base sets it (K284). The
 * check itself is tested in page_scan.
 */
static void
page_answered(struct classic *c)
{
	uint8_t b[8];
	ssize_t r;

	r = recv(adapter, b, sizeof(b), MSG_PEEK);
	if (r >= 4 && le16dec(b + 1) == OP_SCAN_READ) {
		(void)cmd(OP_SCAN_READ, NULL);
		complete2(c, OP_SCAN_READ, 0, 0x02);
	}
}

/*
 * The device's link up, authenticated from its key, then encrypted; its
 * key size asked for, not yet answered.
 */
static void
link_encrypted(struct classic *c, uint8_t enc_status)
{
	uint8_t p[8];

	page_answered(c);
	conn_ev(c, 0, ds_addr);
	ATF_REQUIRE_EQ(cmd(OP_AUTH, p), 2);
	status_ev(c, OP_AUTH, 0);
	addr_ev(c, EV_KEY_REQ, ds_addr);
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	auth_ev(c, 0);
	ATF_REQUIRE_EQ(cmd(OP_ENCRYPT, p), 3);
	status_ev(c, OP_ENCRYPT, 0);
	enc_ev(c, enc_status, enc_status == 0 ? 1 : 0);
}

/* As link_encrypted(), and its key size answered as 16. */
static void
secure_link(struct classic *c, uint8_t enc_status)
{

	link_encrypted(c, enc_status);
	if (enc_status == 0)
		key_size_ev(c, 0, 16);
	run2(c);
}

/* Data elements, as Vol 3 Part B 3 lays them out. */
struct de {
	uint8_t	b[2048];
	size_t	n;
};

static void
de_put(struct de *d, const void *p, size_t n)
{
	ATF_REQUIRE(d->n + n <= sizeof(d->b));
	memcpy(d->b + d->n, p, n);
	d->n += n;
}

static void
de_u8(struct de *d, uint8_t type, uint8_t v)
{
	uint8_t x[2] = { type, v };

	de_put(d, x, 2);
}

static void
de_u16(struct de *d, uint8_t type, uint16_t v)
{
	uint8_t x[3] = { type };

	be16enc(x + 1, v);
	de_put(d, x, 3);
}

#define	U8(d, v)	de_u8(d, 0x08, v)
#define	U16(d, v)	de_u16(d, 0x09, v)
#define	UUID(d, v)	de_u16(d, 0x19, v)
#define	BOOL(d, v)	de_u8(d, 0x28, v)

static size_t
de_open(struct de *d, uint8_t type)		/* 16-bit length */
{
	uint8_t x[3] = { type, 0, 0 };

	de_put(d, x, 3);
	return (d->n);
}

static void
de_close(struct de *d, size_t at)
{
	be16enc(d->b + at - 2, (uint16_t)(d->n - at));
}

#define	SEQ	0x36
#define	TEXT	0x26

static void
de_stack(struct de *d, uint16_t psm)
{
	size_t s, x;

	s = de_open(d, SEQ);
	x = de_open(d, SEQ);
	UUID(d, 0x0100);
	U16(d, psm);
	de_close(d, x);
	x = de_open(d, SEQ);
	UUID(d, 0x0011);
	de_close(d, x);
	de_close(d, s);
}

/* The DualSense's HID record (K452), as one AttributeLists. */
static void
ds_hid_lists(struct de *d)
{
	size_t all, r, l, x, t;

	d->n = 0;
	all = de_open(d, SEQ);
	r = de_open(d, SEQ);
	U16(d, 0x0004);
	de_stack(d, 0x0011);
	U16(d, 0x000d);
	l = de_open(d, SEQ);
	de_stack(d, 0x0013);
	de_close(d, l);
	U16(d, 0x0205);
	BOOL(d, 1);
	U16(d, 0x0206);
	l = de_open(d, SEQ);
	x = de_open(d, SEQ);
	U8(d, 0x22);
	t = de_open(d, TEXT);
	de_put(d, ds_desc, sizeof(ds_desc));
	de_close(d, t);
	de_close(d, x);
	de_close(d, l);
	U16(d, 0x0209);
	BOOL(d, 1);
	U16(d, 0x020d);
	BOOL(d, 0);
	de_close(d, r);
	de_close(d, all);
}

/* Its PnP Information record: Sony, 0x0ce6, USB-IF (K452). */
static void
ds_pnp_lists(struct de *d)
{
	size_t all, r;

	d->n = 0;
	all = de_open(d, SEQ);
	r = de_open(d, SEQ);
	U16(d, 0x0201);
	U16(d, 0x054c);
	U16(d, 0x0202);
	U16(d, 0x0ce6);
	U16(d, 0x0203);
	U16(d, 0x0100);
	U16(d, 0x0204);
	BOOL(d, 1);
	U16(d, 0x0205);
	U16(d, 0x0002);
	de_close(d, r);
	de_close(d, all);
}

/*
 * The request the device received: its service class, and its
 * TransactionID into *tid.  0 if there was none.
 */
static uint16_t
sdp_req(uint16_t *tid)
{
	uint8_t b[128];
	ssize_t n;

	n = recv(FAR_SDP, b, sizeof(b), 0);
	if (n <= 0)			/* none, or the channel closed */
		return (0);
	ATF_REQUIRE(n >= 10);
	ATF_CHECK_EQ(b[0], 0x06);		/* SERVICE_SEARCH_ATTR_REQ */
	ATF_CHECK_EQ(be16dec(b + 3), n - 5);
	ATF_CHECK(b[5] == 0x35 && b[6] == 3 && b[7] == 0x19);
	*tid = be16dec(b + 1);
	return (be16dec(b + 8));
}

/* The device answers with lists, whole, and the engine runs. */
static void
sdp_rsp(struct classic *c, uint16_t tid, const struct de *d)
{
	uint8_t b[1024];
	size_t n;

	b[0] = 0x07;
	be16enc(b + 1, tid);
	be16enc(b + 5, (uint16_t)d->n);
	memcpy(b + 7, d->b, d->n);
	b[7 + d->n] = 0;
	n = 8 + d->n;
	be16enc(b + 3, (uint16_t)(n - 5));
	ATF_REQUIRE_EQ(send(FAR_SDP, b, n, 0), (ssize_t)n);
	run2(c);
}

static void
dev_ev(enum engine_event_kind kind, uint32_t dev, int error)
{
	const struct engine_event *e = ev(kind);

	if (e != NULL) {
		ATF_CHECK_EQ(e->dev, dev);
		ATF_CHECK_EQ(e->error, error);
	}
}

#define	sdp_ev(dev, error)	dev_ev(ENGINE_SDP, dev, error)

/* connect, the channel up, and the HID request read: its TID. */
static uint16_t
connect_to_hid(struct classic *c, uint32_t req, uint32_t dev)
{
	uint16_t tid = 0;

	ATF_REQUIRE_EQ(classic_connect(c, req, dev, ds_addr), 0);
	run2(c);
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1124);
	return (tid);
}

/* Both records answered: ENGINE_SDP. */
static void
answer_records(struct classic *c, uint32_t dev)
{
	struct de d;
	uint16_t tid;

	ds_hid_lists(&d);
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1124);
	sdp_rsp(c, tid, &d);
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1200);
	ds_pnp_lists(&d);
	sdp_rsp(c, tid, &d);
	sdp_ev(dev, 0);
}

/* Connected as req for dev: records read, link secured, both channels. */
static struct classic *
hid_up(uint32_t req, uint32_t dev)
{
	struct classic *c = conn_start();

	ATF_REQUIRE_EQ(classic_connect(c, req, dev, ds_addr), 0);
	run2(c);
	answer_records(c, dev);
	secure_link(c, 0);
	run2(c);
	dev_ev(ENGINE_CONNECTED, dev, 0);
	done_ev(req, 0);
	no_more_events();
	return (c);
}

/* A message from the device on a channel, then the engine runs. */
static void
from_dev(struct classic *c, int far, const void *msg, size_t len)
{
	ATF_REQUIRE_EQ(send(far, msg, len, 0), (ssize_t)len);
	run2(c);
}

/* What the device received on a channel: its length, -1 if nothing. */
static ssize_t
to_dev(int far, uint8_t *b, size_t size)
{
	return (recv(far, b, size, 0));
}

/*
 * The DualSense, end to end: the sdp channel to its address from ours,
 * not "encrypted" (K56); HID then PnP; once the link is encrypted, HID
 * Control then Interrupt; the sdp channel closed; ENGINE_SDP,
 * ENGINE_CONNECTED, then the request done; the record held.
 */
ATF_TC_WITHOUT_HEAD(connect_sdp);
ATF_TC_BODY(connect_sdp, tc)
{
	struct classic *c = conn_start();
	uint8_t saved[SDP_SAVED_MAX], b[8];
	struct engine_pnp pnp;
	struct sdp_hid h;
	struct de d;
	uint16_t tid;
	ssize_t len;

	tid = connect_to_hid(c, 7, 3);
	ATF_CHECK_EQ(l2.n, 1);
	ATF_CHECK(memcmp(l2.source, local_addr, 6) == 0);
	ATF_CHECK(memcmp(l2.peer, ds_addr, 6) == 0);
	ATF_CHECK_EQ(l2.peer_type, PRIV_PEER_CLASSIC);
	ATF_CHECK_EQ(l2.channel, PRIV_CHANNEL_SDP);
	ATF_CHECK(!l2.encrypted);
	ATF_CHECK_EQ(nevs - ev_next, 0);	/* nothing yet */
	ds_hid_lists(&d);
	sdp_rsp(c, tid, &d);
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1200);
	ATF_CHECK_EQ(nevs - ev_next, 0);
	ds_pnp_lists(&d);
	sdp_rsp(c, tid, &d);
	sdp_ev(3, 0);
	no_more_events();			/* the link not yet secure */
	ATF_CHECK_EQ(l2.n, 1);
	secure_link(c, 0);
	run2(c);
	ATF_REQUIRE_EQ(l2.n, 3);
	ATF_CHECK_EQ(l2.order[1], PRIV_CHANNEL_HID_CONTROL);
	ATF_CHECK_EQ(l2.order[2], PRIV_CHANNEL_HID_INTERRUPT);
	ATF_CHECK_EQ(l2.peer_type, PRIV_PEER_CLASSIC);
	ATF_CHECK(!l2.encrypted);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	done_ev(7, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_SDP, b, sizeof(b), 0), 0);	/* closed */
	len = classic_sdp_get(c, 3, saved, sizeof(saved), &pnp);
	ATF_REQUIRE(len > 0);
	ATF_REQUIRE_EQ(sdp_hid_restore(saved, (size_t)len, &h), 0);
	ATF_CHECK_EQ(h.descriptor_len, sizeof(ds_desc));
	ATF_CHECK(memcmp(h.descriptor, ds_desc, sizeof(ds_desc)) == 0);
	ATF_CHECK(h.reconnect_initiate == 1 && h.normally_connectable == 0 &&
	    h.battery_power == 1);
	ATF_CHECK(pnp.present && pnp.source == 2 && pnp.vendor == 0x054c &&
	    pnp.product == 0x0ce6 && pnp.version == 0x0100);
	ATF_CHECK_EQ(classic_sdp_get(c, 3, saved, 10, &pnp), -1);
	ATF_CHECK_EQ(errno, ENOSPC);
	ATF_CHECK_EQ(classic_sdp_get(c, 4, saved, sizeof(saved), &pnp), -1);
	ATF_CHECK_EQ(errno, ENOENT);
	/* Connected already */
	ATF_CHECK_EQ(classic_connect(c, 8, 3, ds_addr), 0);
	run2(c);
	done_ev(8, EISCONN);
	no_command();
	classic_free(c);
	no_more_events();			/* no event for the link */
	l2_close();
}

/*
 * A record given back, and the link encrypted before the sdp channel is
 * up: no SDP question before the channels; then, once connected, the
 * record read again in the background, once (part 4c, D456): ENGINE_SDP,
 * the sdp channel closed, the record now read in this run, so the next
 * connection reads nothing.
 */
ATF_TC_WITHOUT_HEAD(connect_held);
ATF_TC_BODY(connect_held, tc)
{
	struct classic *c = conn_start();
	uint8_t saved[SDP_SAVED_MAX], b[8];
	struct sdp_hid h;
	struct de d;
	size_t len;

	ds_hid_lists(&d);
	ATF_REQUIRE_EQ(sdp_read_hid(d.b, d.n, &h), 0);
	len = sdp_hid_save(&h, saved, sizeof(saved));
	ATF_REQUIRE_EQ(classic_sdp_set(c, 3, NULL, saved, len, NULL), 0);
	l2.unconnected = true;			/* the sdp channel waits */
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	secure_link(c, 0);
	ATF_CHECK_EQ(l2.n, 1);
	no_more_events();
	classic_free(c);
	done_ev(7, ECANCELED);
	no_more_events();

	c = conn_start();
	ATF_REQUIRE_EQ(classic_sdp_set(c, 3, NULL, saved, len, NULL), 0);
	secure_link(c, 0);			/* an earlier link */
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	run2(c);
	ATF_CHECK_EQ(l2.n, 3);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	done_ev(7, 0);
	no_more_events();
	answer_records(c, 3);			/* again, in the background */
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_SDP, b, sizeof(b), 0), 0);	/* closed */
	/* Connected again: read in this run, so nothing asked */
	ATF_CHECK_EQ(classic_disconnect(c, 8, 3), 0);
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	done_ev(8, 0);
	ATF_REQUIRE_EQ(classic_connect(c, 9, 3, ds_addr), 0);
	run2(c);
	run2(c);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	done_ev(9, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_SDP, b, sizeof(b), 0), 0);	/* nothing */
	classic_free(c);
	l2_close();
}

/* Connected from a saved record, which is then read again: up first. */
static uint16_t held_tid;	/* the HID request's TransactionID */

static struct classic *
held_up(uint32_t req, uint32_t dev)
{
	uint8_t saved[SDP_SAVED_MAX];
	struct classic *c = conn_start();
	struct sdp_hid h;
	struct de d;
	size_t len;
	uint16_t tid;

	ds_hid_lists(&d);
	ATF_REQUIRE_EQ(sdp_read_hid(d.b, d.n, &h), 0);
	len = sdp_hid_save(&h, saved, sizeof(saved));
	ATF_REQUIRE_EQ(classic_sdp_set(c, dev, NULL, saved, len, NULL), 0);
	secure_link(c, 0);
	ATF_REQUIRE_EQ(classic_connect(c, req, dev, ds_addr), 0);
	run2(c);
	run2(c);
	dev_ev(ENGINE_CONNECTED, dev, 0);
	done_ev(req, 0);
	no_more_events();
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1124);	/* asked, not answered */
	held_tid = tid;
	return (c);
}

/*
 * The reading again failing leaves the connection: the channel closed
 * (ENOTCONN), silence (ETIMEDOUT in 10 s), a changed record kept; the
 * connection ending during it (ENGINE_SDP, then ENGINE_DISCONNECTED); a
 * record dropped is read anew.
 */
ATF_TC_WITHOUT_HEAD(reread);
ATF_TC_BODY(reread, tc)
{
	struct classic *c;
	struct engine_pnp pnp;
	uint8_t saved[SDP_SAVED_MAX], b[8];
	struct sdp_hid h;
	struct de d;
	uint16_t tid;
	ssize_t len;

	c = held_up(7, 3);
	close(FAR_SDP);
	FAR_SDP = -1;
	run2(c);
	sdp_ev(3, ENOTCONN);
	no_more_events();
	ATF_CHECK_EQ(classic_hid_send(c, 8, 3, (const uint8_t *)"\x01", 1),
	    0);
	run2(c);
	done_ev(8, 0);				/* still connected */
	classic_free(c);
	l2_close();

	c = held_up(7, 3);
	now_ms += 9000;
	run2(c);
	no_more_events();
	now_ms += 1000;
	run2(c);
	sdp_ev(3, ETIMEDOUT);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_SDP, b, sizeof(b), 0), 0);	/* closed */
	classic_free(c);
	l2_close();

	/* Changed: a longer descriptor replaces the held one */
	c = held_up(7, 3);
	{
		struct de x;
		size_t all, r, l, y, t;
		static uint8_t desc2[400];

		memset(desc2, 0x05, sizeof(desc2));
		x.n = 0;
		all = de_open(&x, SEQ);
		r = de_open(&x, SEQ);
		U16(&x, 0x0004);
		de_stack(&x, 0x0011);
		U16(&x, 0x000d);
		l = de_open(&x, SEQ);
		de_stack(&x, 0x0013);
		de_close(&x, l);
		U16(&x, 0x0206);
		l = de_open(&x, SEQ);
		y = de_open(&x, SEQ);
		U8(&x, 0x22);
		t = de_open(&x, TEXT);
		de_put(&x, desc2, sizeof(desc2));
		de_close(&x, t);
		de_close(&x, y);
		de_close(&x, l);
		de_close(&x, r);
		de_close(&x, all);
		sdp_rsp(c, held_tid, &x);
	}
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1200);
	ds_pnp_lists(&d);
	sdp_rsp(c, tid, &d);
	sdp_ev(3, 0);
	len = classic_sdp_get(c, 3, saved, sizeof(saved), &pnp);
	ATF_REQUIRE(len > 0);
	ATF_REQUIRE_EQ(sdp_hid_restore(saved, (size_t)len, &h), 0);
	ATF_CHECK_EQ(h.descriptor_len, 400);
	ATF_CHECK(pnp.present);
	/* Dropped: read anew at the next connection */
	ATF_CHECK_EQ(classic_sdp_set(c, 3, NULL, NULL, 0, NULL), 0);
	ATF_CHECK_EQ(classic_sdp_get(c, 3, saved, sizeof(saved), &pnp), -1);
	ATF_CHECK_EQ(errno, ENOENT);
	no_more_events();
	classic_free(c);
	l2_close();

	c = held_up(7, 3);
	ATF_CHECK_EQ(classic_disconnect(c, 8, 3), 0);
	run2(c);
	sdp_ev(3, ENOTCONN);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	done_ev(8, 0);
	no_more_events();
	classic_free(c);
	l2_close();
}

/*
 * As held_up(), from a record that says HIDVirtualCable TRUE (G7d); the
 * reading again asked, not answered.
 */
static struct classic *
cabled_up(uint32_t req, uint32_t dev)
{
	uint8_t saved[SDP_SAVED_MAX];
	struct classic *c = conn_start();
	struct sdp_hid h;
	struct de d;
	size_t len;
	uint16_t tid;

	ds_hid_lists(&d);
	ATF_REQUIRE_EQ(sdp_read_hid(d.b, d.n, &h), 0);
	h.virtual_cable = 1;
	len = sdp_hid_save(&h, saved, sizeof(saved));
	ATF_REQUIRE_EQ(classic_sdp_set(c, dev, NULL, saved, len, NULL), 0);
	secure_link(c, 0);
	ATF_REQUIRE_EQ(classic_connect(c, req, dev, ds_addr), 0);
	run2(c);
	run2(c);
	dev_ev(ENGINE_CONNECTED, dev, 0);
	done_ev(req, 0);
	no_more_events();
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1124);
	return (c);
}

/*
 * classic_unplug() (G7d): with a Virtual Cable, a pending question and
 * the reading again dropped, VIRTUAL_CABLE_UNPLUG sent on Control, the
 * request done at once; reports ignored; the device closing Interrupt,
 * or 2 s, ends it (both closed, ENGINE_DISCONNECTED); a disconnect
 * meanwhile changes nothing; the link going ends it too.  Without one,
 * as classic_disconnect(): nothing sent.
 */
ATF_TC_WITHOUT_HEAD(unplug);
ATF_TC_BODY(unplug, tc)
{
	struct classic *c;
	uint8_t b[16];

	/* The device closes Interrupt */
	c = cabled_up(7, 3);
	ATF_CHECK_EQ(classic_hid_get(c, 10, 3, 3, 5), 0);
	run2(c);
	ATF_CHECK_EQ(classic_unplug(c, 9, 3), 0);
	run2(c);
	done_ev(10, ENOTCONN);
	sdp_ev(3, ECANCELED);
	done_ev(9, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_SDP, b, sizeof(b), 0), 0);	/* closed */
	/* Read by length: a local SOCK_SEQPACKET may join the two (K479) */
	ATF_CHECK_EQ(recv(FAR_CTL, b, 2, 0), 2);	/* the GET */
	ATF_CHECK(b[0] == 0x43 && b[1] == 5);
	ATF_REQUIRE_EQ(recv(FAR_CTL, b, sizeof(b), 0), 1);
	ATF_CHECK_EQ(b[0], 0x15);		/* HID_CONTROL, unplug */
	from_dev(c, FAR_INT, "\xa1\x01\x02", 3);	/* ignored */
	from_dev(c, FAR_CTL, "\x00", 1);
	no_more_events();
	ATF_CHECK_EQ(classic_hid_send(c, 8, 3, (const uint8_t *)"\x01", 1),
	    0);
	run2(c);
	done_ev(8, ENOTCONN);
	ATF_CHECK_EQ(classic_disconnect(c, 11, 3), 0);
	run2(c);
	done_ev(11, 0);
	no_more_events();
	close(FAR_INT);
	FAR_INT = -1;
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);	/* closed */
	classic_free(c);
	l2_close();

	/* It does not close: 2 s */
	c = cabled_up(7, 3);
	ATF_CHECK_EQ(classic_unplug(c, 9, 3), 0);
	run2(c);
	sdp_ev(3, ECANCELED);
	done_ev(9, 0);
	now_ms += 1999;
	run2(c);
	no_more_events();
	now_ms += 1;
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 1);	/* unplug */
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);
	ATF_CHECK_EQ(recv(FAR_INT, b, sizeof(b), 0), 0);
	classic_free(c);
	l2_close();

	/* The link goes meanwhile */
	c = cabled_up(7, 3);
	ATF_CHECK_EQ(classic_unplug(c, 9, 3), 0);
	run2(c);
	sdp_ev(3, ECANCELED);
	done_ev(9, 0);
	disconn_ev(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	classic_free(c);
	l2_close();

	/* Freed meanwhile: no event */
	c = cabled_up(7, 3);
	ATF_CHECK_EQ(classic_unplug(c, 9, 3), 0);
	run2(c);
	sdp_ev(3, ECANCELED);
	done_ev(9, 0);
	classic_free(c);
	no_more_events();
	l2_close();

	/* Without a Virtual Cable: a disconnect, nothing sent */
	c = hid_up(7, 3);
	ATF_CHECK_EQ(classic_unplug(c, 9, 3), 0);
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	done_ev(9, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);
	ATF_CHECK_EQ(recv(FAR_INT, b, sizeof(b), 0), 0);
	ATF_CHECK_EQ(classic_unplug(c, 9, 3), 0);
	run2(c);
	done_ev(9, ENOTCONN);
	no_more_events();
	classic_free(c);
	l2_close();
}

/*
 * G7e: a connection waits for no inquiry, which it cancels, and pages
 * after; the scan goes on once the link is up.  K480: paging during an
 * inquiry was refused (EBUSY).
 */
ATF_TC_WITHOUT_HEAD(connect_scan_paused);
ATF_TC_BODY(connect_scan_paused, tc)
{
	struct classic *c = conn_start();

	scan_on(c, 2);
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	ATF_CHECK_EQ(l2.n, 0);			/* not yet paged */
	no_more_events();
	/* The fake channel opens at once: paged, the link up, the scan on */
	complete(c, OP_CANCEL, 0);
	ATF_REQUIRE_EQ(l2.n, 1);
	ATF_CHECK_EQ(l2.order[0], PRIV_CHANNEL_SDP);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	answer_records(c, 3);
	secure_link(c, 0);
	run2(c);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	done_ev(7, 0);
	no_more_events();
	no_command();
	classic_free(c);
	l2_close();
}

/*
 * G7e: the channel not opened, or not connected: the request fails as
 * before and the scan goes on; a scan asked while paging is answered at
 * once and starts once the paging is over; freed while waiting.
 */
ATF_TC_WITHOUT_HEAD(connect_scan_fail);
ATF_TC_BODY(connect_scan_fail, tc)
{
	struct classic *c;

	c = conn_start();
	scan_on(c, 2);
	l2.error = EHOSTDOWN;
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	complete(c, OP_CANCEL, 0);
	done_ev(7, EHOSTDOWN);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	no_more_events();
	classic_free(c);
	l2_close();

	/* No scan: paged at once; a scan asked meanwhile waits for it */
	c = conn_start();
	l2.sockerror = ECONNREFUSED;
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	ATF_CHECK_EQ(l2.n, 1);
	no_command();
	ATF_CHECK_EQ(classic_scan(c, 9, true), 0);
	no_command();				/* not while paging */
	run2(c);				/* not connected */
	done_ev(9, 0);
	sdp_ev(3, ECONNREFUSED);
	done_ev(7, ECONNREFUSED);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	no_more_events();
	classic_free(c);
	l2_close();

	/* Freed while waiting: nothing after */
	c = conn_start();
	scan_on(c, 2);
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	classic_free(c);
	ATF_CHECK_EQ(l2.n, 0);
	l2_close();
}

/* G7e: a name being asked is waited for, not cancelled. */
ATF_TC_WITHOUT_HEAD(connect_names_wait);
ATF_TC_BODY(connect_names_wait, tc)
{
	struct classic *c = conn_start();
	uint8_t p[255];

	scan_on(c, 2);
	memset(p, 0, sizeof(p));
	p[0] = 1;			/* 7.7.33, one response */
	memcpy(p + 1, spk, 6);
	p[7] = 0x01;			/* PSRM; p[8] Reserved */
	p[9] = 0x04; p[10] = 0x04; p[11] = 0x24;	/* COD_SPEAKER */
	le16enc(p + 12, 0x0123);
	p[14] = (uint8_t)-50;
	event(c, EV_RSSI, p, 15);
	(void)ev(ENGINE_FOUND);
	event(c, EV_INQ_DONE, (const uint8_t []){ 0 }, 1);
	ATF_REQUIRE_EQ(cmd(OP_NAME, NULL), 10);
	status_ev(c, OP_NAME, 0);
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	no_command();				/* nothing to cancel */
	ATF_CHECK_EQ(l2.n, 0);
	memset(p, 0, sizeof(p));
	memcpy(p + 1, spk, 6);
	memcpy(p + 7, "UE BOOM 2", 9);
	event(c, EV_NAME, p, 255);
	(void)ev(ENGINE_FOUND);
	ATF_CHECK_EQ(l2.n, 1);			/* paged now, the link up */
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	no_more_events();
	classic_free(c);
	l2_close();
}

/* G7e: a pairing during a scan, then a connection: each holds it off. */
ATF_TC_WITHOUT_HEAD(pair_then_connect_scan);
ATF_TC_BODY(pair_then_connect_scan, tc)
{
	struct classic *c = conn_start();

	scan_on(c, 2);
	ATF_CHECK_EQ(classic_pair(c, 5, PDEV, spk, true), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	complete(c, OP_CANCEL, 0);
	ATF_REQUIRE_EQ(cmd(OP_CONNECT, NULL), 13);
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0x04, spk);			/* Page Timeout */
	done_ev(5, ENOTCONN);
	ATF_REQUIRE_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	ATF_CHECK_EQ(l2.n, 0);
	complete(c, OP_CANCEL, 0);
	ATF_CHECK_EQ(l2.n, 1);
	ATF_CHECK_EQ(cmd(OP_INQUIRY, NULL), 5);
	status_ev(c, OP_INQUIRY, 0);
	no_more_events();
	classic_free(c);
	l2_close();
}

/*
 * K485: the scan going on after a pairing, its Inquiry sent but its
 * status not back, when the connection after pairing comes: no page
 * until the inquiry, once started, is cancelled; likewise a pairing;
 * and a scan turned off then is cancelled once started.
 */
ATF_TC_WITHOUT_HEAD(connect_inquiry_pending);
ATF_TC_BODY(connect_inquiry_pending, tc)
{
	struct classic *c = conn_start();

	scan_on(c, 2);
	ATF_CHECK_EQ(classic_pair(c, 5, PDEV, spk, true), 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	complete(c, OP_CANCEL, 0);
	ATF_REQUIRE_EQ(cmd(OP_CONNECT, NULL), 13);
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0x04, spk);
	done_ev(5, ENOTCONN);
	ATF_REQUIRE_EQ(cmd(OP_INQUIRY, NULL), 5);	/* no status yet */
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	no_command();
	ATF_CHECK_EQ(l2.n, 0);
	status_ev(c, OP_INQUIRY, 0);		/* started: cancelled */
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	ATF_CHECK_EQ(l2.n, 0);
	complete(c, OP_CANCEL, 0);
	ATF_CHECK_EQ(l2.n, 1);			/* paged now */
	ATF_REQUIRE_EQ(cmd(OP_INQUIRY, NULL), 5);
	/* A pairing while this one is pending waits too */
	ATF_CHECK_EQ(classic_pair(c, 6, PDEV, tv, true), 0);
	no_command();
	status_ev(c, OP_INQUIRY, 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	complete(c, OP_CANCEL, 0);
	ATF_REQUIRE_EQ(cmd(OP_CONNECT, NULL), 13);
	status_ev(c, OP_CONNECT, 0);
	conn_ev(c, 0x04, tv);
	done_ev(6, ENOTCONN);
	/* The scan turned off while its Inquiry is pending */
	ATF_REQUIRE_EQ(cmd(OP_INQUIRY, NULL), 5);
	ATF_CHECK_EQ(classic_scan(c, 9, false), 0);
	status_ev(c, OP_INQUIRY, 0);
	done_ev(9, 0);
	ATF_CHECK_EQ(cmd(OP_CANCEL, NULL), 0);
	complete(c, OP_CANCEL, 0);
	no_command();
	no_more_events();
	classic_free(c);
	l2_close();
}

/* What classic_connect() refuses, and how. */
ATF_TC_WITHOUT_HEAD(connect_refused);
ATF_TC_BODY(connect_refused, tc)
{
	struct classic *c;
	uint32_t i;

	l2_reset();
	c = start_only();			/* not set up */
	ATF_CHECK_EQ(classic_connect(c, 2, 3, ds_addr), 0);
	run2(c);
	done_ev(2, ENOTSUP);
	classic_free(c);
	done_ev(1, ECANCELED);			/* its set-up */
	no_more_events();

	c = start();				/* no address */
	give_key(c);
	ATF_CHECK_EQ(classic_connect(c, 2, 3, ds_addr), 0);
	run2(c);
	done_ev(2, ENXIO);
	classic_local(c, (const uint8_t *)"\0\0\0\0\0");
	ATF_CHECK_EQ(classic_connect(c, 2, 3, ds_addr), 0);
	run2(c);
	done_ev(2, ENXIO);
	classic_local(c, local_addr);
	ATF_CHECK_EQ(classic_connect(c, 2, 0, ds_addr), EINVAL);
	/* Not paired */
	ATF_CHECK_EQ(classic_connect(c, 2, 3, spk), 0);
	run2(c);
	done_ev(2, EACCES);
	ATF_CHECK_EQ(l2.n, 0);
	/* The channel refused at once */
	l2.error = EHOSTUNREACH;
	ATF_CHECK_EQ(classic_connect(c, 2, 3, ds_addr), 0);
	run2(c);
	done_ev(2, EHOSTUNREACH);
	l2.error = 0;
	l2.unconnected = true;			/* left opening */
	for (i = 0; i < 8; i++)
		ATF_CHECK_EQ(classic_connect(c, 10 + i, 3 + i, ds_addr), 0);
	ATF_CHECK_EQ(classic_connect(c, 20, 3, ds_addr), 0);	/* again */
	ATF_CHECK_EQ(classic_connect(c, 21, 99, ds_addr), 0);	/* ninth */
	run2(c);
	done_ev(20, EBUSY);
	done_ev(21, ENOSPC);
	no_more_events();
	/* Freed: each cancelled, ENGINE_SDP then done */
	classic_free(c);
	for (i = 0; i < 8; i++) {
		sdp_ev(3 + i, ECANCELED);
		done_ev(10 + i, ECANCELED);
	}
	no_more_events();
}

/* The channel never opens: ETIMEDOUT after 30 s, not before. */
ATF_TC_WITHOUT_HEAD(connect_open_timeout);
ATF_TC_BODY(connect_open_timeout, tc)
{
	struct classic *c = conn_start();

	l2.unconnected = true;
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	now_ms += 29999;
	run2(c);
	ATF_CHECK_EQ(nevs - ev_next, 0);
	now_ms += 1;
	run2(c);
	sdp_ev(3, ETIMEDOUT);
	done_ev(7, ETIMEDOUT);
	no_more_events();
	classic_free(c);
}

/* The channel fails to open: its error. */
ATF_TC_WITHOUT_HEAD(connect_open_fails);
ATF_TC_BODY(connect_open_fails, tc)
{
	struct classic *c = conn_start();

	l2.sockerror = EHOSTDOWN;
	ATF_CHECK_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	sdp_ev(3, EHOSTDOWN);
	done_ev(7, EHOSTDOWN);
	no_more_events();
	classic_free(c);
	l2_close();
}

/* No HID record: ENOENT, and no PnP question. */
ATF_TC_WITHOUT_HEAD(connect_no_hid);
ATF_TC_BODY(connect_no_hid, tc)
{
	struct classic *c = conn_start();
	struct engine_pnp pnp;
	uint8_t saved[SDP_SAVED_MAX];
	struct de d = { { 0x35, 0x00 }, 2 };
	uint16_t tid;

	tid = connect_to_hid(c, 7, 3);
	sdp_rsp(c, tid, &d);
	sdp_ev(3, ENOENT);
	done_ev(7, ENOENT);
	no_more_events();
	ATF_CHECK_EQ(sdp_req(&tid), 0);
	ATF_CHECK_EQ(classic_sdp_get(c, 3, saved, sizeof(saved), &pnp), -1);
	classic_free(c);
	l2_close();
}

/*
 * No PnP record, or an SDP error for it: the record kept without vendor
 * numbers; a connection given up while it waits for the link.
 */
ATF_TC_WITHOUT_HEAD(connect_no_pnp);
ATF_TC_BODY(connect_no_pnp, tc)
{
	struct classic *c = conn_start();
	struct engine_pnp pnp;
	uint8_t saved[SDP_SAVED_MAX], err[7] = { 0x01, 0, 0, 0, 2, 0, 3 };
	struct de d, none = { { 0x35, 0x00 }, 2 };
	uint16_t tid;

	tid = connect_to_hid(c, 7, 3);
	ds_hid_lists(&d);
	sdp_rsp(c, tid, &d);
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1200);
	sdp_rsp(c, tid, &none);
	sdp_ev(3, 0);
	ATF_CHECK(classic_sdp_get(c, 3, saved, sizeof(saved), &pnp) > 0);
	ATF_CHECK(!pnp.present);
	ATF_CHECK_EQ(classic_disconnect(c, 9, 3), 0);
	run2(c);
	done_ev(7, ECANCELED);
	done_ev(9, 0);
	no_more_events();

	tid = connect_to_hid(c, 8, 4);
	sdp_rsp(c, tid, &d);
	ATF_REQUIRE_EQ(sdp_req(&tid), 0x1200);
	be16enc(err + 1, tid);
	ATF_REQUIRE_EQ(send(FAR_SDP, err, sizeof(err), 0), 7);
	run2(c);
	sdp_ev(4, 0);
	no_more_events();
	ATF_CHECK(classic_sdp_get(c, 4, saved, sizeof(saved), &pnp) > 0);
	ATF_CHECK(!pnp.present);
	classic_free(c);
	done_ev(8, ECANCELED);
	no_more_events();
	l2_close();
}

/* Silence: ETIMEDOUT 10 s after the request (sdp.h), not before. */
ATF_TC_WITHOUT_HEAD(connect_sdp_timeout);
ATF_TC_BODY(connect_sdp_timeout, tc)
{
	struct classic *c = conn_start();

	(void)connect_to_hid(c, 7, 3);
	now_ms += 9000;
	run2(c);
	ATF_CHECK_EQ(nevs - ev_next, 0);
	now_ms += 1000;
	run2(c);
	sdp_ev(3, ETIMEDOUT);
	done_ev(7, ETIMEDOUT);
	no_more_events();
	classic_free(c);
	l2_close();
}

/* The link or channel gone mid-query: ENOTCONN. */
ATF_TC_WITHOUT_HEAD(connect_dropped);
ATF_TC_BODY(connect_dropped, tc)
{
	struct classic *c = conn_start();

	(void)connect_to_hid(c, 7, 3);
	close(FAR_SDP);
	FAR_SDP = -1;
	run2(c);
	sdp_ev(3, ENOTCONN);
	done_ev(7, ENOTCONN);
	no_more_events();
	classic_free(c);
}

/* A damaged answer: EPROTO, nothing held. */
ATF_TC_WITHOUT_HEAD(connect_damaged);
ATF_TC_BODY(connect_damaged, tc)
{
	struct classic *c = conn_start();
	struct engine_pnp pnp;
	uint8_t saved[SDP_SAVED_MAX];
	struct de d;
	uint16_t tid;

	tid = connect_to_hid(c, 7, 3);
	ds_hid_lists(&d);
	d.n -= 1;				/* cut short */
	sdp_rsp(c, tid, &d);
	sdp_ev(3, EPROTO);
	done_ev(7, EPROTO);
	no_more_events();
	ATF_CHECK_EQ(classic_sdp_get(c, 3, saved, sizeof(saved), &pnp), -1);
	classic_free(c);
	l2_close();
}

/*
 * The link's authentication failing (task G9b): Authentication Failure
 * and PIN or Key Missing are the saved key refused, ENGINE_KEY_REFUSED
 * for its device and the connect ended as refused (EACCES, "rejected");
 * another status, here Connection Timeout, is not, and the connect ends
 * when the link goes (ENOTCONN).
 */
static void
auth_fails(struct classic *c, uint8_t status)
{
	uint8_t q[8];

	page_answered(c);
	conn_ev(c, 0, ds_addr);
	ATF_REQUIRE_EQ(cmd(OP_AUTH, q), 2);
	status_ev(c, OP_AUTH, 0);
	addr_ev(c, EV_KEY_REQ, ds_addr);
	ATF_CHECK_EQ(cmd(OP_KEY_REPLY, NULL), 22);
	complete(c, OP_KEY_REPLY, 0);
	auth_ev(c, status);
	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, q), 3);
	ATF_CHECK_EQ(q[2], 0x05);		/* Authentication Failure */
	status_ev(c, OP_DISCONNECT, 0);
	run2(c);
}

ATF_TC_WITHOUT_HEAD(connect_key_refused);
ATF_TC_BODY(connect_key_refused, tc)
{
	static const uint8_t refused[] = { 0x05, 0x06 };
	const struct engine_event *e;
	struct classic *c;
	size_t i;

	for (i = 0; i < nitems(refused); i++) {
		c = conn_start();
		ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
		run2(c);
		answer_records(c, 3);
		auth_fails(c, refused[i]);
		if ((e = ev(ENGINE_KEY_REFUSED)) != NULL)
			ATF_CHECK_EQ(e->dev, 3);
		done_ev(7, EACCES);
		no_more_events();
		disconn_ev(c);
		run2(c);
		no_more_events();		/* nothing more when it goes */
		classic_free(c);
		l2_close();
	}

	/*
	 * Refused while the sdp channel is still opening, as on the laptop
	 * (K573): the channel waits for the link, which is secured first.
	 */
	c = conn_start();
	l2.unconnected = true;
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	auth_fails(c, 0x05);
	if ((e = ev(ENGINE_KEY_REFUSED)) != NULL)
		ATF_CHECK_EQ(e->dev, 3);
	sdp_ev(3, EACCES);
	done_ev(7, EACCES);
	no_more_events();
	classic_free(c);
	l2_close();

	c = conn_start();
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	answer_records(c, 3);
	auth_fails(c, 0x08);			/* Connection Timeout */
	no_more_events();			/* not a refused key */
	disconn_ev(c);
	run2(c);
	done_ev(7, ENOTCONN);
	no_more_events();
	classic_free(c);
	l2_close();
}

/*
 * Failures after the records: encryption refused (EACCES), the link
 * never encrypted (ETIMEDOUT after 30 s), the link gone while waiting,
 * HID Control refused, HID Interrupt failing to open.
 */
ATF_TC_WITHOUT_HEAD(connect_hid_fails);
ATF_TC_BODY(connect_hid_fails, tc)
{
	struct classic *c;
	uint8_t b[8];

	c = conn_start();
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	answer_records(c, 3);
	secure_link(c, 0x05);			/* Authentication Failure */
	done_ev(7, EACCES);
	no_more_events();
	ATF_CHECK_EQ(l2.n, 1);
	ATF_CHECK_EQ(recv(FAR_SDP, b, sizeof(b), 0), 0);	/* closed */
	classic_free(c);
	l2_close();

	c = conn_start();
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	answer_records(c, 3);
	now_ms += 29999;
	run2(c);
	no_more_events();
	now_ms += 1;
	run2(c);
	done_ev(7, ETIMEDOUT);
	no_more_events();
	classic_free(c);
	l2_close();

	c = conn_start();
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	answer_records(c, 3);
	page_answered(c);
	conn_ev(c, 0, ds_addr);
	(void)cmd(OP_AUTH, NULL);
	status_ev(c, OP_AUTH, 0);
	disconn_ev(c);
	done_ev(7, ENOTCONN);
	no_more_events();
	classic_free(c);
	l2_close();

	c = conn_start();
	l2.error = ECONNREFUSED;
	l2.fail_ch = PRIV_CHANNEL_HID_CONTROL;
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	answer_records(c, 3);
	secure_link(c, 0);
	done_ev(7, ECONNREFUSED);
	no_more_events();
	classic_free(c);
	l2_close();

	c = conn_start();
	l2.sockerror = ECONNREFUSED;
	l2.err_ch = PRIV_CHANNEL_HID_INTERRUPT;
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	answer_records(c, 3);
	secure_link(c, 0);
	run2(c);
	done_ev(7, ECONNREFUSED);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);	/* closed */
	classic_free(c);
	l2_close();
}

/*
 * Reports: DATA Input on Interrupt as ENGINE_HID_REPORT, without its
 * header; anything else, and anything on Control unasked, dropped;
 * reports past ENGINE_HID_MAX dropped.  Output as DATA Output on
 * Interrupt.
 */
ATF_TC_WITHOUT_HEAD(hid_reports);
ATF_TC_BODY(hid_reports, tc)
{
	struct classic *c = hid_up(7, 3);
	const struct engine_event *e;
	uint8_t big[ENGINE_HID_MAX + 2], b[16];

	from_dev(c, FAR_INT, "\xa1\x01\x80\x7f", 4);
	e = ev(ENGINE_HID_REPORT);
	ATF_REQUIRE(e != NULL);
	ATF_CHECK_EQ(e->dev, 3);
	ATF_CHECK_EQ(e->report.index, 0);
	ATF_REQUIRE_EQ(e->report.len, 3);
	ATF_CHECK(memcmp(e->report.data, "\x01\x80\x7f", 3) == 0);
	from_dev(c, FAR_INT, "\xa1", 1);		/* empty */
	from_dev(c, FAR_INT, "\xa2\x01", 2);		/* output: not ours */
	from_dev(c, FAR_INT, "\xa3\x01", 2);		/* feature */
	from_dev(c, FAR_CTL, "\xa1\x01", 2);		/* unasked */
	from_dev(c, FAR_CTL, "\x00", 1);		/* unasked */
	memset(big, 0x11, sizeof(big));
	big[0] = 0xa1;
	from_dev(c, FAR_INT, big, ENGINE_HID_MAX + 1);	/* fits */
	e = ev(ENGINE_HID_REPORT);
	ATF_CHECK(e != NULL && e->report.len == ENGINE_HID_MAX);
	from_dev(c, FAR_INT, big, sizeof(big));		/* one too many */
	no_more_events();
	/* Output */
	ATF_CHECK_EQ(classic_hid_send(c, 8, 3, (const uint8_t *)"\x02\x01",
	    2), 0);
	run2(c);
	done_ev(8, 0);
	ATF_REQUIRE_EQ(to_dev(FAR_INT, b, sizeof(b)), 3);
	ATF_CHECK(memcmp(b, "\xa2\x02\x01", 3) == 0);
	ATF_CHECK_EQ(classic_hid_send(c, 8, 3, b, 0), EINVAL);
	ATF_CHECK_EQ(classic_hid_send(c, 9, 4, b, 1), 0);
	run2(c);
	done_ev(9, ENOTCONN);
	ATF_CHECK_EQ(classic_hid_send(c, 9, 3, big, 672), 0);
	run2(c);
	done_ev(9, EMSGSIZE);
	no_more_events();
	ATF_CHECK_EQ(to_dev(FAR_CTL, b, sizeof(b)), -1);
	classic_free(c);
	l2_close();
}

/*
 * GET_REPORT and SET_REPORT on Control (HIDP 3.1.2.3, 3.1.2.4): the
 * request octets; DATA as ENGINE_HID_ANSWER then done; each HANDSHAKE
 * result; one at a time; a GET answered by SUCCESSFUL or by the wrong
 * type; 5 s; malformed requests.
 */
ATF_TC_WITHOUT_HEAD(hid_get_set);
ATF_TC_BODY(hid_get_set, tc)
{
	static const struct { uint8_t result; int error; } hs[] = {
		{ 0x00, 0 }, { 0x01, EBUSY }, { 0x02, EINVAL },
		{ 0x03, EOPNOTSUPP }, { 0x04, EINVAL }, { 0x0e, EIO },
		{ 0x0f, EIO },
	};
	struct classic *c = hid_up(7, 3);
	const struct engine_event *e;
	uint8_t b[16];
	size_t i;

	/* GET, a feature report with ID 5 */
	ATF_CHECK_EQ(classic_hid_get(c, 10, 3, 3, 5), 0);
	run2(c);
	ATF_REQUIRE_EQ(to_dev(FAR_CTL, b, sizeof(b)), 2);
	ATF_CHECK(b[0] == 0x43 && b[1] == 0x05);
	ATF_CHECK_EQ(classic_hid_get(c, 11, 3, 3, 5), 0);	/* busy */
	run2(c);
	done_ev(11, EBUSY);
	ATF_CHECK_EQ(classic_hid_set(c, 11, 3, 2, b, 1), 0);
	run2(c);
	done_ev(11, EBUSY);
	from_dev(c, FAR_CTL, "\xa3\x05\x01\x02", 4);
	e = ev(ENGINE_HID_ANSWER);
	ATF_REQUIRE(e != NULL);
	ATF_CHECK_EQ(e->req, 10);
	ATF_CHECK_EQ(e->dev, 3);
	ATF_REQUIRE_EQ(e->report.len, 3);
	ATF_CHECK(memcmp(e->report.data, "\x05\x01\x02", 3) == 0);
	done_ev(10, 0);
	from_dev(c, FAR_CTL, "\xa3\x05", 2);		/* late: dropped */
	no_more_events();
	/* GET without IDs: the request octet alone */
	ATF_CHECK_EQ(classic_hid_get(c, 12, 3, 1, 0), 0);
	run2(c);
	ATF_REQUIRE_EQ(to_dev(FAR_CTL, b, sizeof(b)), 1);
	ATF_CHECK_EQ(b[0], 0x41);
	from_dev(c, FAR_CTL, "\x00", 1);		/* SUCCESSFUL: no data */
	done_ev(12, EPROTO);
	ATF_CHECK_EQ(classic_hid_get(c, 13, 3, 1, 0), 0);
	run2(c);
	(void)to_dev(FAR_CTL, b, sizeof(b));
	from_dev(c, FAR_CTL, "\xa3\x01", 2);		/* feature, not input */
	done_ev(13, EPROTO);
	ATF_CHECK_EQ(classic_hid_get(c, 14, 3, 1, 0), 0);
	run2(c);
	(void)to_dev(FAR_CTL, b, sizeof(b));
	from_dev(c, FAR_CTL, "\x02", 1);		/* invalid report ID */
	done_ev(14, EINVAL);
	/* SET, each HANDSHAKE result */
	for (i = 0; i < nitems(hs); i++) {
		ATF_CHECK_EQ(classic_hid_set(c, 20 + (uint32_t)i, 3, 2,
		    (const uint8_t *)"\x03\x09", 2), 0);
		run2(c);
		ATF_REQUIRE_EQ(to_dev(FAR_CTL, b, sizeof(b)), 3);
		ATF_CHECK(memcmp(b, "\x52\x03\x09", 3) == 0);
		from_dev(c, FAR_CTL, &hs[i].result, 1);
		done_ev(20 + (uint32_t)i, hs[i].error);
	}
	/* No answer: ETIMEDOUT in 5 s, not before */
	ATF_CHECK_EQ(classic_hid_set(c, 30, 3, 3, (const uint8_t *)"\x01",
	    1), 0);
	run2(c);
	(void)to_dev(FAR_CTL, b, sizeof(b));
	now_ms += 4999;
	run2(c);
	no_more_events();
	now_ms += 1;
	run2(c);
	done_ev(30, ETIMEDOUT);
	/* Malformed, and not connected */
	ATF_CHECK_EQ(classic_hid_get(c, 31, 3, 0, 0), EINVAL);
	ATF_CHECK_EQ(classic_hid_get(c, 31, 3, 4, 0), EINVAL);
	ATF_CHECK_EQ(classic_hid_set(c, 31, 3, 2, b, 0), EINVAL);
	ATF_CHECK_EQ(classic_hid_get(c, 31, 4, 1, 0), 0);
	run2(c);
	done_ev(31, ENOTCONN);
	no_more_events();
	classic_free(c);
	l2_close();
}

/*
 * The end of a connection: Interrupt or Control closed by the device,
 * the link gone, VIRTUAL_CABLE_UNPLUG, or classic_disconnect(); a
 * question pending ends ENOTCONN first.  Freed: no event, the question
 * cancelled.
 */
ATF_TC_WITHOUT_HEAD(hid_down);
ATF_TC_BODY(hid_down, tc)
{
	struct classic *c;
	uint8_t b[16];

	c = hid_up(7, 3);
	ATF_CHECK_EQ(classic_hid_get(c, 10, 3, 3, 5), 0);
	run2(c);
	close(FAR_INT);
	FAR_INT = -1;
	run2(c);
	done_ev(10, ENOTCONN);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 2);	/* the GET */
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);	/* closed */
	ATF_CHECK_EQ(classic_hid_send(c, 8, 3, b, 1), 0);
	run2(c);
	done_ev(8, ENOTCONN);
	classic_free(c);
	l2_close();

	c = hid_up(7, 3);
	close(FAR_CTL);
	FAR_CTL = -1;
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	classic_free(c);
	l2_close();

	c = hid_up(7, 3);
	disconn_ev(c);				/* the link */
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	classic_free(c);
	l2_close();

	/*
	 * VIRTUAL_CABLE_UNPLUG (G7d): a question pending dropped, no
	 * HANDSHAKE, both channels closed, then ENGINE_UNPLUGGED.
	 */
	c = hid_up(7, 3);
	ATF_CHECK_EQ(classic_hid_get(c, 10, 3, 3, 5), 0);
	run2(c);
	from_dev(c, FAR_CTL, "\x15", 1);
	done_ev(10, ENOTCONN);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	dev_ev(ENGINE_UNPLUGGED, 3, 0);
	no_more_events();
	ATF_CHECK_EQ(recv(FAR_INT, b, sizeof(b), 0), 0);
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 2);	/* the GET only */
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);
	classic_free(c);
	l2_close();

	/* Another HID_CONTROL from the device is ignored (3.1.2.2.3) */
	c = hid_up(7, 3);
	from_dev(c, FAR_CTL, "\x13", 1);	/* SUSPEND */
	no_more_events();
	ATF_CHECK_EQ(classic_hid_send(c, 8, 3, (const uint8_t *)"\x01", 1),
	    0);
	run2(c);
	done_ev(8, 0);
	classic_free(c);
	l2_close();

	c = hid_up(7, 3);
	ATF_CHECK_EQ(classic_disconnect(c, 9, 3), 0);
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	done_ev(9, 0);
	ATF_CHECK_EQ(recv(FAR_INT, b, sizeof(b), 0), 0);
	ATF_CHECK_EQ(recv(FAR_CTL, b, sizeof(b), 0), 0);
	ATF_CHECK_EQ(classic_disconnect(c, 9, 3), 0);
	run2(c);
	done_ev(9, ENOTCONN);
	no_more_events();
	classic_free(c);
	l2_close();

	c = hid_up(7, 3);
	ATF_CHECK_EQ(classic_hid_set(c, 10, 3, 2, b, 1), 0);
	run2(c);
	classic_free(c);
	done_ev(10, ECANCELED);
	no_more_events();
	l2_close();
}

/* Records given back; refused if damaged; the oldest replaced past 8. */
ATF_TC_WITHOUT_HEAD(sdp_records);
ATF_TC_BODY(sdp_records, tc)
{
	struct classic *c = conn_start();
	struct engine_pnp pnp = { true, 2, 0x054c, 0x0ce6, 0x0100 }, got;
	uint8_t saved[SDP_SAVED_MAX], out[SDP_SAVED_MAX];
	struct sdp_hid h;
	struct de d;
	size_t len;
	uint32_t i;

	ds_hid_lists(&d);
	ATF_REQUIRE_EQ(sdp_read_hid(d.b, d.n, &h), 0);
	len = sdp_hid_save(&h, saved, sizeof(saved));
	ATF_REQUIRE(len > 0);
	ATF_CHECK_EQ(classic_sdp_set(c, 0, NULL, saved, len, &pnp), EINVAL);
	ATF_CHECK_EQ(classic_sdp_set(c, 5, NULL, saved, len - 1, &pnp), EINVAL);
	for (i = 1; i <= 9; i++) {
		now_ms += 10;
		ATF_CHECK_EQ(classic_sdp_set(c, i, NULL, saved, len,
		    i == 2 ? NULL : &pnp), 0);
	}
	ATF_CHECK_EQ(classic_sdp_get(c, 1, out, sizeof(out), &got), -1);
	ATF_CHECK_EQ(classic_sdp_get(c, 2, out, sizeof(out), &got),
	    (ssize_t)len);
	ATF_CHECK(!got.present);
	ATF_CHECK_EQ(classic_sdp_get(c, 9, out, sizeof(out), &got),
	    (ssize_t)len);
	ATF_CHECK(memcmp(out, saved, len) == 0);
	ATF_CHECK(got.present && got.vendor == 0x054c);
	classic_free(c);
}

/* --- Devices connecting to us (G7c) --- */

static const uint8_t other_addr[6] = { 9, 9, 9, 9, 9, 9 };

/* The DualSense's saved record, given back for dev at addr. */
static void
give_record(struct classic *c, uint32_t dev, const uint8_t *addr,
    int reconnect)
{
	uint8_t saved[SDP_SAVED_MAX];
	struct sdp_hid h;
	struct de d;
	size_t len;

	ds_hid_lists(&d);
	ATF_REQUIRE_EQ(sdp_read_hid(d.b, d.n, &h), 0);
	if (reconnect >= 0)
		h.reconnect_initiate = (int8_t)reconnect;
	len = sdp_hid_save(&h, saved, sizeof(saved));
	ATF_REQUIRE_EQ(classic_sdp_set(c, dev, addr, saved, len, NULL), 0);
}

/*
 * Listening once set up, from the adapter's address; a paired device with
 * a record connects: Control, then Interrupt; ENGINE_CONNECTED, no
 * request; its record, not read in this run, read again over an sdp
 * channel opened now; reports; its Control closed, ENGINE_DISCONNECTED.
 */
ATF_TC_WITHOUT_HEAD(incoming_ok);
ATF_TC_BODY(incoming_ok, tc)
{
	struct classic *c = conn_start();
	const struct engine_event *e;
	int dctl, dint;

	ATF_CHECK_EQ(lis.n, 2);
	ATF_CHECK(memcmp(lis.source, local_addr, 6) == 0);
	give_record(c, 3, ds_addr, -1);
	secure_link(c, 0);
	dctl = incoming(c, 0, ds_addr);
	no_more_events();
	ATF_CHECK_EQ(l2.n, 0);			/* nothing opened by us */
	dint = incoming(c, 1, ds_addr);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	no_more_events();			/* no request: no DONE */
	/* Read again: an sdp channel to it, from ours */
	ATF_CHECK_EQ(l2.n, 1);
	ATF_CHECK_EQ(l2.channel, PRIV_CHANNEL_SDP);
	ATF_CHECK(memcmp(l2.peer, ds_addr, 6) == 0);
	run2(c);
	answer_records(c, 3);
	no_more_events();
	ATF_CHECK(ch_closed(FAR_SDP));
	/* Reports, as for a connection we made */
	from_dev(c, dint, "\xa1\x01\x80\x7f", 4);
	e = ev(ENGINE_HID_REPORT);
	ATF_REQUIRE(e != NULL);
	ATF_CHECK_EQ(e->dev, 3);
	ATF_CHECK_EQ(e->report.len, 3);
	/* It goes: its Control closed */
	close(dctl);
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	ATF_CHECK(ch_closed(dint));
	close(dint);
	/* Again: read in this run now, so no sdp channel */
	dctl = incoming(c, 0, ds_addr);
	dint = incoming(c, 1, ds_addr);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	no_more_events();
	ATF_CHECK_EQ(l2.n, 1);
	close(dctl);
	close(dint);
	run2(c);
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	classic_free(c);
	no_more_events();
	l2_close();
}

/*
 * Refused, each channel closed, no events: a device without a record,
 * Interrupt before Control, a second Control, Interrupt not coming in
 * 30 s; a record given without an address is not matched; once
 * connected, a third Control.
 */
ATF_TC_WITHOUT_HEAD(incoming_refused);
ATF_TC_BODY(incoming_refused, tc)
{
	struct classic *c = conn_start();
	char buf[4096];
	uint16_t tid;
	int a, b, x;

	give_record(c, 3, ds_addr, -1);
	secure_link(c, 0);			/* its key size read */
	give_record(c, 4, NULL, -1);
	log_begin();
	a = incoming(c, 0, other_addr);
	ATF_CHECK(ch_closed(a));
	close(a);
	a = incoming(c, 1, ds_addr);
	ATF_CHECK(ch_closed(a));
	close(a);
	a = incoming(c, 0, ds_addr);
	b = incoming(c, 0, ds_addr);
	ATF_CHECK(ch_closed(b));
	close(b);
	no_more_events();
	now_ms += 29999;
	run2(c);
	ATF_CHECK(!ch_closed(a));
	now_ms += 1;
	run2(c);
	ATF_CHECK(ch_closed(a));
	close(a);
	no_more_events();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "without a saved HID record") != NULL);
	ATF_CHECK(strstr(buf, "Interrupt before Control") != NULL);
	ATF_CHECK(strstr(buf, "Control while connecting") != NULL);
	/* Connected: a third Control closed too */
	a = incoming(c, 0, ds_addr);
	b = incoming(c, 1, ds_addr);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	run2(c);
	(void)sdp_req(&tid);			/* reading again */
	x = incoming(c, 0, ds_addr);
	ATF_CHECK(ch_closed(x));
	close(x);
	ATF_CHECK(!ch_closed(a) && !ch_closed(b));
	close(a);
	close(b);
	run2(c);
	classic_free(c);
	l2_close();
}

/*
 * A device's channels on a link whose key is too short: held while its
 * size is read, then closed with the link, never connected.  A Control
 * on a link this engine never saw is closed at once.
 */
ATF_TC_WITHOUT_HEAD(incoming_key_short);
ATF_TC_BODY(incoming_key_short, tc)
{
	struct classic *c = conn_start();
	char buf[4096];
	uint8_t q[8];
	int a, b;

	give_record(c, 3, ds_addr, -1);
	log_begin();
	a = incoming(c, 0, ds_addr);		/* no link seen */
	ATF_CHECK(ch_closed(a));
	close(a);
	link_encrypted(c, 0);
	a = incoming(c, 0, ds_addr);
	b = incoming(c, 1, ds_addr);
	no_more_events();
	ATF_CHECK(!ch_closed(a) && !ch_closed(b));
	key_size_ev(c, 0, 7);
	run2(c);
	ATF_REQUIRE_EQ(cmd(OP_DISCONNECT, q), 3);
	ATF_CHECK_EQ(q[2], 0x05);
	ATF_CHECK(ch_closed(a) && ch_closed(b));
	no_more_events();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "HID Control on a link not followed") != NULL);
	ATF_CHECK(strstr(buf, "device 3 encrypted with a key of 7 octets")
	    != NULL);
	ATF_CHECK(strstr(buf, "connected to us") == NULL);
	close(a);
	close(b);
	classic_free(c);
	l2_close();
}

/*
 * Our connection and the device's at once: before our Control, theirs
 * is taken and our request ends when it is up; after, theirs is closed.
 */
ATF_TC_WITHOUT_HEAD(incoming_collision);
ATF_TC_BODY(incoming_collision, tc)
{
	struct classic *c = conn_start();
	int a, b;

	give_record(c, 3, ds_addr, -1);
	page_answered(c);
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);				/* sdp up, link not secure */
	ATF_CHECK_EQ(l2.n, 1);
	/* Encrypted, its key size not yet known: the kernel lets theirs in */
	link_encrypted(c, 0);
	a = incoming(c, 0, ds_addr);
	ATF_CHECK(ch_closed(FAR_SDP));		/* ours given up */
	b = incoming(c, 1, ds_addr);
	no_more_events();			/* up once the size is read */
	key_size_ev(c, 0, 16);
	run2(c);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	done_ev(7, 0);
	no_more_events();
	close(a);
	close(b);
	run2(c);
	dev_ev(ENGINE_SDP, 3, ENOTCONN);	/* its reading again, ended */
	dev_ev(ENGINE_DISCONNECTED, 3, 0);
	no_more_events();
	classic_free(c);
	l2_close();

	/* Ours has opened Control: theirs closed */
	c = conn_start();
	give_record(c, 3, ds_addr, -1);
	page_answered(c);
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);				/* sdp up, link not secure */
	l2.unconnected = true;			/* Control waits */
	secure_link(c, 0);
	a = incoming(c, 0, ds_addr);
	ATF_CHECK(ch_closed(a));
	close(a);
	no_more_events();
	classic_free(c);
	done_ev(7, ECANCELED);
	no_more_events();
	l2_close();
}

/* Listening refused: told; connections from here still work. */
ATF_TC_WITHOUT_HEAD(listen_fails);
ATF_TC_BODY(listen_fails, tc)
{
	struct classic *c;
	char buf[4096];

	l2_reset();
	lis.error = EADDRINUSE;
	log_begin();
	c = start();
	classic_local(c, local_addr);
	classic_local(c, local_addr);		/* tried once */
	log_end(buf, sizeof(buf));
	ATF_CHECK_EQ(lis.n, 1);
	ATF_CHECK(strstr(buf, "not listening for HID devices") != NULL);
	give_key(c);
	give_record(c, 3, ds_addr, -1);
	page_answered(c);
	ATF_REQUIRE_EQ(classic_connect(c, 7, 3, ds_addr), 0);
	run2(c);
	secure_link(c, 0);
	run2(c);
	dev_ev(ENGINE_CONNECTED, 3, 0);
	done_ev(7, 0);
	classic_free(c);
	dev_ev(ENGINE_SDP, 3, ECANCELED);	/* its reading again */
	no_more_events();
	l2_close();
}

/*
 * Page scan: read once a record's device reconnects by itself; turned on
 * if off, inquiry scan kept; left as it is if on; not read for records
 * that do not reconnect, nor twice.
 */
ATF_TC_WITHOUT_HEAD(page_scan);
ATF_TC_BODY(page_scan, tc)
{
	struct classic *c;
	uint8_t p[8];
	char buf[4096];

	/* Off, inquiry scan on: both after */
	c = conn_start();
	log_begin();
	give_record(c, 3, ds_addr, 1);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, NULL), 0);
	complete2(c, OP_SCAN_READ, 0, 0x01);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x03);
	complete(c, OP_SCAN_WRITE, 0);
	run2(c);
	give_record(c, 4, other_addr, 1);	/* not read again */
	no_command();
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "page scan turned on") != NULL);
	classic_free(c);
	l2_close();

	/* Off, the write refused: told */
	c = conn_start();
	log_begin();
	give_record(c, 3, ds_addr, 1);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, NULL), 0);
	complete2(c, OP_SCAN_READ, 0, 0x00);
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x02);
	complete(c, OP_SCAN_WRITE, 0x0c);
	run2(c);
	log_end(buf, sizeof(buf));
	ATF_CHECK(strstr(buf, "page scan not turned on") != NULL);
	classic_free(c);
	l2_close();

	/* On: nothing written */
	c = conn_start();
	give_record(c, 3, ds_addr, 1);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, NULL), 0);
	complete2(c, OP_SCAN_READ, 0, 0x02);
	run2(c);
	no_command();
	classic_free(c);
	l2_close();

	/* A device that does not reconnect: not read */
	c = conn_start();
	give_record(c, 3, ds_addr, 0);
	run2(c);
	no_command();
	classic_free(c);
	l2_close();
}

/* --- A pairing started by the other device (task G14, D625) --- */

#define	OP_COD_READ	OP(0x03, 0x0023)	/* 7.3.25 */
#define	OP_COD_WRITE	OP(0x03, 0x0024)	/* 7.3.26 */
#define	OP_NIAC_READ	OP(0x03, 0x0038)	/* 7.3.43 */
#define	OP_IAC_READ	OP(0x03, 0x0039)	/* 7.3.44 */
#define	OP_IAC_WRITE	OP(0x03, 0x003a)	/* 7.3.45 */
#define	COD_LAPTOP	0x5a010c	/* as a laptop's, bit 13 clear */

/* Command Complete with Status and a Class of Device. */
static void
cod_answer(struct classic *c, uint32_t cod)
{
	uint8_t p[7] = { 1 };

	le16enc(p + 1, OP_COD_READ);
	p[3] = 0;
	p[4] = cod & 0xff;
	p[5] = (cod >> 8) & 0xff;
	p[6] = (cod >> 16) & 0xff;
	event(c, EV_COMPL, p, sizeof(p));
}

/*
 * classic_pair_incoming(), then discoverable: Scan_Enable 0x02 read; if
 * niac is 2, limited mode (GAP 4.1.2): the IACs read (the GIAC), the LIAC
 * and GIAC written, bit 13 set; Scan_Enable 0x03 written.
 */
static void
window_open(struct classic *c, uint32_t req, int seconds, uint8_t niac)
{
	uint8_t p[16], r[8] = { 1 };
	uint32_t cod;

	ATF_CHECK_EQ(classic_pair_incoming(c, req, seconds, true), 0);
	ATF_CHECK_EQ(cmd(OP_SCAN_READ, p), 0);
	complete2(c, OP_SCAN_READ, 0, 0x02);
	ATF_CHECK_EQ(cmd(OP_COD_READ, p), 0);
	cod_answer(c, COD_LAPTOP);
	ATF_CHECK_EQ(cmd(OP_NIAC_READ, p), 0);
	complete2(c, OP_NIAC_READ, 0, niac);
	if (niac >= 2) {
		ATF_CHECK_EQ(cmd(OP_IAC_READ, p), 0);
		le16enc(r + 1, OP_IAC_READ);
		r[3] = 0;
		r[4] = 1;
		r[5] = 0x33;		/* the GIAC, 0x9E8B33, LSB first */
		r[6] = 0x8b;
		r[7] = 0x9e;
		event(c, EV_COMPL, r, sizeof(r));
		/* Num_Current_IAC 2: the LIAC 0x9E8B00, the GIAC */
		ATF_REQUIRE_EQ(cmd(OP_IAC_WRITE, p), 7);
		ATF_CHECK_EQ(p[0], 2);
		ATF_CHECK(p[1] == 0x00 && p[2] == 0x8b && p[3] == 0x9e);
		ATF_CHECK(p[4] == 0x33 && p[5] == 0x8b && p[6] == 0x9e);
		complete(c, OP_IAC_WRITE, 0);
		ATF_REQUIRE_EQ(cmd(OP_COD_WRITE, p), 3);
		cod = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
		ATF_CHECK_EQ(cod, COD_LAPTOP | 0x2000);
		complete(c, OP_COD_WRITE, 0);
	}
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x03);		/* inquiry and page scan */
	complete(c, OP_SCAN_WRITE, 0);
	no_command();
}

/* Put back: Scan_Enable, then in limited mode the Class and the IACs. */
static void
window_closed(struct classic *c, bool limited)
{
	uint8_t p[16];
	uint32_t cod;

	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, p), 1);
	ATF_CHECK_EQ(p[0], 0x02);
	complete(c, OP_SCAN_WRITE, 0);
	if (limited) {
		ATF_REQUIRE_EQ(cmd(OP_COD_WRITE, p), 3);
		cod = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
		ATF_CHECK_EQ(cod, COD_LAPTOP);
		complete(c, OP_COD_WRITE, 0);
		ATF_REQUIRE_EQ(cmd(OP_IAC_WRITE, p), 4);
		ATF_CHECK_EQ(p[0], 1);
		ATF_CHECK(p[1] == 0x33 && p[2] == 0x8b && p[3] == 0x9e);
		complete(c, OP_IAC_WRITE, 0);
	}
	no_command();
}

/* The Class of Device its Connection Request (7.7.4) gives; 0: none. */
static uint32_t in_cod = 0x5a020c;		/* a smartphone */

/* The device's IO Capability Response (7.7.41). */
static void
io_resp_ev(struct classic *c, uint8_t io, uint8_t auth)
{
	uint8_t p[9];

	memcpy(p, spk, 6);
	p[6] = io;
	p[7] = 0x00;
	p[8] = auth;
	event(c, EV_IO_RESP, p, sizeof(p));
}

/*
 * The device connects and starts pairing in the window: its link, the
 * Link Key Request declined, its IO capabilities heard first, as a
 * responder does, then its name asked (7.1.19) and given if name.
 */
static void
incoming_to_io(struct classic *c, uint32_t req, uint8_t io, uint8_t auth,
    const char *name)
{
	const struct engine_event *e;
	uint8_t p[255];

	/* BD_ADDR, Class_Of_Device, Link_Type ACL; the kernel answers it */
	memcpy(p, spk, 6);
	p[6] = in_cod & 0xff;
	p[7] = (in_cod >> 8) & 0xff;
	p[8] = (in_cod >> 16) & 0xff;
	p[9] = 0x01;
	event(c, EV_CONN_REQ, p, 10);
	no_command();
	conn_ev(c, 0, spk);
	no_command();
	addr_ev(c, EV_KEY_REQ, spk);
	reply_cmd(c, OP_KEY_NEG, spk, 6);
	io_resp_ev(c, io, auth);
	if ((e = ev(ENGINE_PAIR_FROM)) != NULL) {
		ATF_CHECK_EQ(e->req, req);
		ATF_CHECK_EQ(e->dev, 0);
		ATF_CHECK(e->found.classic);
		ATF_CHECK(memcmp(e->found.addr, spk, 6) == 0);
		ATF_CHECK_EQ(e->found.has_class, in_cod != 0);
		if (in_cod != 0)
			ATF_CHECK_EQ(e->found.class_of_device, in_cod);
	}
	ATF_REQUIRE_EQ(cmd(OP_NAME, p), 10);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	status_ev(c, OP_NAME, 0);
	addr_ev(c, EV_IO_REQ, spk);
	no_command();			/* the name first */
	memset(p, 0, sizeof(p));
	p[0] = name != NULL ? 0 : 0x04;	/* Page Timeout if none */
	memcpy(p + 1, spk, 6);
	if (name != NULL)
		memcpy(p + 7, name, strlen(name));
	event(c, EV_NAME, p, 255);
	if (name != NULL && (e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK_EQ(e->found.name_len, strlen(name));
		ATF_CHECK(memcmp(e->found.name, name, strlen(name)) == 0);
	}
}

/* Our IO reply in the window: DisplayYesNo, general bonding, no MITM. */
static void
incoming_io_reply(struct classic *c)
{
	uint8_t p[16];

	ATF_REQUIRE_EQ(cmd(OP_IO_REPLY, p), 9);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(p[6], 0x01);		/* DisplayYesNo */
	ATF_CHECK_EQ(p[7], 0x00);
	ATF_CHECK_EQ(p[8], 0x04);		/* no MITM, general bonding */
	complete(c, OP_IO_REPLY, 0);
}

/*
 * A phone pairs from its side (K619's case): the number compared, a
 * P-256 key, the link left as it is; discoverable until TGAP(103),
 * 30.72 s, then everything put back.
 */
ATF_TC_WITHOUT_HEAD(incoming_compare);
ATF_TC_BODY(incoming_compare, tc)
{
	const struct engine_event *e;
	struct classic *c = start();

	window_open(c, 40, 60, 2);
	incoming_to_io(c, 40, 0x01, 0x05, "Phone");
	incoming_io_reply(c);
	value_ev(c, EV_CONFIRM, spk, 749999);
	if ((e = ev(ENGINE_QUESTION)) != NULL) {
		ATF_CHECK_EQ(e->req, 40);
		ATF_CHECK_EQ(e->dev, 0);
		ATF_CHECK_EQ(e->question, ENGINE_Q_COMPARE);
		ATF_CHECK_EQ(e->code, 749999);
	}
	ATF_CHECK_EQ(classic_answer(c, 40, true), 0);
	reply_cmd(c, OP_CONFIRM, spk, 6);
	ssp_done_ev(c, 0);
	key_ev(c, 0x5a, 0x08);
	if ((e = ev(ENGINE_KEYS)) != NULL)
		ATF_CHECK_EQ(e->keys.link_type, 0x08);
	done_ev(40, 0);
	no_command();			/* the device's link stays */
	no_more_events();
	now_ms += 30000;
	classic_run(c);
	no_command();			/* not before 30.72 s */
	now_ms += 1000;
	classic_run(c);
	window_closed(c, true);
	classic_free(c);
}

/* The key first, then Simple Pairing Complete: the same end. */
ATF_TC_WITHOUT_HEAD(incoming_key_first);
ATF_TC_BODY(incoming_key_first, tc)
{
	const struct engine_event *e;
	struct classic *c = start();

	window_open(c, 41, 60, 2);
	incoming_to_io(c, 41, 0x01, 0x05, "Phone");
	incoming_io_reply(c);
	value_ev(c, EV_CONFIRM, spk, 1);
	(void)ev(ENGINE_QUESTION);
	ATF_CHECK_EQ(classic_answer(c, 41, true), 0);
	reply_cmd(c, OP_CONFIRM, spk, 6);
	key_ev(c, 0x5a, 0x08);
	if ((e = ev(ENGINE_KEYS)) != NULL)
		ATF_CHECK_EQ(e->keys.link_type, 0x08);
	no_more_events();
	ssp_done_ev(c, 0);
	done_ev(41, 0);
	classic_free(c);
}

/*
 * A device with nothing to compare: asked as incoming, with no code,
 * and refused here.
 */
ATF_TC_WITHOUT_HEAD(incoming_just_works);
ATF_TC_BODY(incoming_just_works, tc)
{
	const struct engine_event *e;
	struct classic *c = start();

	window_open(c, 42, 60, 2);
	incoming_to_io(c, 42, 0x03, 0x04, "Headset");
	incoming_io_reply(c);
	value_ev(c, EV_CONFIRM, spk, 123456);
	if ((e = ev(ENGINE_QUESTION)) != NULL) {
		ATF_CHECK_EQ(e->question, ENGINE_Q_INCOMING);
		ATF_CHECK_EQ(e->dev, 0);
		ATF_CHECK(e->seconds > 0 && e->seconds < 30);
	}
	ATF_CHECK_EQ(classic_answer(c, 42, false), 0);
	reply_cmd(c, OP_CONFIRM_NEG, spk, 6);
	ssp_done_ev(c, 0x05);
	done_ev(42, EPERM);
	no_more_events();
	classic_free(c);
}

/* No name given: the IO reply goes at once, the question nameless. */
ATF_TC_WITHOUT_HEAD(incoming_no_name);
ATF_TC_BODY(incoming_no_name, tc)
{
	struct classic *c = start();

	window_open(c, 43, 60, 2);
	in_cod = 0;			/* Unknown Class of Device */
	incoming_to_io(c, 43, 0x01, 0x05, NULL);
	in_cod = 0x5a020c;
	incoming_io_reply(c);
	no_more_events();
	classic_free(c);
}

/* The name not answered: the IO reply goes after NAME_WAIT_MS. */
ATF_TC_WITHOUT_HEAD(incoming_name_late);
ATF_TC_BODY(incoming_name_late, tc)
{
	struct classic *c = start();
	uint8_t p[16];

	window_open(c, 44, 60, 2);
	conn_ev(c, 0, spk);
	addr_ev(c, EV_IO_REQ, spk);
	(void)ev(ENGINE_PAIR_FROM);
	ATF_REQUIRE_EQ(cmd(OP_NAME, p), 10);
	status_ev(c, OP_NAME, 0);
	no_command();
	now_ms += 3000;
	classic_run(c);
	incoming_io_reply(c);
	classic_free(c);
}

/*
 * A Connection Request from another device, or one before the window:
 * no class for the one that pairs.
 */
ATF_TC_WITHOUT_HEAD(incoming_class_other);
ATF_TC_BODY(incoming_class_other, tc)
{
	const struct engine_event *e;
	struct classic *c = start();
	uint8_t p[10];

	memcpy(p, spk, 6);
	p[6] = 0x0c;
	p[7] = 0x02;
	p[8] = 0x5a;
	p[9] = 0x01;
	event(c, EV_CONN_REQ, p, 10);	/* no window yet */
	window_open(c, 55, 60, 2);
	p[0] ^= 0xff;			/* another device */
	event(c, EV_CONN_REQ, p, 10);
	no_command();
	conn_ev(c, 0, spk);
	addr_ev(c, EV_IO_REQ, spk);
	if ((e = ev(ENGINE_PAIR_FROM)) != NULL)
		ATF_CHECK(!e->found.has_class);
	classic_free(c);
}

/*
 * No device in the window: ETIMEDOUT at its end; cancelled sooner, the
 * laptop stays discoverable until 30.72 s.
 */
ATF_TC_WITHOUT_HEAD(incoming_timeout);
ATF_TC_BODY(incoming_timeout, tc)
{
	struct classic *c = start();

	window_open(c, 45, 31, 2);
	now_ms += 30800;
	classic_run(c);
	no_command();
	no_more_events();
	now_ms += 200;
	classic_run(c);
	done_ev(45, ETIMEDOUT);
	window_closed(c, true);
	window_open(c, 46, 60, 2);
	now_ms += 5000;
	ATF_CHECK_EQ(classic_cancel(c, 46), 0);
	classic_run(c);
	done_ev(46, ECANCELED);
	now_ms += 25000;
	classic_run(c);
	no_command();
	now_ms += 1000;
	classic_run(c);
	window_closed(c, true);
	classic_free(c);
}

/* An adapter with one IAC: general discoverable mode, less to put back. */
ATF_TC_WITHOUT_HEAD(incoming_one_iac);
ATF_TC_BODY(incoming_one_iac, tc)
{
	struct classic *c = start();

	window_open(c, 47, 31, 1);
	now_ms += 31000;
	classic_run(c);
	done_ev(47, ETIMEDOUT);
	window_closed(c, false);
	classic_free(c);
}

/*
 * Declined in the window: a paired device, a PIN, a pairing without
 * bonding.  The first two leave the window open.
 */
ATF_TC_WITHOUT_HEAD(incoming_declined);
ATF_TC_BODY(incoming_declined, tc)
{
	struct classic_key k;
	struct classic *c = start();
	uint8_t p[16];

	memset(&k, 0, sizeof(k));
	memcpy(k.addr, spk, 6);
	classic_keys(c, &k, 1);
	window_open(c, 48, 60, 2);
	io_resp_ev(c, 0x01, 0x05);
	addr_ev(c, EV_IO_REQ, spk);
	ATF_REQUIRE_EQ(cmd(OP_IO_NEG, p), 7);
	ATF_CHECK(memcmp(p, spk, 6) == 0);
	ATF_CHECK_EQ(p[6], 0x18);		/* Pairing Not Allowed */
	complete(c, OP_IO_NEG, 0);
	no_more_events();
	classic_keys(c, NULL, 0);
	addr_ev(c, EV_PIN, spk);
	reply_cmd(c, OP_PIN_NEG, spk, 6);
	no_more_events();
	/* No bonding asked: declined, and the window ends. */
	incoming_to_io(c, 48, 0x01, 0x01, "Phone");
	ATF_REQUIRE_EQ(cmd(OP_IO_NEG, p), 7);
	ATF_CHECK_EQ(p[6], 0x18);
	complete(c, OP_IO_NEG, 0);
	done_ev(48, ENOTSUP);
	no_more_events();
	classic_free(c);
}

/* A PIN asked once pairing has started: declined, and it ends. */
ATF_TC_WITHOUT_HEAD(incoming_pin);
ATF_TC_BODY(incoming_pin, tc)
{
	struct classic *c = start();

	window_open(c, 49, 60, 2);
	incoming_to_io(c, 49, 0x01, 0x05, "Phone");
	incoming_io_reply(c);
	addr_ev(c, EV_PIN, spk);
	reply_cmd(c, OP_PIN_NEG, spk, 6);
	done_ev(49, ENOTSUP);
	classic_free(c);
}

/* Limits: seconds out of range; a second window or pairing busy. */
ATF_TC_WITHOUT_HEAD(incoming_limits);
ATF_TC_BODY(incoming_limits, tc)
{
	struct classic *c = start();

	ATF_CHECK_EQ(classic_pair_incoming(c, 50, 30, true), EINVAL);
	ATF_CHECK_EQ(classic_pair_incoming(c, 50, 61, true), EINVAL);
	no_command();
	window_open(c, 51, 60, 2);
	ATF_CHECK_EQ(classic_pair_incoming(c, 52, 60, true), 0);
	classic_run(c);
	done_ev(52, EBUSY);
	ATF_CHECK_EQ(classic_pair(c, 53, PDEV, spk, true), 0);
	classic_run(c);
	done_ev(53, EBUSY);
	classic_free(c);
	done_ev(51, ECANCELED);
	/* Stopping while discoverable: Scan_Enable put back. */
	ATF_REQUIRE_EQ(cmd(OP_SCAN_WRITE, NULL), 1);
}

/* The device drops its link during the pairing. */
ATF_TC_WITHOUT_HEAD(incoming_dropped);
ATF_TC_BODY(incoming_dropped, tc)
{
	struct classic *c = start();

	window_open(c, 54, 60, 2);
	incoming_to_io(c, 54, 0x01, 0x05, "Phone");
	incoming_io_reply(c);
	disconn_ev(c);
	done_ev(54, ENOTCONN);
	classic_free(c);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, connect_sdp);
	ATF_TP_ADD_TC(tp, connect_held);
	ATF_TP_ADD_TC(tp, reread);
	ATF_TP_ADD_TC(tp, connect_refused);
	ATF_TP_ADD_TC(tp, connect_open_timeout);
	ATF_TP_ADD_TC(tp, connect_open_fails);
	ATF_TP_ADD_TC(tp, connect_no_hid);
	ATF_TP_ADD_TC(tp, connect_no_pnp);
	ATF_TP_ADD_TC(tp, connect_sdp_timeout);
	ATF_TP_ADD_TC(tp, connect_dropped);
	ATF_TP_ADD_TC(tp, connect_damaged);
	ATF_TP_ADD_TC(tp, connect_key_refused);
	ATF_TP_ADD_TC(tp, connect_hid_fails);
	ATF_TP_ADD_TC(tp, incoming_ok);
	ATF_TP_ADD_TC(tp, incoming_refused);
	ATF_TP_ADD_TC(tp, incoming_collision);
	ATF_TP_ADD_TC(tp, incoming_key_short);
	ATF_TP_ADD_TC(tp, listen_fails);
	ATF_TP_ADD_TC(tp, page_scan);
	ATF_TP_ADD_TC(tp, hid_reports);
	ATF_TP_ADD_TC(tp, hid_get_set);
	ATF_TP_ADD_TC(tp, hid_down);
	ATF_TP_ADD_TC(tp, connect_scan_paused);
	ATF_TP_ADD_TC(tp, connect_scan_fail);
	ATF_TP_ADD_TC(tp, connect_names_wait);
	ATF_TP_ADD_TC(tp, pair_then_connect_scan);
	ATF_TP_ADD_TC(tp, connect_inquiry_pending);
	ATF_TP_ADD_TC(tp, unplug);
	ATF_TP_ADD_TC(tp, sdp_records);
	ATF_TP_ADD_TC(tp, pin_ok);
	ATF_TP_ADD_TC(tp, pin_failed);
	ATF_TP_ADD_TC(tp, setup_ssp_unwanted);
	ATF_TP_ADD_TC(tp, secure_ok);
	ATF_TP_ADD_TC(tp, secure_none);
	ATF_TP_ADD_TC(tp, secure_failed);
	ATF_TP_ADD_TC(tp, secure_not_pairing);
	ATF_TP_ADD_TC(tp, key_size_refused);
	ATF_TP_ADD_TC(tp, pair_logged);
	ATF_TP_ADD_TC(tp, pair_ok);
	ATF_TP_ADD_TC(tp, pair_scan_paused);
	ATF_TP_ADD_TC(tp, pair_user_no);
	ATF_TP_ADD_TC(tp, pair_compare);
	ATF_TP_ADD_TC(tp, pair_compare_not);
	ATF_TP_ADD_TC(tp, pair_compare_range);
	ATF_TP_ADD_TC(tp, pair_passkey_note);
	ATF_TP_ADD_TC(tp, pair_unsupported);
	ATF_TP_ADD_TC(tp, pair_debug_key);
	ATF_TP_ADD_TC(tp, pair_timeouts);
	ATF_TP_ADD_TC(tp, pair_errors);
	ATF_TP_ADD_TC(tp, pair_cancel);
	ATF_TP_ADD_TC(tp, pair_damaged);
	ATF_TP_ADD_TC(tp, setup);
	ATF_TP_ADD_TC(tp, setup_refused);
	ATF_TP_ADD_TC(tp, setup_ssp_refused);
	ATF_TP_ADD_TC(tp, setup_ssp_on);
	ATF_TP_ADD_TC(tp, setup_scan_off);
	ATF_TP_ADD_TC(tp, setup_scan_unread);
	ATF_TP_ADD_TC(tp, setup_scan_stays);
	ATF_TP_ADD_TC(tp, setup_scan_not_back);
	ATF_TP_ADD_TC(tp, setup_ssp_odd);
	ATF_TP_ADD_TC(tp, setup_sc);
	ATF_TP_ADD_TC(tp, setup_sc_on);
	ATF_TP_ADD_TC(tp, setup_sc_only);
	ATF_TP_ADD_TC(tp, setup_sc_refused);
	ATF_TP_ADD_TC(tp, setup_sc_ssp_refused);
	ATF_TP_ADD_TC(tp, setup_sc_not);
	ATF_TP_ADD_TC(tp, cipher_logged);
	ATF_TP_ADD_TC(tp, sc_downgrade);
	ATF_TP_ADD_TC(tp, attach_fails);
	ATF_TP_ADD_TC(tp, free_cancels);
	ATF_TP_ADD_TC(tp, scan_eir_name);
	ATF_TP_ADD_TC(tp, scan_names);
	ATF_TP_ADD_TC(tp, name_refused);
	ATF_TP_ADD_TC(tp, scan_off);
	ATF_TP_ADD_TC(tp, inquiry_refused);
	ATF_TP_ADD_TC(tp, damaged);
	ATF_TP_ADD_TC(tp, eir_parse);
	ATF_TP_ADD_TC(tp, incoming_compare);
	ATF_TP_ADD_TC(tp, incoming_key_first);
	ATF_TP_ADD_TC(tp, incoming_just_works);
	ATF_TP_ADD_TC(tp, incoming_no_name);
	ATF_TP_ADD_TC(tp, incoming_name_late);
	ATF_TP_ADD_TC(tp, incoming_timeout);
	ATF_TP_ADD_TC(tp, incoming_one_iac);
	ATF_TP_ADD_TC(tp, incoming_declined);
	ATF_TP_ADD_TC(tp, incoming_pin);
	ATF_TP_ADD_TC(tp, incoming_limits);
	ATF_TP_ADD_TC(tp, incoming_dropped);
	ATF_TP_ADD_TC(tp, incoming_class_other);
	return (atf_no_error());
}
