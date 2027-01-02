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
 * Tests of hci.c with no adapter: a socket pair stands in for the raw HCI
 * socket, and the filter, the ioctls and the clock are stubs.  Packets are
 * written as Bluetooth Core v7.0, Vol 4, Part E, section 5.4 and 7.7 lay
 * them out, with FreeBSD's packet type in front.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bitstring.h>
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "clock.h"
#include "hci.h"

#define	LE(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_LE, (ocf))
#define	OP_CLEAR	LE(NG_HCI_OCF_LE_CLEAR_WHITE_LIST)
#define	OP_ADD		LE(NG_HCI_OCF_LE_ADD_DEVICE_TO_WHITE_LIST)
#define	OP_ENC		LE(NG_HCI_OCF_LE_START_ENCRYPTION)
/* The resolving list, Core Vol 4 Part E (K272) */
#define	OP_RES_ADD	LE(0x0027)	/* 7.8.38 */
#define	OP_RES_CLEAR	LE(0x0029)	/* 7.8.40 */
#define	OP_RES_ENABLE	LE(0x002d)	/* 7.8.44 */
#define	OP_RES_MODE	LE(0x004e)	/* 7.8.77 */

/* --- Stubs --- */

static uint64_t now_ms = 1000;
static uint64_t
fake_clock(void)
{
	return (now_ms);
}

static struct ng_btsocket_hci_raw_filter filter_seen;
static int filter_calls;
static int
fake_setsockopt(int fd __unused, int level, int name, const void *val,
    socklen_t len)
{
	ATF_CHECK_EQ(level, SOL_HCI_RAW);
	ATF_CHECK_EQ(name, SO_HCI_RAW_FILTER);
	ATF_REQUIRE_EQ(len, sizeof(filter_seen));
	memcpy(&filter_seen, val, len);
	filter_calls++;
	return (0);
}

/* The kernel's side: auto-connect, and the connection list. */
static bool k_supported = true, k_on;
static char k_log[64];		/* g get, 0 or 1 set */
static ng_hci_node_con_ep k_cons[8];
static uint32_t k_ncons;
static int k_con_error;
static int k_state = NG_HCI_UNIT_READY;	/* the node's state */

static void
klog(char c)
{
	size_t n = strlen(k_log);

	if (n + 1 < sizeof(k_log)) {
		k_log[n] = c;
		k_log[n + 1] = '\0';
	}
}

/* The kernel's extended connections (F6c1): 0 known, else the errno. */
static int k_ext_error = EINVAL;
static int k_ext = -1;			/* last set, -1 none */

static int
fake_ioctl(int fd __unused, unsigned long req, void *data)
{
	struct ng_btsocket_hci_raw_node_le_extended *x = data;
	struct ng_btsocket_hci_raw_node_le_autoconnect *a = data;
	struct ng_btsocket_hci_raw_con_list *l = data;
	uint32_t i;

	if (req == SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT ||
	    req == SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT) {
		if (!k_supported) {
			errno = ENOTTY;
			return (-1);
		}
		if (req == SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT) {
			klog('g');
			a->le_autoconnect = k_on;
		} else {
			k_on = a->le_autoconnect != 0;
			klog(k_on ? '1' : '0');
		}
		return (0);
	}
	if (req == SIOC_HCI_RAW_NODE_GET_LE_EXTENDED ||
	    req == SIOC_HCI_RAW_NODE_SET_LE_EXTENDED) {
		if (k_ext_error != 0) {
			errno = k_ext_error;
			return (-1);
		}
		if (req == SIOC_HCI_RAW_NODE_SET_LE_EXTENDED)
			k_ext = x->le_extended;
		else
			x->le_extended = k_ext < 0 ? 0 : k_ext;
		return (0);
	}
	if (req == SIOC_HCI_RAW_NODE_GET_STATE) {
		if (k_state < 0) {
			errno = EIO;
			return (-1);
		}
		((struct ng_btsocket_hci_raw_node_state *)data)->state =
		    (ng_hci_node_state_ep)k_state;
		return (0);
	}
	if (req == SIOC_HCI_RAW_NODE_GET_CON_LIST) {
		if (k_con_error != 0) {
			errno = k_con_error;
			return (-1);
		}
		for (i = 0; i < k_ncons && i < l->num_connections; i++)
			l->connections[i] = k_cons[i];
		l->num_connections = i;
		return (0);
	}
	errno = EINVAL;
	return (-1);
}

/* --- What the ops saw --- */

static struct hci_le_conn seen_conn;
static int n_conn, n_disc, n_enc, n_adv;
static uint16_t seen_handle;
static uint8_t seen_status, seen_reason;
static uint8_t seen_enc;
static size_t seen_adv_len;

static void
op_conn(void *arg __unused, const struct hci_le_conn *c)
{
	seen_conn = *c;
	n_conn++;
}

static void
op_disc(void *arg __unused, uint16_t handle, uint8_t status, uint8_t reason)
{
	seen_handle = handle;
	seen_status = status;
	seen_reason = reason;
	n_disc++;
}

static void
op_enc(void *arg __unused, uint16_t handle, uint8_t status, uint8_t enc)
{
	seen_handle = handle;
	seen_status = status;
	seen_enc = enc;
	n_enc++;
}

static void
op_adv(void *arg __unused, const uint8_t *p __unused, size_t len)
{
	seen_adv_len = len;
	n_adv++;
}

/* Up to four reports of an LE Extended Advertising Report, copied. */
static struct ext_seen {
	struct hci_ext_adv	r;
	uint8_t			data[229];
} ext_seen[4];
static int n_ext;

static void
op_ext(void *arg __unused, const struct hci_ext_adv *r)
{
	if (n_ext < 4) {
		ext_seen[n_ext].r = *r;
		if (r->data_len > 0)
			memcpy(ext_seen[n_ext].data, r->data, r->data_len);
	}
	n_ext++;
}

static const struct hci_ops ops = { op_conn, op_disc, op_enc, op_adv, NULL,
    op_ext };

/* --- Commands' and lists' ends --- */

struct done_rec {
	int	calls, error;
	uint8_t	status;
	size_t	len;
	uint8_t	ret[8];
};

static void
cmd_done(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct done_rec *d = arg;

	d->calls++;
	d->error = error;
	d->status = status;
	d->len = len;
	if (ret != NULL)
		memcpy(d->ret, ret, MIN(len, sizeof(d->ret)));
}

struct rs_rec {
	int	calls, error;
	size_t	added;
};

static void
rs_done(void *arg, int error, size_t added)
{
	struct rs_rec *r = arg;

	r->calls++;
	r->error = error;
	r->added = added;
}

/* --- Set-up and packets --- */

static int peer = -1;

static struct hci *
setup(void)
{
	struct hci *h;
	int sv[2];

	hci_setsockopt = fake_setsockopt;
	hci_ioctl = fake_ioctl;
	clock_ms_fn = fake_clock;
	k_supported = true;
	k_on = false;
	k_log[0] = '\0';
	k_ncons = 0;
	k_con_error = 0;
	n_conn = n_disc = n_enc = n_adv = 0;
	/* Datagrams: one send, one packet; SOCK_SEQPACKET needs MSG_EOR. */
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) == 0);
	ATF_REQUIRE(fcntl(sv[1], F_SETFL, O_NONBLOCK) == 0);
	peer = sv[1];
	h = hci_new(sv[0], &ops, NULL);
	ATF_REQUIRE(h != NULL);
	return (h);
}

/* Writes raw bytes as one packet, and lets hci read them. */
static void
raw(struct hci *h, const uint8_t *b, size_t n)
{
	ATF_REQUIRE_EQ(send(peer, b, n, 0), (ssize_t)n);
	hci_input(h);
}

/* An event: packet type, Event_Code, Parameter_Total_Length, params. */
static void
event(struct hci *h, uint8_t code, const uint8_t *p, size_t len)
{
	uint8_t b[300];

	b[0] = NG_HCI_EVENT_PKT;
	b[1] = code;
	b[2] = (uint8_t)len;
	memcpy(b + 3, p, len);
	raw(h, b, 3 + len);
}

static void
cmd_complete(struct hci *h, uint16_t opcode, const uint8_t *ret, size_t len)
{
	uint8_t p[64];

	p[0] = 1;
	le16enc(p + 1, opcode);
	memcpy(p + 3, ret, len);
	event(h, NG_HCI_EVENT_COMMAND_COMPL, p, 3 + len);
}

static void
cmd_status(struct hci *h, uint8_t status, uint16_t opcode)
{
	uint8_t p[4] = { status, 1 };

	le16enc(p + 2, opcode);
	event(h, NG_HCI_EVENT_COMMAND_STATUS, p, 4);
}

/* Reads what hci sent; false if nothing. */
static bool
sent(uint16_t *opcode, uint8_t *params, size_t *len)
{
	uint8_t b[300];
	ssize_t r;

	r = recv(peer, b, sizeof(b), 0);
	if (r < 0)
		return (false);
	ATF_REQUIRE(r >= 4);
	ATF_CHECK_EQ(b[0], NG_HCI_CMD_PKT);
	ATF_CHECK_EQ((size_t)b[3], (size_t)r - 4);
	*opcode = le16dec(b + 1);
	*len = (size_t)r - 4;
	if (params != NULL)
		memcpy(params, b + 4, *len);
	return (true);
}

static uint16_t
sent_op(void)
{
	uint16_t op;
	size_t len;

	if (!sent(&op, NULL, &len))
		return (0);
	return (op);
}

/* --- Tests --- */

ATF_TC_WITHOUT_HEAD(filter);
ATF_TC_BODY(filter, tc)
{
	static const int on[] = { 0x05, 0x08, 0x0e, 0x0f, 0x30, 0x3e };
	struct hci *h;
	size_t i;
	int e, n;

	filter_calls = 0;
	h = setup();
	ATF_CHECK_EQ(filter_calls, 1);
	ATF_CHECK(bit_test(filter_seen.packet_mask, NG_HCI_EVENT_PKT - 1));
	ATF_CHECK(!bit_test(filter_seen.packet_mask, NG_HCI_CMD_PKT - 1));
	for (i = 0; i < nitems(on); i++)
		ATF_CHECK_MSG(bit_test(filter_seen.event_mask, on[i] - 1),
		    "event %#x off", on[i]);
	for (e = n = 0; e < NG_HCI_EVENT_MASK_SIZE * 8; e++)
		if (bit_test(filter_seen.event_mask, e))
			n++;
	ATF_CHECK_EQ(n, (int)nitems(on));
	hci_free(h);
}

static const uint8_t le_conn[19] = {
	NG_HCI_LEEV_CON_COMPL, 0x00, 0x42, 0x30,	/* handle, flags set */
	0x00, 0x01, 1, 2, 3, 4, 5, 0xc6,		/* Central, random */
	0x18, 0x00, 0x02, 0x00, 0x90, 0x01, 0x00 };

ATF_TC_WITHOUT_HEAD(good_events);
ATF_TC_BODY(good_events, tc)
{
	static const uint8_t disc[4] = { 0, 0x42, 0x00, 0x08 };
	static const uint8_t enc_on[4] = { 0, 0x42, 0xf0, 1 };
	static const uint8_t enc_fail[4] = { 0x06, 0x42, 0x00, 0 };
	static const uint8_t refresh[3] = { 0, 0x42, 0x00 };
	static const uint8_t enc_aes[4] = { 0, 0x42, 0x00, 2 };	/* G13 */
	static const uint8_t refresh_fail[3] = { 0x06, 0x42, 0x00 };
	static const uint8_t adv[5] = { NG_HCI_LEEV_ADVREP, 1, 2, 3, 4 };
	static const uint8_t other_le[3] = { 0x14, 0, 0 };
	static const uint8_t other[2] = { 0, 0 };
	struct hci *h;

	h = setup();
	event(h, NG_HCI_EVENT_LE, le_conn, sizeof(le_conn));
	ATF_REQUIRE_EQ(n_conn, 1);
	ATF_CHECK_EQ(seen_conn.status, 0);
	ATF_CHECK_EQ(seen_conn.handle, 0x042);
	ATF_CHECK_EQ(seen_conn.role, 0);
	ATF_CHECK_EQ(seen_conn.peer_type, 1);
	ATF_CHECK(memcmp(seen_conn.peer, le_conn + 6, 6) == 0);
	ATF_CHECK_EQ(seen_conn.interval, 0x18);
	ATF_CHECK_EQ(seen_conn.latency, 2);
	ATF_CHECK_EQ(seen_conn.timeout, 0x190);

	event(h, NG_HCI_EVENT_DISCON_COMPL, disc, sizeof(disc));
	ATF_CHECK_EQ(n_disc, 1);
	ATF_CHECK_EQ(seen_handle, 0x042);
	ATF_CHECK_EQ(seen_reason, 0x08);
	event(h, NG_HCI_EVENT_ENCRYPTION_CHANGE, enc_on, sizeof(enc_on));
	ATF_CHECK(n_enc == 1 && seen_enc == HCI_ENC_E0 && seen_status == 0);
	ATF_CHECK_EQ(seen_handle, 0x042);
	event(h, NG_HCI_EVENT_ENCRYPTION_CHANGE, enc_fail, sizeof(enc_fail));
	ATF_CHECK(n_enc == 2 && seen_enc == HCI_ENC_OFF && seen_status == 0x06);
	event(h, NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL, refresh,
	    sizeof(refresh));
	ATF_CHECK(n_enc == 3 && seen_enc == HCI_ENC_REFRESHED);
	/* Encryption_Enabled handed on as it is, AES-CCM for BR/EDR included */
	event(h, NG_HCI_EVENT_ENCRYPTION_CHANGE, enc_aes, sizeof(enc_aes));
	ATF_CHECK(n_enc == 4 && seen_enc == HCI_ENC_AES_CCM);
	event(h, NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL, refresh_fail,
	    sizeof(refresh_fail));
	ATF_CHECK(n_enc == 5 && seen_enc == HCI_ENC_OFF && seen_status == 0x06);
	event(h, NG_HCI_EVENT_LE, adv, sizeof(adv));
	ATF_CHECK(n_adv == 1 && seen_adv_len == 4);
	/* Not asked for: ignored, and not counted as damage. */
	event(h, NG_HCI_EVENT_LE, other_le, sizeof(other_le));
	event(h, 0x03, other, sizeof(other));
	ATF_CHECK_EQ(n_conn + n_disc + n_enc + n_adv, 8);
	ATF_CHECK_EQ(hci_damaged(h), 0);
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(damaged_events);
ATF_TC_BODY(damaged_events, tc)
{
	static const struct {
		uint8_t	code;
		size_t	len;
	} bad_len[] = {
		{ NG_HCI_EVENT_DISCON_COMPL, 3 },
		{ NG_HCI_EVENT_DISCON_COMPL, 5 },
		{ NG_HCI_EVENT_ENCRYPTION_CHANGE, 3 },
		{ NG_HCI_EVENT_ENCRYPTION_CHANGE, 5 },
		{ NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL, 2 },
		{ NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL, 4 },
		{ NG_HCI_EVENT_COMMAND_STATUS, 3 },
		{ NG_HCI_EVENT_COMMAND_STATUS, 5 },
		{ NG_HCI_EVENT_COMMAND_COMPL, 2 }, { NG_HCI_EVENT_LE, 0 },
	};
	uint8_t b[400], p[32];
	struct hci *h;
	unsigned want = 0;
	size_t i;

	h = setup();
	memset(p, 0, sizeof(p));
	raw(h, b, 0), want++;
	b[0] = NG_HCI_EVENT_PKT, b[1] = 0x05;
	raw(h, b, 2), want++;
	memcpy(b, (const uint8_t[]){ NG_HCI_ACL_DATA_PKT, 5, 0 }, 3);
	raw(h, b, 3), want++;
	/* Parameter_Total_Length more and less than what came. */
	memcpy(b, (const uint8_t[]){ NG_HCI_EVENT_PKT, 0x05, 5, 0, 0x42, 0,
	    0x08 }, 7);
	raw(h, b, 7), want++;
	b[2] = 3;
	raw(h, b, 7), want++;
	memset(b, 0, sizeof(b));
	b[0] = NG_HCI_EVENT_PKT, b[1] = 0x3e, b[2] = 255;
	raw(h, b, sizeof(b)), want++;		/* longer than any */
	for (i = 0; i < nitems(bad_len); i++)
		event(h, bad_len[i].code, p, bad_len[i].len), want++;
	memcpy(p, le_conn, sizeof(le_conn));
	event(h, NG_HCI_EVENT_LE, p, 18), want++;
	event(h, NG_HCI_EVENT_LE, p, 20), want++;
	p[4] = 2;				/* Role */
	event(h, NG_HCI_EVENT_LE, p, 19), want++;
	p[4] = 0, p[5] = 2;			/* Peer_Address_Type */
	event(h, NG_HCI_EVENT_LE, p, 19), want++;
	p[5] = 0, p[2] = 0x00, p[3] = 0x0f;	/* handle 0xF00 */
	event(h, NG_HCI_EVENT_LE, p, 19), want++;
	memcpy(p, (const uint8_t[]){ 0, 0x00, 0x0f, 0x13 }, 4);
	event(h, NG_HCI_EVENT_DISCON_COMPL, p, 4), want++;
	/* 0x0EFF is the highest handle there is (7.7.5): accepted. */
	memcpy(p, (const uint8_t[]){ 0, 0xff, 0x0e, 0x13 }, 4);
	event(h, NG_HCI_EVENT_DISCON_COMPL, p, 4);
	ATF_CHECK(n_disc == 1 && seen_handle == 0x0eff);
	n_disc = 0;
	ATF_CHECK_EQ_MSG(hci_damaged(h), want, "damaged %u, want %u",
	    hci_damaged(h), want);
	ATF_CHECK_EQ_MSG(n_conn + n_disc + n_enc + n_adv, 0,
	    "conn %d disc %d enc %d adv %d", n_conn, n_disc, n_enc, n_adv);
	hci_free(h);
}

/* LE Enhanced Connection Complete [v1] (7.7.65.10): 31 octets. */
static const uint8_t le_enh[31] = {
	NG_HCI_LEEV_ENH_CONN_COMPL, 0x00, 0x42, 0x30,	/* handle, flags */
	0x00, 0x03, 1, 2, 3, 4, 5, 0xc6,		/* Central, 0x03 */
	9, 9, 9, 9, 9, 9, 8, 8, 8, 8, 8, 8,		/* the RPAs */
	0x18, 0x00, 0x02, 0x00, 0x90, 0x01, 0x00 };

ATF_TC_WITHOUT_HEAD(enhanced_event);
ATF_TC_BODY(enhanced_event, tc)
{
	static const uint8_t type_of[4] = { 0, 1, 0, 1 };
	uint8_t p[40];
	struct hci *h;
	unsigned want = 0;
	int t;

	h = setup();
	memcpy(p, le_enh, sizeof(le_enh));
	for (t = 0; t < 4; t++) {
		p[5] = t;
		n_conn = 0;
		event(h, NG_HCI_EVENT_LE, p, sizeof(le_enh));
		ATF_REQUIRE_EQ(n_conn, 1);
		ATF_CHECK_EQ(seen_conn.status, 0);
		ATF_CHECK_EQ(seen_conn.handle, 0x042);
		ATF_CHECK_EQ(seen_conn.role, 0);
		ATF_CHECK_EQ(seen_conn.peer_type, type_of[t]);
		ATF_CHECK(memcmp(seen_conn.peer, le_enh + 6, 6) == 0);
		ATF_CHECK_EQ(seen_conn.interval, 0x18);
		ATF_CHECK_EQ(seen_conn.latency, 2);
		ATF_CHECK_EQ(seen_conn.timeout, 0x190);
	}
	/* A failure: its fields need not be valid (7.7.65.10). */
	p[1] = 0x3e, p[4] = 0xff, p[5] = 0xff;
	n_conn = 0;
	event(h, NG_HCI_EVENT_LE, p, sizeof(le_enh));
	ATF_CHECK(n_conn == 1 && seen_conn.status == 0x3e);
	ATF_CHECK_EQ(hci_damaged(h), 0);
	n_conn = 0;
	memcpy(p, le_enh, sizeof(le_enh));
	event(h, NG_HCI_EVENT_LE, p, 30), want++;
	event(h, NG_HCI_EVENT_LE, p, 32), want++;
	p[4] = 2;				/* Role */
	event(h, NG_HCI_EVENT_LE, p, 31), want++;
	p[4] = 0, p[5] = 4;			/* Peer_Address_Type */
	event(h, NG_HCI_EVENT_LE, p, 31), want++;
	p[5] = 0, p[2] = 0x00, p[3] = 0x0f;	/* handle 0xF00 */
	event(h, NG_HCI_EVENT_LE, p, 31), want++;
	ATF_CHECK_EQ(n_conn, 0);
	ATF_CHECK_EQ(hci_damaged(h), want);
	hci_free(h);
}

/*
 * LE Extended Advertising Report (7.7.65.13) as an adapter sends it: the
 * subevent code, Num_Reports, then each field for all reports in turn.
 */
struct xrep {
	uint16_t	type;
	uint8_t		at;
	uint8_t		addr0;		/* the address: addr0, then 1 to 5 */
	int8_t		rssi;
	uint8_t		dl;
	const char	*data;
};

static size_t
ext_event(uint8_t *b, const struct xrep *r, size_t n)
{
	size_t i, k = 0;
	int j;

	b[k++] = 0x0d;
	b[k++] = (uint8_t)n;
	for (i = 0; i < n; i++, k += 2)
		le16enc(b + k, r[i].type);
	for (i = 0; i < n; i++)
		b[k++] = r[i].at;
	for (i = 0; i < n; i++)
		for (j = 0; j < 6; j++)
			b[k++] = j == 0 ? r[i].addr0 : (uint8_t)j;
	for (i = 0; i < n; i++)
		b[k++] = 0x01;			/* Primary_PHY: LE 1M */
	for (i = 0; i < n; i++)
		b[k++] = 0x00;			/* Secondary_PHY */
	for (i = 0; i < n; i++)
		b[k++] = 0xff;			/* Advertising_SID: none */
	for (i = 0; i < n; i++)
		b[k++] = 0x7f;			/* TX_Power */
	for (i = 0; i < n; i++)
		b[k++] = (uint8_t)r[i].rssi;
	for (i = 0; i < n; i++, k += 2)
		le16enc(b + k, 0);		/* no periodic advertising */
	for (i = 0; i < n; i++)
		b[k++] = 0;			/* Direct_Address_Type */
	for (i = 0; i < n; i++)
		for (j = 0; j < 6; j++)
			b[k++] = 0xee;		/* Direct_Address */
	for (i = 0; i < n; i++)
		b[k++] = r[i].dl;
	for (i = 0; i < n; i++) {
		memcpy(b + k, r[i].data, r[i].dl);
		k += r[i].dl;
	}
	return (k);
}

ATF_TC_WITHOUT_HEAD(ext_adv_report);
ATF_TC_BODY(ext_adv_report, tc)
{
	/* ADV_IND as a legacy PDU (Table 7.1), random, a name */
	static const struct xrep one[] = {
		{ 0x0013, 0x01, 0xa1, -60, 6, "\x05\x09Phon" } };
	/* Two: an extended connectable one, public; a SCAN_RSP */
	static const struct xrep two[] = {
		{ 0x0001, 0x00, 0xb1, -40, 3, "\x02\x01\x06" },
		{ 0x001b, 0x03, 0xb2, -41, 0, "" } };
	/* Skipped: anonymous, reserved type, incomplete, truncated */
	static const struct xrep skip[] = {
		{ 0x0001, 0xff, 0xc1, -50, 0, "" },
		{ 0x0001, 0x04, 0xc2, -50, 0, "" },
		{ 0x0021, 0x00, 0xc3, -50, 2, "\x01\x09" },
		{ 0x0041, 0x00, 0xc4, -50, 0, "" } };
	static const struct xrep resolved[] = {
		{ 0x0013, 0x02, 0xd1, 127, 0, "" },
		{ 0x0013, 0x01, 0xd2, -1, 0, "" } };
	struct xrep big[1] = { { 0x0013, 0x00, 0xe1, -9, 229, NULL } };
	static char fill[230];
	uint8_t b[300];
	struct hci *h;
	size_t len;
	unsigned want = 0;

	h = setup();
	n_ext = 0;
	len = ext_event(b, one, 1);
	ATF_CHECK_EQ(len, 2 + 24 + 6);
	event(h, NG_HCI_EVENT_LE, b, len);
	ATF_REQUIRE_EQ(n_ext, 1);
	ATF_CHECK_EQ(ext_seen[0].r.event_type, 0x0013);
	ATF_CHECK_EQ(ext_seen[0].r.addr_type, 1);
	ATF_CHECK(ext_seen[0].r.addr[0] == 0xa1 && ext_seen[0].r.addr[5] == 5);
	ATF_CHECK_EQ(ext_seen[0].r.rssi, -60);
	ATF_CHECK_EQ(ext_seen[0].r.data_len, 6);
	ATF_CHECK(memcmp(ext_seen[0].data, "\x05\x09Phon", 6) == 0);

	n_ext = 0;
	len = ext_event(b, two, 2);
	event(h, NG_HCI_EVENT_LE, b, len);
	ATF_REQUIRE_EQ(n_ext, 2);
	ATF_CHECK(ext_seen[0].r.addr[0] == 0xb1 &&
	    ext_seen[0].r.addr_type == 0 && ext_seen[0].r.rssi == -40 &&
	    ext_seen[0].r.data_len == 3 &&
	    memcmp(ext_seen[0].data, "\x02\x01\x06", 3) == 0);
	ATF_CHECK(ext_seen[1].r.addr[0] == 0xb2 &&
	    ext_seen[1].r.addr_type == 1 && ext_seen[1].r.rssi == -41 &&
	    ext_seen[1].r.event_type == 0x001b &&
	    ext_seen[1].r.data_len == 0 && ext_seen[1].r.data == NULL);

	n_ext = 0;
	len = ext_event(b, skip, 4);
	event(h, NG_HCI_EVENT_LE, b, len);
	ATF_CHECK_EQ(n_ext, 0);

	/* 0x02 and 0x03 resolved: the identity's type; RSSI as given */
	n_ext = 0;
	len = ext_event(b, resolved, 2);
	event(h, NG_HCI_EVENT_LE, b, len);
	ATF_REQUIRE_EQ(n_ext, 2);
	ATF_CHECK(ext_seen[0].r.addr_type == 0 && ext_seen[0].r.rssi == 127);
	ATF_CHECK(ext_seen[1].r.addr_type == 1 && ext_seen[1].r.rssi == -1);

	/* The longest data, 229 octets, in one report */
	memset(fill, 'x', sizeof(fill));
	big[0].data = fill;
	n_ext = 0;
	len = ext_event(b, big, 1);
	event(h, NG_HCI_EVENT_LE, b, len);
	ATF_CHECK(n_ext == 1 && ext_seen[0].r.data_len == 229);
	ATF_CHECK_EQ(hci_damaged(h), 0);

	/* Damaged: each refused whole, nothing reported */
	n_ext = 0;
	b[0] = 0x0d;
	event(h, NG_HCI_EVENT_LE, b, 1), want++;	/* no Num_Reports */
	len = ext_event(b, one, 1);
	b[1] = 0;					/* no reports */
	event(h, NG_HCI_EVENT_LE, b, len), want++;
	b[1] = 11;					/* over 10 */
	event(h, NG_HCI_EVENT_LE, b, len), want++;
	b[1] = 2;			/* two claimed, one there */
	event(h, NG_HCI_EVENT_LE, b, len), want++;
	b[1] = 1;
	event(h, NG_HCI_EVENT_LE, b, len - 1), want++;	/* data short */
	b[len] = 0;
	event(h, NG_HCI_EVENT_LE, b, len + 1), want++;	/* one too many */
	event(h, NG_HCI_EVENT_LE, b, 20), want++;	/* fixed part cut */
	big[0].dl = 230;
	len = ext_event(b, big, 1);			/* over 229 */
	event(h, NG_HCI_EVENT_LE, b, len), want++;
	ATF_CHECK_EQ(n_ext, 0);
	ATF_CHECK_EQ(hci_damaged(h), want);
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(le_extended_set);
ATF_TC_BODY(le_extended_set, tc)
{
	struct hci *h;
	bool on;

	h = setup();
	k_ext_error = 0, k_ext = 0;
	ATF_CHECK_EQ(hci_le_extended_set(h, true, &on), 0);
	ATF_CHECK(on && k_ext == 1);
	ATF_CHECK_EQ(hci_le_extended_set(h, false, &on), 0);
	ATF_CHECK(!on && k_ext == 0);
	k_ext_error = ENXIO;
	ATF_CHECK_EQ(hci_le_extended_set(h, true, &on), ENXIO);
	k_ext_error = EINVAL, k_ext = -1;
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(le_extended_probe);
ATF_TC_BODY(le_extended_probe, tc)
{
	struct hci *h;
	bool known;

	h = setup();
	/* A stock kernel: unknown ioctl, EINVAL; not an error. */
	k_ext_error = EINVAL, k_ext = -1;
	known = true;
	ATF_CHECK_EQ(hci_le_extended(h, &known), 0);
	ATF_CHECK(!known);
	k_ext_error = ENOTTY, known = true;
	ATF_CHECK_EQ(hci_le_extended(h, &known), 0);
	ATF_CHECK(!known);
	/* Ours: turned off, and known. */
	k_ext_error = 0, k_ext = 1;
	ATF_CHECK_EQ(hci_le_extended(h, &known), 0);
	ATF_CHECK(known);
	ATF_CHECK_EQ(k_ext, 0);
	/* Anything else is the caller's. */
	k_ext_error = ENXIO;
	ATF_CHECK_EQ(hci_le_extended(h, &known), ENXIO);
	ATF_CHECK(!known);
	k_ext_error = EINVAL, k_ext = -1;
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(random_bytes);
ATF_TC_BODY(random_bytes, tc)
{
	uint8_t b[300];
	struct hci *h;
	size_t n;
	int i;

	h = setup();
	srandom(7);
	for (i = 0; i < 20000; i++) {
		n = (size_t)(random() % sizeof(b));
		arc4random_buf(b, n);
		if (n >= 3 && (i & 1)) {	/* mostly well framed */
			b[0] = NG_HCI_EVENT_PKT;
			b[2] = (uint8_t)(n - 3);
			if (i & 2)
				b[1] = (const uint8_t[]){ 0x05, 0x08, 0x0e,
				    0x0f, 0x30, 0x3e }[random() % 6];
		}
		raw(h, b, n);
	}
	n_conn = 0;
	event(h, NG_HCI_EVENT_LE, le_conn, sizeof(le_conn));
	ATF_CHECK_EQ(n_conn, 1);
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(commands);
ATF_TC_BODY(commands, tc)
{
	static const uint8_t key[28] = { 0x42, 0x00, 9, 9 };
	static const uint8_t ok[2] = { 0x00, 0x77 };
	struct done_rec a = { 0 }, b = { 0 }, c = { 0 }, d = { 0 };
	uint8_t params[300];
	struct hci *h;
	uint16_t op;
	size_t len;

	h = setup();
	ATF_REQUIRE_EQ(hci_cmd(h, OP_CLEAR, NULL, 0, cmd_done, &a), 0);
	ATF_REQUIRE_EQ(hci_cmd(h, OP_ENC, key, sizeof(key), cmd_done, &b), 0);
	ATF_REQUIRE_EQ(hci_cmd(h, OP_ADD, key, 7, cmd_done, &c), 0);
	ATF_REQUIRE(sent(&op, params, &len));
	ATF_CHECK(op == OP_CLEAR && len == 0);
	ATF_CHECK(!sent(&op, params, &len));		/* one at a time */

	/* Not ours: another opcode, opcode 0, the kernel's Status. */
	cmd_complete(h, OP_ADD, ok, 1);
	cmd_complete(h, 0, NULL, 0);
	cmd_status(h, 0, LE(NG_HCI_OCF_LE_CREATE_CONNECTION));
	ATF_CHECK_EQ(a.calls, 0);
	ATF_CHECK(!sent(&op, params, &len));

	cmd_complete(h, OP_CLEAR, ok, 2);
	ATF_CHECK(a.calls == 1 && a.error == 0 && a.status == 0);
	ATF_CHECK(a.len == 2 && a.ret[1] == 0x77);
	ATF_REQUIRE(sent(&op, params, &len));
	ATF_CHECK(op == OP_ENC && len == sizeof(key));
	ATF_CHECK(memcmp(params, key, sizeof(key)) == 0);
	cmd_status(h, 0x0c, OP_ENC);
	ATF_CHECK(b.calls == 1 && b.error == 0 && b.status == 0x0c);
	ATF_CHECK_EQ(b.len, 0);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_ADD, NULL, 0);	/* no return parameters */
	ATF_CHECK(c.calls == 1 && c.error == EBADMSG);
	/* A second answer for a finished command changes nothing. */
	cmd_complete(h, OP_ADD, ok, 1);
	ATF_CHECK_EQ(c.calls, 1);
	ATF_CHECK_EQ(hci_timeout(h), -1);

	/* No answer: ETIMEDOUT, then the next one goes. */
	ATF_REQUIRE_EQ(hci_cmd(h, OP_CLEAR, NULL, 0, cmd_done, &a), 0);
	ATF_REQUIRE_EQ(hci_cmd(h, OP_ADD, key, 7, cmd_done, &d), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	ATF_CHECK_EQ(hci_timeout(h), HCI_CMD_TIMEOUT_MS);
	now_ms += HCI_CMD_TIMEOUT_MS - 1;
	hci_timer(h);
	ATF_CHECK_EQ(a.calls, 1);
	now_ms += 1;
	ATF_CHECK_EQ(hci_timeout(h), 0);
	hci_timer(h);
	ATF_CHECK(a.calls == 2 && a.error == ETIMEDOUT);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_CLEAR, ok, 1);	/* late: ignored */
	ATF_CHECK(a.calls == 2 && d.calls == 0);
	hci_free(h);
	ATF_CHECK(d.calls == 1 && d.error == ECANCELED);
}

ATF_TC_WITHOUT_HEAD(queue_and_arguments);
ATF_TC_BODY(queue_and_arguments, tc)
{
	struct done_rec d[HCI_QUEUE_MAX + 1];
	uint8_t big[HCI_PARAMS_MAX + 1];
	struct hci *h;
	int i;

	memset(d, 0, sizeof(d));
	memset(big, 0, sizeof(big));
	h = setup();
	ATF_CHECK_EQ(hci_cmd(h, 0, NULL, 0, cmd_done, d), EINVAL);
	ATF_CHECK_EQ(hci_cmd(h, OP_ADD, big, sizeof(big), cmd_done, d),
	    EINVAL);
	ATF_CHECK_EQ(hci_cmd(h, OP_ADD, NULL, 3, cmd_done, d), EINVAL);
	ATF_CHECK_EQ(hci_cmd(h, OP_ADD, big, 3, NULL, d), EINVAL);
	for (i = 0; i < HCI_QUEUE_MAX; i++)
		ATF_CHECK_EQ(hci_cmd(h, OP_ADD, big, HCI_PARAMS_MAX, cmd_done,
		    &d[i]), 0);
	ATF_CHECK_EQ(hci_cmd(h, OP_ADD, big, 1, cmd_done, &d[i]), ENOBUFS);
	hci_free(h);
	for (i = 0; i < HCI_QUEUE_MAX; i++)
		ATF_CHECK(d[i].calls == 1 && d[i].error == ECANCELED);
	ATF_CHECK_EQ(d[HCI_QUEUE_MAX].calls, 0);
}

/* A failed send is reported later, never inside hci_cmd(). */
ATF_TC_WITHOUT_HEAD(send_fails);
ATF_TC_BODY(send_fails, tc)
{
	struct done_rec a = { 0 };
	struct hci *h;

	h = setup();
	close(peer);
	ATF_REQUIRE_EQ(hci_cmd(h, OP_CLEAR, NULL, 0, cmd_done, &a), 0);
	ATF_CHECK_EQ(a.calls, 0);
	ATF_CHECK_EQ(hci_timeout(h), 0);
	hci_timer(h);
	ATF_CHECK_EQ(a.calls, 1);
	ATF_CHECK(a.error != 0 && a.error != ETIMEDOUT);
	hci_free(h);
}

static const struct hci_device devs[2] = {
	{ 1, { 6, 5, 4, 3, 2, 0xc1 }, false, { 0 } },
	{ 0, { 1, 2, 3, 4, 5, 6 }, false, { 0 } },
};

/* Answers each command of a list being set, and checks what was sent. */
static void
answer_list(struct hci *h, size_t n, uint8_t status)
{
	uint8_t p[16], ok = status;
	uint16_t op;
	size_t len, i;

	ATF_REQUIRE(sent(&op, p, &len));
	ATF_CHECK(op == OP_CLEAR && len == 0);
	cmd_complete(h, OP_CLEAR, &ok, 1);
	for (i = 0; i < n; i++) {
		ATF_REQUIRE(sent(&op, p, &len));
		ATF_CHECK(op == OP_ADD && len == 7);
		/* sorted: devs[1] (type 0) first */
		ATF_CHECK_EQ(p[0], devs[1 - i].type);
		ATF_CHECK(memcmp(p + 1, devs[1 - i].addr, 6) == 0);
		cmd_complete(h, OP_ADD, &ok, 1);
	}
}

ATF_TC_WITHOUT_HEAD(reconnect_list);
ATF_TC_BODY(reconnect_list, tc)
{
	struct rs_rec r = { 0 };
	struct hci *h;

	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	ATF_CHECK_STREQ(k_log, "g0g");		/* read, off, wait */
	answer_list(h, 2, 0);
	ATF_CHECK_STREQ(k_log, "g0g1g");	/* then on */
	ATF_CHECK(k_on);
	ATF_CHECK_EQ(r.calls, 0);		/* not before hci_timer */
	ATF_CHECK_EQ(hci_timeout(h), 0);
	hci_timer(h);
	ATF_CHECK(r.calls == 1 && r.error == 0 && r.added == 2);

	/* The same list: nothing sent. */
	k_log[0] = '\0';
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	ATF_CHECK_EQ(sent_op(), 0);
	ATF_CHECK_STREQ(k_log, "g");
	hci_timer(h);
	ATF_CHECK(r.calls == 2 && r.error == 0 && r.added == 2);

	/* The kernel turned it off (an adapter reset): set again. */
	k_on = false;
	k_log[0] = '\0';
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	answer_list(h, 2, 0);
	ATF_CHECK_STREQ(k_log, "g0g1g");
	hci_timer(h);
	ATF_CHECK(r.calls == 3 && r.added == 2);

	/* An empty list: off, cleared, left off. */
	k_log[0] = '\0';
	ATF_REQUIRE_EQ(hci_reconnect_set(h, NULL, 0, rs_done, &r), 0);
	answer_list(h, 0, 0);
	ATF_CHECK_STREQ(k_log, "g0g");
	ATF_CHECK(!k_on);
	hci_timer(h);
	ATF_CHECK(r.calls == 4 && r.error == 0 && r.added == 0);
	hci_free(h);
}

/* Stopping leaves auto-connect off, as the base stack expects (E4a). */
ATF_TC_WITHOUT_HEAD(free_turns_off);
ATF_TC_BODY(free_turns_off, tc)
{
	struct rs_rec r = { 0 };
	struct hci *h;

	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	answer_list(h, 2, 0);
	hci_timer(h);
	ATF_REQUIRE(k_on);
	k_log[0] = '\0';
	hci_free(h);
	ATF_CHECK(!k_on);
	ATF_CHECK_STREQ(k_log, "0g");

	/* Without the kernel's support: still freed, nothing else. */
	h = setup();
	k_supported = false;
	hci_free(h);
	ATF_CHECK(!k_on);
	k_supported = true;
}

ATF_TC_WITHOUT_HEAD(reconnect_disallowed);
ATF_TC_BODY(reconnect_disallowed, tc)
{
	uint8_t no = 0x0c, ok = 0;
	struct rs_rec r = { 0 };
	struct hci *h;
	int i;

	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 1, rs_done, &r), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	cmd_complete(h, OP_CLEAR, &no, 1);
	ATF_CHECK_EQ(sent_op(), 0);			/* waits */
	ATF_CHECK_EQ(hci_timeout(h), HCI_RETRY_MS);
	now_ms += HCI_RETRY_MS;
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);		/* again */
	cmd_complete(h, OP_CLEAR, &ok, 1);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_ADD, &no, 1);
	now_ms += HCI_RETRY_MS;
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_ADD, &ok, 1);
	hci_timer(h);
	ATF_CHECK(r.calls == 1 && r.error == 0 && r.added == 1);
	ATF_CHECK(k_on);

	/* Disallowed every time: gives up after HCI_RETRIES. */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	for (i = 0; i <= HCI_RETRIES; i++) {
		ATF_REQUIRE_EQ(sent_op(), OP_CLEAR);
		cmd_complete(h, OP_CLEAR, &no, 1);
		now_ms += HCI_RETRY_MS;
		hci_timer(h);
	}
	ATF_CHECK_EQ(sent_op(), 0);
	ATF_CHECK(r.calls == 2 && r.error == EIO);
	ATF_CHECK(!k_on);
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(reconnect_no_answer);
ATF_TC_BODY(reconnect_no_answer, tc)
{
	uint8_t ok = 0;
	struct rs_rec r = { 0 };
	struct hci *h;

	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	cmd_complete(h, OP_CLEAR, &ok, 1);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	now_ms += HCI_CMD_TIMEOUT_MS;
	hci_timer(h);
	hci_timer(h);
	ATF_CHECK(r.calls == 1 && r.error == ETIMEDOUT);
	ATF_CHECK(!k_on);				/* left off */
	ATF_CHECK_EQ(sent_op(), 0);
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(reconnect_refused);
ATF_TC_BODY(reconnect_refused, tc)
{
	uint8_t ok = 0, bad = 0x12, full = 0x07;
	struct rs_rec r = { 0 };
	struct hci *h;

	/* One refused: skipped, the other added, then on. */
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	cmd_complete(h, OP_CLEAR, &ok, 1);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_ADD, &bad, 1);
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_ADD, &ok, 1);
	hci_timer(h);
	ATF_CHECK(r.calls == 1 && r.error == 0 && r.added == 1);
	ATF_CHECK(k_on);
	/* Not all were taken, so the same list is tried again in full. */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	cmd_complete(h, OP_CLEAR, &ok, 1);
	/* The list is full at once: no more adds, left off. */
	ATF_CHECK_EQ(sent_op(), OP_ADD);
	cmd_complete(h, OP_ADD, &full, 1);
	ATF_CHECK_EQ(sent_op(), 0);
	hci_timer(h);
	ATF_CHECK(r.calls == 2 && r.error == 0 && r.added == 0);
	ATF_CHECK(!k_on);
	/* Clear refused. */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 1, rs_done, &r), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	cmd_complete(h, OP_CLEAR, &bad, 1);
	hci_timer(h);
	ATF_CHECK(r.calls == 3 && r.error == EIO);
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(reconnect_unsupported);
ATF_TC_BODY(reconnect_unsupported, tc)
{
	struct hci_device bad = { 2, { 1, 2, 3, 4, 5, 6 }, false, { 0 } };
	struct rs_rec r = { 0 };
	struct hci *h;

	h = setup();
	k_supported = false;
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	ATF_CHECK_EQ(r.calls, 0);
	hci_timer(h);
	ATF_CHECK(r.calls == 1 && r.error == ENOTSUP);
	ATF_CHECK_EQ(sent_op(), 0);
	ATF_CHECK_EQ(hci_reconnect_set(h, &bad, 1, rs_done, &r), EINVAL);
	ATF_CHECK_EQ(hci_reconnect_set(h, devs, HCI_RECONNECT_MAX + 1,
	    rs_done, &r), EINVAL);
	ATF_CHECK_EQ(hci_reconnect_set(h, devs, 1, NULL, &r), EINVAL);
	hci_timer(h);
	ATF_CHECK_EQ(r.calls, 1);
	hci_free(h);
}

/* --- The resolving list (task F5b, D150) --- */

/*
 * Sorted as hci.c sorts (the whole struct): rdevs[0] public without an
 * IRK, then rdevs[1] random static with one, rdevs[2] random static with
 * one, rdevs[3] random but not static with one (left off the list).
 */
static struct hci_device rdevs[4];

static void
rdevs_make(void)
{
	static const uint8_t a0[6] = { 1, 2, 3, 4, 5, 6 };
	static const uint8_t a1[6] = { 1, 1, 1, 1, 1, 0xc1 };
	static const uint8_t a2[6] = { 2, 2, 2, 2, 2, 0xc2 };
	static const uint8_t a3[6] = { 3, 3, 3, 3, 3, 0x43 };
	int i;

	memset(rdevs, 0, sizeof(rdevs));
	memcpy(rdevs[0].addr, a0, 6);
	memcpy(rdevs[1].addr, a1, 6);
	memcpy(rdevs[2].addr, a2, 6);
	memcpy(rdevs[3].addr, a3, 6);
	for (i = 1; i < 4; i++) {
		rdevs[i].type = 1;
		rdevs[i].has_irk = true;
		memset(rdevs[i].irk, 0x10 * i, HCI_IRK_SIZE);
	}
}

/* The next command is op with status answered; its parameters copied. */
static void
expect(struct hci *h, uint16_t op, uint8_t status, uint8_t *p, size_t *len)
{
	uint8_t buf[64];
	size_t n;
	uint16_t got;

	ATF_REQUIRE_MSG(sent(&got, buf, &n), "nothing sent, want %#x", op);
	ATF_CHECK_EQ_MSG(got, op, "sent %#x, want %#x", got, op);
	if (p != NULL)
		memcpy(p, buf, n);
	if (len != NULL)
		*len = n;
	cmd_complete(h, got, &status, 1);
}

static void
expect_enable(struct hci *h, uint8_t on, uint8_t status)
{
	uint8_t p[64];
	size_t len;

	expect(h, OP_RES_ENABLE, status, p, &len);
	ATF_CHECK(len == 1 && p[0] == on);
}

/* Add, then device privacy mode, for rdevs[i]. */
static void
expect_entry(struct hci *h, int i, uint8_t add, uint8_t mode)
{
	static const uint8_t zero[HCI_IRK_SIZE];
	uint8_t p[64];
	size_t len;

	expect(h, OP_RES_ADD, add, p, &len);
	ATF_CHECK_EQ(len, 39);
	ATF_CHECK_EQ(p[0], rdevs[i].type);
	ATF_CHECK(memcmp(p + 1, rdevs[i].addr, 6) == 0);
	ATF_CHECK(memcmp(p + 7, rdevs[i].irk, HCI_IRK_SIZE) == 0);
	ATF_CHECK(memcmp(p + 23, zero, HCI_IRK_SIZE) == 0);
	if (add != 0)
		return;
	expect(h, OP_RES_MODE, mode, p, &len);
	ATF_CHECK(len == 8 && p[0] == rdevs[i].type &&
	    memcmp(p + 1, rdevs[i].addr, 6) == 0 && p[7] == 0x01);
}

static void
expect_accept(struct hci *h, size_t n)
{
	size_t i;

	expect(h, OP_CLEAR, 0, NULL, NULL);
	for (i = 0; i < n; i++)
		expect(h, OP_ADD, 0, NULL, NULL);
}

static void
settle(struct hci *h, struct rs_rec *r, int calls, size_t added)
{
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);
	ATF_CHECK_MSG(r->calls == calls && r->error == 0 &&
	    r->added == added, "calls %d error %d added %zu", r->calls,
	    r->error, r->added);
}

/*
 * Devices with an IRK and an identity address go on the resolving list,
 * each in device privacy mode, before the accept list; an unchanged list
 * is not written again; one without such devices empties it once; a
 * list of devices without IRKs, the list empty, does not touch it.
 */
ATF_TC_WITHOUT_HEAD(resolving_list);
ATF_TC_BODY(resolving_list, tc)
{
	struct rs_rec r = { 0 };
	struct hci *h;

	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 4, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	expect_entry(h, 2, 0, 0);
	expect_enable(h, 1, 0);
	expect_accept(h, 4);
	settle(h, &r, 1, 4);
	ATF_CHECK(k_on);
	/* The same: nothing */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 4, rs_done, &r), 0);
	settle(h, &r, 2, 4);
	/* Another IRK: written again */
	rdevs[2].irk[0] ^= 1;
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 4, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	expect_entry(h, 2, 0, 0);
	expect_enable(h, 1, 0);
	expect_accept(h, 4);
	settle(h, &r, 3, 4);
	/* None with an IRK: emptied and left off, once */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 1, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_accept(h, 1);
	settle(h, &r, 4, 1);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &r), 0);
	expect_accept(h, 2);
	settle(h, &r, 5, 2);
	/* Only one not static: nothing to resolve, the list untouched */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs + 3, 1, rs_done, &r), 0);
	expect_accept(h, 1);
	settle(h, &r, 6, 1);
	hci_free(h);
}

/*
 * The adapter refusing: resolution not offered (never tried again); the
 * list full (the rest by their own address); device privacy mode refused
 * (the list emptied, resolution left off, never tried again).
 */
ATF_TC_WITHOUT_HEAD(resolving_refused);
ATF_TC_BODY(resolving_refused, tc)
{
	struct rs_rec r = { 0 };
	struct hci *h;

	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 3, rs_done, &r), 0);
	expect_enable(h, 0, 0x01);		/* Unknown HCI Command */
	expect_accept(h, 3);
	settle(h, &r, 1, 3);
	rdevs[1].irk[0] ^= 1;
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 3, rs_done, &r), 0);
	expect_accept(h, 3);
	settle(h, &r, 2, 3);
	hci_free(h);

	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 3, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	expect_entry(h, 2, 0x07, 0);		/* Memory Capacity Exceeded */
	expect_enable(h, 1, 0);
	expect_accept(h, 3);
	settle(h, &r, 3, 3);
	hci_free(h);

	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 3, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0x12, 0);		/* refused: the next one */
	expect_entry(h, 2, 0, 0x01);		/* privacy mode refused */
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_accept(h, 3);
	settle(h, &r, 4, 3);
	rdevs[1].irk[0] ^= 1;
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 3, rs_done, &r), 0);
	expect_accept(h, 3);
	settle(h, &r, 5, 3);
	hci_free(h);
}

/*
 * During a scan the resolving list waits for it to end, without giving
 * up; a list replaced meanwhile ends at once.
 */
ATF_TC_WITHOUT_HEAD(resolving_scanning);
ATF_TC_BODY(resolving_scanning, tc)
{
	struct rs_rec r = { 0 }, r2 = { 0 };
	struct hci *h;
	int i;

	rdevs_make();
	h = setup();
	hci_scanning(h, true);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	expect_enable(h, 0, 0x0c);		/* Command Disallowed */
	for (i = 0; i < 2 * HCI_RETRIES; i++) {
		now_ms += HCI_RETRY_MS;
		hci_timer(h);
		ATF_CHECK_EQ(sent_op(), 0);	/* waits, does not give up */
	}
	ATF_CHECK_EQ(r.calls, 0);
	hci_scanning(h, false);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	hci_scanning(h, true);			/* a scan starts meanwhile */
	expect(h, OP_RES_ADD, 0x0c, NULL, NULL);
	ATF_CHECK_EQ(sent_op(), 0);
	hci_scanning(h, false);
	expect_entry(h, 1, 0, 0);
	expect_enable(h, 1, 0);
	expect_accept(h, 2);
	settle(h, &r, 1, 2);
	/* Replaced while waiting: ended, and the next one starts */
	rdevs[1].irk[0] ^= 1;
	hci_scanning(h, true);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	expect_enable(h, 0, 0x0c);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 1, rs_done, &r2), 0);
	hci_timer(h);
	ATF_CHECK(r.calls == 2 && r.error == ECANCELED);
	expect_enable(h, 0, 0x0c);		/* the next one waits too */
	hci_scanning(h, false);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_accept(h, 1);
	settle(h, &r2, 1, 1);
	hci_free(h);
}

/* Command Disallowed for a step, through all its retries (F5c). */
static void
busy_enable(struct hci *h, uint8_t on)
{
	int i;

	expect_enable(h, on, 0x0c);
	for (i = 0; i < HCI_RETRIES; i++) {
		now_ms += HCI_RETRY_MS;
		hci_timer(h);
		expect_enable(h, on, 0x0c);
	}
}

/*
 * Refused as busy beyond the retries, with no scan of ours: the
 * accept list is set and auto-connect is on, resolution is not taken as
 * unsupported, and the whole is set again HCI_RES_AGAIN_MS later until
 * it is accepted; meanwhile the same list is not taken as written, and a
 * new list takes its place (F5c).
 */
ATF_TC_WITHOUT_HEAD(resolving_busy);
ATF_TC_BODY(resolving_busy, tc)
{
	struct rs_rec r = { 0 }, r2 = { 0 };
	struct hci *h;

	/* Refused turning on: again later, then on. */
	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	busy_enable(h, 1);
	expect_accept(h, 2);
	settle(h, &r, 1, 2);
	ATF_CHECK(k_on);
	now_ms += HCI_RES_AGAIN_MS - 1;
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);
	now_ms += 1;
	hci_timer(h);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	busy_enable(h, 1);			/* still busy: again */
	expect_accept(h, 2);
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);
	/* The same list meanwhile: written in full, not taken as done. */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	expect_enable(h, 1, 0);			/* accepted */
	expect_accept(h, 2);
	settle(h, &r, 2, 2);
	ATF_CHECK(k_on);
	now_ms += 3 * HCI_RES_AGAIN_MS;		/* nothing more */
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	settle(h, &r, 3, 2);			/* now as it should be */
	ATF_CHECK(r.calls == 3);
	hci_free(h);

	/* Refused turning off: not taken as unsupported. */
	memset(&r, 0, sizeof(r));
	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	busy_enable(h, 0);
	expect_accept(h, 2);
	settle(h, &r, 1, 2);
	now_ms += HCI_RES_AGAIN_MS;
	hci_timer(h);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	expect_enable(h, 1, 0);
	expect_accept(h, 2);
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);
	ATF_CHECK_EQ(r.calls, 1);		/* nobody waited for it */
	hci_free(h);

	/* A new list before the time: it is set, and nothing after. */
	memset(&r, 0, sizeof(r));
	rdevs_make();
	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	busy_enable(h, 0);
	expect_accept(h, 2);
	settle(h, &r, 1, 2);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 3, rs_done, &r2), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	expect_entry(h, 2, 0, 0);
	expect_enable(h, 1, 0);
	expect_accept(h, 3);
	settle(h, &r2, 1, 3);
	now_ms += 2 * HCI_RES_AGAIN_MS;
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);
	/* Freed while waiting: nothing called. */
	ATF_REQUIRE_EQ(hci_reconnect_set(h, rdevs, 2, rs_done, &r), 0);
	expect_enable(h, 0, 0);
	expect(h, OP_RES_CLEAR, 0, NULL, NULL);
	expect_entry(h, 1, 0, 0);
	busy_enable(h, 1);
	expect_accept(h, 2);
	settle(h, &r, 2, 2);
	hci_free(h);
	ATF_CHECK_EQ(r.calls, 2);
}

ATF_TC_WITHOUT_HEAD(reconnect_replaced);
ATF_TC_BODY(reconnect_replaced, tc)
{
	struct rs_rec a = { 0 }, b = { 0 }, c = { 0 };
	uint8_t ok = 0, no = 0x0c;
	struct hci *h;

	h = setup();
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &a), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 1, rs_done, &b), 0);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &c), 0);
	hci_timer(h);
	ATF_CHECK_EQ(a.calls, 0);			/* still running */
	ATF_CHECK(b.calls == 1 && b.error == ECANCELED);
	k_log[0] = '\0';
	cmd_complete(h, OP_CLEAR, &ok, 1);		/* a's answer */
	hci_timer(h);
	ATF_CHECK(a.calls == 1 && a.error == ECANCELED);
	ATF_CHECK_STREQ(k_log, "g0g");			/* c starts */
	answer_list(h, 2, 0);
	hci_timer(h);
	ATF_CHECK(c.calls == 1 && c.error == 0 && c.added == 2);
	ATF_CHECK(k_on);

	/* Replaced while waiting to retry: ended at once. */
	memset(&a, 0, sizeof(a));
	memset(&b, 0, sizeof(b));
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 1, rs_done, &a), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);
	cmd_complete(h, OP_CLEAR, &no, 1);
	ATF_REQUIRE_EQ(hci_reconnect_set(h, devs, 2, rs_done, &b), 0);
	ATF_CHECK_EQ(sent_op(), OP_CLEAR);		/* b's */
	hci_timer(h);
	ATF_CHECK(a.calls == 1 && a.error == ECANCELED);
	now_ms += HCI_RETRY_MS;
	hci_timer(h);
	ATF_CHECK_EQ(sent_op(), 0);			/* no retry for a */
	/* Freed while running: ECANCELED once. */
	hci_free(h);
	ATF_CHECK(b.calls == 1 && b.error == ECANCELED);
}

/* Set up, reset (INITED cleared, G11), and the kernel failing. */
ATF_TC_WITHOUT_HEAD(ready);
ATF_TC_BODY(ready, tc)
{
	struct hci *h;
	bool r;

	h = setup();
	k_state = NG_HCI_UNIT_READY;
	ATF_REQUIRE_EQ(hci_ready(h, &r), 0);
	ATF_CHECK(r);
	k_state = NG_HCI_UNIT_CONNECTED;
	ATF_REQUIRE_EQ(hci_ready(h, &r), 0);
	ATF_CHECK(!r);
	k_state = -1;
	ATF_CHECK_EQ(hci_ready(h, &r), EIO);
	k_state = NG_HCI_UNIT_READY;
	hci_free(h);
}

ATF_TC_WITHOUT_HEAD(links);
ATF_TC_BODY(links, tc)
{
	struct hci_link l[4];
	struct hci *h;
	size_t n;

	h = setup();
	memset(k_cons, 0, sizeof(k_cons));
	k_cons[0].link_type = NG_HCI_LINK_LE_RANDOM;
	k_cons[0].state = NG_HCI_CON_OPEN;
	k_cons[0].con_handle = 0x42;
	k_cons[0].encryption_mode = NG_HCI_ENCRYPTION_MODE_P2P;
	memcpy(&k_cons[0].bdaddr, devs[0].addr, 6);
	k_cons[1] = k_cons[0];
	k_cons[1].link_type = NG_HCI_LINK_ACL;		/* Classic */
	k_cons[2] = k_cons[0];
	k_cons[2].state = NG_HCI_CON_OPEN - 1;		/* not open */
	k_cons[3] = k_cons[0];
	k_cons[3].con_handle = 0x0f00;
	k_cons[4] = k_cons[0];
	k_cons[4].link_type = NG_HCI_LINK_LE_PUBLIC;
	k_cons[4].role = 1;
	k_cons[4].con_handle = 0x43;
	k_cons[4].encryption_mode = NG_HCI_ENCRYPTION_MODE_NONE;
	k_ncons = 5;
	ATF_REQUIRE_EQ(hci_links(h, l, nitems(l), &n), 0);
	ATF_REQUIRE_EQ(n, 2);
	ATF_CHECK(l[0].handle == 0x42 && l[0].peer_type == 1 &&
	    l[0].encrypted && l[0].role == 0);
	ATF_CHECK(memcmp(l[0].peer, devs[0].addr, 6) == 0);
	ATF_CHECK(l[1].handle == 0x43 && l[1].peer_type == 0 &&
	    !l[1].encrypted && l[1].role == 1);
	ATF_REQUIRE_EQ(hci_links(h, l, 1, &n), 0);
	ATF_CHECK_EQ(n, 1);
	k_con_error = EIO;
	ATF_CHECK_EQ(hci_links(h, l, nitems(l), &n), EIO);
	ATF_CHECK_EQ(n, 0);
	hci_free(h);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, filter);
	ATF_TP_ADD_TC(tp, good_events);
	ATF_TP_ADD_TC(tp, damaged_events);
	ATF_TP_ADD_TC(tp, enhanced_event);
	ATF_TP_ADD_TC(tp, le_extended_probe);
	ATF_TP_ADD_TC(tp, le_extended_set);
	ATF_TP_ADD_TC(tp, ext_adv_report);
	ATF_TP_ADD_TC(tp, random_bytes);
	ATF_TP_ADD_TC(tp, commands);
	ATF_TP_ADD_TC(tp, queue_and_arguments);
	ATF_TP_ADD_TC(tp, send_fails);
	ATF_TP_ADD_TC(tp, reconnect_list);
	ATF_TP_ADD_TC(tp, free_turns_off);
	ATF_TP_ADD_TC(tp, reconnect_disallowed);
	ATF_TP_ADD_TC(tp, reconnect_no_answer);
	ATF_TP_ADD_TC(tp, reconnect_refused);
	ATF_TP_ADD_TC(tp, reconnect_unsupported);
	ATF_TP_ADD_TC(tp, reconnect_replaced);
	ATF_TP_ADD_TC(tp, resolving_list);
	ATF_TP_ADD_TC(tp, resolving_refused);
	ATF_TP_ADD_TC(tp, resolving_scanning);
	ATF_TP_ADD_TC(tp, resolving_busy);
	ATF_TP_ADD_TC(tp, links);
	ATF_TP_ADD_TC(tp, ready);
	return (atf_no_error());
}
