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
 * Tests of le.c, with hci.c underneath: the test plays the adapter and the
 * kernel over a socket pair, priv.h's calls are stubs that hand out socket
 * pairs for the SMP and ATT channels, and the kernel's ioctls are stubs.
 * Packets are laid out as Bluetooth Core v7.0, Vol 4, Part E, sections
 * 5.4, 7.7 and 7.8 say.  For pairing, smp_peer.c answers on the far end
 * of the SMP channel, and the test plays the user.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "clock.h"
#include "hci.h"
#include "le.h"
#include "gatt.h"
#include "le_pairing.h"
#include "priv.h"
#include "simdev.h"
#include "simmouse.h"
#include "smp_peer.h"

#define	OP(g, c)	NG_HCI_OPCODE((g), (c))
#define	LEOP(c)		OP(NG_HCI_OGF_LE, (c))
#define	OP_MASK		OP(NG_HCI_OGF_HC_BASEBAND, NG_HCI_OCF_SET_EVENT_MASK)
#define	OP_LE_MASK	LEOP(NG_HCI_OCF_LE_SET_EVENT_MASK)
#define	OP_LE_BUFFER	LEOP(NG_HCI_OCF_LE_READ_BUFFER_SIZE)
#define	OP_ENC		LEOP(NG_HCI_OCF_LE_START_ENCRYPTION)
#define	OP_SCAN_PARAMS	LEOP(NG_HCI_OCF_LE_SET_SCAN_PARAMETERS)
#define	OP_SCAN		LEOP(NG_HCI_OCF_LE_SET_SCAN_ENABLE)
#define	OP_LE_FEATURES	LEOP(0x0003)	/* 7.8.3 */
#define	OP_EXT_PARAMS	LEOP(0x0041)	/* 7.8.64 */
#define	OP_EXT_SCAN	LEOP(0x0042)	/* 7.8.65 */
#define	OP_CLEAR	LEOP(NG_HCI_OCF_LE_CLEAR_WHITE_LIST)
#define	OP_ADD		LEOP(NG_HCI_OCF_LE_ADD_DEVICE_TO_WHITE_LIST)
#define	OP_DISCON	OP(NG_HCI_OGF_LINK_CONTROL, NG_HCI_OCF_DISCON)
/* The resolving list, Core Vol 4 Part E (K272) */
#define	OP_RES_ADD	LEOP(0x0027)	/* 7.8.38 */
#define	OP_RES_CLEAR	LEOP(0x0029)	/* 7.8.40 */
#define	OP_RES_ENABLE	LEOP(0x002d)	/* 7.8.44 */
#define	OP_RES_MODE	LEOP(0x004e)	/* 7.8.77 */

static const uint8_t local[6] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 };

/* --- Stubs: the kernel --- */

static uint64_t now_ms = 5000;
static uint64_t fake_clock(void) { return (now_ms); }
static time_t now_s = 1000;		/* le_pairing.c's clock */
static time_t fake_time(void) { return (now_s); }

static int
fake_setsockopt(int fd __unused, int level __unused, int name __unused,
    const void *val __unused, socklen_t len __unused)
{
	return (0);
}

static bool k_on, k_bdaddr_fails;
static int k_ext_error = EINVAL;	/* 0: the kernel has F6c1's setting */
static int k_ext = -1;
static bool k_ext_refuse;		/* a set ignored, as EBUSY (F6c1) */
static ng_hci_node_con_ep k_cons[4];
static uint32_t k_ncons;

static int
fake_ioctl(int fd __unused, unsigned long req, void *data)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect *a = data;
	struct ng_btsocket_hci_raw_node_le_extended *x = data;
	struct ng_btsocket_hci_raw_con_list *cl = data;
	struct ng_btsocket_hci_raw_node_bdaddr *b = data;
	uint32_t i;

	switch (req) {
	case SIOC_HCI_RAW_NODE_GET_BDADDR:
		if (k_bdaddr_fails) {
			errno = ENXIO;
			return (-1);
		}
		memcpy(&b->bdaddr, local, 6);
		return (0);
	case SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT:
		a->le_autoconnect = k_on;
		return (0);
	case SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT:
		k_on = a->le_autoconnect != 0;
		return (0);
	case SIOC_HCI_RAW_NODE_GET_LE_EXTENDED:
	case SIOC_HCI_RAW_NODE_SET_LE_EXTENDED:
		if (k_ext_error != 0) {
			errno = k_ext_error;
			return (-1);
		}
		if (req == SIOC_HCI_RAW_NODE_SET_LE_EXTENDED) {
			if (!k_ext_refuse)
				k_ext = x->le_extended;
		}
		else
			x->le_extended = k_ext < 0 ? 0 : k_ext;
		return (0);
	case SIOC_HCI_RAW_NODE_GET_CON_LIST:
		for (i = 0; i < k_ncons && i < cl->num_connections; i++)
			cl->connections[i] = k_cons[i];
		cl->num_connections = i;
		return (0);
	}
	errno = EINVAL;
	return (-1);
}

/* --- Stubs: priv.h --- */

static int adapter = -1;		/* the test's end */
static int hci_end = -1;		/* le.c's end */
static int attach_error;

static int
fake_attach(const char *name, int *hci, bool *created, uint32_t *id)
{
	int sv[2];

	ATF_CHECK_STREQ(name, "ubt0");
	if (attach_error != 0)
		return (attach_error);
	/* Datagrams: one send, one packet (see fake_l2cap()). */
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) == 0);
	ATF_REQUIRE(fcntl(sv[1], F_SETFL, O_NONBLOCK) == 0);
	adapter = sv[1];
	hci_end = sv[0];
	*hci = sv[0];
	*created = false;
	*id = 7;
	return (0);
}

struct chan {
	uint8_t	peer[6];
	int	peer_type, channel;
	bool	encrypted;
	bool	connecting;	/* sends refused until le.c checks it */
	int	fd, other;
};

static struct chan chans[64];
static int nchans, l2cap_error, sock_error_fd = -1, sock_error;
/* ATT channels made now start still connecting (K180). */
static bool att_connecting;
static int nsend_refused;

static int
fake_l2cap(const uint8_t source[6], const uint8_t peer[6], int peer_type,
    int channel, bool encrypted, int *sock)
{
	struct chan *c;
	int sv[2];

	ATF_CHECK(memcmp(source, local, 6) == 0);
	if (l2cap_error != 0)
		return (l2cap_error);
	ATF_REQUIRE(nchans < (int)nitems(chans));
	/*
	 * Datagrams, so that each send is read as one PDU, as on an L2CAP
	 * channel: a Unix-domain SOCK_SEQPACKET record ends only at MSG_EOR
	 * (sys/kern/uipc_usrreq.c), so two sends may be read as one.
	 */
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) == 0);
	c = &chans[nchans++];
	memcpy(c->peer, peer, 6);
	c->peer_type = peer_type;
	c->channel = channel;
	c->encrypted = encrypted;
	c->connecting = att_connecting && channel == PRIV_CHANNEL_ATT;
	c->fd = sv[0];
	c->other = sv[1];
	*sock = sv[0];
	return (0);
}

static int
fake_sockerror(int fd)
{
	int i;

	/* Asked once it is writable: a connecting channel has connected. */
	for (i = 0; i < nchans; i++)
		if (chans[i].fd == fd)
			chans[i].connecting = false;
	return (fd == sock_error_fd ? sock_error : 0);
}

/* A send on a channel still connecting fails, as on a real socket. */
static ssize_t
fake_send(int fd, const void *buf, size_t len, int flags)
{
	int i;

	for (i = 0; i < nchans; i++)
		if (chans[i].fd == fd && chans[i].connecting) {
			nsend_refused++;
			errno = ENOTCONN;
			return (-1);
		}
	return (send(fd, buf, len, flags));
}

/* Is the channel's descriptor still open in le.c? */
static bool
chan_open(const struct chan *c)
{
	return (fcntl(c->fd, F_GETFD) != -1);
}

/* --- Events --- */

static struct engine_event evs[256];
static int nevs, in_call;

static void
on_event(void *arg __unused, const struct engine_event *e)
{
	ATF_CHECK_MSG(in_call == 0, "event %d inside a call", e->kind);
	ATF_REQUIRE(nevs < (int)nitems(evs));
	evs[nevs++] = *e;
	/* The user types the code that is shown. */
	if (e->kind == ENGINE_QUESTION)
		smp_peer.shown_passkey = e->code;
}

/* The next event, which must be of kind; NULL if there is none. */
static int ev_next;

static const struct engine_event *
ev(enum engine_event_kind kind)
{
	const struct engine_event *e;

	/* ENGINE_CACHE (F4b) is looked at only by tests that ask for it. */
	while (kind != ENGINE_CACHE && ev_next < nevs &&
	    evs[ev_next].kind == ENGINE_CACHE)
		ev_next++;
	if (ev_next >= nevs) {
		ATF_CHECK_MSG(0, "no event %d", kind);
		return (NULL);
	}
	e = &evs[ev_next++];
	ATF_CHECK_EQ_MSG(e->kind, kind, "event %d, want %d", e->kind, kind);
	return (e);
}

static void
ev_done(uint32_t req, int error)
{
	const struct engine_event *e = ev(ENGINE_DONE);

	if (e != NULL) {
		ATF_CHECK_EQ(e->req, req);
		ATF_CHECK_EQ_MSG(e->error, error, "req %u: error %d, want %d",
		    req, e->error, error);
	}
}

static void
no_more_events(void)
{
	while (ev_next < nevs && evs[ev_next].kind == ENGINE_CACHE)
		ev_next++;
	ATF_CHECK_EQ_MSG(ev_next, nevs, "%d events left", nevs - ev_next);
}

/* --- The adapter's side --- */

static void
run(struct le *l)
{
	le_run(l);
	le_run(l);
}

static void
event(struct le *l, uint8_t code, const uint8_t *p, size_t len)
{
	uint8_t b[300];

	b[0] = NG_HCI_EVENT_PKT;
	b[1] = code;
	b[2] = (uint8_t)len;
	memcpy(b + 3, p, len);
	ATF_REQUIRE_EQ(send(adapter, b, 3 + len, 0), (ssize_t)(3 + len));
	run(l);
}

static void
complete(struct le *l, uint16_t op, uint8_t status)
{
	uint8_t p[4] = { 1 };

	le16enc(p + 1, op);
	p[3] = status;
	event(l, NG_HCI_EVENT_COMMAND_COMPL, p, 4);
}

/* Command Complete with return parameters after the status. */
static void
complete_ret(struct le *l, uint16_t op, uint8_t status, const uint8_t *ret,
    size_t len)
{
	uint8_t p[64] = { 1 };

	le16enc(p + 1, op);
	p[3] = status;
	memcpy(p + 4, ret, len);
	event(l, NG_HCI_EVENT_COMMAND_COMPL, p, 4 + len);
}

static void
status_ev(struct le *l, uint16_t op, uint8_t status)
{
	uint8_t p[4] = { status, 1 };

	le16enc(p + 2, op);
	event(l, NG_HCI_EVENT_COMMAND_STATUS, p, 4);
}

/* The next command le.c sent: its opcode, and its parameters. */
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
le_conn(struct le *l, uint16_t handle, uint8_t role, uint8_t type,
    const uint8_t *addr, uint8_t status)
{
	uint8_t p[19] = { NG_HCI_LEEV_CON_COMPL };

	p[1] = status;
	le16enc(p + 2, handle);
	p[4] = role;
	p[5] = type;
	memcpy(p + 6, addr, 6);
	le16enc(p + 12, 0x18);
	le16enc(p + 16, 0x190);
	event(l, NG_HCI_EVENT_LE, p, 19);
}

static void
enc_change(struct le *l, uint16_t handle, uint8_t status, uint8_t on)
{
	uint8_t p[4] = { status };

	le16enc(p + 1, handle);
	p[3] = on;
	event(l, NG_HCI_EVENT_ENCRYPTION_CHANGE, p, 4);
}

static void
discon(struct le *l, uint16_t handle, uint8_t reason)
{
	uint8_t p[4] = { 0 };

	le16enc(p + 1, handle);
	p[3] = reason;
	event(l, NG_HCI_EVENT_DISCON_COMPL, p, 4);
}

/* --- Set-up --- */

static const struct engine_device mouse = {
	7, ENGINE_ADDR_RANDOM, { 1, 2, 3, 4, 5, 0xc6 },
	{ true, { 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9,
	    0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf }, 0x1234,
	    { 1, 2, 3, 4, 5, 6, 7, 8 }, 16, true, false },
	false, { 0 }
};

static struct engine_device
nokey(void)
{
	struct engine_device d = mouse;

	memset(&d.key, 0, sizeof(d.key));
	return (d);
}

/* Starts an engine and answers its two masks. */
static struct le *
start(void)
{
	struct le *l;

	hci_setsockopt = fake_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	le_attach = fake_attach;
	le_l2cap = fake_l2cap;
	le_sockerror = fake_sockerror;
	le_send = fake_send;
	clock_s_fn = fake_time;
	now_s = 1000;
	nevs = ev_next = nchans = 0;
	l2cap_error = sock_error = 0;
	att_connecting = false;
	nsend_refused = 0;
	sock_error_fd = -1;
	k_on = k_bdaddr_fails = false;
	k_ncons = 0;
	attach_error = 0;
	in_call++;
	l = le_new("ubt0", 1, on_event, NULL);
	in_call--;
	ATF_REQUIRE(l != NULL);
	ATF_REQUIRE(le_fd(l) >= 0);
	cmd(OP_MASK, NULL);
	complete(l, OP_MASK, 0);
	cmd(OP_LE_MASK, NULL);
	complete(l, OP_LE_MASK, 0);
	cmd(OP_LE_BUFFER, NULL);
	complete(l, OP_LE_BUFFER, 0);
	ev_done(1, 0);
	no_more_events();
	return (l);
}

#define	CALL(x)	do { in_call++; x; in_call--; } while (0)

/* --- Tests --- */

ATF_TC_WITHOUT_HEAD(start_masks_enhanced);
ATF_TC_BODY(start_masks_enhanced, tc)
{
	uint8_t p[16];
	struct le *l;

	hci_setsockopt = fake_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	le_attach = fake_attach;
	le_l2cap = fake_l2cap;
	le_sockerror = fake_sockerror;
	le_send = fake_send;
	nevs = ev_next = 0;
	k_bdaddr_fails = false;
	attach_error = 0;
	/* A kernel with F6c1: extended off, bit 9 on (7.8.1). */
	k_ext_error = 0, k_ext = 1;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	ATF_REQUIRE(l != NULL);
	ATF_CHECK_EQ(k_ext, 0);
	cmd(OP_MASK, NULL);
	complete(l, OP_MASK, 0);
	ATF_REQUIRE_EQ(cmd(OP_LE_MASK, p), 8);
	ATF_CHECK_EQ(le64dec(p), 0x121fULL);	/* and 12 (F6c2) */
	complete(l, OP_LE_MASK, 0);
	cmd(OP_LE_BUFFER, NULL);
	complete(l, OP_LE_BUFFER, 0);
	/* No LE Extended Advertising: legacy, the kernel's setting off */
	cmd(OP_LE_FEATURES, NULL);
	complete_ret(l, OP_LE_FEATURES, 0, "\xff\x0f\0\0\0\0\0\0", 8);
	ev_done(9, 0);
	ATF_CHECK_EQ(k_ext, 0);
	no_more_events();
	le_free(l);

	/* Another error from the kernel ends the start. */
	nevs = ev_next = 0;
	k_ext_error = ENXIO;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	ATF_CHECK(l == NULL);
	k_ext_error = EINVAL, k_ext = -1;
}

/*
 * A start on a kernel with F6c1's setting, to the end of the test of
 * 3.1.1: the features (bit 12 or not, or the command's status), then, if
 * sent, LE Set Extended Scan Parameters answered with probe.
 */
static struct le *
start_ext(bool bit12, uint8_t feat_status, int probe)
{
	uint8_t f[8] = { 0xff, 0x00 }, p[16];
	struct le *l;

	hci_setsockopt = fake_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	le_attach = fake_attach;
	le_l2cap = fake_l2cap;
	le_sockerror = fake_sockerror;
	le_send = fake_send;
	nevs = ev_next = 0;
	k_bdaddr_fails = false;
	attach_error = 0;
	k_ext_error = 0, k_ext = 0;
	if (bit12)
		f[1] = 0x10;			/* bit 12: octet 1, bit 4 */
	CALL(l = le_new("ubt0", 1, on_event, NULL));
	ATF_REQUIRE(l != NULL);
	cmd(OP_MASK, NULL);
	complete(l, OP_MASK, 0);
	cmd(OP_LE_MASK, NULL);
	complete(l, OP_LE_MASK, 0);
	cmd(OP_LE_BUFFER, NULL);
	complete(l, OP_LE_BUFFER, 0);
	cmd(OP_LE_FEATURES, NULL);
	complete_ret(l, OP_LE_FEATURES, feat_status, f, sizeof(f));
	if (probe >= 0) {
		/* Public, no filter, LE 1M; active, 60 ms, 30 ms (7.8.64) */
		ATF_REQUIRE_EQ(cmd(OP_EXT_PARAMS, p), 8);
		ATF_CHECK(memcmp(p, "\x00\x00\x01\x01\x60\x00\x30\x00",
		    8) == 0);
		complete(l, OP_EXT_PARAMS, (uint8_t)probe);
	}
	ev_done(1, 0);
	no_more_events();
	cmd(0, NULL);
	return (l);
}

/* A scan, on and off, with the commands of the mode chosen. */
static void
scan_both_ways(struct le *l, bool ext)
{
	uint8_t p[16];

	CALL(le_scan(l, 2, true));
	if (ext) {
		ATF_REQUIRE_EQ(cmd(OP_EXT_PARAMS, p), 8);
		complete(l, OP_EXT_PARAMS, 0);
		/* Enable, Filter_Duplicates, Duration 0, Period 0 (7.8.65) */
		ATF_REQUIRE_EQ(cmd(OP_EXT_SCAN, p), 6);
		ATF_CHECK(memcmp(p, "\x01\x01\0\0\0\0", 6) == 0);
		complete(l, OP_EXT_SCAN, 0);
	} else {
		ATF_REQUIRE_EQ(cmd(OP_SCAN_PARAMS, p), 7);
		complete(l, OP_SCAN_PARAMS, 0);
		ATF_REQUIRE_EQ(cmd(OP_SCAN, p), 2);
		complete(l, OP_SCAN, 0);
	}
	ev_done(2, 0);
	CALL(le_scan(l, 3, false));
	if (ext) {
		ATF_REQUIRE_EQ(cmd(OP_EXT_SCAN, p), 6);
		ATF_CHECK(memcmp(p, "\0\0\0\0\0\0", 6) == 0);
		complete(l, OP_EXT_SCAN, 0);
	} else {
		ATF_REQUIRE_EQ(cmd(OP_SCAN, p), 2);
		ATF_CHECK(p[0] == 0);
		complete(l, OP_SCAN, 0);
	}
	ev_done(3, 0);
	no_more_events();
}

ATF_TC_WITHOUT_HEAD(ext_mode_chosen);
ATF_TC_BODY(ext_mode_chosen, tc)
{
	struct le *l;

	/* Bit 12 and the test accepted: extended, the kernel's setting on */
	l = start_ext(true, 0, 0);
	ATF_CHECK_EQ(k_ext, 1);
	scan_both_ways(l, true);
	le_free(l);

	/* The kernel keeps its setting (EBUSY): extended all the same, as
	 * the adapter now takes nothing legacy (3.1.1) */
	k_ext_refuse = true;
	l = start_ext(true, 0, 0);
	ATF_CHECK_EQ(k_ext, 0);
	scan_both_ways(l, true);
	le_free(l);
	k_ext_refuse = false;
	k_ext_error = EINVAL, k_ext = -1;
}

ATF_TC_WITHOUT_HEAD(ext_mode_legacy);
ATF_TC_BODY(ext_mode_legacy, tc)
{
	struct le *l;

	/* The test refused: legacy commands came first (3.1.1) */
	l = start_ext(true, 0, 0x0c);
	ATF_CHECK_EQ(k_ext, 0);
	scan_both_ways(l, false);
	le_free(l);
	/* Another refusal of the test */
	l = start_ext(true, 0, 0x12);
	ATF_CHECK_EQ(k_ext, 0);
	scan_both_ways(l, false);
	le_free(l);
	/* No bit 12; the features not read: no test */
	l = start_ext(false, 0, -1);
	scan_both_ways(l, false);
	le_free(l);
	l = start_ext(true, 0x01, -1);
	ATF_CHECK_EQ(k_ext, 0);
	scan_both_ways(l, false);
	le_free(l);
	k_ext_error = EINVAL, k_ext = -1;
}

/* Reports in the extended mode reach the daemon as found devices. */
ATF_TC_WITHOUT_HEAD(ext_scan_reports);
ATF_TC_BODY(ext_scan_reports, tc)
{
	/* One report: legacy ADV_IND, random, a name and an appearance */
	static const uint8_t rep1[] = { 0x0d, 1, 0x13, 0x00, 0x01,
	    1, 2, 3, 4, 5, 6, 0x01, 0x00, 0xff, 0x7f, 0xc4, 0, 0, 0,
	    0, 0, 0, 0, 0, 0, 11, 6, 0x09, 'P', 'h', 'o', 'n', 'e', 3,
	    0x19, 0xc2, 0x03 };
	/* An extended, not connectable; then an incomplete one, dropped */
	static const uint8_t rep2[] = { 0x0d, 1, 0x00, 0x00, 0x02,
	    7, 7, 7, 7, 7, 7, 0x01, 0x02, 0x03, 0x7f, 0x7f, 0, 0, 0,
	    0, 0, 0, 0, 0, 0, 0 };
	static const uint8_t rep3[] = { 0x0d, 1, 0x21, 0x00, 0x00,
	    8, 8, 8, 8, 8, 8, 0x01, 0x00, 0xff, 0x7f, 0xc0, 0, 0, 0,
	    0, 0, 0, 0, 0, 0, 0 };
	uint8_t p[16];
	const struct engine_event *e;
	struct le *l;

	l = start_ext(true, 0, 0);
	event(l, NG_HCI_EVENT_LE, rep1, sizeof(rep1));	/* not scanning */
	no_more_events();
	CALL(le_scan(l, 2, true));
	cmd(OP_EXT_PARAMS, p);
	complete(l, OP_EXT_PARAMS, 0);
	cmd(OP_EXT_SCAN, p);
	complete(l, OP_EXT_SCAN, 0);
	ev_done(2, 0);
	event(l, NG_HCI_EVENT_LE, rep1, sizeof(rep1));
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(e->found.addr_type == 1 && e->found.connectable);
		ATF_CHECK(memcmp(e->found.addr, rep1 + 5, 6) == 0);
		ATF_CHECK(e->found.name_len == 5 &&
		    memcmp(e->found.name, "Phone", 5) == 0);
		ATF_CHECK(e->found.has_appearance &&
		    e->found.appearance == 0x03c2);
		ATF_CHECK_EQ(e->found.rssi, (int8_t)0xc4);
	}
	event(l, NG_HCI_EVENT_LE, rep2, sizeof(rep2));
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK(e->found.addr_type == 0 && !e->found.connectable &&
		    e->found.rssi == 127 && e->found.name_len == 0);
	event(l, NG_HCI_EVENT_LE, rep3, sizeof(rep3));
	no_more_events();
	le_free(l);
	k_ext_error = EINVAL, k_ext = -1;
}

ATF_TC_WITHOUT_HEAD(start_masks);
ATF_TC_BODY(start_masks, tc)
{
	uint8_t p[16];
	struct le *l;

	hci_setsockopt = fake_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	le_attach = fake_attach;
	le_l2cap = fake_l2cap;
	le_sockerror = fake_sockerror;
	le_send = fake_send;
	nevs = ev_next = 0;
	k_bdaddr_fails = false;
	attach_error = 0;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	ATF_REQUIRE(l != NULL);
	/*
	 * 7.3.1: bits 0 to 44, 46, 48 to 53 (G2a), 58 (G2b2c) and 61; 7.8.1:
	 * 0 to 4, not 9.
	 */
	ATF_REQUIRE_EQ(cmd(OP_MASK, p), 8);
	ATF_CHECK_EQ(le64dec(p), 0x243f5fffffffffffULL);
	ATF_CHECK_EQ(nevs, 0);
	complete(l, OP_MASK, 0);
	ATF_REQUIRE_EQ(cmd(OP_LE_MASK, p), 8);
	ATF_CHECK_EQ(le64dec(p), 0x1fULL);
	ATF_CHECK_EQ(nevs, 0);
	complete(l, OP_LE_MASK, 0);
	/* 7.8.2: then LE Read Buffer Size, no parameters. */
	ATF_REQUIRE_EQ(cmd(OP_LE_BUFFER, p), 0);
	ATF_CHECK_EQ(nevs, 0);
	complete(l, OP_LE_BUFFER, 0);
	ev_done(9, 0);
	no_more_events();
	le_free(l);

	/* A refused LE Read Buffer Size still starts: the kernel shares. */
	nevs = ev_next = 0;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	cmd(OP_MASK, NULL);
	complete(l, OP_MASK, 0);
	cmd(OP_LE_MASK, NULL);
	complete(l, OP_LE_MASK, 0);
	cmd(OP_LE_BUFFER, NULL);
	complete(l, OP_LE_BUFFER, 0x01);
	ev_done(9, 0);
	cmd(0, NULL);
	le_free(l);
	no_more_events();

	/* A refused mask ends the start with EIO. */
	nevs = ev_next = 0;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	cmd(OP_MASK, NULL);
	complete(l, OP_MASK, 0x12);
	ev_done(9, EIO);
	cmd(0, NULL);
	le_free(l);
	no_more_events();

	/* No adapter, or no address: nothing begins. */
	nevs = ev_next = 0;
	attach_error = ENXIO;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	ATF_CHECK(l == NULL && errno == ENXIO);
	attach_error = 0;
	k_bdaddr_fails = true;
	CALL(l = le_new("ubt0", 9, on_event, NULL));
	ATF_CHECK(l == NULL && errno == ENXIO);
	ATF_CHECK_EQ(nevs, 0);
}

ATF_TC_WITHOUT_HEAD(connect_without_key);
ATF_TC_BODY(connect_without_key, tc)
{
	struct engine_device d = nokey();
	struct le *l;
	const struct engine_event *e;

	l = start();
	CALL(ATF_REQUIRE_EQ(le_connect(l, 2, &d), 0));
	ATF_REQUIRE_EQ(nchans, 2);
	ATF_CHECK(chans[0].channel == PRIV_CHANNEL_SMP && !chans[0].encrypted);
	ATF_CHECK(chans[1].channel == PRIV_CHANNEL_ATT && !chans[1].encrypted);
	ATF_CHECK_EQ(chans[0].peer_type, PRIV_PEER_LE_RANDOM);
	ATF_CHECK(memcmp(chans[0].peer, d.addr, 6) == 0);
	run(l);
	no_more_events();
	/* A Peripheral-role link, and one to another device: not ours. */
	le_conn(l, 0x41, 1, 1, d.addr, 0);
	le_conn(l, 0x42, 0, 0, d.addr, 0);
	no_more_events();
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	if ((e = ev(ENGINE_CONNECTED)) != NULL)
		ATF_CHECK_EQ(e->dev, 7);
	ev_done(2, 0);
	cmd(0, NULL);				/* no key: no encryption */
	no_more_events();
	discon(l, 0x40, 0x13);
	if ((e = ev(ENGINE_DISCONNECTED)) != NULL)
		ATF_CHECK(e->dev == 7 && e->reason == 0x13);
	no_more_events();
	ATF_CHECK(!chan_open(&chans[0]) && !chan_open(&chans[1]));
	le_free(l);
}

ATF_TC_WITHOUT_HEAD(connect_with_key);
ATF_TC_BODY(connect_with_key, tc)
{
	const struct engine_event *e;
	uint8_t p[64];
	struct le *l;

	l = start();
	CALL(le_connect(l, 2, &mouse));
	ATF_CHECK(chans[1].channel == PRIV_CHANNEL_ATT && chans[1].encrypted);
	ATF_CHECK(!chans[0].encrypted);
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	no_more_events();
	/* 7.8.24 v1: handle, Random_Number, Encrypted_Diversifier, LTK */
	ATF_REQUIRE_EQ(cmd(OP_ENC, p), 28);
	ATF_CHECK_EQ(le16dec(p), 0x40);
	ATF_CHECK(memcmp(p + 2, mouse.key.rand, 8) == 0);
	ATF_CHECK_EQ(le16dec(p + 10), 0x1234);
	ATF_CHECK(memcmp(p + 12, mouse.key.ltk, 16) == 0);
	status_ev(l, OP_ENC, 0);
	no_more_events();
	enc_change(l, 0x40, 0, 1);
	if ((e = ev(ENGINE_SECURED)) != NULL)
		ATF_CHECK(e->dev == 7 && e->key_size == 16 &&
		    e->authenticated && !e->sc);
	ev_done(2, 0);
	no_more_events();
	/* A second connect while connected. */
	CALL(le_connect(l, 3, &mouse));
	run(l);
	ev_done(3, EALREADY);
	discon(l, 0x40, 0x08);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	le_free(l);
}

/* The device lost its key: PIN or Key Missing, the link stays. */
ATF_TC_WITHOUT_HEAD(key_missing);
ATF_TC_BODY(key_missing, tc)
{
	struct le *l;

	l = start();
	CALL(le_connect(l, 2, &mouse));
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	enc_change(l, 0x40, 0x06, 0);
	ev(ENGINE_KEY_REFUSED);
	ev_done(2, EAUTH);
	no_more_events();
	ATF_CHECK(chan_open(&chans[0]));
	le_free(l);
}

/* The device has another key: the link ends with MIC Failure. */
ATF_TC_WITHOUT_HEAD(mic_failure);
ATF_TC_BODY(mic_failure, tc)
{
	const struct engine_event *e;
	struct le *l;

	l = start();
	CALL(le_connect(l, 2, &mouse));
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	discon(l, 0x40, 0x3d);
	ev(ENGINE_KEY_REFUSED);
	ev_done(2, EAUTH);
	if ((e = ev(ENGINE_DISCONNECTED)) != NULL)
		ATF_CHECK_EQ(e->reason, 0x3d);
	no_more_events();
	/* After securing, MIC Failure is only a disconnection. */
	CALL(le_connect(l, 3, &mouse));
	le_conn(l, 0x41, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	enc_change(l, 0x41, 0, 1);
	ev(ENGINE_CONNECTED);
	ev(ENGINE_SECURED);
	ev_done(3, 0);
	discon(l, 0x41, 0x3d);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	le_free(l);
}

/* A link that drops, or never comes, at each step. */
ATF_TC_WITHOUT_HEAD(drops);
ATF_TC_BODY(drops, tc)
{
	struct le *l;

	l = start();
	/* The channels cannot be opened. */
	l2cap_error = EHOSTUNREACH;
	CALL(le_connect(l, 2, &mouse));
	run(l);
	ev_done(2, EHOSTUNREACH);
	l2cap_error = 0;
	/* The kernel gives up before a link: the channel fails. */
	CALL(le_connect(l, 3, &mouse));
	sock_error_fd = chans[0].fd;
	sock_error = ETIMEDOUT;
	run(l);
	ev_done(3, ETIMEDOUT);
	no_more_events();
	ATF_CHECK(!chan_open(&chans[0]) && !chan_open(&chans[1]));
	sock_error_fd = -1;
	/* Linked, dropped before Command Status. */
	CALL(le_connect(l, 4, &mouse));
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	discon(l, 0x40, 0x08);
	ev(ENGINE_CONNECTED);
	ev(ENGINE_DISCONNECTED);
	ev_done(4, ENOTCONN);
	status_ev(l, OP_ENC, 0);		/* late: nothing */
	enc_change(l, 0x40, 0, 1);
	no_more_events();
	/* Dropped after Command Status, before Encryption Change. */
	CALL(le_connect(l, 5, &mouse));
	le_conn(l, 0x41, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	discon(l, 0x41, 0x22);
	ev(ENGINE_CONNECTED);
	ev(ENGINE_DISCONNECTED);
	ev_done(5, ENOTCONN);
	no_more_events();
	/* The command is refused at once. */
	CALL(le_connect(l, 6, &mouse));
	le_conn(l, 0x42, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0x0c);
	ev(ENGINE_CONNECTED);
	ev_done(6, EIO);
	no_more_events();
	discon(l, 0x42, 0x13);
	ev(ENGINE_DISCONNECTED);
	/* No answer at all. */
	CALL(le_connect(l, 7, &mouse));
	le_conn(l, 0x43, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	ev(ENGINE_CONNECTED);
	now_ms += HCI_CMD_TIMEOUT_MS;
	run(l);
	ev_done(7, ETIMEDOUT);
	no_more_events();
	le_free(l);
}

/*
 * Command Status, then no Encryption Change (K226): at LE_ENC_TIMEOUT
 * the connect fails and the link is ended (Vol 4 Part E, 7.1.6); a late
 * Encryption Change changes nothing.
 */
ATF_TC_WITHOUT_HEAD(encryption_lost);
ATF_TC_BODY(encryption_lost, tc)
{
	uint8_t p[8];
	struct le *l;

	l = start();
	CALL(le_connect(l, 2, &mouse));
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	ev(ENGINE_CONNECTED);
	no_more_events();
	now_s += LE_ENC_TIMEOUT - 1;
	run(l);
	no_more_events();
	cmd(0, NULL);
	now_s += 1;
	run(l);
	ev_done(2, ETIMEDOUT);
	no_more_events();
	/* Connection_Handle, then Remote User Terminated (0x13) */
	ATF_REQUIRE_EQ(cmd(OP_DISCON, p), 3);
	ATF_CHECK_EQ(le16dec(p), 0x40);
	ATF_CHECK_EQ(p[2], 0x13);
	status_ev(l, OP_DISCON, 0);
	enc_change(l, 0x40, 0, 1);		/* late: nothing */
	no_more_events();
	discon(l, 0x40, 0x16);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	/* Encryption that does come in time is not given up later. */
	CALL(le_connect(l, 3, &mouse));
	le_conn(l, 0x41, 0, 1, mouse.addr, 0);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	enc_change(l, 0x41, 0, 1);
	ev(ENGINE_CONNECTED);
	ev(ENGINE_SECURED);
	ev_done(3, 0);
	now_s += LE_ENC_TIMEOUT + 1;
	run(l);
	/* Only HID over GATT gives up, as no device answers it. */
	ev(ENGINE_HID_READY);
	no_more_events();
	cmd(0, NULL);
	le_free(l);
}

static void
answer_list(struct le *l, size_t n)
{
	size_t i;

	cmd(OP_CLEAR, NULL);
	complete(l, OP_CLEAR, 0);
	for (i = 0; i < n; i++) {
		cmd(OP_ADD, NULL);
		complete(l, OP_ADD, 0);
	}
}

/*
 * Task F5b (D150): a device's IRK reaches the resolving list, in device
 * privacy mode, before the accept list; a list set during a scan waits
 * for the scan to end.
 */
ATF_TC_WITHOUT_HEAD(reconnect_resolving);
ATF_TC_BODY(reconnect_resolving, tc)
{
	struct engine_device m = mouse;
	uint8_t p[64];
	struct le *l;

	m.has_irk = true;
	memset(m.irk, 0x5a, sizeof(m.irk));
	l = start();
	CALL(ATF_REQUIRE_EQ(le_reconnect_set(l, 2, &m, 1), 0));
	ATF_REQUIRE_EQ(cmd(OP_RES_ENABLE, p), 1);
	ATF_CHECK_EQ(p[0], 0);
	complete(l, OP_RES_ENABLE, 0);
	cmd(OP_RES_CLEAR, NULL);
	complete(l, OP_RES_CLEAR, 0);
	ATF_REQUIRE_EQ(cmd(OP_RES_ADD, p), 39);
	ATF_CHECK(p[0] == 1 && memcmp(p + 1, m.addr, 6) == 0 &&
	    memcmp(p + 7, m.irk, 16) == 0);
	complete(l, OP_RES_ADD, 0);
	ATF_REQUIRE_EQ(cmd(OP_RES_MODE, p), 8);
	ATF_CHECK(p[0] == 1 && memcmp(p + 1, m.addr, 6) == 0 && p[7] == 1);
	complete(l, OP_RES_MODE, 0);
	ATF_REQUIRE_EQ(cmd(OP_RES_ENABLE, p), 1);
	ATF_CHECK_EQ(p[0], 1);
	complete(l, OP_RES_ENABLE, 0);
	answer_list(l, 1);
	ev_done(2, 0);
	ATF_CHECK(k_on);
	no_more_events();
	/* During a scan: waits for it to end */
	CALL(le_scan(l, 3, true));
	cmd(OP_SCAN_PARAMS, NULL);
	complete(l, OP_SCAN_PARAMS, 0);
	cmd(OP_SCAN, NULL);
	complete(l, OP_SCAN, 0);
	ev_done(3, 0);
	m.irk[0] ^= 1;
	CALL(ATF_REQUIRE_EQ(le_reconnect_set(l, 4, &m, 1), 0));
	cmd(OP_RES_ENABLE, NULL);
	complete(l, OP_RES_ENABLE, 0x0c);	/* Command Disallowed */
	run(l);
	ATF_CHECK_EQ(cmd(0, NULL), 0);
	no_more_events();
	CALL(le_scan(l, 5, false));
	cmd(OP_SCAN, NULL);
	complete(l, OP_SCAN, 0);
	ev_done(5, 0);
	ATF_REQUIRE_EQ(cmd(OP_RES_ENABLE, p), 1);
	ATF_CHECK_EQ(p[0], 0);
	complete(l, OP_RES_ENABLE, 0);
	cmd(OP_RES_CLEAR, NULL);
	complete(l, OP_RES_CLEAR, 0);
	cmd(OP_RES_ADD, NULL);
	complete(l, OP_RES_ADD, 0);
	cmd(OP_RES_MODE, NULL);
	complete(l, OP_RES_MODE, 0);
	cmd(OP_RES_ENABLE, NULL);
	complete(l, OP_RES_ENABLE, 0);
	answer_list(l, 1);
	ev_done(4, 0);
	no_more_events();
	le_free(l);
}

ATF_TC_WITHOUT_HEAD(reconnect_by_itself);
ATF_TC_BODY(reconnect_by_itself, tc)
{
	struct engine_device other = nokey();
	const struct engine_event *e;
	struct le *l;

	other.dev = 8;
	other.addr[0] = 9;
	l = start();
	CALL(ATF_REQUIRE_EQ(le_reconnect_set(l, 2, &mouse, 1), 0));
	answer_list(l, 1);
	ev_done(2, 0);
	ATF_CHECK(k_on);
	no_more_events();
	/* The mouse comes back by itself. */
	le_conn(l, 0x50, 0, 1, mouse.addr, 0);
	ATF_REQUIRE_EQ(nchans, 2);
	ATF_CHECK(chans[1].channel == PRIV_CHANNEL_ATT && chans[1].encrypted);
	if ((e = ev(ENGINE_CONNECTED)) != NULL)
		ATF_CHECK_EQ(e->dev, 7);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	enc_change(l, 0x50, 0, 1);
	ev(ENGINE_SECURED);
	no_more_events();			/* no request: no done */
	/* A device not in the list: left alone. */
	le_conn(l, 0x51, 0, 0, other.addr, 0);
	ATF_CHECK_EQ(nchans, 2);
	no_more_events();
	le_free(l);
}

/* Links already open, as after a restart: the listed ones are taken. */
ATF_TC_WITHOUT_HEAD(open_links);
ATF_TC_BODY(open_links, tc)
{
	struct engine_device devs[2] = { mouse, mouse };
	const struct engine_event *e;
	struct le *l;

	devs[1].dev = 8;
	devs[1].addr[0] = 0x77;
	l = start();
	memset(k_cons, 0, sizeof(k_cons));
	k_cons[0].link_type = NG_HCI_LINK_LE_RANDOM;
	k_cons[0].state = NG_HCI_CON_OPEN;
	k_cons[0].con_handle = 0x60;
	memcpy(&k_cons[0].bdaddr, mouse.addr, 6);
	k_cons[1] = k_cons[0];
	k_cons[1].con_handle = 0x61;
	k_cons[1].encryption_mode = NG_HCI_ENCRYPTION_MODE_P2P;
	memcpy(&k_cons[1].bdaddr, devs[1].addr, 6);
	k_cons[2] = k_cons[0];
	k_cons[2].con_handle = 0x62;
	k_cons[2].bdaddr.b[0] = 0x55;		/* not listed */
	k_ncons = 3;
	CALL(le_reconnect_set(l, 2, devs, 2));
	ATF_CHECK_EQ(nchans, 4);
	run(l);
	if ((e = ev(ENGINE_CONNECTED)) != NULL)
		ATF_CHECK_EQ(e->dev, 7);
	if ((e = ev(ENGINE_CONNECTED)) != NULL)
		ATF_CHECK_EQ(e->dev, 8);
	if ((e = ev(ENGINE_SECURED)) != NULL)	/* already encrypted */
		ATF_CHECK_EQ(e->dev, 8);
	no_more_events();
	/* One command at a time: the list's Clear, then the mouse's. */
	cmd(OP_CLEAR, NULL);
	complete(l, OP_CLEAR, 0);
	cmd(OP_ENC, NULL);			/* only the mouse's link */
	cmd(0, NULL);
	le_free(l);
}

static void
adv(struct le *l, const uint8_t *p, size_t len)
{
	uint8_t b[300] = { NG_HCI_LEEV_ADVREP };

	memcpy(b + 1, p, len);
	event(l, NG_HCI_EVENT_LE, b, 1 + len);
}

ATF_TC_WITHOUT_HEAD(scan);
ATF_TC_BODY(scan, tc)
{
	/* One report: ADV_IND, random, address, data, RSSI. */
	static const uint8_t one[] = { 1, 0x00, 0x01, 1, 2, 3, 4, 5, 6,
	    14, 2, 0x01, 0x06, 3, 0x19, 0xc2, 0x03, 6, 0x08, 'M', 'o', 'u',
	    's', 'e', 0xc4 };
	/* Shortened, then complete; a zero length, then padding. */
	static const uint8_t names[] = { 1, 0x04, 0x00, 1, 2, 3, 4, 5, 6,
	    12, 3, 0x08, 'M', 'o', 5, 0x09, 'M', 'o', 'u', 's', 0, 0xff,
	    0xd0 };
	/* Two reports, field by field. */
	static const uint8_t two[] = { 2, 0x03, 0x00, 0x00, 0x01,
	    1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 0, 3, 2, 0x09, 'K',
	    0xb0, 0xb1 };
	static const uint8_t bad_ad[] = { 1, 0x00, 0x00, 1, 2, 3, 4, 5, 6,
	    3, 9, 0x09, 'X', 0xc0 };
	/* Complete first, then shortened: the complete name stays. */
	static const uint8_t complete_first[] = { 1, 0x00, 0x00, 1, 2, 3, 4,
	    5, 6, 8, 4, 0x09, 'A', 'B', 'C', 2, 0x08, 'A', 0xc0 };
	uint8_t p[16], b[64];
	const struct engine_event *e;
	struct le *l;

	l = start();
	adv(l, one, sizeof(one));		/* not scanning: ignored */
	no_more_events();
	CALL(le_scan(l, 2, true));
	/* 7.8.10: active, interval 0x0060, window 0x0030, public, all */
	ATF_REQUIRE_EQ(cmd(OP_SCAN_PARAMS, p), 7);
	ATF_CHECK(memcmp(p, "\x01\x60\x00\x30\x00\x00\x00", 7) == 0);
	CALL(le_scan(l, 3, true));		/* busy */
	run(l);
	ev_done(3, EBUSY);
	complete(l, OP_SCAN_PARAMS, 0);
	ATF_REQUIRE_EQ(cmd(OP_SCAN, p), 2);
	ATF_CHECK(p[0] == 1 && p[1] == 1);
	complete(l, OP_SCAN, 0);
	ev_done(2, 0);

	adv(l, one, sizeof(one));
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(e->found.addr_type == 1 && e->found.connectable);
		ATF_CHECK(memcmp(e->found.addr, one + 3, 6) == 0);
		ATF_CHECK(e->found.has_appearance &&
		    e->found.appearance == 0x03c2);
		ATF_CHECK(e->found.name_len == 5 &&
		    memcmp(e->found.name, "Mouse", 5) == 0);
		ATF_CHECK_EQ(e->found.rssi, (int8_t)0xc4);
	}
	adv(l, names, sizeof(names));
	if ((e = ev(ENGINE_FOUND)) != NULL) {
		ATF_CHECK(!e->found.connectable);	/* SCAN_RSP */
		ATF_CHECK(e->found.name_len == 4 &&
		    memcmp(e->found.name, "Mous", 4) == 0);
		ATF_CHECK(!e->found.has_appearance);
	}
	adv(l, two, sizeof(two));
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK(e->found.addr[0] == 1 && e->found.name_len == 0 &&
		    !e->found.connectable && e->found.rssi == (int8_t)0xb0);
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK(e->found.addr[0] == 2 && e->found.addr_type == 1 &&
		    e->found.name_len == 1 && e->found.name[0] == 'K' &&
		    e->found.connectable && e->found.rssi == (int8_t)0xb1);
	adv(l, bad_ad, sizeof(bad_ad));		/* AD runs past the end */
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK_EQ(e->found.name_len, 0);
	adv(l, complete_first, sizeof(complete_first));
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK(e->found.name_len == 3 &&
		    memcmp(e->found.name, "ABC", 3) == 0);
	no_more_events();
	/* Resolved by the adapter: the identity address's type (F5b) */
	memcpy(b, one, sizeof(one));
	b[2] = 0x02;
	adv(l, b, sizeof(one));
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK_EQ(e->found.addr_type, 0);
	b[2] = 0x03;
	adv(l, b, sizeof(one));
	if ((e = ev(ENGINE_FOUND)) != NULL)
		ATF_CHECK_EQ(e->found.addr_type, 1);
	no_more_events();

	/* Damaged reports: nothing found. */
	memcpy(b, one, sizeof(one));
	adv(l, b, sizeof(one) - 1);		/* one short */
	b[0] = 0;
	adv(l, b, sizeof(one));			/* no reports */
	b[0] = 0x1a;
	adv(l, b, sizeof(one));			/* too many */
	memcpy(b, one, sizeof(one));
	b[1] = 0x05;				/* event type */
	adv(l, b, sizeof(one));
	b[1] = 0, b[2] = 4;			/* address type */
	adv(l, b, sizeof(one));
	memcpy(b, one, sizeof(one));
	b[9] = 0x20;				/* data too long */
	adv(l, b, sizeof(one));
	memcpy(b, two, sizeof(two));
	b[sizeof(two)] = 0;
	adv(l, b, sizeof(two) + 1);		/* one too many */
	adv(l, two, sizeof(two) - 1);		/* one short */
	no_more_events();

	CALL(le_scan(l, 4, false));
	ATF_REQUIRE_EQ(cmd(OP_SCAN, p), 2);
	ATF_CHECK(p[0] == 0);
	adv(l, one, sizeof(one));		/* after off: ignored */
	complete(l, OP_SCAN, 0);
	ev_done(4, 0);
	CALL(le_scan(l, 5, false));		/* already off */
	run(l);
	ev_done(5, 0);
	cmd(0, NULL);
	/* Refused: still off. */
	CALL(le_scan(l, 6, true));
	cmd(OP_SCAN_PARAMS, NULL);
	complete(l, OP_SCAN_PARAMS, 0);
	cmd(OP_SCAN, NULL);
	complete(l, OP_SCAN, 0x0c);
	ev_done(6, EIO);
	adv(l, one, sizeof(one));
	no_more_events();
	le_free(l);
}

ATF_TC_WITHOUT_HEAD(free_cancels);
ATF_TC_BODY(free_cancels, tc)
{
	struct engine_device other = nokey();
	struct le *l;
	int i, n;

	other.dev = 8;
	l = start();
	CALL(le_connect(l, 2, &mouse));
	CALL(le_scan(l, 3, true));
	CALL(le_reconnect_set(l, 4, &other, 1));
	CALL(le_connect(l, 5, &mouse));		/* EALREADY, decided */
	le_free(l);
	ATF_REQUIRE_EQ(nevs - ev_next, 4);	/* after start()'s done */
	for (i = ev_next, n = 0; i < nevs; i++) {
		ATF_CHECK_EQ(evs[i].kind, ENGINE_DONE);
		n += (int)evs[i].req;
		if (evs[i].req == 5)
			ATF_CHECK_EQ(evs[i].error, EALREADY);
		else
			ATF_CHECK_EQ(evs[i].error, ECANCELED);
	}
	ATF_CHECK_EQ(n, 2 + 3 + 4 + 5);
	ATF_CHECK_EQ(evs[ev_next].req, 5);	/* decided first */
}

ATF_TC_WITHOUT_HEAD(arguments_and_limits);
ATF_TC_BODY(arguments_and_limits, tc)
{
	struct engine_device d = mouse, many[HCI_RECONNECT_MAX + 1];
	struct le *l;
	int i;

	l = start();
	d.dev = 0;
	ATF_CHECK_EQ(le_connect(l, 2, &d), EINVAL);
	d = mouse;
	d.addr_type = 2;
	ATF_CHECK_EQ(le_connect(l, 2, &d), EINVAL);
	d = mouse;
	d.key.size = 6;
	ATF_CHECK_EQ(le_connect(l, 2, &d), EINVAL);
	d.key.size = 17;
	ATF_CHECK_EQ(le_reconnect_set(l, 2, &d, 1), EINVAL);
	ATF_CHECK_EQ(le_connect(l, 2, NULL), EINVAL);
	for (i = 0; i < HCI_RECONNECT_MAX + 1; i++) {
		many[i] = mouse;
		many[i].dev = (uint32_t)i + 1;
	}
	ATF_CHECK_EQ(le_reconnect_set(l, 2, many, HCI_RECONNECT_MAX + 1),
	    EINVAL);
	many[1].dev = 1;			/* the same device twice */
	ATF_CHECK_EQ(le_reconnect_set(l, 2, many, 2), EINVAL);
	run(l);
	no_more_events();
	cmd(0, NULL);
	/* Too many connections. */
	for (i = 0; i < LE_CONNS_MAX + 1; i++) {
		d = nokey();
		d.dev = (uint32_t)i + 10;
		d.addr[0] = (uint8_t)i;
		CALL(le_connect(l, (uint32_t)i + 10, &d));
	}
	run(l);
	ev_done(LE_CONNS_MAX + 10, ENOBUFS);
	no_more_events();
	le_free(l);
	ATF_CHECK_EQ(nevs - ev_next, LE_CONNS_MAX);	/* each cancelled */
}

/* --- Pairing (task C4) --- */

static struct smp_peer_cfg pcfg;
static int peer = -1;			/* the far end of the SMP channel */
static bool hold_enc, hold_dist;	/* stop before answering these */
static uint8_t enc_cmd_status, enc_status;
static uint8_t last_pdu[80];		/* the last PDU le.c sent */
static int nenc;

/* The device's PDUs; once le.c has closed the channel, they are lost. */
static void
to_le(const uint8_t *b, size_t len)
{
	ssize_t r = send(peer, b, len, 0);

	ATF_REQUIRE_MSG(r == (ssize_t)len || errno == ECONNREFUSED ||
	    errno == ENOTCONN || errno == ECONNRESET || errno == EPIPE ||
	    errno == EDESTADDRREQ,
	    "send to le.c: %s", strerror(errno));
}

/* After le_pair() opened the channels: the device's side. */
static void
peer_on(uint8_t io, int sc)
{
	int i;

	memset(&pcfg, 0, sizeof(pcfg));
	pcfg.io = io;
	pcfg.sc = sc;
	pcfg.max_key = 16;
	pcfg.rdist = LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY;
	for (i = nchans - 1; i >= 0; i--)
		if (chans[i].channel == PRIV_CHANNEL_SMP)
			break;
	ATF_REQUIRE(i >= 0);
	peer = chans[i].other;
	smp_peer_reset(&pcfg, 0, local, ENGINE_ADDR_RANDOM, mouse.addr, to_le);
	hold_enc = hold_dist = false;
	enc_cmd_status = enc_status = 0;
	nenc = 0;
	memset(last_pdu, 0, sizeof(last_pdu));
}

/* The device's PDUs and the adapter's encryption, until nothing moves. */
static void
pump(struct le *l)
{
	uint8_t b[300];
	ssize_t r;
	bool moved;

	do {
		moved = false;
		run(l);
		while ((r = recv(peer, b, sizeof(b), MSG_DONTWAIT)) > 0) {
			memcpy(last_pdu, b, MIN((size_t)r, sizeof(last_pdu)));
			smp_peer_input(b, (size_t)r);
			moved = true;
		}
		if (hold_enc ||
		    (r = recv(adapter, b, sizeof(b), MSG_DONTWAIT)) <= 0)
			continue;
		moved = true;
		ATF_REQUIRE_EQ(r, 4 + 28);
		ATF_REQUIRE_EQ(le16dec(b + 1), OP_ENC);
		ATF_CHECK_EQ(le16dec(b + 4), 0x40);
		nenc++;
		status_ev(l, OP_ENC, enc_cmd_status);
		if (enc_cmd_status != 0)
			continue;
		if (enc_status == 0)
			ATF_CHECK_MSG(memcmp(b + 16, smp_peer.expect_key, 16) ==
			    0, "both sides must use one key");
		if (pcfg.early_keys)
			smp_peer_distribute();
		enc_change(l, 0x40, enc_status, enc_status == 0);
		if (enc_status == 0 && !pcfg.early_keys && !hold_dist)
			smp_peer_distribute();
	} while (moved);
}

/* Starts pairing with d, which has no link, up to CONNECTED. */
static struct le *
pair_begin(const struct engine_device *d, uint8_t io, int sc, bool show)
{
	struct le *l = start();

	CALL(ATF_REQUIRE_EQ(le_pair(l, 2, d, show), 0));
	ATF_REQUIRE_EQ(nchans, 2);
	ATF_CHECK(chans[0].channel == PRIV_CHANNEL_SMP && !chans[0].encrypted);
	/* ATT waits for the encryption that pairing brings. */
	ATF_CHECK(chans[1].channel == PRIV_CHANNEL_ATT && chans[1].encrypted);
	peer_on(io, sc);
	run(l);
	no_more_events();
	le_conn(l, 0x40, 0, 1, d->addr, 0);
	ev(ENGINE_CONNECTED);
	return (l);
}

/* keys, secured and done, as smp_peer distributed them. */
static void
check_paired(uint32_t req, int sc, int auth)
{
	const struct engine_event *e;

	if ((e = ev(ENGINE_KEYS)) != NULL) {
		ATF_CHECK_EQ(e->req, req);
		ATF_CHECK_EQ(e->dev, 7);
		ATF_CHECK(e->keys.key.present);
		ATF_CHECK_EQ(e->keys.key.size, 16);
		ATF_CHECK_EQ(e->keys.key.sc, sc);
		ATF_CHECK_EQ(e->keys.key.authenticated, auth);
		if (sc) {
			ATF_CHECK(memcmp(e->keys.key.ltk, smp_peer.expect_key,
			    16) == 0);
			ATF_CHECK_EQ(e->keys.key.ediv, 0);
		} else {
			ATF_CHECK(memcmp(e->keys.key.ltk, smp_peer.ltk, 16) ==
			    0);
			ATF_CHECK_EQ(e->keys.key.ediv, smp_peer.ediv);
			ATF_CHECK(memcmp(e->keys.key.rand, smp_peer.rand, 8) ==
			    0);
		}
		ATF_CHECK(e->keys.has_irk &&
		    memcmp(e->keys.irk, smp_peer.irk, 16) == 0);
		ATF_CHECK(e->keys.has_id && e->keys.id_type == 1 &&
		    memcmp(e->keys.id_addr, smp_peer.id, 6) == 0);
	}
	if ((e = ev(ENGINE_SECURED)) != NULL)
		ATF_CHECK(e->dev == 7 && e->key_size == 16 && e->sc == sc &&
		    e->authenticated == auth);
	ev_done(req, 0);
}

static void
check_failed(uint32_t req, int error, uint8_t reason, bool remote)
{
	const struct engine_event *e = ev(ENGINE_DONE);

	if (e == NULL)
		return;
	ATF_CHECK_EQ(e->req, req);
	ATF_CHECK_EQ_MSG(e->error, error, "error %d, want %d", e->error,
	    error);
	ATF_CHECK_EQ_MSG(e->reason, reason, "reason %#x, want %#x",
	    e->reason, reason);
	ATF_CHECK_EQ(e->remote, remote);
}

/* Just Works waits for the user (K53), then pairs. */
ATF_TC_WITHOUT_HEAD(pair_just_works);
ATF_TC_BODY(pair_just_works, tc)
{
	struct engine_device d = nokey();
	const struct engine_event *e;
	struct le *l;

	l = pair_begin(&d, LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1, true);
	pump(l);
	if ((e = ev(ENGINE_NEEDS_AGREEMENT)) != NULL)
		ATF_CHECK(e->req == 2 && e->dev == 7 && e->seconds > 0 &&
		    e->seconds <= LE_PAIRING_TIMEOUT);
	no_more_events();
	/* Nothing moves until the answer. */
	pump(l);
	no_more_events();
	ATF_CHECK_EQ(nenc, 0);
	ATF_CHECK_EQ(le_answer(l, 3, true), ENOENT);
	CALL(ATF_CHECK_EQ(le_answer(l, 2, true), 0));
	ATF_CHECK_EQ(le_answer(l, 2, true), ENOENT);	/* answered */
	pump(l);
	ATF_CHECK_EQ(nenc, 1);
	check_paired(2, 1, 0);
	no_more_events();
	/* Paired and encrypted: again is EALREADY. */
	CALL(le_pair(l, 3, &d, true));
	run(l);
	ev_done(3, EALREADY);
	le_free(l);
	smp_peer_free();
}

/* Passkey Entry, legacy and Secure Connections; a saved key is not used. */
ATF_TC_WITHOUT_HEAD(pair_passkey);
ATF_TC_BODY(pair_passkey, tc)
{
	const struct engine_event *e;
	struct le *l;
	int sc;

	for (sc = 0; sc <= 1; sc++) {
		l = pair_begin(&mouse, LE_PAIRING_IO_KEYBOARD_ONLY, sc, true);
		pump(l);
		if ((e = ev(ENGINE_QUESTION)) != NULL)
			ATF_CHECK(e->req == 2 && e->dev == 7 &&
			    e->question == ENGINE_Q_SHOW_CODE &&
			    e->code <= 999999 && e->seconds > 0);
		ATF_CHECK_EQ(nenc, 1);		/* the pairing's key only */
		/* Table 2.8: legacy Passkey Entry is unauthenticated. */
		check_paired(2, sc, sc);
		no_more_events();
		le_free(l);
		smp_peer_free();
	}
}

/* The user says no; a code that cannot be shown. */
ATF_TC_WITHOUT_HEAD(pair_refused);
ATF_TC_BODY(pair_refused, tc)
{
	struct engine_device d = nokey();
	struct le *l;

	l = pair_begin(&d, LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1, true);
	pump(l);
	ev(ENGINE_NEEDS_AGREEMENT);
	CALL(ATF_CHECK_EQ(le_answer(l, 2, false), 0));
	pump(l);
	ATF_CHECK(last_pdu[0] == LE_PAIRING_PAIRING_FAILED &&
	    last_pdu[1] == LE_PAIRING_ERR_AUTH_REQUIREMENTS);
	check_failed(2, EPERM, LE_PAIRING_ERR_AUTH_REQUIREMENTS, false);
	no_more_events();
	ATF_CHECK_EQ(nenc, 0);
	le_free(l);
	smp_peer_free();

	l = pair_begin(&d, LE_PAIRING_IO_KEYBOARD_ONLY, 1, false);
	pump(l);
	ATF_CHECK(last_pdu[0] == LE_PAIRING_PAIRING_FAILED &&
	    last_pdu[1] == LE_PAIRING_ERR_PASSKEY_ENTRY_FAILED);
	check_failed(2, ENOTSUP, LE_PAIRING_ERR_PASSKEY_ENTRY_FAILED, false);
	no_more_events();
	le_free(l);
	smp_peer_free();
}

/* Pairing Failed both ways, encryption failing, and the 30 s timer. */
ATF_TC_WITHOUT_HEAD(pair_fails);
ATF_TC_BODY(pair_fails, tc)
{
	struct engine_device d = nokey();
	struct le *l;

	/* The device's confirm value is wrong: we fail it. */
	l = pair_begin(&d, LE_PAIRING_IO_KEYBOARD_ONLY, 0, true);
	pcfg.bad_confirm = 1;
	pump(l);
	ev(ENGINE_QUESTION);
	check_failed(2, EAUTH, LE_PAIRING_ERR_CONFIRM_VALUE_FAILED, false);
	no_more_events();
	le_free(l);
	smp_peer_free();

	/* The user types another number: the device fails it. */
	l = pair_begin(&d, LE_PAIRING_IO_KEYBOARD_ONLY, 1, true);
	pcfg.wrong_passkey = 1;
	pump(l);
	ev(ENGINE_QUESTION);
	check_failed(2, EAUTH, LE_PAIRING_ERR_CONFIRM_VALUE_FAILED, true);
	no_more_events();
	le_free(l);
	smp_peer_free();

	/* The controller refuses the command, then fails encryption. */
	l = pair_begin(&d, LE_PAIRING_IO_KEYBOARD_ONLY, 1, true);
	enc_cmd_status = 0x0c;
	pump(l);
	ev(ENGINE_QUESTION);
	check_failed(2, EIO, 0x0c, false);	/* the controller's status */
	no_more_events();
	le_free(l);
	smp_peer_free();
	l = pair_begin(&d, LE_PAIRING_IO_KEYBOARD_ONLY, 1, true);
	enc_status = 0x3d;
	pump(l);
	ev(ENGINE_QUESTION);
	check_failed(2, EIO, 0x3d, false);
	no_more_events();
	le_free(l);
	smp_peer_free();

	/* A device that never answers, and a user who never does. */
	l = pair_begin(&d, LE_PAIRING_IO_KEYBOARD_ONLY, 1, true);
	pcfg.silent = 1;
	pump(l);
	no_more_events();
	now_s += LE_PAIRING_TIMEOUT - 1;
	pump(l);
	no_more_events();
	now_s += 1;
	pump(l);
	check_failed(2, ETIMEDOUT, 0, false);
	no_more_events();
	/* No SMP may follow on this link (3.4): a new pairing fails. */
	CALL(le_pair(l, 3, &d, true));
	run(l);
	ev_done(3, EIO);
	le_free(l);
	smp_peer_free();
	l = pair_begin(&d, LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1, true);
	pump(l);
	ev(ENGINE_NEEDS_AGREEMENT);
	now_s += LE_PAIRING_TIMEOUT;
	pump(l);
	check_failed(2, ETIMEDOUT, 0, false);
	ATF_CHECK_EQ(le_answer(l, 2, true), ENOENT);
	no_more_events();
	le_free(l);
	smp_peer_free();
}

/*
 * The steps of a Just Works pairing, at which a test drops the link or
 * cancels: before the link, before the device answers, waiting for the
 * user, while encrypting, and before the keys come.
 */
enum step { S_NO_LINK, S_LINKED, S_AGREE, S_ENCRYPTING, S_KEYS, S_END };

static struct le *
pair_to(struct engine_device *d, enum step s)
{
	struct le *l = start();

	CALL(le_pair(l, 2, d, true));
	peer_on(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	run(l);
	if (s == S_NO_LINK)
		return (l);
	le_conn(l, 0x40, 0, 1, d->addr, 0);
	ev(ENGINE_CONNECTED);
	if (s == S_LINKED)
		return (l);
	pump(l);
	ev(ENGINE_NEEDS_AGREEMENT);
	if (s == S_AGREE)
		return (l);
	hold_enc = s == S_ENCRYPTING;
	hold_dist = s == S_KEYS;
	CALL(le_answer(l, 2, true));
	pump(l);
	return (l);
}

ATF_TC_WITHOUT_HEAD(pair_drops);
ATF_TC_BODY(pair_drops, tc)
{
	struct engine_device d = nokey();
	const struct engine_event *e;
	struct le *l;
	enum step s;

	for (s = S_NO_LINK; s < S_END; s++) {
		if (s == S_NO_LINK) {
			/* The channel's connect fails: no link came. */
			l = start();
			CALL(le_pair(l, 2, &d, true));
			peer_on(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
			sock_error_fd = chans[0].fd;
			sock_error = EHOSTDOWN;
			run(l);
			check_failed(2, EHOSTDOWN, 0, false);
		} else {
			l = pair_to(&d, s);
			no_more_events();
			discon(l, 0x40, 0x08);
			if ((e = ev(ENGINE_DISCONNECTED)) != NULL)
				ATF_CHECK_EQ(e->reason, 0x08);
			check_failed(2, ENOTCONN, 0, false);
		}
		no_more_events();
		ATF_CHECK(!chan_open(&chans[0]) && !chan_open(&chans[1]));
		/* What was held arrives late, and is ignored. */
		hold_enc = hold_dist = false;
		if (s >= S_ENCRYPTING) {
			pump(l);
			smp_peer_distribute();
			pump(l);
		}
		no_more_events();
		le_free(l);
		no_more_events();
		smp_peer_free();
	}
}

ATF_TC_WITHOUT_HEAD(pair_cancel);
ATF_TC_BODY(pair_cancel, tc)
{
	struct engine_device d = nokey();
	struct le *l;
	enum step s;

	for (s = S_NO_LINK; s < S_END; s++) {
		l = pair_to(&d, s);
		no_more_events();
		CALL(ATF_CHECK_EQ(le_cancel(l, 2), 0));
		ATF_CHECK_EQ(le_cancel(l, 2), ENOENT);
		run(l);
		check_failed(2, ECANCELED, 0, false);
		no_more_events();
		if (s == S_NO_LINK) {
			ATF_CHECK(!chan_open(&chans[0]) &&
			    !chan_open(&chans[1]));
			le_free(l);
			no_more_events();
			smp_peer_free();
			continue;
		}
		pump(l);
		/* The device is told, once pairing had begun (3.5.5). */
		if (s >= S_AGREE)
			ATF_CHECK(last_pdu[0] == LE_PAIRING_PAIRING_FAILED &&
			    last_pdu[1] == LE_PAIRING_ERR_UNSPECIFIED_REASON);
		/* What was held arrives late, and is ignored. */
		hold_enc = hold_dist = false;
		pump(l);
		if (s == S_KEYS) {
			smp_peer_distribute();
			pump(l);
		}
		no_more_events();
		/* The link stays, and pairs again from the start. */
		if (s != S_KEYS && s != S_ENCRYPTING) {
			smp_peer_reset(&pcfg, 0, local, ENGINE_ADDR_RANDOM,
			    mouse.addr, to_le);
			nenc = 0;
			CALL(le_pair(l, 3, &d, true));
			pump(l);
			ev(ENGINE_NEEDS_AGREEMENT);
			CALL(le_answer(l, 3, true));
			pump(l);
			ATF_CHECK_EQ(nenc, 1);
			check_paired(3, 1, 0);
		}
		no_more_events();
		le_free(l);
		smp_peer_free();
	}
	/* Nothing to cancel. */
	l = start();
	ATF_CHECK_EQ(le_cancel(l, 0), ENOENT);
	ATF_CHECK_EQ(le_cancel(l, 9), ENOENT);
	le_free(l);
}

/* One at a time; a link that is busy; a link that is there already. */
ATF_TC_WITHOUT_HEAD(pair_busy);
ATF_TC_BODY(pair_busy, tc)
{
	struct engine_device d = nokey(), other = nokey();
	struct le *l;

	other.dev = 8;
	other.addr[0] = 9;
	l = pair_begin(&d, LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1, true);
	CALL(le_pair(l, 3, &other, true));
	run(l);
	ev_done(3, EBUSY);
	ATF_CHECK_EQ(nchans, 2);		/* nothing opened for it */
	d.dev = 0;
	ATF_CHECK_EQ(le_pair(l, 4, &d, true), EINVAL);
	ATF_CHECK_EQ(le_pair(l, 4, NULL, true), EINVAL);
	no_more_events();
	le_free(l);
	smp_peer_free();

	/* Connecting, or encrypting with its key: busy. */
	l = start();
	CALL(le_connect(l, 2, &mouse));
	CALL(le_pair(l, 3, &mouse, true));
	run(l);
	ev_done(3, EBUSY);
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	CALL(le_pair(l, 4, &mouse, true));
	run(l);
	ev_done(4, EBUSY);
	no_more_events();
	le_free(l);

	/* A link with no key: paired on it, with no new channels. */
	d = nokey();
	l = start();
	CALL(le_connect(l, 2, &d));
	run(l);
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	ev(ENGINE_CONNECTED);
	ev_done(2, 0);
	CALL(le_pair(l, 3, &d, true));
	ATF_CHECK_EQ(nchans, 2);
	peer_on(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	pump(l);
	ev(ENGINE_NEEDS_AGREEMENT);
	CALL(le_answer(l, 3, true));
	pump(l);
	check_paired(3, 1, 0);
	no_more_events();
	le_free(l);
	smp_peer_free();
}

/* A Security Request that nobody asked for (Vol 3 Part H, 2.4.6). */
ATF_TC_WITHOUT_HEAD(security_request);
ATF_TC_BODY(security_request, tc)
{
	static const uint8_t sr[2] = { LE_PAIRING_SECURITY_REQUEST, 0x05 };
	static uint8_t big[LE_PAIRING_MAX_PDU + 1];
	struct engine_device d = nokey();
	uint8_t b[8];
	struct le *l;

	/* No key: Pairing Not Supported, and no event. */
	l = start();
	CALL(le_connect(l, 2, &d));
	run(l);
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	ev(ENGINE_CONNECTED);
	ev_done(2, 0);
	ATF_REQUIRE_EQ(send(chans[0].other, sr, 2, 0), 2);
	run(l);
	ATF_REQUIRE_EQ(recv(chans[0].other, b, sizeof(b), MSG_DONTWAIT), 2);
	ATF_CHECK(b[0] == LE_PAIRING_PAIRING_FAILED &&
	    b[1] == LE_PAIRING_ERR_PAIRING_NOT_SUPPORTED);
	/* A PDU too long is dropped. */
	big[0] = LE_PAIRING_SECURITY_REQUEST;
	big[1] = 0x05;
	ATF_REQUIRE(send(chans[0].other, big, sizeof(big), 0) > 0);
	run(l);
	ATF_CHECK(recv(chans[0].other, b, sizeof(b), MSG_DONTWAIT) < 0);
	no_more_events();
	le_free(l);

	/* Being secured with its key: answered by that, not by SMP. */
	l = start();
	CALL(le_connect(l, 2, &mouse));
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	ATF_REQUIRE_EQ(send(chans[0].other, sr, 2, 0), 2);
	run(l);
	ATF_CHECK(recv(chans[0].other, b, sizeof(b), MSG_DONTWAIT) < 0);
	no_more_events();
	le_free(l);
}

/* le_free() during pairing ends it once. */
ATF_TC_WITHOUT_HEAD(pair_free);
ATF_TC_BODY(pair_free, tc)
{
	struct engine_device d = nokey();
	struct le *l;

	l = pair_to(&d, S_AGREE);
	no_more_events();
	le_free(l);
	check_failed(2, ECANCELED, 0, false);
	no_more_events();
	smp_peer_free();
}

/* --- HID over GATT (task C5) --- */

static int att_peer = -1;		/* the far end of the ATT channel */
static int nanswered;			/* requests simdev answered */

/*
 * The device's side of ATT: each PDU from le.c goes to simdev, and its
 * answer back, until nothing moves or max requests were answered (-1:
 * no limit).
 */
static void
gatt_pump(struct le *l, int max)
{
	uint8_t q[600], r[PDU];
	ssize_t n;
	size_t len;
	bool moved;

	do {
		moved = false;
		run(l);
		while ((max < 0 || nanswered < max) &&
		    (n = recv(att_peer, q, sizeof(q), MSG_DONTWAIT)) > 0) {
			len = simdev_answer(q, (size_t)n, r);
			if (simdev_is_request(q[0]))
				nanswered++;
			if (len > 0)
				ATF_REQUIRE_EQ(send(att_peer, r, len, 0),
				    (ssize_t)len);
			moved = true;
		}
	} while (moved);
}

/* A device with a key, reconnected and secured: up to SECURED, done. */
static struct le *
secured_mouse(void)
{
	struct le *l = start();
	int i;

	CALL(le_connect(l, 2, &mouse));
	for (i = nchans - 1; i >= 0; i--)
		if (chans[i].channel == PRIV_CHANNEL_ATT)
			break;
	ATF_REQUIRE(i >= 0);
	att_peer = chans[i].other;
	nanswered = 0;
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	enc_change(l, 0x40, 0, 1);
	ev(ENGINE_SECURED);
	ev_done(2, 0);
	return (l);
}

/*
 * A secured link taken over after a crash, its new ATT channel still
 * connecting when it is secured: HID over GATT waits for the channel
 * instead of failing on its first send (task L4, K180).
 */
ATF_TC_WITHOUT_HEAD(hid_waits_for_channel);
ATF_TC_BODY(hid_waits_for_channel, tc)
{
	const struct engine_event *e;
	struct le *l;
	int i;

	simmouse();
	l = start();
	memset(k_cons, 0, sizeof(k_cons));
	k_cons[0].link_type = NG_HCI_LINK_LE_RANDOM;
	k_cons[0].state = NG_HCI_CON_OPEN;
	k_cons[0].con_handle = 0x61;
	k_cons[0].encryption_mode = NG_HCI_ENCRYPTION_MODE_P2P;
	memcpy(&k_cons[0].bdaddr, mouse.addr, 6);
	k_ncons = 1;
	att_connecting = true;
	CALL(le_reconnect_set(l, 2, &mouse, 1));
	att_connecting = false;
	for (i = nchans - 1; i >= 0; i--)
		if (chans[i].channel == PRIV_CHANNEL_ATT)
			break;
	ATF_REQUIRE(i >= 0);
	ATF_CHECK(chans[i].connecting);
	ATF_CHECK_EQ(nsend_refused, 0);		/* nothing sent too early */
	att_peer = chans[i].other;
	nanswered = 0;
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_CONNECTED)) != NULL)
		ATF_CHECK_EQ(e->dev, 7);
	if ((e = ev(ENGINE_SECURED)) != NULL)	/* already encrypted */
		ATF_CHECK_EQ(e->dev, 7);
	ATF_CHECK(!chans[i].connecting);
	ATF_CHECK_EQ(nsend_refused, 0);
	ATF_CHECK(nanswered > 10);
	if ((e = ev(ENGINE_HID_SERVICE)) != NULL)
		ATF_CHECK_EQ(e->dev, 7);
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK(e->dev == 7 && e->error == 0);
	le_free(l);
}

/* --- The whole layout, for clients (task F6b1, D169) --- */

static int	count_done(uint32_t);
static int	count_kind(enum engine_event_kind);

/* The simulated device as it stands, linked, unpaired. */
static struct le *
link_unpaired(void)
{
	struct engine_device d = nokey();
	struct le *l;
	int c;

	l = start();
	CALL(le_connect(l, 2, &d));
	for (c = nchans - 1; c >= 0; c--)
		if (chans[c].channel == PRIV_CHANNEL_ATT)
			break;
	ATF_REQUIRE(c >= 0);
	att_peer = chans[c].other;
	nanswered = 0;
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	ev_done(2, 0);			/* no key: up is enough */
	return (l);
}

/* The simulated mouse, unpaired, with a 300-octet readable value. */
static struct le *
linked_unpaired(uint16_t *long_vh)
{
	struct sattr *svc;
	uint8_t big[300];
	size_t i;

	simmouse();
	for (i = 0; i < sizeof(big); i++)
		big[i] = (uint8_t)i;
	svc = simdev_service("\xf0\xff", 2);
	*long_vh = simdev_characteristic(GATT_PROP_READ, 0xfff1, NULL, big,
	    sizeof(big))->handle;
	simdev_end_service(svc);
	return (link_unpaired());
}

static uint16_t
uuid16_of(const struct engine_attr *a)
{
	struct gatt_uuid u;
	uint16_t v;

	memcpy(u.b, a->uuid, sizeof(u.b));
	return (gatt_uuid_get16(&u, &v) ? v : 0);
}

static const struct engine_attr *
attr_at(const struct engine_attr *a, size_t n, uint16_t h)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (a[i].handle == h)
			return (&a[i]);
	return (NULL);
}

ATF_TC_WITHOUT_HEAD(gatt_list_read);
ATF_TC_BODY(gatt_list_read, tc)
{
	const struct engine_event *e;
	const struct engine_attr *a, *x;
	struct sattr *sa;
	uint16_t long_vh;
	uint32_t gen;
	size_t n, i, nsvc, nchr, ndsc;
	struct le *l;

	l = linked_unpaired(&long_vh);
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) == NULL);  /* not yet */
	CALL(le_gatt_list(l, 3, 7));
	CALL(le_gatt_list(l, 4, 7));		/* waits for the same */
	gatt_pump(l, -1);
	ev_done(3, 0);
	ev_done(4, 0);
	no_more_events();			/* no HID: not secured */
	a = le_gatt_attrs(l, 7, &n, &gen);
	ATF_REQUIRE(a != NULL);
	ATF_CHECK(gen != 0);

	/* Every service, value and descriptor of the device, in order */
	nsvc = nchr = ndsc = 0;
	for (i = 0; i < (size_t)S.n; i++) {
		sa = &S.db[i];
		if (sa->type == GATT_UUID_PRIMARY_SERVICE)
			nsvc++;
		else if (sa->type == GATT_UUID_CHARACTERISTIC) {
			nchr++;
			i++;		/* its value */
		} else
			ndsc++;
	}
	ATF_CHECK_EQ(n, nsvc + nchr + ndsc);
	for (i = 1; i < n; i++)
		ATF_CHECK(a[i - 1].handle < a[i].handle);
	ATF_REQUIRE((x = attr_at(a, n, 1)) != NULL);
	ATF_CHECK_EQ(x->type, ENGINE_ATTR_SERVICE);
	ATF_CHECK_EQ(uuid16_of(x), 0x1800);
	ATF_REQUIRE((x = attr_at(a, n, long_vh)) != NULL);
	ATF_CHECK_EQ(x->type, ENGINE_ATTR_CHARACTERISTIC);
	ATF_CHECK_EQ(x->props, GATT_PROP_READ);
	ATF_CHECK(!x->hid);

	/* Each descriptor's UUID is the device's type */
	for (i = 0; i < n; i++)
		if (a[i].type == ENGINE_ATTR_DESCRIPTOR) {
			ATF_REQUIRE((sa = simdev_find(a[i].handle)) != NULL);
			ATF_CHECK_EQ(uuid16_of(&a[i]), sa->type);
		}

	/* Inside the HID Service, and only there, closed */
	for (i = 0; i < n && !(a[i].type == ENGINE_ATTR_SERVICE &&
	    uuid16_of(&a[i]) == 0x1812); i++)
		;
	ATF_REQUIRE(i < n);
	ATF_CHECK(a[i].hid);
	ATF_CHECK(i + 1 < n && a[i + 1].hid);
	ATF_CHECK(!attr_at(a, n, a[i].end + 1)->hid);

	/* A long value, read whole */
	CALL(le_gatt_read(l, 5, 7, gen, long_vh));
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_GATT_VALUE)) != NULL) {
		ATF_CHECK_EQ(e->req, 5);
		ATF_CHECK_EQ(e->report.len, 300);
		ATF_CHECK(memcmp(e->report.data, simdev_find(long_vh)->value,
		    300) == 0);
	}
	ev_done(5, 0);

	/* Refused: HID, another generation, no such handle */
	CALL(le_gatt_read(l, 6, 7, gen, a[i + 1].handle));
	run(l);
	ev_done(6, EPERM);
	CALL(le_gatt_read(l, 7, 7, gen + 1, long_vh));
	run(l);
	ev_done(7, ESTALE);
	CALL(le_gatt_read(l, 8, 7, gen, long_vh - 1));	/* a declaration */
	run(l);
	ev_done(8, ENOENT);

	/* The device's own error: the Battery Level (0x0A, K304) */
	for (i = 0; i < n && !(a[i].type == ENGINE_ATTR_CHARACTERISTIC &&
	    uuid16_of(&a[i]) == 0x2a19); i++)
		;
	ATF_REQUIRE(i < n);
	CALL(le_gatt_read(l, 9, 7, gen, a[i].handle));
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_DONE)) != NULL) {
		ATF_CHECK_EQ(e->req, 9);
		ATF_CHECK_EQ(e->error, EIO);
		ATF_CHECK_EQ(e->reason, 0x0a);
	}

	/* Listed again: the same generation, nothing asked */
	CALL(le_gatt_list(l, 10, 7));
	run(l);
	ev_done(10, 0);
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) != NULL);
	no_more_events();
	le_free(l);
}

/*
 * Writes (task F6b2a, D177), on the simulated mouse with a service of
 * values: one taking both kinds of write, one readable only, one that
 * says it takes writes but refuses them, and a writable descriptor.
 */
ATF_TC_WITHOUT_HEAD(gatt_write);
ATF_TC_BODY(gatt_write, tc)
{
	const struct engine_event *e15;
	const struct engine_attr *a;
	struct sattr *svc, *w, *ro, *no, *desc;
	uint8_t big[600];
	uint32_t gen;
	size_t n, i, j;
	struct le *l;

	simmouse();
	svc = simdev_service("\xf0\xff", 2);
	w = simdev_characteristic(GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP,
	    0xfff1, NULL, "\0", 1);
	w->writable = 1;
	desc = simdev_add(0x2901, "w", 1);	/* User Description */
	desc->writable = 1;
	ro = simdev_characteristic(GATT_PROP_READ, 0xfff2, NULL, "\0", 1);
	ro->writable = 1;			/* the device would take it */
	no = simdev_characteristic(GATT_PROP_WRITE, 0xfff3, NULL, "\0", 1);
	simdev_end_service(svc);
	l = link_unpaired();
	CALL(le_gatt_list(l, 3, 7));
	gatt_pump(l, -1);
	ev_done(3, 0);
	ATF_REQUIRE((a = le_gatt_attrs(l, 7, &n, &gen)) != NULL);

	/* With a response: done once the device answers */
	CALL(le_gatt_write(l, 4, 7, gen, w->handle,
	    (const uint8_t *)"\x0a\x0b", 2, true));
	run(l);
	no_more_events();
	gatt_pump(l, -1);
	ev_done(4, 0);
	ATF_CHECK(w->len == 2 && memcmp(w->value, "\x0a\x0b", 2) == 0);

	/* Without: done at once, the device written all the same */
	CALL(le_gatt_write(l, 5, 7, gen, w->handle,
	    (const uint8_t *)"\x0c", 1, false));
	run(l);
	ev_done(5, 0);
	gatt_pump(l, -1);
	ATF_CHECK(w->len == 1 && w->value[0] == 0x0c);
	no_more_events();

	/* Empty, and the longest that fits (ATT_MTU 23 here: 20) */
	CALL(le_gatt_write(l, 6, 7, gen, w->handle, NULL, 0, true));
	gatt_pump(l, -1);
	ev_done(6, 0);
	ATF_CHECK_EQ(w->len, 0);
	memset(big, 0x5a, sizeof(big));
	CALL(le_gatt_write(l, 7, 7, gen, w->handle, big, 20, true));
	gatt_pump(l, -1);
	ev_done(7, 0);
	ATF_CHECK_EQ(w->len, 20);
	CALL(le_gatt_write(l, 8, 7, gen, w->handle, big, 21, true));
	run(l);
	ev_done(8, EMSGSIZE);
	CALL(le_gatt_write(l, 9, 7, gen, w->handle, big, 21, false));
	run(l);
	ev_done(9, EMSGSIZE);

	/* A descriptor: with a response only */
	CALL(le_gatt_write(l, 10, 7, gen, desc->handle,
	    (const uint8_t *)"xyz", 3, true));
	gatt_pump(l, -1);
	ev_done(10, 0);
	ATF_CHECK(desc->len == 3 && memcmp(desc->value, "xyz", 3) == 0);
	CALL(le_gatt_write(l, 11, 7, gen, desc->handle,
	    (const uint8_t *)"q", 1, false));
	run(l);
	ev_done(11, EPERM);

	/* Not as the characteristic's properties say; the device not asked */
	CALL(le_gatt_write(l, 12, 7, gen, ro->handle,
	    (const uint8_t *)"\x01", 1, true));
	run(l);
	ev_done(12, EPERM);
	CALL(le_gatt_write(l, 13, 7, gen, ro->handle,
	    (const uint8_t *)"\x01", 1, false));
	run(l);
	ev_done(13, EPERM);
	CALL(le_gatt_write(l, 14, 7, gen, no->handle,
	    (const uint8_t *)"\x01", 1, false));
	run(l);
	ev_done(14, EPERM);
	gatt_pump(l, -1);
	ATF_CHECK(ro->len == 1 && ro->value[0] == 0);

	/* The device's refusal: Write Not Permitted (Part F 3.4.1.1) */
	CALL(le_gatt_write(l, 15, 7, gen, no->handle,
	    (const uint8_t *)"\x01", 1, true));
	gatt_pump(l, -1);
	if ((e15 = ev(ENGINE_DONE)) != NULL) {
		ATF_CHECK_EQ(e15->req, 15);
		ATF_CHECK_EQ(e15->error, EIO);
		ATF_CHECK_EQ(e15->reason, 0x03);
	}

	/* Every CCC is ours; the HID Service is closed; no service */
	for (i = j = 0; i < n; i++)
		if (a[i].type == ENGINE_ATTR_DESCRIPTOR &&
		    a[i].uuid16 == GATT_UUID_CCC) {
			CALL(le_gatt_write(l, 16, 7, gen, a[i].handle,
			    (const uint8_t *)"\x01\x00", 2, true));
			run(l);
			ev_done(16, EPERM);
			j++;
		}
	ATF_CHECK(j > 0);
	for (i = 0; i < n && !(a[i].type == ENGINE_ATTR_CHARACTERISTIC &&
	    a[i].hid && (a[i].props & GATT_PROP_WRITE) != 0); i++)
		;
	ATF_REQUIRE(i < n);
	CALL(le_gatt_write(l, 17, 7, gen, a[i].handle,
	    (const uint8_t *)"\x01", 1, true));
	run(l);
	ev_done(17, EPERM);
	CALL(le_gatt_write(l, 18, 7, gen, svc->handle,
	    (const uint8_t *)"\x01", 1, true));
	run(l);
	ev_done(18, ENOENT);
	CALL(le_gatt_write(l, 19, 7, gen, w->handle - 1,	/* declaration */
	    (const uint8_t *)"\x01", 1, true));
	run(l);
	ev_done(19, ENOENT);
	CALL(le_gatt_write(l, 20, 7, gen + 1, w->handle,
	    (const uint8_t *)"\x01", 1, true));
	run(l);
	ev_done(20, ESTALE);
	gatt_pump(l, -1);
	no_more_events();

	/* The link drops while a write waits: it ends with ENOTCONN */
	CALL(le_gatt_write(l, 21, 7, gen, w->handle,
	    (const uint8_t *)"\x01", 1, true));
	run(l);
	discon(l, 0x40, 0x13);
	run(l);
	ATF_CHECK_EQ(count_done(21), 1);
	for (i = 0; i < (size_t)nevs; i++)
		if (evs[i].kind == ENGINE_DONE && evs[i].req == 21)
			ATF_CHECK_EQ(evs[i].error, ENOTCONN);
	le_free(l);
}

ATF_TC_WITHOUT_HEAD(gatt_not_connected);
ATF_TC_BODY(gatt_not_connected, tc)
{
	struct le *l;
	size_t n;
	uint32_t gen;

	simmouse();
	l = start();
	CALL(le_gatt_list(l, 3, 7));
	run(l);
	ev_done(3, ENOTCONN);
	CALL(le_gatt_read(l, 4, 7, 1, 1));
	run(l);
	ev_done(4, ENOTCONN);
	CALL(le_gatt_write(l, 5, 7, 1, 1, (const uint8_t *)"\x01", 1, true));
	run(l);
	ev_done(5, ENOTCONN);
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) == NULL);
	no_more_events();
	le_free(l);
}

/* The link drops during the discovery: the list ends, nothing kept. */
ATF_TC_WITHOUT_HEAD(gatt_list_dropped);
ATF_TC_BODY(gatt_list_dropped, tc)
{
	struct le *l;
	uint16_t long_vh;
	int i;

	l = linked_unpaired(&long_vh);
	CALL(le_gatt_list(l, 3, 7));
	gatt_pump(l, 3);			/* part of the way */
	discon(l, 0x40, 0x13);
	run(l);
	ATF_CHECK_EQ(count_done(3), 1);
	ATF_CHECK_EQ(count_kind(ENGINE_DISCONNECTED), 1);
	for (i = 0; i < nevs; i++)
		if (evs[i].kind == ENGINE_DONE && evs[i].req == 3)
			ATF_CHECK_EQ(evs[i].error, ENOTCONN);
	le_free(l);
}

/* --- Watches (task F6b2b, D201) --- */

/* A notification (0x1b) or indication (0x1d) from the device. */
static void
value_from_dev(uint8_t op, uint16_t handle, const void *v, size_t len)
{
	uint8_t p[64];

	p[0] = op;		/* Part F 3.4.7.1, 3.4.7.2 */
	le16enc(p + 1, handle);
	memcpy(p + 3, v, len);
	ATF_REQUIRE_EQ(send(att_peer, p, 3 + len, 0), (ssize_t)(3 + len));
}

/* The next event: handle's value v, len octets. */
static void
ev_value(uint16_t handle, const void *v, size_t len)
{
	const struct engine_event *e = ev(ENGINE_GATT_NOTIFY);

	if (e != NULL) {
		ATF_CHECK_EQ(e->dev, 7);
		ATF_CHECK_EQ(e->code, handle);
		ATF_CHECK_EQ(e->report.len, len);
		ATF_CHECK(memcmp(e->report.data, v, len) == 0);
	}
}

/* The CCC that follows value handle h, as the device holds it. */
static uint16_t
ccc_of(uint16_t h)
{
	struct sattr *a = simdev_find(h + 1);

	ATF_REQUIRE(a != NULL && a->type == GATT_UUID_CCC);
	return (a->len == 2 ? le16dec(a->value) : 0xffff);
}

ATF_TC_WITHOUT_HEAD(gatt_watch);
ATF_TC_BODY(gatt_watch, tc)
{
	const struct engine_attr *a;
	struct sattr *svc, *n1, *i1, *both, *nocc, *rd, *refused;
	uint32_t gen;
	size_t n, i;
	struct le *l;
	int before;

	simmouse();
	svc = simdev_service("\xf0\xff", 2);
	n1 = simdev_characteristic(GATT_PROP_NOTIFY, 0xfff1, NULL, "\0", 1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	i1 = simdev_characteristic(GATT_PROP_INDICATE, 0xfff2, NULL, "\0", 1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	both = simdev_characteristic(GATT_PROP_NOTIFY | GATT_PROP_INDICATE,
	    0xfff3, NULL, "\0", 1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	nocc = simdev_characteristic(GATT_PROP_NOTIFY, 0xfff4, NULL, "\0", 1);
	rd = simdev_characteristic(GATT_PROP_READ, 0xfff5, NULL, "\0", 1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	refused = simdev_characteristic(GATT_PROP_NOTIFY, 0xfff6, NULL, "\0",
	    1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2);	/* the device refuses */
	simdev_end_service(svc);
	l = link_unpaired();
	CALL(le_gatt_list(l, 3, 7));
	gatt_pump(l, -1);
	ev_done(3, 0);
	ATF_REQUIRE((a = le_gatt_attrs(l, 7, &n, &gen)) != NULL);

	/* Notify: the CCC written 01 00, done once the device takes it */
	CALL(le_gatt_watch(l, 4, 7, gen, n1->handle, true));
	run(l);
	no_more_events();
	gatt_pump(l, -1);
	ev_done(4, 0);
	ATF_CHECK_EQ(ccc_of(n1->handle), 0x0001);
	before = nanswered;
	CALL(le_gatt_watch(l, 5, 7, gen, n1->handle, true));
	gatt_pump(l, -1);
	ev_done(5, 0);			/* watched already: nothing sent */
	ATF_CHECK_EQ(nanswered, before);
	value_from_dev(0x1b, n1->handle, "\xaa\xbb", 2);
	gatt_pump(l, -1);
	ev_value(n1->handle, "\xaa\xbb", 2);
	value_from_dev(0x1b, n1->handle, "", 0);	/* an empty value */
	gatt_pump(l, -1);
	ev_value(n1->handle, "", 0);

	/* Indicate: 02 00, and each indication confirmed */
	CALL(le_gatt_watch(l, 6, 7, gen, i1->handle, true));
	gatt_pump(l, -1);
	ev_done(6, 0);
	ATF_CHECK_EQ(ccc_of(i1->handle), 0x0002);
	value_from_dev(0x1d, i1->handle, "\x07", 1);
	gatt_pump(l, -1);
	ev_value(i1->handle, "\x07", 1);
	ATF_CHECK_EQ(S.ncfm, 1);

	/* Both: Notify chosen (Part G 3.3.3.3) */
	CALL(le_gatt_watch(l, 7, 7, gen, both->handle, true));
	gatt_pump(l, -1);
	ev_done(7, 0);
	ATF_CHECK_EQ(ccc_of(both->handle), 0x0001);
	no_more_events();

	/* Refused: no CCC, no property, a descriptor, a service, HID */
	CALL(le_gatt_watch(l, 8, 7, gen, nocc->handle, true));
	CALL(le_gatt_watch(l, 9, 7, gen, rd->handle, true));
	CALL(le_gatt_watch(l, 10, 7, gen, n1->handle + 1, true));
	CALL(le_gatt_watch(l, 11, 7, gen, svc->handle, true));
	for (i = 0; i < n && !(a[i].hid && a[i].type ==
	    ENGINE_ATTR_CHARACTERISTIC && (a[i].props & GATT_PROP_NOTIFY)); i++)
		;
	ATF_REQUIRE(i < n);		/* an Input Report */
	CALL(le_gatt_watch(l, 12, 7, gen, a[i].handle, true));
	/* Another generation; a declaration, which is no handle listed */
	CALL(le_gatt_watch(l, 13, 7, gen + 1, n1->handle, true));
	CALL(le_gatt_watch(l, 14, 7, gen, n1->handle - 1, true));
	run(l);
	ev_done(8, EPERM);
	ev_done(9, EPERM);
	ev_done(10, EPERM);
	ev_done(11, EPERM);
	ev_done(12, EPERM);
	ev_done(13, ESTALE);
	ev_done(14, ENOENT);
	no_more_events();
	ATF_CHECK_EQ(ccc_of(rd->handle), 0);	/* nothing was written */

	/* The device refuses the CCC write: its error, the slot let go */
	for (i = 0; i < 2; i++) {
		const struct engine_event *e;

		CALL(le_gatt_watch(l, 15, 7, gen, refused->handle, true));
		gatt_pump(l, -1);
		if ((e = ev(ENGINE_DONE)) != NULL) {
			ATF_CHECK_EQ(e->req, 15);
			ATF_CHECK_EQ(e->error, EIO);
			ATF_CHECK_EQ(e->reason, 0x03);
		}
	}
	value_from_dev(0x1b, refused->handle, "\x01", 1);
	gatt_pump(l, -1);
	no_more_events();

	/* Off: 00 00, values no longer passed on; off again is fine */
	CALL(le_gatt_watch(l, 16, 7, gen, n1->handle, false));
	run(l);
	ev_done(16, 0);
	gatt_pump(l, -1);
	ATF_CHECK_EQ(ccc_of(n1->handle), 0);
	value_from_dev(0x1b, n1->handle, "\x01", 1);
	gatt_pump(l, -1);
	CALL(le_gatt_watch(l, 17, 7, gen, n1->handle, false));
	run(l);
	ev_done(17, 0);
	no_more_events();

	/* Two requests while the write waits: one write, both answered */
	before = nanswered;
	CALL(le_gatt_watch(l, 18, 7, gen, n1->handle, true));
	CALL(le_gatt_watch(l, 19, 7, gen, n1->handle, true));
	run(l);
	no_more_events();
	gatt_pump(l, -1);
	ev_done(18, 0);
	ev_done(19, 0);
	ATF_CHECK_EQ(nanswered, before + 1);
	ATF_CHECK_EQ(ccc_of(n1->handle), 0x0001);

	/* Off while the write waits: ECANCELED, and 00 00 in the end */
	CALL(le_gatt_watch(l, 20, 7, gen, i1->handle, false));
	gatt_pump(l, -1);
	ev_done(20, 0);
	CALL(le_gatt_watch(l, 21, 7, gen, i1->handle, true));
	run(l);
	CALL(le_gatt_watch(l, 22, 7, gen, i1->handle, false));
	run(l);
	ev_done(21, ECANCELED);
	ev_done(22, 0);
	gatt_pump(l, -1);
	no_more_events();
	ATF_CHECK_EQ(ccc_of(i1->handle), 0);
	value_from_dev(0x1d, i1->handle, "\x01", 1);
	gatt_pump(l, -1);
	no_more_events();
	CALL(le_gatt_watch(l, 23, 7, gen, i1->handle, true));
	gatt_pump(l, -1);
	ev_done(23, 0);			/* its slot was let go */
	ATF_CHECK_EQ(ccc_of(i1->handle), 0x0002);

	/* The link drops while a write waits: ENOTCONN, nothing more */
	CALL(le_gatt_watch(l, 24, 7, gen, both->handle, false));
	run(l);
	ev_done(24, 0);
	CALL(le_gatt_watch(l, 25, 7, gen, both->handle, true));
	run(l);
	discon(l, 0x40, 0x13);
	run(l);
	ATF_CHECK_EQ(count_done(25), 1);
	for (i = 0; i < (size_t)nevs; i++)
		if (evs[i].kind == ENGINE_DONE && evs[i].req == 25)
			ATF_CHECK_EQ(evs[i].error, ENOTCONN);
	ATF_CHECK_EQ(count_kind(ENGINE_GATT_NOTIFY), 3);
	CALL(le_gatt_watch(l, 26, 7, gen, n1->handle, true));
	run(l);
	ATF_CHECK_EQ(count_done(26), 1);	/* ENOTCONN */
	le_free(l);
}

/*
 * The Battery Level, which HOGP watches too: one CCC for both, so
 * nothing is written for the watch, and its off leaves HOGP's on.
 */
ATF_TC_WITHOUT_HEAD(gatt_watch_hogp);
ATF_TC_BODY(gatt_watch_hogp, tc)
{
	const struct engine_attr *a;
	const struct engine_event *e;
	uint16_t bat = 0;
	uint32_t gen;
	size_t n, i;
	struct le *l;
	int before;

	simmouse();
	l = secured_mouse();
	gatt_pump(l, -1);
	CALL(le_gatt_list(l, 3, 7));
	gatt_pump(l, -1);
	ATF_REQUIRE((a = le_gatt_attrs(l, 7, &n, &gen)) != NULL);
	for (i = 0; i < n; i++)
		if (a[i].type == ENGINE_ATTR_CHARACTERISTIC &&
		    uuid16_of(&a[i]) == 0x2a19)
			bat = a[i].handle;
	ATF_REQUIRE(bat != 0);
	ATF_CHECK_EQ(ccc_of(bat), 0x0001);	/* HOGP's */
	ev_next = nevs;				/* HOGP's events, the list */
	before = nanswered;
	CALL(le_gatt_watch(l, 4, 7, gen, bat, true));
	gatt_pump(l, -1);
	ev_done(4, 0);
	ATF_CHECK_EQ(nanswered, before);	/* nothing written */
	value_from_dev(0x1b, bat, "\x42", 1);
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_BATTERY)) != NULL)
		ATF_CHECK_EQ(e->code, 0x42);
	ev_value(bat, "\x42", 1);
	CALL(le_gatt_watch(l, 5, 7, gen, bat, false));
	gatt_pump(l, -1);
	ev_done(5, 0);
	ATF_CHECK_EQ(nanswered, before);	/* HOGP still wants it */
	ATF_CHECK_EQ(ccc_of(bat), 0x0001);
	value_from_dev(0x1b, bat, "\x41", 1);
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_BATTERY)) != NULL)
		ATF_CHECK_EQ(e->code, 0x41);
	no_more_events();
	le_free(l);
}

/* LE_WATCHES_MAX handles at once; one more is EBUSY until one goes. */
ATF_TC_WITHOUT_HEAD(gatt_watch_slots);
ATF_TC_BODY(gatt_watch_slots, tc)
{
	struct sattr *svc, *c[LE_WATCHES_MAX + 1];
	const struct engine_attr *a;
	uint32_t gen;
	size_t n;
	struct le *l;
	int i;

	simdev_reset();
	svc = simdev_service("\xf0\xff", 2);
	for (i = 0; i <= LE_WATCHES_MAX; i++) {
		c[i] = simdev_characteristic(GATT_PROP_NOTIFY,
		    (uint16_t)(0xff00 + i), NULL, "\0", 1);
		simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	}
	simdev_end_service(svc);
	l = link_unpaired();
	CALL(le_gatt_list(l, 3, 7));
	gatt_pump(l, -1);
	ev_done(3, 0);
	ATF_REQUIRE((a = le_gatt_attrs(l, 7, &n, &gen)) != NULL);
	for (i = 0; i < LE_WATCHES_MAX; i++)
		CALL(le_gatt_watch(l, 10 + i, 7, gen, c[i]->handle, true));
	ATF_CHECK_EQ(le_gatt_watch(l, 9, 7, gen, c[LE_WATCHES_MAX]->handle,
	    true), EBUSY);
	/* Four requests may wait for one write; a fifth is EBUSY */
	for (i = 0; i < 3; i++)
		CALL(le_gatt_watch(l, 40 + i, 7, gen, c[0]->handle, true));
	ATF_CHECK_EQ(le_gatt_watch(l, 43, 7, gen, c[0]->handle, true),
	    EBUSY);
	gatt_pump(l, -1);
	for (i = 0; i < LE_WATCHES_MAX; i++)
		ATF_CHECK_EQ(count_done(10 + i), 1);
	for (i = 0; i < 3; i++)
		ATF_CHECK_EQ(count_done(40 + i), 1);
	ATF_CHECK_EQ(count_done(9), 0);
	ATF_CHECK_EQ(count_done(43), 0);
	ATF_CHECK_EQ(le_gatt_watch(l, 9, 7, gen, c[LE_WATCHES_MAX]->handle,
	    true), EBUSY);
	CALL(le_gatt_watch(l, 50, 7, gen, c[3]->handle, false));
	CALL(le_gatt_watch(l, 51, 7, gen, c[LE_WATCHES_MAX]->handle, true));
	gatt_pump(l, -1);
	ATF_CHECK_EQ(count_done(51), 1);
	ATF_CHECK_EQ(ccc_of(c[LE_WATCHES_MAX]->handle), 0x0001);
	ATF_CHECK_EQ(ccc_of(c[3]->handle), 0);
	le_free(l);
}

/* --- Service Changed for clients (task F6b2c, D217) --- */

/* The Service Changed value's handle in the simulated device. */
static uint16_t
sc_vh(void)
{
	struct sattr *a;
	uint16_t h;

	for (h = 1; (a = simdev_find(h)) != NULL; h++)
		if (a->type == 0x2a05)
			return (h);
	ATF_REQUIRE_MSG(0, "no Service Changed");
	return (0);
}

/* The device indicates Service Changed over start to end (Part G 7.1). */
static void
sc_indicate(uint16_t start, uint16_t end)
{
	uint8_t v[4];

	le16enc(v, start);
	le16enc(v + 2, end);
	value_from_dev(0x1d, sc_vh(), v, sizeof(v));
}

/*
 * The simulated mouse, unpaired, with a service (fff0) of two notifying
 * values and another (fff8) with one, all with a CCC.
 */
static struct le *
sc_device(struct sattr **svc1, struct sattr **in1, struct sattr **out1)
{
	struct sattr *svc;

	simmouse();
	*svc1 = simdev_service("\xf0\xff", 2);
	*in1 = simdev_characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY |
	    GATT_PROP_WRITE, 0xfff1, NULL, "\x01", 1);
	(*in1)->writable = 1;
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_characteristic(GATT_PROP_NOTIFY, 0xfff2, NULL, "\0", 1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_end_service(*svc1);
	svc = simdev_service("\xf8\xff", 2);
	*out1 = simdev_characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY,
	    0xfff9, NULL, "\x02", 1);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_end_service(svc);
	return (link_unpaired());
}

static uint32_t
listed(struct le *l, uint32_t req)
{
	uint32_t gen = 0;
	size_t n;

	CALL(le_gatt_list(l, req, 7));
	gatt_pump(l, -1);
	ev_done(req, 0);
	ATF_REQUIRE(le_gatt_attrs(l, 7, &n, &gen) != NULL);
	return (gen);
}

/*
 * Watched only once listed; a change drops the layout and every watch,
 * those in the range without a write, the others turned off; the old
 * generation is stale and a new listing gives a new one.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed);
ATF_TC_BODY(gatt_changed, tc)
{
	struct sattr *svc1, *in1, *out1;
	uint32_t gen, gen2;
	size_t n;
	struct le *l;
	int cfm;

	l = sc_device(&svc1, &in1, &out1);
	gatt_pump(l, -1);
	ATF_CHECK_EQ(ccc_of(sc_vh()), 0);	/* not before a listing */
	gen = listed(l, 3);
	ATF_CHECK_EQ(ccc_of(sc_vh()), 0x0002);	/* indications on */
	CALL(le_gatt_watch(l, 4, 7, gen, in1->handle, true));
	CALL(le_gatt_watch(l, 5, 7, gen, out1->handle, true));
	gatt_pump(l, -1);
	ev_done(4, 0);
	ev_done(5, 0);
	no_more_events();
	cfm = S.ncfm;
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ATF_CHECK_EQ(S.ncfm, cfm + 1);		/* confirmed (Part F 3.4.7.2) */
	if (ev(ENGINE_GATT_CHANGED) != NULL)
		ATF_CHECK_EQ(evs[ev_next - 1].dev, 7);
	no_more_events();
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen2) == NULL);
	ATF_CHECK_EQ(ccc_of(in1->handle), 0x0001);	/* nothing written */
	ATF_CHECK_EQ(ccc_of(out1->handle), 0);		/* turned off */
	/* Nothing more from the dropped watches */
	value_from_dev(0x1b, in1->handle, "\x09", 1);
	value_from_dev(0x1b, out1->handle, "\x09", 1);
	gatt_pump(l, -1);
	no_more_events();
	CALL(le_gatt_read(l, 6, 7, gen, out1->handle));
	CALL(le_gatt_watch(l, 7, 7, gen, out1->handle, true));
	run(l);
	ev_done(6, ESTALE);
	ev_done(7, ESTALE);
	gen2 = listed(l, 8);
	ATF_CHECK(gen2 != gen);
	/* Watched still: a second change is told too */
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	/* Once dropped, another change tells nothing */
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	no_more_events();
	le_free(l);
}

/*
 * Requests waiting when the change comes: a read or write in the range
 * ends with ESTALE whatever the device answers, one outside it is
 * answered; a watch's waiting CCC write ends with ESTALE, after the
 * change is told, and its late answer changes nothing.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed_waiting);
ATF_TC_BODY(gatt_changed_waiting, tc)
{
	const struct engine_event *e;
	struct sattr *svc1, *in1, *out1;
	uint32_t gen;
	struct le *l;

	l = sc_device(&svc1, &in1, &out1);
	gen = listed(l, 3);
	CALL(le_gatt_read(l, 4, 7, gen, in1->handle));
	run(l);				/* sent, not answered */
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	ev_done(4, ESTALE);
	no_more_events();

	gen = listed(l, 5);
	CALL(le_gatt_read(l, 6, 7, gen, out1->handle));
	run(l);
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	if ((e = ev(ENGINE_GATT_VALUE)) != NULL)
		ATF_CHECK(e->req == 6 && e->report.len == 1 &&
		    e->report.data[0] == 0x02);
	ev_done(6, 0);
	no_more_events();

	gen = listed(l, 7);
	CALL(le_gatt_write(l, 8, 7, gen, in1->handle, "\x05", 1, true));
	run(l);
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	ev_done(8, ESTALE);		/* written, as it happens */
	ATF_CHECK_EQ(in1->value[0], 0x05);
	no_more_events();

	gen = listed(l, 9);
	CALL(le_gatt_watch(l, 10, 7, gen, out1->handle, true));
	CALL(le_gatt_watch(l, 11, 7, gen, out1->handle, true));
	run(l);
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	ev_done(10, ESTALE);
	ev_done(11, ESTALE);
	no_more_events();
	/* The slot is free again once its write was answered */
	gen = listed(l, 12);
	CALL(le_gatt_watch(l, 13, 7, gen, out1->handle, true));
	gatt_pump(l, -1);
	ev_done(13, 0);
	le_free(l);
}

/* A change during a discovery has it run again; one answer, all new. */
ATF_TC_WITHOUT_HEAD(gatt_changed_discovering);
ATF_TC_BODY(gatt_changed_discovering, tc)
{
	struct sattr *svc1, *in1, *out1;
	uint32_t gen, gen2;
	struct le *l;
	size_t n;
	int before, whole;

	/* Ranges without the Service Changed handle, which stays watched */
	l = sc_device(&svc1, &in1, &out1);
	gen = listed(l, 3);
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	before = nanswered;
	gen2 = listed(l, 4);
	whole = nanswered - before;	/* one discovery's requests */
	ATF_REQUIRE(whole > 4);
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);

	before = nanswered;
	CALL(le_gatt_list(l, 5, 7));
	CALL(le_gatt_list(l, 6, 7));
	gatt_pump(l, nanswered + 3);	/* part of the way */
	sc_indicate(svc1->handle, svc1->group_end);
	gatt_pump(l, -1);
	ATF_CHECK_EQ(count_done(5), 1);
	ATF_CHECK_EQ(count_done(6), 1);
	ev_done(5, 0);
	ev_done(6, 0);
	no_more_events();		/* nothing to drop: no event */
	/* Started again once the requests out came back, not at the end */
	ATF_CHECK(nanswered - before > whole);
	ATF_CHECK(nanswered - before < 2 * whole);
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) != NULL);
	ATF_CHECK(gen != gen2);
	le_free(l);
}

/*
 * A change over the Service Changed handle itself: that watch is
 * forgotten and set up again by the next listing, with a new write.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed_own_handle);
ATF_TC_BODY(gatt_changed_own_handle, tc)
{
	struct sattr *svc1, *in1, *out1;
	struct le *l;

	l = sc_device(&svc1, &in1, &out1);
	(void)listed(l, 3);
	sc_indicate(sc_vh(), sc_vh());
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	no_more_events();
	ATF_CHECK_EQ(ccc_of(sc_vh()), 0x0002);	/* nothing written */
	simdev_find(sc_vh() + 1)->value[0] = 0;	/* as if reset */
	(void)listed(l, 4);
	ATF_CHECK_EQ(ccc_of(sc_vh()), 0x0002);	/* written again */
	sc_indicate(0x0001, 0xffff);
	gatt_pump(l, -1);
	ev(ENGINE_GATT_CHANGED);
	no_more_events();
	le_free(l);
}

/*
 * Not watched without Service Changed or without its Indicate; without a
 * CCC listened for, nothing written (D219); a bad indication changes
 * nothing.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed_not_watched);
ATF_TC_BODY(gatt_changed_not_watched, tc)
{
	static const uint8_t bad[][5] = {
		{ 3, 0x01, 0x00, 0xff, 0xff },	/* too short */
		{ 5, 0x01, 0x00, 0xff, 0xff },	/* too long */
		{ 4, 0x00, 0x00, 0xff, 0xff },	/* start 0 */
		{ 4, 0x09, 0x00, 0x08, 0x00 },	/* start after end */
	};
	struct sattr *svc, *sc, *svc1, *in1, *out1;
	uint8_t v[5];
	uint32_t gen;
	struct le *l;
	size_t i, n;
	int k;

	for (k = 0; k < 3; k++) {
		simdev_reset();
		svc = simdev_service("\x01\x18", 2);
		/* 0: another UUID; 1: no Indicate; 2: no CCC */
		sc = simdev_characteristic(k == 1 ? GATT_PROP_READ :
		    GATT_PROP_INDICATE, k == 0 ? 0x2aff : 0x2a05, NULL,
		    "\0\0\0\0", 4);
		if (k != 2)
			simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
		simdev_end_service(svc);
		l = link_unpaired();
		(void)listed(l, 3);
		if (k != 2)
			ATF_CHECK_EQ(ccc_of(sc->handle), 0);
		ATF_CHECK(S.last[0] != 0x12);	/* nothing written */
		value_from_dev(0x1d, sc->handle, "\x01\x00\xff\xff", 4);
		gatt_pump(l, -1);
		if (k == 2) {
			ev(ENGINE_GATT_CHANGED);
			ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) == NULL);
		} else
			ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) != NULL);
		no_more_events();
		le_free(l);
	}

	l = sc_device(&svc1, &in1, &out1);
	(void)listed(l, 3);
	for (i = 0; i < nitems(bad); i++) {
		memcpy(v, bad[i] + 1, 4);
		v[4] = 0;
		value_from_dev(0x1d, sc_vh(), v, bad[i][0]);
		gatt_pump(l, -1);
		no_more_events();
		ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) != NULL);
	}
	/* A notification is not an indication (Part G 7.1) */
	value_from_dev(0x1b, sc_vh(), "\x01\x00\xff\xff", 4);
	gatt_pump(l, -1);
	no_more_events();
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) != NULL);
	le_free(l);
}

/*
 * A HID device: the listing shares HOGP's Service Changed subscription,
 * with no write; a change drops the clients' layout and HOGP finds its
 * services again.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed_hogp);
ATF_TC_BODY(gatt_changed_hogp, tc)
{
	uint32_t gen;
	struct le *l;
	size_t n;
	int before;

	simmouse();
	l = secured_mouse();
	gatt_pump(l, -1);
	ATF_CHECK_EQ(ccc_of(sc_vh()), 0x0002);	/* HOGP's */
	CALL(le_gatt_list(l, 3, 7));
	ev_next = nevs;				/* HOGP's events */
	before = nanswered;
	gatt_pump(l, -1);
	ATF_REQUIRE(le_gatt_attrs(l, 7, &n, &gen) != NULL);
	ATF_CHECK_EQ(count_done(3), 1);
	ev_next = nevs;
	before = nanswered;
	sc_indicate(0x0001, 0xffff);
	gatt_pump(l, -1);
	ATF_CHECK_EQ(count_kind(ENGINE_GATT_CHANGED), 1);
	ATF_CHECK(le_gatt_attrs(l, 7, &n, &gen) == NULL);
	ATF_CHECK(nanswered > before);		/* HOGP found again */
	ATF_CHECK(count_kind(ENGINE_HID_READY) >= 2);
	le_free(l);
}

static void
notify_le(uint16_t handle, const uint8_t *v, size_t len)
{
	uint8_t p[64];

	p[0] = 0x1b;		/* Handle Value Notification, Part F 3.4.7.1 */
	le16enc(p + 1, handle);
	memcpy(p + 3, v, len);
	ATF_REQUIRE_EQ(send(att_peer, p, 3 + len, 0), (ssize_t)(3 + len));
}

/* The mouse: one service announced, then ready; reports both ways. */
ATF_TC_WITHOUT_HEAD(hid_mouse);
ATF_TC_BODY(hid_mouse, tc)
{
	static const uint8_t move[3] = { 1, 2, 3 }, led[2] = { 2, 1 };
	const struct engine_event *e;
	uint8_t q[64];
	struct le *l;
	int full;

	simmouse();
	l = secured_mouse();
	no_more_events();
	gatt_pump(l, -1);
	full = nanswered;
	ATF_CHECK(full > 10);
	if ((e = ev(ENGINE_HID_SERVICE)) != NULL) {
		ATF_CHECK_EQ(e->dev, 7);
		ATF_CHECK_EQ(e->hid.index, 0);
		ATF_CHECK_EQ(e->hid.map_len, sizeof(map));
		ATF_CHECK(memcmp(e->hid.map, map, sizeof(map)) == 0);
		/* The PnP ID as the mouse gives it: 02 3512 22aa 0001 */
		ATF_CHECK(e->hid.has_pnp && e->hid.vendor_source == 2 &&
		    e->hid.vendor == 0x1235 && e->hid.product == 0xaa22 &&
		    e->hid.version == 0x0001);
		/* HID Information 01 01 00 03 */
		ATF_CHECK(e->hid.bcd_hid == 0x0101 && e->hid.country == 0 &&
		    e->hid.flags == 3);
		ATF_CHECK(e->hid.ninput == 4 && e->hid.noutput == 1);
	}
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK(e->dev == 7 && e->error == 0);
	no_more_events();
	/* An input report: Report ID 2, then the data. */
	notify_le(h_report[0], move, sizeof(move));
	run(l);
	if ((e = ev(ENGINE_HID_REPORT)) != NULL) {
		ATF_CHECK(e->dev == 7 && e->report.index == 0);
		ATF_CHECK_EQ(e->report.len, 4);
		ATF_CHECK(e->report.data[0] == 2 &&
		    memcmp(e->report.data + 1, move, 3) == 0);
	}
	no_more_events();
	/* An output report to Report ID 2, the mouse's only one. */
	CALL(ATF_CHECK_EQ(le_hid_send(l, 5, 7, 0, led, sizeof(led)), 0));
	gatt_pump(l, -1);
	ev_done(5, 0);
	ATF_CHECK_EQ(S.db[h_report[4] - 1].value[0], 1);
	CALL(le_hid_send(l, 6, 99, 0, led, sizeof(led)));
	run(l);
	ev_done(6, ENOTCONN);
	ATF_CHECK_EQ(le_hid_send(l, 7, 7, 0, led, 0), EINVAL);
	ATF_CHECK_EQ(le_hid_send(l, 7, 7, -1, led, 2), EINVAL);
	ATF_CHECK_EQ(le_hid_send(l, 7, 7, 0, NULL, 2), EINVAL);
	no_more_events();
	discon(l, 0x40, 0x13);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	/* Nothing is sent on a link that has gone, not even CCC writes. */
	ATF_CHECK(recv(att_peer, q, sizeof(q), MSG_DONTWAIT) <= 0);
	le_free(l);
}

static int	count_kind(enum engine_event_kind kind);

/* The same mouse again on link handle, secured from its key. */
static void
secured_again(struct le *l, uint32_t req, uint16_t handle)
{
	int i;

	CALL(le_connect(l, req, &mouse));
	for (i = nchans - 1; i >= 0; i--)
		if (chans[i].channel == PRIV_CHANNEL_ATT)
			break;
	ATF_REQUIRE(i >= 0);
	att_peer = chans[i].other;
	nanswered = 0;
	le_conn(l, handle, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	cmd(OP_ENC, NULL);
	status_ev(l, OP_ENC, 0);
	enc_change(l, handle, 0, 1);
	ev(ENGINE_SECURED);
	ev_done(req, 0);
}

/*
 * Task F4b (D147): the cache made after the first discovery and told;
 * used at the next connection with nothing read; one the daemon gives
 * checked once against the device; one that is not a cache dropped,
 * told, and made again.
 */
ATF_TC_WITHOUT_HEAD(hid_cache);
ATF_TC_BODY(hid_cache, tc)
{
	static uint8_t buf[ENGINE_CACHE_MAX], got[ENGINE_CACHE_MAX];
	const struct engine_event *e;
	struct le *l;
	size_t len;
	int full;

	simmouse();
	l = secured_mouse();
	gatt_pump(l, -1);
	full = nanswered;
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	ATF_CHECK_EQ(1, count_kind(ENGINE_CACHE));
	if ((e = ev(ENGINE_CACHE)) != NULL)
		ATF_CHECK_EQ(7, e->dev);
	ATF_REQUIRE((len = le_cache_get(l, 7, buf)) > 0);
	ATF_CHECK_EQ(0, le_cache_get(l, 8, got));
	discon(l, 0x40, 0x13);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	/* Made in this run: used, not checked; only the writes */
	secured_again(l, 3, 0x41);
	gatt_pump(l, -1);
	/* With the battery's read and CCC write (task F6a) */
	ATF_CHECK_MSG(nanswered == 7, "%d requests, %d at first", nanswered,
	    full);
	if ((e = ev(ENGINE_HID_SERVICE)) != NULL)
		ATF_CHECK(e->hid.map_len == sizeof(map) &&
		    memcmp(e->hid.map, map, sizeof(map)) == 0 &&
		    e->hid.ninput == 4 && e->hid.vendor == 0x1235);
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK_EQ(0, e->error);
	ATF_CHECK_EQ(1, count_kind(ENGINE_CACHE));
	discon(l, 0x41, 0x13);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	/* Given by the daemon: checked once, then trusted */
	ATF_CHECK_EQ(0, le_cache_set(l, 7, buf, len));
	secured_again(l, 4, 0x42);
	gatt_pump(l, -1);
	ATF_CHECK_MSG(nanswered > 7, "%d requests", nanswered);
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	ATF_CHECK_EQ(1, count_kind(ENGINE_CACHE));
	discon(l, 0x42, 0x13);
	ev(ENGINE_DISCONNECTED);
	secured_again(l, 5, 0x43);
	gatt_pump(l, -1);
	ATF_CHECK_MSG(nanswered == 7, "%d requests", nanswered);
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	discon(l, 0x43, 0x13);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	/* Not a cache: dropped and told, discovered, made and told again */
	ATF_CHECK_EQ(0, le_cache_set(l, 7, (const uint8_t *)"junk", 4));
	secured_again(l, 6, 0x44);
	gatt_pump(l, -1);
	/* The first, at "secured", was passed over by secured_again() */
	ATF_CHECK_EQ(3, count_kind(ENGINE_CACHE));
	ATF_CHECK(nanswered > 10);
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	ev(ENGINE_CACHE);
	ATF_CHECK_EQ(len, le_cache_get(l, 7, got));
	ATF_CHECK(memcmp(buf, got, len) == 0);
	/* Taken away; what cannot be given */
	ATF_CHECK_EQ(0, le_cache_set(l, 7, NULL, 0));
	ATF_CHECK_EQ(0, le_cache_get(l, 7, got));
	ATF_CHECK_EQ(-1, le_cache_set(l, 0, buf, len));
	ATF_CHECK_EQ(-1, le_cache_set(l, 7, buf, ENGINE_CACHE_MAX + 1));
	discon(l, 0x44, 0x13);
	ev(ENGINE_DISCONNECTED);
	no_more_events();
	le_free(l);
}

/* A device without a key gets no cache (D146). */
ATF_TC_WITHOUT_HEAD(hid_cache_unpaired);
ATF_TC_BODY(hid_cache_unpaired, tc)
{
	uint8_t got[ENGINE_CACHE_MAX];
	struct engine_device d = nokey();
	struct le *l;

	simmouse();
	l = start();
	CALL(le_connect(l, 2, &d));
	{
		int i;

		for (i = nchans - 1; i >= 0; i--)
			if (chans[i].channel == PRIV_CHANNEL_ATT)
				break;
		ATF_REQUIRE(i >= 0);
		att_peer = chans[i].other;
	}
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	gatt_pump(l, -1);
	ATF_CHECK_EQ(0, count_kind(ENGINE_CACHE));
	ATF_CHECK_EQ(0, le_cache_get(l, d.dev, got));
	le_free(l);
}

/* Paired, then HID, with no reconnect in between. */
ATF_TC_WITHOUT_HEAD(hid_after_pairing);
ATF_TC_BODY(hid_after_pairing, tc)
{
	struct engine_device d = nokey();
	struct le *l;

	simmouse();
	l = pair_begin(&d, LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1, true);
	att_peer = chans[1].other;
	nanswered = 0;
	pump(l);
	ev(ENGINE_NEEDS_AGREEMENT);
	CALL(le_answer(l, 2, true));
	pump(l);
	check_paired(2, 1, 0);
	no_more_events();
	gatt_pump(l, -1);
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	no_more_events();
	le_free(l);
	smp_peer_free();
}

/* No HID before the link is secured, nor on a link with no key. */
ATF_TC_WITHOUT_HEAD(hid_needs_security);
ATF_TC_BODY(hid_needs_security, tc)
{
	struct engine_device d = nokey();
	uint8_t q[8];
	struct le *l;

	simmouse();
	l = start();
	CALL(le_connect(l, 2, &d));
	run(l);
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	ev(ENGINE_CONNECTED);
	ev_done(2, 0);
	ATF_CHECK(recv(chans[1].other, q, sizeof(q), MSG_DONTWAIT) < 0);
	no_more_events();
	le_free(l);
}

/* Two HID Services: two indexes; none at all; a device that goes quiet. */
ATF_TC_WITHOUT_HEAD(hid_services);
ATF_TC_BODY(hid_services, tc)
{
	static const uint8_t led[2] = { 2, 1 };
	const struct engine_event *e;
	struct sattr *svc;
	struct le *l;
	uint16_t out0;
	int i;

	simdev_reset();
	simmouse_hid_service(0);
	out0 = h_report[4];
	simmouse_hid_service(0);
	l = secured_mouse();
	gatt_pump(l, -1);
	for (i = 0; i < 2; i++)
		if ((e = ev(ENGINE_HID_SERVICE)) != NULL)
			ATF_CHECK(e->hid.index == i && e->hid.ninput == 4);
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK_EQ(e->error, 0);
	no_more_events();
	/* An output report goes to the service it names. */
	CALL(le_hid_send(l, 5, 7, 1, led, sizeof(led)));
	gatt_pump(l, -1);
	ev_done(5, 0);
	ATF_CHECK_EQ(S.db[h_report[4] - 1].value[0], 1);
	ATF_CHECK_EQ(S.db[out0 - 1].value[0], 0);
	no_more_events();
	le_free(l);

	/* The first service cannot be used: only index 1 is announced. */
	simdev_reset();
	simmouse_hid_service(0);
	S.db[h_map - 1].read_error = 0x02;	/* Read Not Permitted */
	simmouse_hid_service(0);
	l = secured_mouse();
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_HID_SERVICE)) != NULL)
		ATF_CHECK_EQ(e->hid.index, 1);
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK_EQ(e->error, 0);
	no_more_events();
	le_free(l);

	simdev_reset();
	svc = simdev_service("\x0f\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a19, NULL, "\x55", 1);
	simdev_end_service(svc);
	l = secured_mouse();
	gatt_pump(l, -1);
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK_EQ(e->error, ENOENT);
	/* A setup that failed takes no output reports. */
	CALL(le_hid_send(l, 5, 7, 0, led, sizeof(led)));
	run(l);
	ev_done(5, ENOTCONN);
	no_more_events();
	le_free(l);

	/* After three answers, nothing: the ATT timer (Part F, 3.3.3). */
	simmouse();
	l = secured_mouse();
	gatt_pump(l, 3);
	no_more_events();
	now_s += GATT_TIMEOUT - 1;
	run(l);
	no_more_events();
	now_s += 1;
	run(l);
	if ((e = ev(ENGINE_HID_READY)) != NULL)
		ATF_CHECK_EQ(e->error, ETIMEDOUT);
	no_more_events();
	le_free(l);
}

/* The link drops after each request of the setup: only DISCONNECTED. */
ATF_TC_WITHOUT_HEAD(hid_drops);
ATF_TC_BODY(hid_drops, tc)
{
	static const uint8_t move[3] = { 1, 2, 3 };
	struct le *l;
	int full, ready, k;

	simmouse();
	l = secured_mouse();
	gatt_pump(l, -1);
	full = nanswered;
	le_free(l);
	/*
	 * The setup is the answers until HID_SERVICE: the Service Changed
	 * and battery writes and the battery read come after it (task S1).
	 */
	simmouse();
	l = secured_mouse();
	for (ready = 0; ready < full && ev_next == nevs; )
		gatt_pump(l, ++ready);
	ATF_REQUIRE(ev_next < nevs);
	ATF_CHECK_EQ(full - 3, ready);
	le_free(l);
	for (k = 0; k < ready; k++) {
		simmouse();
		l = secured_mouse();
		gatt_pump(l, k);
		/* A report before setup is over is not passed on. */
		notify_le(h_report[0], move, sizeof(move));
		run(l);
		no_more_events();
		discon(l, 0x40, 0x08);
		ev(ENGINE_DISCONNECTED);
		no_more_events();
		ATF_CHECK(!chan_open(&chans[0]) && !chan_open(&chans[1]));
		le_free(l);
		no_more_events();
	}
}

/*
 * Ending a link (K148, K149): what waits ends with ECANCELED, a link that
 * is up gets an HCI_Disconnect (Vol 4 Part E, 7.1.6), the channels close,
 * and the link's later events are nobody's.
 */
ATF_TC_WITHOUT_HEAD(disconnect);
ATF_TC_BODY(disconnect, tc)
{
	static const uint8_t move[3] = { 1, 2, 3 };
	uint8_t p[16];
	struct le *l;

	/* No link, and a bad device. */
	l = start();
	ATF_CHECK_EQ(le_disconnect(l, 2, 0), EINVAL);
	CALL(ATF_CHECK_EQ(le_disconnect(l, 3, 7), 0));
	run(l);
	ev_done(3, ENOTCONN);
	no_more_events();

	/* While connecting: the connect ends first. */
	CALL(le_connect(l, 4, &mouse));
	ATF_REQUIRE_EQ(nchans, 2);
	CALL(ATF_CHECK_EQ(le_disconnect(l, 5, 7), 0));
	run(l);
	ev_done(4, ECANCELED);
	ev_done(5, 0);
	no_more_events();
	cmd(0, NULL);			/* no handle yet: no Disconnect */
	ATF_CHECK(!chan_open(&chans[0]) && !chan_open(&chans[1]));
	/* The link that was coming is not adopted. */
	le_conn(l, 0x40, 0, 1, mouse.addr, 0);
	run(l);
	no_more_events();
	le_free(l);
	no_more_events();

	/* A secured mouse with HID ready. */
	simmouse();
	l = secured_mouse();
	gatt_pump(l, -1);
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	no_more_events();
	CALL(ATF_CHECK_EQ(le_disconnect(l, 6, 7), 0));
	run(l);
	ev_done(6, 0);
	no_more_events();
	/* Connection_Handle, then Reason: Remote User Terminated (0x13) */
	ATF_REQUIRE_EQ(cmd(OP_DISCON, p), 3);
	ATF_CHECK_EQ(le16dec(p), 0x40);
	ATF_CHECK_EQ(p[2], 0x13);
	status_ev(l, OP_DISCON, 0);
	no_more_events();
	ATF_CHECK(!chan_open(&chans[nchans - 2]) &&
	    !chan_open(&chans[nchans - 1]));
	/* The mouse's end finds the channel closed. */
	ATF_CHECK(send(att_peer, move, sizeof(move), 0) < 0);
	discon(l, 0x40, 0x16);		/* Connection Terminated by Local Host */
	run(l);
	no_more_events();
	/* Connecting again works. */
	CALL(le_connect(l, 8, &mouse));
	le_conn(l, 0x41, 0, 1, mouse.addr, 0);
	ev(ENGINE_CONNECTED);
	no_more_events();
	le_free(l);
}

/* The name our GATT server gives (Vol 3 Part C, 12.1). */
ATF_TC_WITHOUT_HEAD(gap_name);
ATF_TC_BODY(gap_name, tc)
{
	static const uint8_t read_name[3] = { 0x0a, 3, 0 };	/* handle 3 */
	char want[300], host[MAXHOSTNAMELEN], big[ENGINE_NAME_MAX + 2];
	struct engine_device d = nokey();
	uint8_t r[64];
	struct le *l;
	ssize_t n;
	size_t wl;

	ATF_REQUIRE(gethostname(host, sizeof(host)) == 0);
	snprintf(want, sizeof(want), "%s (ubt0)", host);
	l = start();
	CALL(le_connect(l, 2, &d));
	run(l);
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	ATF_REQUIRE_EQ(send(chans[1].other, read_name, 3, 0), 3);
	run(l);
	n = recv(chans[1].other, r, sizeof(r), MSG_DONTWAIT);
	/* Read Response, cut to ATT_MTU - 1 (Part F, 3.4.4.4). */
	wl = MIN(strlen(want), GATT_DEFAULT_MTU - 1);
	ATF_REQUIRE_EQ(n, (ssize_t)(1 + wl));
	ATF_CHECK(r[0] == 0x0b && memcmp(r + 1, want, wl) == 0);
	memset(big, 'x', sizeof(big));
	big[sizeof(big) - 1] = '\0';
	ATF_CHECK_EQ(le_set_name(l, big), EINVAL);
	ATF_CHECK_EQ(le_set_name(l, NULL), EINVAL);
	ATF_CHECK_EQ(le_set_name(l, "Test laptop"), 0);
	/* For links from now on. */
	discon(l, 0x40, 0x13);
	CALL(le_connect(l, 3, &d));
	run(l);
	le_conn(l, 0x41, 0, 1, d.addr, 0);
	ATF_REQUIRE_EQ(send(chans[3].other, read_name, 3, 0), 3);
	run(l);
	n = recv(chans[3].other, r, sizeof(r), MSG_DONTWAIT);
	ATF_REQUIRE_EQ(n, 12);
	ATF_CHECK(memcmp(r + 1, "Test laptop", 11) == 0);
	le_free(l);
}

/* --- Task E7: damaged radio data at every step (D125) --- */

/*
 * How the PDU or event sent at step dmg.at is damaged.  Cut keeps its
 * first arg octets, short does too and sets an HCI event's length octet
 * to match; flip turns over the bits of mask in octet arg; random keeps
 * the length; big pads it with random octets to arg; error puts the
 * caller's error PDU, with mask as its code, in its place; code makes
 * octet 0 arg; drop loses it; twice sends it twice; extra sends arg
 * random octets before it.  random() is seeded for each case, so that a
 * failure can be repeated.
 */
enum dmg_kind { D_CUT, D_SHORT, D_FLIP, D_RANDOM, D_BIG, D_ERROR, D_CODE,
    D_DROP, D_TWICE, D_EXTRA };

static const char *const dmg_name[] = { "cut", "short", "flip", "random",
    "big", "error", "code", "drop", "twice", "extra" };

static struct {
	int		at;		/* the step; -1: none */
	enum dmg_kind	kind;
	size_t		arg;
	uint8_t		mask;
} dmg = { -1, D_CUT, 0, 0 };
static int dmg_seen;			/* steps sent so far */
static size_t dmg_lens[128];		/* each step's length */
static char dmg_ctx[128];		/* the case, for messages */

static void
dmg_set(const char *what, int at, enum dmg_kind kind, size_t arg,
    uint8_t mask)
{
	dmg.at = at;
	dmg.kind = kind;
	dmg.arg = arg;
	dmg.mask = mask;
	dmg_seen = 0;
	srandom((unsigned)(at * 7919 + (int)kind * 104729) +
	    (unsigned)arg * 31 + mask);
	snprintf(dmg_ctx, sizeof(dmg_ctx), "%s, step %d, %s %zu %#x", what,
	    at, dmg_name[kind], arg, mask);
}

/* Sends b through out, damaged if this is the step. */
static void
dmg_send(void (*out)(const uint8_t *, size_t), const uint8_t *b, size_t n,
    const uint8_t *err, size_t errn)
{
	uint8_t d[700], x[700];
	size_t i, m = n;

	ATF_REQUIRE(n <= sizeof(d));
	if (dmg_seen < (int)nitems(dmg_lens))
		dmg_lens[dmg_seen] = n;
	if (dmg_seen++ != dmg.at) {
		out(b, n);
		return;
	}
	memcpy(d, b, n);
	switch (dmg.kind) {
	case D_CUT:
	case D_SHORT:
		m = MIN(dmg.arg, n);
		if (dmg.kind == D_SHORT && m >= 3)
			d[2] = (uint8_t)(m - 3);
		break;
	case D_FLIP:
		if (dmg.arg < n)
			d[dmg.arg] ^= dmg.mask;
		break;
	case D_RANDOM:
		for (i = 0; i < n; i++)
			d[i] = (uint8_t)random();
		break;
	case D_BIG:
		ATF_REQUIRE(dmg.arg <= sizeof(d));
		for (i = n; i < dmg.arg; i++)
			d[i] = (uint8_t)random();
		m = MAX(n, dmg.arg);
		break;
	case D_ERROR:
		if (err == NULL)
			return;
		memcpy(d, err, errn);
		m = errn;
		break;
	case D_CODE:
		d[0] = (uint8_t)dmg.arg;
		break;
	case D_DROP:
		return;
	case D_TWICE:
		out(d, m);
		break;
	case D_EXTRA:
		ATF_REQUIRE(dmg.arg > 0 && dmg.arg <= sizeof(x));
		for (i = 0; i < dmg.arg; i++)
			x[i] = (uint8_t)random();
		out(x, dmg.arg);
		break;
	}
	/* An empty datagram would read as the channel's end, not a PDU. */
	if (m > 0)
		out(d, m);
}

/* Answers what le.c sends the adapter, as a controller would. */
static void
answer_cmds(struct le *l)
{
	uint8_t b[300];
	ssize_t r;
	uint16_t op;

	while ((r = recv(adapter, b, sizeof(b), MSG_DONTWAIT)) >= 4) {
		op = le16dec(b + 1);
		if (op == OP_ENC && r >= 6) {
			status_ev(l, op, 0);
			enc_change(l, le16dec(b + 4), 0, 1);
		} else if (op == OP_DISCON && r >= 6) {
			status_ev(l, op, 0);
			discon(l, le16dec(b + 4), 0x16);
		} else
			complete(l, op, 0);
	}
}

/* Time passes: every timer that waits runs out. */
static void
settle(struct le *l)
{
	now_s += MAX(MAX(GATT_TIMEOUT, LE_PAIRING_TIMEOUT), LE_ENC_TIMEOUT) + 1;
	now_ms += HCI_CMD_TIMEOUT_MS + 1;
	run(l);
	answer_cmds(l);
}

/*
 * After the damage, the device is disconnected, and the same engine
 * connects it again, secures the link and sets HID up fully: request
 * req is the disconnect, req + 1 the connect.
 */
static void
works_again(struct le *l, uint32_t req)
{
	bool done = false, ready = false;
	int i, from;

	dmg.at = -1;
	answer_cmds(l);
	CALL(ATF_CHECK_EQ(le_disconnect(l, req, 7), 0));
	run(l);
	answer_cmds(l);
	discon(l, 0x40, 0x13);	/* the device's end, if le.c had not seen it */
	answer_cmds(l);
	simmouse();
	from = nevs;
	CALL(ATF_CHECK_EQ(le_connect(l, req + 1, &mouse), 0));
	run(l);
	for (i = nchans - 1; i >= 0; i--)
		if (chans[i].channel == PRIV_CHANNEL_ATT)
			break;
	ATF_REQUIRE(i >= 0);
	att_peer = chans[i].other;
	nanswered = 0;
	le_conn(l, 0x41, 0, 1, mouse.addr, 0);
	answer_cmds(l);
	gatt_pump(l, -1);
	for (i = from; i < nevs; i++) {
		if (evs[i].kind == ENGINE_DONE && evs[i].req == req + 1 &&
		    evs[i].error == 0)
			done = true;
		if (evs[i].kind == ENGINE_HID_READY && evs[i].error == 0)
			ready = true;
	}
	ATF_CHECK_MSG(done && ready, "%s: not set up again (connected %d, "
	    "HID %d)", dmg_ctx, done, ready);
}

static bool
test_end(int fd)
{
	int i;

	for (i = 0; i < nchans; i++)
		if (chans[i].other == fd)
			return (true);
	return (fd == adapter);
}

/*
 * After le_free(): each request asked for ended exactly once, nothing
 * else ended, keys came only for a pairing that then succeeded, every
 * other event is about device 7, reports kept to their size, and le.c's
 * descriptors are closed.  Then the test's ends are closed.
 */
static void
check_case(const uint32_t *reqs, int nreqs)
{
	const struct engine_event *e;
	int i, j, k, n;

	for (j = 0; j < nreqs; j++) {
		for (n = i = 0; i < nevs; i++)
			n += evs[i].kind == ENGINE_DONE &&
			    evs[i].req == reqs[j];
		ATF_CHECK_MSG(n == 1, "%s: request %u ended %d times",
		    dmg_ctx, reqs[j], n);
	}
	for (i = 0; i < nevs; i++) {
		e = &evs[i];
		if (e->kind == ENGINE_DONE) {
			for (j = 0; j < nreqs && reqs[j] != e->req; j++)
				;
			ATF_CHECK_MSG(j < nreqs, "%s: request %u ended, not "
			    "asked for", dmg_ctx, e->req);
			continue;
		}
		ATF_CHECK_MSG(e->dev == 7, "%s: event %d about device %u",
		    dmg_ctx, e->kind, e->dev);
		if (e->kind == ENGINE_KEYS) {
			for (k = i + 1; k < nevs; k++)
				if (evs[k].kind == ENGINE_DONE &&
				    evs[k].req == e->req)
					break;
			ATF_CHECK_MSG(k < nevs && evs[k].error == 0,
			    "%s: keys from a pairing that failed", dmg_ctx);
		}
		if (e->kind == ENGINE_HID_REPORT)
			ATF_CHECK_MSG(e->report.len > 0 &&
			    e->report.len <= ENGINE_HID_MAX,
			    "%s: report of %u octets", dmg_ctx, e->report.len);
	}
	for (i = 0; i < nchans; i++)
		if (!test_end(chans[i].fd))
			ATF_CHECK_MSG(!chan_open(&chans[i]),
			    "%s: channel %d left open", dmg_ctx, i);
	ATF_CHECK_MSG(test_end(hci_end) || fcntl(hci_end, F_GETFD) == -1,
	    "%s: the adapter's socket left open", dmg_ctx);
	for (i = 0; i < nchans; i++)
		close(chans[i].other);
	close(adapter);
	adapter = att_peer = peer = -1;
	nchans = 0;
	ev_next = nevs;
}

static const uint32_t four_reqs[] = { 1, 2, 3, 4 };

/* How often request req has ended, or an event of kind come, so far. */
static int
count_done(uint32_t req)
{
	int i, n = 0;

	for (i = 0; i < nevs; i++)
		n += evs[i].kind == ENGINE_DONE && evs[i].req == req;
	return (n);
}

static int
count_kind(enum engine_event_kind kind)
{
	int i, n = 0;

	for (i = 0; i < nevs; i++)
		n += evs[i].kind == kind;
	return (n);
}

/* --- Part 1: ATT --- */

static void
att_out(const uint8_t *b, size_t n)
{
	(void)send(att_peer, b, n, 0);	/* lost once le.c closed it */
}

/* gatt_pump(), the device's answers through dmg_send(). */
static void
dgatt_pump(struct le *l)
{
	uint8_t q[600], r[PDU], err[5];
	ssize_t n;
	size_t len;
	bool moved;

	do {
		moved = false;
		run(l);
		while ((n = recv(att_peer, q, sizeof(q), MSG_DONTWAIT)) > 0) {
			moved = true;
			if ((len = simdev_answer(q, (size_t)n, r)) == 0)
				continue;
			/* ATT_ERROR_RSP, Vol 3 Part F, 3.4.1.1 */
			err[0] = 0x01;
			err[1] = q[0];
			err[2] = n >= 3 ? q[1] : 0;
			err[3] = n >= 3 ? q[2] : 0;
			err[4] = dmg.mask;
			dmg_send(att_out, r, len, err, sizeof(err));
		}
	} while (moved);
}

static void
att_case(int at, enum dmg_kind kind, size_t arg, uint8_t mask)
{
	struct le *l;

	dmg_set("ATT", at, kind, arg, mask);
	simmouse();
	l = secured_mouse();
	dmg_seen = 0;
	dgatt_pump(l);
	settle(l);
	dgatt_pump(l);
	/* The setup ended by itself, or the link did. */
	ATF_CHECK_MSG(count_kind(ENGINE_HID_READY) == 1 ||
	    (count_kind(ENGINE_HID_READY) == 0 &&
	    count_kind(ENGINE_DISCONNECTED) > 0),
	    "%s: HID setup ended %d times by itself", dmg_ctx,
	    count_kind(ENGINE_HID_READY));
	works_again(l, 3);
	le_free(l);
	check_case(four_reqs, nitems(four_reqs));
}

/*
 * Each of the device's answers in a HID setup, damaged in each way: the
 * engine goes on, and sets the mouse up again (D125, parts 1 and 5).
 * Error codes: Vol 3 Part F, 3.4.1.1, Table 3.4, and two reserved.
 */
ATF_TC_WITHOUT_HEAD(damaged_att);
ATF_TC_BODY(damaged_att, tc)
{
	static const uint8_t errs[] = { 0x00, 0x01, 0x05, 0x0e, 0x0f, 0x12,
	    0x80, 0xff };
	static const size_t extra[] = { 1, 3, 23 };
	size_t lens[nitems(dmg_lens)], n, j;
	int full, k, c;

	att_case(-1, D_CUT, 0, 0);
	full = dmg_seen;
	ATF_REQUIRE(full > 10 && full <= (int)nitems(lens));
	memcpy(lens, dmg_lens, sizeof(lens));
	for (k = 0; k < full; k++) {
		n = lens[k];
		for (j = 1; j < n; j++)
			att_case(k, D_CUT, j, 0);
		for (j = 0; j < n; j++) {
			att_case(k, D_FLIP, j, 0xff);
			att_case(k, D_FLIP, j, 0x01);
		}
		for (j = 0; j < 8; j++)
			att_case(k, D_RANDOM, j, 0);
		att_case(k, D_BIG, ATT_MAX_PDU, 0);
		att_case(k, D_BIG, ATT_MAX_PDU + 1, 0);
		att_case(k, D_BIG, 600, 0);
		for (j = 0; j < nitems(errs); j++)
			att_case(k, D_ERROR, 0, errs[j]);
		for (c = 0; c <= 0x1f; c++)
			att_case(k, D_CODE, (size_t)c, 0);
		att_case(k, D_CODE, 0x52, 0);
		att_case(k, D_CODE, 0xd2, 0);
		att_case(k, D_CODE, 0xff, 0);
		att_case(k, D_DROP, 0, 0);
		att_case(k, D_TWICE, 0, 0);
		for (j = 0; j < nitems(extra); j++)
			att_case(k, D_EXTRA, extra[j], 0);
	}
}

/* --- Part 2: SMP --- */

static const struct {
	uint8_t		io;
	int		sc;
	const char	*name;
} pmodes[] = {
	{ LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1, "SMP, Just Works, SC" },
	{ LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0, "SMP, Just Works, legacy" },
	{ LE_PAIRING_IO_KEYBOARD_ONLY, 1, "SMP, passkey, SC" },
	{ LE_PAIRING_IO_KEYBOARD_ONLY, 0, "SMP, passkey, legacy" },
};

/* The device's SMP PDUs, through dmg_send(); error: Pairing Failed. */
static void
smp_dsend(const uint8_t *b, size_t n)
{
	uint8_t err[2] = { LE_PAIRING_PAIRING_FAILED, dmg.mask };

	dmg_send(to_le, b, n, err, sizeof(err));
}

/*
 * pump(), answering any command as answer_cmds() does, the encryption
 * failing if le.c's key is not the device's, and the device seeing only
 * the PDUs smp_peer.c knows.
 */
static void
dpump(struct le *l)
{
	uint8_t b[300];
	ssize_t r;
	uint16_t op;
	bool moved;

	do {
		moved = false;
		run(l);
		while ((r = recv(peer, b, sizeof(b), MSG_DONTWAIT)) > 0) {
			moved = true;
			switch (b[0]) {
			case LE_PAIRING_PAIRING_REQUEST:
			case LE_PAIRING_PAIRING_CONFIRM:
			case LE_PAIRING_PAIRING_RANDOM:
			case LE_PAIRING_PAIRING_FAILED:
			case LE_PAIRING_PAIRING_PUBLIC_KEY:
			case LE_PAIRING_PAIRING_DHKEY_CHECK:
				if (r <= LE_PAIRING_MAX_PDU)
					smp_peer_input(b, (size_t)r);
				break;
			}
		}
		if ((r = recv(adapter, b, sizeof(b), MSG_DONTWAIT)) < 4)
			continue;
		moved = true;
		op = le16dec(b + 1);
		if (op == OP_ENC && r == 4 + 28) {
			status_ev(l, op, 0);
			/* PIN or Key Missing (0x06), Vol 1 Part F, 2.6 */
			if (memcmp(b + 16, smp_peer.expect_key, 16) != 0) {
				enc_change(l, le16dec(b + 4), 0x06, 0);
				continue;
			}
			enc_change(l, le16dec(b + 4), 0, 1);
			smp_peer_distribute();
		} else if (op == OP_DISCON && r >= 6) {
			status_ev(l, op, 0);
			discon(l, le16dec(b + 4), 0x16);
		} else
			complete(l, op, 0);
	} while (moved);
}

static void
smp_case(int mode, int at, enum dmg_kind kind, size_t arg, uint8_t mask)
{
	struct engine_device d = nokey();
	struct le *l;
	int i, from, before;

	dmg_set(pmodes[mode].name, at, kind, arg, mask);
	l = start();
	CALL(ATF_REQUIRE_EQ(le_pair(l, 2, &d, true), 0));
	peer_on(pmodes[mode].io, pmodes[mode].sc);
	smp_peer.send = smp_dsend;
	dmg_seen = 0;
	run(l);
	le_conn(l, 0x40, 0, 1, d.addr, 0);
	/* The user agrees to whatever is asked. */
	for (from = 0;;) {
		before = nevs;
		dpump(l);
		for (i = from; i < nevs; i++)
			if (evs[i].kind == ENGINE_NEEDS_AGREEMENT)
				CALL((void)le_answer(l, evs[i].req, true));
		from = nevs;
		if (nevs == before)
			break;
	}
	settle(l);
	dpump(l);
	ATF_CHECK_MSG(count_done(2) == 1, "%s: the pairing ended %d times by "
	    "itself", dmg_ctx, count_done(2));
	works_again(l, 3);
	le_free(l);
	smp_peer_free();
	check_case(four_reqs, nitems(four_reqs));
}

/*
 * Each of the device's SMP PDUs, in each method, damaged in each way:
 * the engine goes on, and connects the mouse again (D125, parts 2 and
 * 5).  Reasons: Vol 3 Part H, 3.5.5, and two reserved.
 */
ATF_TC_WITHOUT_HEAD(damaged_smp);
ATF_TC_BODY(damaged_smp, tc)
{
	static const uint8_t reasons[] = { 0x00, 0x05, 0x08, 0xff };
	static const size_t extra[] = { 1, 2, 17 };
	size_t lens[nitems(dmg_lens)], n, j;
	int mode, full, k, c;

	for (mode = 0; mode < (int)nitems(pmodes); mode++) {
		smp_case(mode, -1, D_CUT, 0, 0);
		full = dmg_seen;
		ATF_REQUIRE(full >= 3 && full <= (int)nitems(lens));
		memcpy(lens, dmg_lens, sizeof(lens));
		for (k = 0; k < full; k++) {
			n = lens[k];
			for (j = 1; j < n; j++)
				smp_case(mode, k, D_CUT, j, 0);
			for (j = 0; j < n; j++) {
				smp_case(mode, k, D_FLIP, j, 0xff);
				smp_case(mode, k, D_FLIP, j, 0x01);
			}
			for (j = 0; j < 8; j++)
				smp_case(mode, k, D_RANDOM, j, 0);
			smp_case(mode, k, D_BIG, LE_PAIRING_MAX_PDU, 0);
			smp_case(mode, k, D_BIG, LE_PAIRING_MAX_PDU + 1, 0);
			smp_case(mode, k, D_BIG, 300, 0);
			for (j = 0; j < nitems(reasons); j++)
				smp_case(mode, k, D_ERROR, 0, reasons[j]);
			for (c = 0; c <= 0x10; c++)
				smp_case(mode, k, D_CODE, (size_t)c, 0);
			smp_case(mode, k, D_CODE, 0xff, 0);
			smp_case(mode, k, D_DROP, 0, 0);
			smp_case(mode, k, D_TWICE, 0, 0);
			for (j = 0; j < nitems(extra); j++)
				smp_case(mode, k, D_EXTRA, extra[j], 0);
		}
	}
}

/* --- Part 3: HCI events --- */

static void
hci_out(const uint8_t *b, size_t n)
{
	ATF_REQUIRE_EQ(send(adapter, b, n, 0), (ssize_t)n);
}

/* event(), through dmg_send(). */
static void
devent(struct le *l, uint8_t code, const uint8_t *p, size_t len)
{
	uint8_t b[300];

	b[0] = NG_HCI_EVENT_PKT;
	b[1] = code;
	b[2] = (uint8_t)len;
	memcpy(b + 3, p, len);
	dmg_send(hci_out, b, 3 + len, NULL, 0);
	run(l);
}

/*
 * The events of connecting and encrypting, then of the link's end, as
 * le_conn(), status_ev(), enc_change() and discon() lay them out.
 */
static void
hci_case(int at, enum dmg_kind kind, size_t arg, uint8_t mask, bool end)
{
	uint8_t p[19] = { NG_HCI_LEEV_CON_COMPL }, b[300], s[4], e[4];
	struct le *l;
	ssize_t r;
	uint16_t op;
	int i;

	dmg_set(end ? "HCI" : "HCI, link kept", at, kind, arg, mask);
	simmouse();
	l = start();
	dmg_seen = 0;
	CALL(le_connect(l, 2, &mouse));
	for (i = nchans - 1; i >= 0; i--)
		if (chans[i].channel == PRIV_CHANNEL_ATT)
			break;
	ATF_REQUIRE(i >= 0);
	att_peer = chans[i].other;
	run(l);
	p[1] = 0;
	le16enc(p + 2, 0x40);
	p[4] = 0;
	p[5] = 1;
	memcpy(p + 6, mouse.addr, 6);
	le16enc(p + 12, 0x18);
	le16enc(p + 16, 0x190);
	devent(l, NG_HCI_EVENT_LE, p, sizeof(p));
	while ((r = recv(adapter, b, sizeof(b), MSG_DONTWAIT)) >= 6) {
		op = le16dec(b + 1);
		if (op != OP_ENC) {
			complete(l, op, 0);
			continue;
		}
		s[0] = 0;
		s[1] = 1;
		le16enc(s + 2, op);
		devent(l, NG_HCI_EVENT_COMMAND_STATUS, s, sizeof(s));
		e[0] = 0;
		le16enc(e + 1, le16dec(b + 4));
		e[3] = 1;
		devent(l, NG_HCI_EVENT_ENCRYPTION_CHANGE, e, sizeof(e));
	}
	gatt_pump(l, -1);
	if (end) {
		e[0] = 0;
		le16enc(e + 1, 0x40);
		e[3] = 0x13;
		devent(l, NG_HCI_EVENT_DISCON_COMPL, e, sizeof(e));
	}
	settle(l);
	/* Once there was a link, the connect ended by itself. */
	if (count_kind(ENGINE_CONNECTED) > 0)
		ATF_CHECK_MSG(count_done(2) == 1, "%s: the connect ended %d "
		    "times by itself", dmg_ctx, count_done(2));
	works_again(l, 3);
	le_free(l);
	check_case(four_reqs, nitems(four_reqs));
}

/*
 * Each event of connecting, encrypting and the link's end, damaged in
 * each way, and those of connecting and encrypting with the link kept:
 * the engine goes on, and connects the mouse again (D125, parts 3 and
 * 5).
 */
ATF_TC_WITHOUT_HEAD(damaged_hci);
ATF_TC_BODY(damaged_hci, tc)
{
	static const size_t extra[] = { 1, 3, 10, 258 };
	size_t lens[nitems(dmg_lens)], n, j;
	int full, k, end;

	hci_case(-1, D_CUT, 0, 0, true);
	full = dmg_seen;
	ATF_REQUIRE_EQ(full, 4);
	memcpy(lens, dmg_lens, sizeof(lens));
	for (end = 1; end >= 0; end--)
	for (k = 0; k < (end ? full : full - 1); k++) {
		n = lens[k];
		for (j = 1; j < n; j++) {
			hci_case(k, D_CUT, j, 0, end);
			hci_case(k, D_SHORT, j, 0, end);
		}
		for (j = 0; j < n; j++) {
			hci_case(k, D_FLIP, j, 0xff, end);
			hci_case(k, D_FLIP, j, 0x01, end);
		}
		for (j = 0; j < 16; j++)
			hci_case(k, D_RANDOM, j, 0, end);
		hci_case(k, D_BIG, 3 + 255, 0, end);
		hci_case(k, D_BIG, 3 + 256, 0, end);
		hci_case(k, D_DROP, 0, 0, end);
		hci_case(k, D_TWICE, 0, 0, end);
		for (j = 0; j < nitems(extra); j++)
			hci_case(k, D_EXTRA, extra[j], 0, end);
	}
}

/* --- Part 4: HID reports --- */

/*
 * Notifications and indications of every shape, on report handles and
 * others: reports pass only within their size, and the mouse still
 * works (D125, part 4).
 */
ATF_TC_WITHOUT_HEAD(damaged_reports);
ATF_TC_BODY(damaged_reports, tc)
{
	static const uint8_t move[3] = { 1, 2, 3 };
	static const size_t lens[] = { 0, 1, 2, 19, 20, 21, 22, 64,
	    ATT_MAX_PDU - 3, ATT_MAX_PDU - 2, 600 };
	static const uint8_t ops[] = { 0x1b, 0x1d };	/* Part F, 3.4.7 */
	const struct engine_event *e;
	uint16_t hs[9];
	uint8_t p[700], q[64];
	struct le *l;
	size_t i, j, k, m;
	int from, nh, good;

	dmg_set("reports", -1, D_CUT, 0, 0);
	simmouse();
	l = secured_mouse();
	gatt_pump(l, -1);
	ev(ENGINE_HID_SERVICE);
	ev(ENGINE_HID_READY);
	nh = 0;
	for (i = 0; i < 5; i++)
		hs[nh++] = h_report[i];
	hs[nh++] = 0;
	hs[nh++] = 1;
	hs[nh++] = 0xfffe;
	hs[nh++] = 0xffff;
	from = nevs;
	for (i = 0; i < (size_t)nh; i++)
		for (j = 0; j < nitems(lens); j++)
			for (k = 0; k < nitems(ops); k++) {
				p[0] = ops[k];
				le16enc(p + 1, hs[i]);
				for (m = 0; m < lens[j]; m++)
					p[3 + m] = (uint8_t)random();
				(void)send(att_peer, p, 3 + lens[j], 0);
				run(l);
				while (recv(att_peer, q, sizeof(q),
				    MSG_DONTWAIT) > 0)
					;
			}
	/* Too short to hold a handle. */
	p[0] = 0x1b;
	(void)send(att_peer, p, 1, 0);
	(void)send(att_peer, p, 2, 0);
	p[0] = 0x1d;
	(void)send(att_peer, p, 1, 0);
	(void)send(att_peer, p, 2, 0);
	run(l);
	for (i = (size_t)from; i < (size_t)nevs; i++) {
		e = &evs[i];
		ATF_CHECK_MSG(e->kind == ENGINE_HID_REPORT && e->dev == 7,
		    "event %d", e->kind);
		ATF_CHECK(e->report.len > 0 && e->report.len <= ENGINE_HID_MAX);
	}
	ev_next = nevs;
	/* A good report still comes through. */
	notify_le(h_report[0], move, sizeof(move));
	run(l);
	good = 0;
	for (i = (size_t)ev_next; i < (size_t)nevs; i++)
		good += evs[i].kind == ENGINE_HID_REPORT &&
		    evs[i].report.len == 4 &&
		    memcmp(evs[i].report.data + 1, move, 3) == 0;
	ATF_CHECK_EQ(good, 1);
	ev_next = nevs;
	le_free(l);
	check_case(four_reqs, 2);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, start_masks);
	ATF_TP_ADD_TC(tp, start_masks_enhanced);
	ATF_TP_ADD_TC(tp, connect_without_key);
	ATF_TP_ADD_TC(tp, connect_with_key);
	ATF_TP_ADD_TC(tp, key_missing);
	ATF_TP_ADD_TC(tp, mic_failure);
	ATF_TP_ADD_TC(tp, drops);
	ATF_TP_ADD_TC(tp, encryption_lost);
	ATF_TP_ADD_TC(tp, reconnect_by_itself);
	ATF_TP_ADD_TC(tp, reconnect_resolving);
	ATF_TP_ADD_TC(tp, open_links);
	ATF_TP_ADD_TC(tp, scan);
	ATF_TP_ADD_TC(tp, ext_mode_chosen);
	ATF_TP_ADD_TC(tp, ext_mode_legacy);
	ATF_TP_ADD_TC(tp, ext_scan_reports);
	ATF_TP_ADD_TC(tp, free_cancels);
	ATF_TP_ADD_TC(tp, arguments_and_limits);
	ATF_TP_ADD_TC(tp, pair_just_works);
	ATF_TP_ADD_TC(tp, pair_passkey);
	ATF_TP_ADD_TC(tp, pair_refused);
	ATF_TP_ADD_TC(tp, pair_fails);
	ATF_TP_ADD_TC(tp, pair_drops);
	ATF_TP_ADD_TC(tp, pair_cancel);
	ATF_TP_ADD_TC(tp, pair_busy);
	ATF_TP_ADD_TC(tp, security_request);
	ATF_TP_ADD_TC(tp, pair_free);
	ATF_TP_ADD_TC(tp, hid_mouse);
	ATF_TP_ADD_TC(tp, hid_cache);
	ATF_TP_ADD_TC(tp, hid_cache_unpaired);
	ATF_TP_ADD_TC(tp, hid_waits_for_channel);
	ATF_TP_ADD_TC(tp, gatt_list_read);
	ATF_TP_ADD_TC(tp, gatt_not_connected);
	ATF_TP_ADD_TC(tp, gatt_list_dropped);
	ATF_TP_ADD_TC(tp, gatt_watch);
	ATF_TP_ADD_TC(tp, gatt_watch_slots);
	ATF_TP_ADD_TC(tp, gatt_watch_hogp);
	ATF_TP_ADD_TC(tp, gatt_changed);
	ATF_TP_ADD_TC(tp, gatt_changed_waiting);
	ATF_TP_ADD_TC(tp, gatt_changed_discovering);
	ATF_TP_ADD_TC(tp, gatt_changed_own_handle);
	ATF_TP_ADD_TC(tp, gatt_changed_not_watched);
	ATF_TP_ADD_TC(tp, gatt_changed_hogp);
	ATF_TP_ADD_TC(tp, gatt_write);
	ATF_TP_ADD_TC(tp, hid_after_pairing);
	ATF_TP_ADD_TC(tp, hid_needs_security);
	ATF_TP_ADD_TC(tp, hid_services);
	ATF_TP_ADD_TC(tp, hid_drops);
	ATF_TP_ADD_TC(tp, disconnect);
	ATF_TP_ADD_TC(tp, gap_name);
	ATF_TP_ADD_TC(tp, damaged_att);
	ATF_TP_ADD_TC(tp, damaged_smp);
	ATF_TP_ADD_TC(tp, damaged_hci);
	ATF_TP_ADD_TC(tp, damaged_reports);
	return (atf_no_error());
}
