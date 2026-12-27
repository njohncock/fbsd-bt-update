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
 * Tests of classic.c, with hci.c underneath (task G2a): the test plays the
 * adapter over a socket pair.  Packets are laid out as Bluetooth Core
 * v7.0, Vol 4, Part E, sections 7.1, 7.3 and 7.7 say, and extended
 * inquiry response data as Vol 3 Part C, section 8.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "ad.h"
#include "classic.h"
#include "hci.h"

#define	OP(g, c)	((uint16_t)(((g) << 10) | (c)))
#define	OP_INQUIRY	OP(0x01, 0x0001)	/* 7.1.1 */
#define	OP_CANCEL	OP(0x01, 0x0002)	/* 7.1.2 */
#define	OP_NAME		OP(0x01, 0x0019)	/* 7.1.19 */
#define	OP_INQ_MODE	OP(0x03, 0x0045)	/* 7.3.50 */
#define	OP_SSP_READ	OP(0x03, 0x0055)	/* 7.3.58 */
#define	OP_SSP_WRITE	OP(0x03, 0x0056)	/* 7.3.59 */
#define	OP_SCAN_READ	OP(0x03, 0x0019)	/* 7.3.17 */
#define	OP_SCAN_WRITE	OP(0x03, 0x001a)	/* 7.3.18 */
#define	EV_COMPL	0x0e			/* 7.7.14 */
#define	EV_STATUS	0x0f			/* 7.7.15 */
#define	EV_INQ_DONE	0x01			/* 7.7.1 */
#define	EV_NAME		0x07			/* 7.7.7 */
#define	EV_RSSI		0x22			/* 7.7.33 */
#define	EV_EIR		0x2f			/* 7.7.38 */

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
	hci_clock = fake_clock;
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
	inquiry_mode(c);
	complete(c, OP_INQ_MODE, 0);
	done_ev(1, 0);
	classic_free(c);
	c = start_only();
	complete2(c, OP_SSP_READ, 0, 0x07);	/* reserved */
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
	hci_clock = fake_clock;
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

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, setup);
	ATF_TP_ADD_TC(tp, setup_refused);
	ATF_TP_ADD_TC(tp, setup_ssp_refused);
	ATF_TP_ADD_TC(tp, setup_ssp_on);
	ATF_TP_ADD_TC(tp, setup_scan_off);
	ATF_TP_ADD_TC(tp, setup_scan_unread);
	ATF_TP_ADD_TC(tp, setup_scan_stays);
	ATF_TP_ADD_TC(tp, setup_scan_not_back);
	ATF_TP_ADD_TC(tp, setup_ssp_odd);
	ATF_TP_ADD_TC(tp, attach_fails);
	ATF_TP_ADD_TC(tp, free_cancels);
	ATF_TP_ADD_TC(tp, scan_eir_name);
	ATF_TP_ADD_TC(tp, scan_names);
	ATF_TP_ADD_TC(tp, name_refused);
	ATF_TP_ADD_TC(tp, scan_off);
	ATF_TP_ADD_TC(tp, inquiry_refused);
	ATF_TP_ADD_TC(tp, damaged);
	ATF_TP_ADD_TC(tp, eir_parse);
	return (atf_no_error());
}
