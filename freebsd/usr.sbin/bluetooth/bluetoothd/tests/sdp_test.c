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
 * sdp.c: the request it sends, answers whole and in pieces, every
 * damaged response refused with the right error, a device that never
 * answers, the data element reader against each type and size, and the
 * HID and PnP records, the DualSense's among them (K452), read or
 * refused.  Random and mutated answers must not crash it (run under
 * ASan too).
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/fnv_hash.h>

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "clock.h"
#include "sdp.h"

/* The DualSense's Report descriptor, read with bthidcontrol (K452). */
static const uint8_t ds_desc[320] = {
	0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
	0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95,
	0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46,
	0x3b, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x0e, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
	0x95, 0x0e, 0x81, 0x02, 0x75, 0x06, 0x95, 0x01, 0x81, 0x01, 0x05, 0x01,
	0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95,
	0x02, 0x81, 0x02, 0x06, 0x00, 0xff, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75,
	0x08, 0x95, 0x4d, 0x85, 0x31, 0x09, 0x31, 0x91, 0x02, 0x09, 0x3b, 0x81,
	0x02, 0x85, 0x32, 0x09, 0x32, 0x95, 0x8d, 0x91, 0x02, 0x85, 0x33, 0x09,
	0x33, 0x95, 0xcd, 0x91, 0x02, 0x85, 0x34, 0x09, 0x34, 0x96, 0x0d, 0x01,
	0x91, 0x02, 0x85, 0x35, 0x09, 0x35, 0x96, 0x4d, 0x01, 0x91, 0x02, 0x85,
	0x36, 0x09, 0x36, 0x96, 0x8d, 0x01, 0x91, 0x02, 0x85, 0x37, 0x09, 0x37,
	0x96, 0xcd, 0x01, 0x91, 0x02, 0x85, 0x38, 0x09, 0x38, 0x96, 0x0d, 0x02,
	0x91, 0x02, 0x85, 0x39, 0x09, 0x39, 0x96, 0x22, 0x02, 0x91, 0x02, 0x06,
	0x80, 0xff, 0x85, 0x05, 0x09, 0x33, 0x95, 0x28, 0xb1, 0x02, 0x85, 0x08,
	0x09, 0x34, 0x95, 0x2f, 0xb1, 0x02, 0x85, 0x09, 0x09, 0x24, 0x95, 0x13,
	0xb1, 0x02, 0x85, 0x0b, 0x09, 0x41, 0x95, 0x29, 0xb1, 0x02, 0x85, 0x20,
	0x09, 0x26, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x22, 0x09, 0x40, 0x95, 0x3f,
	0xb1, 0x02, 0x85, 0x80, 0x09, 0x28, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x81,
	0x09, 0x29, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x82, 0x09, 0x2a, 0x95, 0x09,
	0xb1, 0x02, 0x85, 0x83, 0x09, 0x2b, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf1,
	0x09, 0x31, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf2, 0x09, 0x32, 0x95, 0x0f,
	0xb1, 0x02, 0x85, 0xf0, 0x09, 0x30, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf4,
	0x09, 0x2c, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf5, 0x09, 0x2d, 0x95, 0x07,
	0xb1, 0x02, 0x85, 0xf6, 0x09, 0x2e, 0x96, 0x22, 0x02, 0xb1, 0x02, 0x85,
	0xf7, 0x09, 0x2f, 0x95, 0x07, 0xb1, 0x02, 0xc0,
};

static time_t now = 1000;

static time_t
fclock(void)
{

	return (now);
}

/* A growing buffer of data elements. */
struct buf {
	uint8_t	b[16384];
	size_t	n;
};

static void
put(struct buf *b, const void *p, size_t n)
{

	ATF_REQUIRE(b->n + n <= sizeof(b->b));
	memcpy(b->b + b->n, p, n);
	b->n += n;
}

static void
put8(struct buf *b, uint8_t v)
{

	put(b, &v, 1);
}

static void
u8(struct buf *b, uint8_t v)
{

	put8(b, SDP_DE_UINT << 3 | 0);
	put8(b, v);
}

static void
u16(struct buf *b, uint16_t v)
{
	uint8_t x[2];

	put8(b, SDP_DE_UINT << 3 | 1);
	be16enc(x, v);
	put(b, x, 2);
}

static void
uuid(struct buf *b, uint16_t v)
{
	uint8_t x[2];

	put8(b, SDP_DE_UUID << 3 | 1);
	be16enc(x, v);
	put(b, x, 2);
}

static void
boolean(struct buf *b, bool v)
{

	put8(b, SDP_DE_BOOL << 3);
	put8(b, v ? 1 : 0);
}

/* A sequence (or text) header with a 16-bit length, filled in later. */
static size_t
open_(struct buf *b, uint8_t type)
{

	put8(b, type << 3 | 6);
	put8(b, 0);
	put8(b, 0);
	return (b->n);
}

static void
close_(struct buf *b, size_t at)
{

	be16enc(b->b + at - 2, (uint16_t)(b->n - at));
}

static void
text(struct buf *b, const uint8_t *p, size_t n)
{
	size_t at;

	at = open_(b, SDP_DE_TEXT);
	put(b, p, n);
	close_(b, at);
}

/* ((L2CAP, psm), (HIDP)) */
static void
stack(struct buf *b, uint16_t psm)
{
	size_t s, d;

	s = open_(b, SDP_DE_SEQ);
	d = open_(b, SDP_DE_SEQ);
	uuid(b, SDP_UUID_L2CAP);
	u16(b, psm);
	close_(b, d);
	d = open_(b, SDP_DE_SEQ);
	uuid(b, SDP_UUID_HIDP);
	close_(b, d);
	close_(b, s);
}

struct hid_opts {
	uint16_t	 control, interrupt;
	const uint8_t	*desc;
	size_t		 desc_len;
	bool		 no_desc, no_more;
};

/* One HID record, attributes in ascending order. */
static void
hid_record(struct buf *b, const struct hid_opts *o)
{
	size_t r, l, d;

	r = open_(b, SDP_DE_SEQ);
	u16(b, 0x0000);
	put8(b, SDP_DE_UINT << 3 | 2);
	put(b, "\x00\x01\x00\x01", 4);
	u16(b, SDP_ATTR_PROTOCOLS);
	stack(b, o->control);
	if (!o->no_more) {
		u16(b, SDP_ATTR_MORE_PROTOCOLS);
		l = open_(b, SDP_DE_SEQ);
		stack(b, o->interrupt);
		close_(b, l);
	}
	u16(b, SDP_ATTR_HID_PARSER_VERSION);
	u16(b, 0x0111);
	u16(b, SDP_ATTR_HID_SUBCLASS);
	u8(b, 0x08);
	u16(b, SDP_ATTR_HID_COUNTRY);
	u8(b, 0x00);
	u16(b, SDP_ATTR_HID_VIRTUAL_CABLE);
	boolean(b, false);
	u16(b, SDP_ATTR_HID_RECONNECT);
	boolean(b, true);
	if (!o->no_desc) {
		u16(b, SDP_ATTR_HID_DESCRIPTORS);
		l = open_(b, SDP_DE_SEQ);
		d = open_(b, SDP_DE_SEQ);
		u8(b, 0x22);
		text(b, o->desc, o->desc_len);
		close_(b, d);
		close_(b, l);
	}
	u16(b, SDP_ATTR_HID_BATTERY);
	boolean(b, true);
	u16(b, SDP_ATTR_HID_CONNECTABLE);
	boolean(b, false);
	close_(b, r);
}

static void
ds_answer(struct buf *b)
{
	struct hid_opts o = { 0x11, 0x13, ds_desc, sizeof(ds_desc),
	    false, false };
	size_t all;

	b->n = 0;
	all = open_(b, SDP_DE_SEQ);
	hid_record(b, &o);
	close_(b, all);
}

/* The transport: what was sent, what done() said. */
static struct {
	uint8_t	 sent[64][128];
	size_t	 sent_len[64];
	int	 nsent;
	int	 fail_send_at;	/* 1-based; 0 never */
	int	 done;
	int	 error;
	uint8_t	 lists[SDP_MAX_ANSWER];
	size_t	 len;
} t;

static int
t_send(void *arg, const uint8_t *pdu, size_t len)
{

	(void)arg;
	if (t.fail_send_at != 0 && t.nsent + 1 == t.fail_send_at)
		return (-1);
	ATF_REQUIRE(t.nsent < 64 && len <= sizeof(t.sent[0]));
	memcpy(t.sent[t.nsent], pdu, len);
	t.sent_len[t.nsent++] = len;
	return (0);
}

static void
t_done(void *arg, int error, const uint8_t *lists, size_t len)
{

	(void)arg;
	t.done++;
	t.error = error;
	if (error == 0) {
		ATF_REQUIRE(len <= sizeof(t.lists));
		memcpy(t.lists, lists, len);
		t.len = len;
	} else
		ATF_CHECK(lists == NULL && len == 0);
}

static const struct sdp_ops ops = { t_send, t_done };
static const uint32_t hid_ranges[] = { 0x00000000, 0x00040004,
    0x000d000d, 0x02010210 };

static struct sdp_query *
start(uint16_t imtu)
{
	struct sdp_query *q;

	memset(&t, 0, sizeof(t));
	clock_s_fn = fclock;
	q = sdp_query_new(&ops, NULL, imtu, SDP_UUID_HID, hid_ranges, 4);
	ATF_REQUIRE(q != NULL);
	ATF_REQUIRE_EQ(sdp_query_start(q), 0);
	return (q);
}

/* A response to the last request: count octets of lists, then cont. */
static void
respond(struct sdp_query *q, const uint8_t *lists, size_t count,
    const uint8_t *cont, size_t cont_len)
{
	uint8_t pdu[1024];
	size_t n;

	ATF_REQUIRE(t.nsent > 0);
	pdu[0] = SDP_SERVICE_SEARCH_ATTR_RSP;
	memcpy(pdu + 1, t.sent[t.nsent - 1] + 1, 2);	/* its TID */
	be16enc(pdu + 5, (uint16_t)count);
	memcpy(pdu + 7, lists, count);
	pdu[7 + count] = (uint8_t)cont_len;
	memcpy(pdu + 8 + count, cont, cont_len);
	n = 8 + count + cont_len;
	be16enc(pdu + 3, (uint16_t)(n - 5));
	sdp_query_input(q, pdu, n);
}

/* The request on the wire, octet by octet (4.7.1). */
ATF_TC_WITHOUT_HEAD(request);
ATF_TC_BODY(request, tc)
{
	static const uint8_t want[] = {
		0x06, 0x00, 0x01, 0x00, 0x1e,		/* header */
		0x35, 0x03, 0x19, 0x11, 0x24,		/* (HID) */
		0x02, 0x88,				/* 672 - 24 */
		0x35, 0x14,				/* four ranges */
		0x0a, 0x00, 0x00, 0x00, 0x00,
		0x0a, 0x00, 0x04, 0x00, 0x04,
		0x0a, 0x00, 0x0d, 0x00, 0x0d,
		0x0a, 0x02, 0x01, 0x02, 0x10,
		0x00 };					/* no state */
	struct sdp_query *q;

	q = start(672);
	ATF_REQUIRE_EQ(t.nsent, 1);
	ATF_CHECK_EQ(t.sent_len[0], sizeof(want));
	ATF_CHECK(memcmp(t.sent[0], want, sizeof(want)) == 0);
	ATF_CHECK_EQ(sdp_query_deadline(q), now + SDP_TIMEOUT);
	ATF_CHECK_EQ(sdp_query_start(q), EALREADY);
	sdp_query_free(q);
}

/* Bad arguments to sdp_query_new(). */
ATF_TC_WITHOUT_HEAD(new_refuses);
ATF_TC_BODY(new_refuses, tc)
{
	static const uint32_t down[] = { 0x00050001 };
	static const uint32_t overlap[] = { 0x00000005, 0x00050006 };
	static const uint32_t nine[9] = { 0 };
	static const struct sdp_ops no_done = { t_send, NULL };

	ATF_CHECK(sdp_query_new(&ops, NULL, 47, 0x1124, hid_ranges, 4) ==
	    NULL);
	ATF_CHECK(sdp_query_new(&ops, NULL, 672, 0x1124, hid_ranges, 0) ==
	    NULL);
	ATF_CHECK(sdp_query_new(&ops, NULL, 672, 0x1124, nine, 9) == NULL);
	ATF_CHECK(sdp_query_new(&ops, NULL, 672, 0x1124, down, 1) == NULL);
	ATF_CHECK(sdp_query_new(&ops, NULL, 672, 0x1124, overlap, 2) ==
	    NULL);
	ATF_CHECK(sdp_query_new(&no_done, NULL, 672, 0x1124, hid_ranges,
	    4) == NULL);
	ATF_CHECK(sdp_query_new(NULL, NULL, 672, 0x1124, hid_ranges, 4) ==
	    NULL);
}

/* The DualSense's record in one response, then read. */
ATF_TC_WITHOUT_HEAD(whole);
ATF_TC_BODY(whole, tc)
{
	struct sdp_query *q;
	struct sdp_hid h;
	struct buf b;

	ds_answer(&b);
	ATF_REQUIRE(b.n <= 648);
	q = start(672);
	respond(q, b.b, b.n, NULL, 0);
	ATF_REQUIRE_EQ(t.done, 1);
	ATF_REQUIRE_EQ(t.error, 0);
	ATF_CHECK_EQ(t.len, b.n);
	ATF_CHECK_EQ(sdp_query_deadline(q), 0);
	ATF_REQUIRE_EQ(sdp_read_hid(t.lists, t.len, &h), 0);
	ATF_CHECK_EQ(h.control_psm, 0x11);
	ATF_CHECK_EQ(h.interrupt_psm, 0x13);
	ATF_CHECK_EQ(h.parser_version, 0x0111);
	ATF_CHECK_EQ(h.subclass, 0x08);
	ATF_CHECK_EQ(h.virtual_cable, 0);
	ATF_CHECK_EQ(h.reconnect_initiate, 1);
	ATF_CHECK_EQ(h.battery_power, 1);
	ATF_CHECK_EQ(h.normally_connectable, 0);
	ATF_CHECK_EQ(h.boot_device, -1);
	ATF_CHECK_EQ(h.supervision_timeout, 0);
	ATF_REQUIRE_EQ(h.descriptor_len, sizeof(ds_desc));
	ATF_CHECK(memcmp(h.descriptor, ds_desc, sizeof(ds_desc)) == 0);
	/* Anything after the end is ignored. */
	respond(q, b.b, 10, NULL, 0);
	ATF_CHECK_EQ(t.done, 1);
	sdp_query_free(q);
}

/*
 * In pieces: the server splits wherever it likes (4.3), here every 37
 * octets, so elements are cut in two.  Each request is the first again
 * with a new TID and the state given.
 */
ATF_TC_WITHOUT_HEAD(continued);
ATF_TC_BODY(continued, tc)
{
	struct sdp_query *q;
	struct sdp_hid h;
	struct buf b;
	uint8_t cont[16];
	size_t off, n, i;
	int round;

	ds_answer(&b);
	q = start(672);
	for (off = 0, round = 0; off < b.n; off += n, round++) {
		n = b.n - off < 37 ? b.n - off : 37;
		for (i = 0; i < sizeof(cont); i++)
			cont[i] = (uint8_t)(round * 16 + i);
		respond(q, b.b + off, n, cont,
		    off + n < b.n ? 1 + round % 16 : 0);
		if (off + n < b.n) {
			ATF_REQUIRE_EQ(t.done, 0);
			ATF_REQUIRE_EQ(t.nsent, round + 2);
			/* TID up by one; state echoed at the end. */
			ATF_CHECK_EQ(be16dec(t.sent[round + 1] + 1),
			    round + 2);
			ATF_CHECK_EQ(t.sent_len[round + 1],
			    t.sent_len[0] + 1 + round % 16);
			ATF_CHECK_EQ(t.sent[round + 1][34], 1 + round % 16);
			ATF_CHECK(memcmp(t.sent[round + 1] + 35, cont,
			    1 + round % 16) == 0);
			ATF_CHECK(memcmp(t.sent[round + 1] + 5,
			    t.sent[0] + 5, 29) == 0);
		}
	}
	ATF_REQUIRE_EQ(t.done, 1);
	ATF_REQUIRE_EQ(t.error, 0);
	ATF_CHECK_EQ(t.len, b.n);
	ATF_CHECK(memcmp(t.lists, b.b, b.n) == 0);
	ATF_CHECK_EQ(sdp_read_hid(t.lists, t.len, &h), 0);
	sdp_query_free(q);
}

/* One damaged response; the error done() must give. */
static void
damaged(const uint8_t *pdu, size_t len, bool keep_tid, int want)
{
	struct sdp_query *q;
	uint8_t x[64];

	q = start(672);
	ATF_REQUIRE(len <= sizeof(x));
	memcpy(x, pdu, len);
	if (keep_tid && len >= 3)
		memcpy(x + 1, t.sent[0] + 1, 2);
	sdp_query_input(q, x, len);
	ATF_CHECK_EQ_MSG(t.done, 1, "len %zu", len);
	ATF_CHECK_EQ_MSG(t.error, want, "len %zu: %d", len, t.error);
	sdp_query_free(q);
}

ATF_TC_WITHOUT_HEAD(damaged_responses);
ATF_TC_BODY(damaged_responses, tc)
{
	/* A good empty answer: ID, TID, length 5, count 2, (), no state. */
	static const uint8_t good[] = { 0x07, 0, 0, 0x00, 0x05, 0x00, 0x02,
	    0x35, 0x00, 0x00 };
	uint8_t x[64];

	damaged(good, sizeof(good), true, 0);
	damaged(good, 4, true, EPROTO);			/* short header */
	damaged(good, sizeof(good), false, EPROTO);	/* TID 0 */
	memcpy(x, good, sizeof(good));
	x[4] = 0x06;					/* length + 1 */
	damaged(x, sizeof(good), true, EPROTO);
	x[4] = 0x04;					/* length - 1 */
	damaged(x, sizeof(good), true, EPROTO);
	memcpy(x, good, sizeof(good));
	x[0] = 0x05;					/* another PDU */
	damaged(x, sizeof(good), true, EPROTO);
	x[0] = 0x00;
	damaged(x, sizeof(good), true, EPROTO);
	memcpy(x, good, sizeof(good));
	x[6] = 0x03;					/* count past end */
	damaged(x, sizeof(good), true, EPROTO);
	x[5] = 0x02;					/* count > max */
	x[6] = 0x89;
	damaged(x, sizeof(good), true, EPROTO);
	memcpy(x, good, sizeof(good));
	x[9] = 0x01;					/* state missing */
	damaged(x, sizeof(good), true, EPROTO);
	/* State of 17 octets. */
	memcpy(x, good, 9);
	x[4] = 0x05 + 17;
	x[9] = 17;
	memset(x + 10, 0xaa, 17);
	damaged(x, 27, true, EPROTO);
	/* Parameters too short for a count and state. */
	memcpy(x, good, 7);
	x[4] = 0x02;
	damaged(x, 7, true, EPROTO);
	/* SDP_ERROR_RSP: EIO and its code; without a code, EPROTO. */
	memcpy(x, "\x01\x00\x00\x00\x02\x00\x03", 7);
	damaged(x, 7, true, EIO);
	memcpy(x, "\x01\x00\x00\x00\x01\x00", 6);
	damaged(x, 6, true, EPROTO);
}

ATF_TC_WITHOUT_HEAD(server_error);
ATF_TC_BODY(server_error, tc)
{
	struct sdp_query *q;
	uint8_t x[7] = { 0x01, 0, 0, 0x00, 0x02, 0x00, 0x06 };

	q = start(672);
	memcpy(x + 1, t.sent[0] + 1, 2);
	sdp_query_input(q, x, sizeof(x));
	ATF_CHECK_EQ(t.error, EIO);
	ATF_CHECK_EQ(sdp_query_server_error(q), 0x0006);
	sdp_query_free(q);
}

/* Nothing asked, nothing pending: a packet then is a broken server. */
ATF_TC_WITHOUT_HEAD(unasked);
ATF_TC_BODY(unasked, tc)
{
	static const uint8_t good[] = { 0x07, 0, 1, 0x00, 0x05, 0x00, 0x02,
	    0x35, 0x00, 0x00 };
	struct sdp_query *q;

	memset(&t, 0, sizeof(t));
	q = sdp_query_new(&ops, NULL, 672, SDP_UUID_HID, hid_ranges, 4);
	ATF_REQUIRE(q != NULL);
	sdp_query_input(q, good, sizeof(good));
	ATF_CHECK_EQ(t.done, 1);
	ATF_CHECK_EQ(t.error, EPROTO);
	ATF_CHECK_EQ(sdp_query_start(q), EALREADY);
	sdp_query_free(q);
}

/* A device that never answers: ETIMEDOUT at the deadline, not before. */
ATF_TC_WITHOUT_HEAD(timeout);
ATF_TC_BODY(timeout, tc)
{
	struct sdp_query *q;

	q = start(672);
	now += SDP_TIMEOUT - 1;
	sdp_query_timeout(q);
	ATF_CHECK_EQ(t.done, 0);
	now += 1;
	sdp_query_timeout(q);
	ATF_CHECK_EQ(t.done, 1);
	ATF_CHECK_EQ(t.error, ETIMEDOUT);
	ATF_CHECK_EQ(sdp_query_deadline(q), 0);
	sdp_query_timeout(q);
	ATF_CHECK_EQ(t.done, 1);
	sdp_query_free(q);
}

/* send() failing: at the start (no done()), and on a continuation. */
ATF_TC_WITHOUT_HEAD(send_fails);
ATF_TC_BODY(send_fails, tc)
{
	struct sdp_query *q;
	uint8_t c = 1;

	memset(&t, 0, sizeof(t));
	t.fail_send_at = 1;
	q = sdp_query_new(&ops, NULL, 672, SDP_UUID_HID, hid_ranges, 4);
	ATF_REQUIRE(q != NULL);
	ATF_CHECK_EQ(sdp_query_start(q), ENOTCONN);
	ATF_CHECK_EQ(t.done, 0);
	sdp_query_free(q);

	q = start(672);
	t.fail_send_at = 2;
	respond(q, (const uint8_t *)"\x35\x00", 2, &c, 1);
	ATF_CHECK_EQ(t.done, 1);
	ATF_CHECK_EQ(t.error, ENOTCONN);
	sdp_query_free(q);
}

/* Too much: past SDP_MAX_ANSWER, or more than SDP_MAX_REQUESTS. */
ATF_TC_WITHOUT_HEAD(too_much);
ATF_TC_BODY(too_much, tc)
{
	struct sdp_query *q;
	uint8_t zeros[648], c = 1;
	int i;

	memset(zeros, 0, sizeof(zeros));
	q = start(672);
	for (i = 0; t.done == 0 && i < 100; i++)
		respond(q, zeros, sizeof(zeros), &c, 1);
	ATF_CHECK_EQ(t.error, EMSGSIZE);
	ATF_CHECK_EQ(i, SDP_MAX_ANSWER / 648 + 1);
	sdp_query_free(q);

	q = start(672);
	for (i = 0; t.done == 0 && i < 100; i++)
		respond(q, zeros, 2, &c, 1);
	ATF_CHECK_EQ(t.error, EMSGSIZE);
	ATF_CHECK_EQ(t.nsent, SDP_MAX_REQUESTS);
	sdp_query_free(q);
}

/* Each type with each size index: allowed or EPROTO (Table 3.1, 3.2). */
ATF_TC_WITHOUT_HEAD(elements);
ATF_TC_BODY(elements, tc)
{
	/* allowed[type] has bit idx set when the size index is allowed. */
	static const uint8_t allowed[32] = { 0x01, 0x1f, 0x1f, 0x16, 0xe0,
	    0x01, 0xe0, 0xe0, 0xe0 };
	static const size_t fixed[] = { 1, 2, 4, 8, 16 };
	uint8_t x[64];
	const uint8_t *p;
	struct sdp_elem e;
	unsigned type, idx;
	size_t want;
	int r;

	for (type = 0; type < 32; type++)
		for (idx = 0; idx < 8; idx++) {
			memset(x, 0, sizeof(x));
			x[0] = (uint8_t)(type << 3 | idx);
			/* Lengths of 3 for the variable sizes. */
			if (idx == 5)
				x[1] = 3;
			else if (idx == 6)
				x[2] = 3;
			else if (idx == 7)
				x[4] = 3;
			p = x;
			r = sdp_elem_next(&p, x + sizeof(x), &e);
			if (!(allowed[type] & (1 << idx))) {
				ATF_CHECK_EQ_MSG(r, EPROTO, "%u/%u", type,
				    idx);
				continue;
			}
			ATF_REQUIRE_EQ_MSG(r, 0, "%u/%u", type, idx);
			if (type == SDP_DE_NIL)
				want = 0;
			else if (type == SDP_DE_BOOL)
				want = 1;
			else if (idx < 5)
				want = fixed[idx];
			else
				want = 3;
			ATF_CHECK_EQ_MSG(e.len, want, "%u/%u", type, idx);
			ATF_CHECK_EQ(e.type, type);
			ATF_CHECK(p == e.data + e.len);
		}
}

/* Lengths that do not fit, one octet short each. */
ATF_TC_WITHOUT_HEAD(element_bounds);
ATF_TC_BODY(element_bounds, tc)
{
	static const uint8_t cases[][6] = {
		{ 0x0a, 0, 0, 0 },		/* uint32, 3 of 4 */
		{ 0x1c, 0 },			/* UUID128, 1 of 16 */
		{ 0x35, 2, 0 },			/* seq of 2, 1 there */
		{ 0x36, 0 },			/* 16-bit length cut */
		{ 0x37, 0, 0, 0 },		/* 32-bit length cut */
		{ 0x37, 0xff, 0xff, 0xff, 0xff, 0 },	/* 4 GiB */
		{ 0x25 },			/* text, no length */
	};
	static const size_t lens[] = { 4, 2, 3, 2, 4, 6, 1 };
	const uint8_t *p;
	struct sdp_elem e;
	size_t i;

	for (i = 0; i < nitems(cases); i++) {
		p = cases[i];
		ATF_CHECK_EQ_MSG(sdp_elem_next(&p, cases[i] + lens[i], &e),
		    EPROTO, "case %zu", i);
		ATF_CHECK(p == cases[i]);
	}
	p = cases[0];
	ATF_CHECK_EQ(sdp_elem_next(&p, p, &e), EPROTO);
}

ATF_TC_WITHOUT_HEAD(values);
ATF_TC_BODY(values, tc)
{
	static const uint8_t u16b[] = { 0x19, 0x11, 0x24 };
	static const uint8_t u32b[] = { 0x1a, 0x00, 0x00, 0x11, 0x24 };
	static const uint8_t u32x[] = { 0x1a, 0x00, 0x01, 0x11, 0x24 };
	static const uint8_t u128[] = { 0x1c, 0x00, 0x00, 0x11, 0x24,
	    0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b,
	    0x34, 0xfb };
	uint8_t other[sizeof(u128)];
	static const uint8_t b2[] = { 0x28, 0x02 }, b0[] = { 0x28, 0x00 };
	static const uint8_t i16[] = { 0x11, 0x00, 0x01 };
	static const uint8_t u64[] = { 0x0b, 0, 0, 0, 0, 0, 0, 0, 1 };
	struct sdp_elem e;
	const uint8_t *p;
	uint16_t v;
	uint32_t n;
	bool b;

#define	ELEM(a)	(p = (a), sdp_elem_next(&p, (a) + sizeof(a), &e))
	ATF_REQUIRE_EQ(ELEM(u16b), 0);
	ATF_CHECK(sdp_elem_uuid16(&e, &v) == 0 && v == 0x1124);
	ATF_REQUIRE_EQ(ELEM(u32b), 0);
	ATF_CHECK(sdp_elem_uuid16(&e, &v) == 0 && v == 0x1124);
	ATF_REQUIRE_EQ(ELEM(u32x), 0);
	ATF_CHECK_EQ(sdp_elem_uuid16(&e, &v), ENOENT);
	ATF_REQUIRE_EQ(ELEM(u128), 0);
	ATF_CHECK(sdp_elem_uuid16(&e, &v) == 0 && v == 0x1124);
	memcpy(other, u128, sizeof(u128));
	other[16] ^= 1;
	ATF_REQUIRE_EQ(ELEM(other), 0);
	ATF_CHECK_EQ(sdp_elem_uuid16(&e, &v), ENOENT);
	ATF_CHECK_EQ(sdp_elem_uint(&e, &n), EPROTO);
	ATF_REQUIRE_EQ(ELEM(b2), 0);
	ATF_CHECK(sdp_elem_bool(&e, &b) == 0 && b);	/* 3.2 */
	ATF_REQUIRE_EQ(ELEM(b0), 0);
	ATF_CHECK(sdp_elem_bool(&e, &b) == 0 && !b);
	ATF_CHECK_EQ(sdp_elem_uuid16(&e, &v), EPROTO);
	ATF_REQUIRE_EQ(ELEM(i16), 0);
	ATF_CHECK_EQ(sdp_elem_uint(&e, &n), EPROTO);	/* signed */
	ATF_REQUIRE_EQ(ELEM(u64), 0);
	ATF_CHECK_EQ(sdp_elem_uint(&e, &n), EPROTO);	/* too wide */
#undef ELEM
}

/* HID records that are not usable, and one usable after them. */
ATF_TC_WITHOUT_HEAD(hid_records);
ATF_TC_BODY(hid_records, tc)
{
	static uint8_t big[4097];
	struct hid_opts o[] = {
		{ 0x11, 0x13, ds_desc, 10, true, false },	/* no desc */
		{ 0x11, 0x13, ds_desc, 10, false, true },	/* no intr */
		{ 0x19, 0x13, ds_desc, 10, false, false },	/* PSM */
		{ 0x11, 0x15, ds_desc, 10, false, false },	/* PSM */
		{ 0x11, 0x13, big, sizeof(big), false, false },	/* 4097 */
		{ 0x11, 0x13, ds_desc, 0, false, false },	/* empty */
	};
	struct hid_opts ok = { 0x11, 0x13, ds_desc, 20, false, false };
	struct sdp_hid h;
	struct sdp_pnp p;
	struct buf b;
	size_t i, all;

	for (i = 0; i < nitems(o); i++) {
		b.n = 0;
		all = open_(&b, SDP_DE_SEQ);
		hid_record(&b, &o[i]);
		close_(&b, all);
		ATF_CHECK_EQ_MSG(sdp_read_hid(b.b, b.n, &h), ENOENT,
		    "record %zu", i);
	}
	b.n = 0;
	all = open_(&b, SDP_DE_SEQ);
	for (i = 0; i < nitems(o); i++)
		hid_record(&b, &o[i]);
	hid_record(&b, &ok);
	close_(&b, all);
	ATF_REQUIRE_EQ(sdp_read_hid(b.b, b.n, &h), 0);
	ATF_CHECK_EQ(h.descriptor_len, 20);
	/* No PnP values in it. */
	ATF_CHECK_EQ(sdp_read_pnp(b.b, b.n, &p), ENOENT);
	/* Empty: no records. */
	ATF_CHECK_EQ(sdp_read_hid((const uint8_t *)"\x35\x00", 2, &h),
	    ENOENT);
}

/* Framing that is wrong is EPROTO, wherever it is. */
ATF_TC_WITHOUT_HEAD(hid_framing);
ATF_TC_BODY(hid_framing, tc)
{
	struct sdp_hid h;
	struct buf b;
	uint8_t x[64];

	ds_answer(&b);
	put8(&b, 0x00);				/* a nil after the end */
	ATF_CHECK_EQ(sdp_read_hid(b.b, b.n, &h), EPROTO);
	ds_answer(&b);
	ATF_CHECK_EQ(sdp_read_hid(b.b, b.n - 1, &h), EPROTO);
	b.b[0] = SDP_DE_ALT << 3 | 6;		/* not a sequence */
	ATF_CHECK_EQ(sdp_read_hid(b.b, b.n, &h), EPROTO);
	/* A record that is not a sequence. */
	memcpy(x, "\x35\x03\x09\x00\x01", 5);
	ATF_CHECK_EQ(sdp_read_hid(x, 5, &h), EPROTO);
	/* An attribute ID of 8 bits, and one without a value. */
	memcpy(x, "\x35\x06\x35\x04\x08\x01\x08\x01", 8);
	ATF_CHECK_EQ(sdp_read_hid(x, 8, &h), EPROTO);
	memcpy(x, "\x35\x05\x35\x03\x09\x00\x04", 7);
	ATF_CHECK_EQ(sdp_read_hid(x, 7, &h), EPROTO);
	ATF_CHECK_EQ(sdp_read_hid(x, 0, &h), EPROTO);
}

/* An alternative of stacks (5.1.5): its first HIDP stack is taken. */
ATF_TC_WITHOUT_HEAD(hid_alternative);
ATF_TC_BODY(hid_alternative, tc)
{
	struct sdp_hid h;
	struct buf b;
	size_t all, r, alt, l, d;

	b.n = 0;
	all = open_(&b, SDP_DE_SEQ);
	r = open_(&b, SDP_DE_SEQ);
	u16(&b, SDP_ATTR_PROTOCOLS);
	alt = open_(&b, SDP_DE_ALT);
	u8(&b, 7);				/* not a stack */
	stack(&b, 0x11);
	close_(&b, alt);
	u16(&b, SDP_ATTR_MORE_PROTOCOLS);
	l = open_(&b, SDP_DE_SEQ);
	stack(&b, 0x13);
	close_(&b, l);
	u16(&b, SDP_ATTR_HID_DESCRIPTORS);
	l = open_(&b, SDP_DE_SEQ);
	d = open_(&b, SDP_DE_SEQ);
	u8(&b, 0x23);				/* Physical: skipped */
	text(&b, ds_desc, 5);
	close_(&b, d);
	d = open_(&b, SDP_DE_SEQ);
	u8(&b, 0x22);
	text(&b, ds_desc, 7);
	close_(&b, d);
	close_(&b, l);
	u16(&b, SDP_ATTR_HID_SUPERVISION);
	u16(&b, 0x0c80);
	u16(&b, SDP_ATTR_HID_BOOT);
	put8(&b, SDP_DE_UINT << 3);		/* wrong type: ignored */
	put8(&b, 1);
	close_(&b, r);
	close_(&b, all);
	ATF_REQUIRE_EQ(sdp_read_hid(b.b, b.n, &h), 0);
	ATF_CHECK_EQ(h.descriptor_len, 7);
	ATF_CHECK_EQ(h.supervision_timeout, 0x0c80);
	ATF_CHECK_EQ(h.boot_device, -1);
	ATF_CHECK_EQ(h.reconnect_initiate, -1);
}

static void
pnp_record(struct buf *b, uint16_t vendor, bool primary, bool all4)
{
	size_t r;

	r = open_(b, SDP_DE_SEQ);
	u16(b, SDP_ATTR_PNP_VENDOR - 1);	/* SpecificationID */
	u16(b, 0x0103);
	u16(b, SDP_ATTR_PNP_VENDOR);
	u16(b, vendor);
	u16(b, SDP_ATTR_PNP_PRODUCT);
	u16(b, 0x0ce6);
	u16(b, SDP_ATTR_PNP_VERSION);
	u16(b, 0x0100);
	u16(b, SDP_ATTR_PNP_PRIMARY);
	boolean(b, primary);
	if (all4) {
		u16(b, SDP_ATTR_PNP_SOURCE);
		u16(b, 0x0002);
	}
	close_(b, r);
}

ATF_TC_WITHOUT_HEAD(pnp);
ATF_TC_BODY(pnp, tc)
{
	struct sdp_pnp p;
	struct buf b;
	size_t all;

	/* Incomplete, then not primary, then primary: the primary. */
	b.n = 0;
	all = open_(&b, SDP_DE_SEQ);
	pnp_record(&b, 0x1111, true, false);
	pnp_record(&b, 0x2222, false, true);
	pnp_record(&b, 0x054c, true, true);
	pnp_record(&b, 0x3333, true, true);
	close_(&b, all);
	ATF_REQUIRE_EQ(sdp_read_pnp(b.b, b.n, &p), 0);
	ATF_CHECK_EQ(p.vendor, 0x054c);
	ATF_CHECK_EQ(p.product, 0x0ce6);
	ATF_CHECK_EQ(p.version, 0x0100);
	ATF_CHECK_EQ(p.source, 2);
	ATF_CHECK(p.primary);
	/* None primary: the first complete one. */
	b.n = 0;
	all = open_(&b, SDP_DE_SEQ);
	pnp_record(&b, 0x2222, false, true);
	pnp_record(&b, 0x3333, false, true);
	close_(&b, all);
	ATF_REQUIRE_EQ(sdp_read_pnp(b.b, b.n, &p), 0);
	ATF_CHECK_EQ(p.vendor, 0x2222);
	ATF_CHECK(!p.primary);
	b.n = 0;
	all = open_(&b, SDP_DE_SEQ);
	pnp_record(&b, 0x2222, true, false);
	close_(&b, all);
	ATF_CHECK_EQ(sdp_read_pnp(b.b, b.n, &p), ENOENT);
}

/*
 * Hostile answers: every single octet of the DualSense's answer
 * changed to each of a few values, cut at every length, and random
 * octets.  Nothing may crash or read outside the buffer (ASan); a
 * descriptor found must lie inside the answer.
 */
ATF_TC_WITHOUT_HEAD(hostile);
ATF_TC_BODY(hostile, tc)
{
	static const uint8_t vals[] = { 0x00, 0x01, 0x07, 0x35, 0x36,
	    0x37, 0x7f, 0x80, 0xff };
	struct sdp_hid h;
	struct sdp_pnp p;
	struct buf b, m;
	uint8_t *heap;
	size_t i, j, len;
	int r;

	ds_answer(&b);
	for (i = 0; i < b.n; i++)
		for (j = 0; j < nitems(vals); j++) {
			m = b;
			m.b[i] = vals[j];
			heap = malloc(m.n);
			ATF_REQUIRE(heap != NULL);
			memcpy(heap, m.b, m.n);
			r = sdp_read_hid(heap, m.n, &h);
			ATF_CHECK(r == 0 || r == ENOENT || r == EPROTO);
			if (r == 0)
				ATF_CHECK(h.descriptor >= heap &&
				    h.descriptor + h.descriptor_len <=
				    heap + m.n);
			r = sdp_read_pnp(heap, m.n, &p);
			ATF_CHECK(r == 0 || r == ENOENT || r == EPROTO);
			free(heap);
		}
	for (len = 0; len < b.n; len++) {
		heap = malloc(len + 1);
		ATF_REQUIRE(heap != NULL);
		memcpy(heap, b.b, len);
		ATF_CHECK_EQ(sdp_read_hid(heap, len, &h), EPROTO);
		free(heap);
	}
	srandom(457);
	for (i = 0; i < 20000; i++) {
		len = (size_t)(random() % 64);
		heap = malloc(len + 1);
		ATF_REQUIRE(heap != NULL);
		for (j = 0; j < len; j++)
			heap[j] = (uint8_t)random();
		if (len > 0 && random() % 2)
			heap[0] = 0x35;
		r = sdp_read_hid(heap, len, &h);
		ATF_CHECK(r == 0 || r == ENOENT || r == EPROTO);
		(void)sdp_read_pnp(heap, len, &p);
		free(heap);
	}
}

/* Re-seal a changed saved record, so that only the change is judged. */
static void
reseal(uint8_t *b, size_t len)
{

	le32enc(b + len - 4, fnv_32_buf(b, len - 4, FNV1_32_INIT));
}

/*
 * The saved record: the DualSense's read back the same; every octet
 * changed is refused by the checksum; each part wrong, re-sealed, is
 * refused by its own check; unusable records are not saved.
 */
ATF_TC_WITHOUT_HEAD(saved);
ATF_TC_BODY(saved, tc)
{
	struct sdp_hid h, r;
	struct buf b;
	uint8_t s[SDP_SAVED_MAX], x[SDP_SAVED_MAX];
	size_t len, i;

	ds_answer(&b);
	ATF_REQUIRE_EQ(sdp_read_hid(b.b, b.n, &h), 0);
	h.supervision_timeout = 0x0c80;
	len = sdp_hid_save(&h, s, sizeof(s));
	ATF_REQUIRE_EQ(len, SDP_SAVED_FIXED + sizeof(ds_desc) + 4);
	ATF_CHECK(memcmp(s, "BTSD\1", 5) == 0);
	ATF_REQUIRE_EQ(sdp_hid_restore(s, len, &r), 0);
	ATF_CHECK(r.descriptor == s + SDP_SAVED_FIXED);
	ATF_CHECK(memcmp(r.descriptor, ds_desc, sizeof(ds_desc)) == 0);
	ATF_CHECK_EQ(r.descriptor_len, sizeof(ds_desc));
	ATF_CHECK(r.control_psm == 0x11 && r.interrupt_psm == 0x13);
	ATF_CHECK(r.parser_version == 0x0111 && r.subclass == 0x08 &&
	    r.country == 0);
	ATF_CHECK(r.virtual_cable == 0 && r.reconnect_initiate == 1 &&
	    r.battery_power == 1 && r.normally_connectable == 0 &&
	    r.boot_device == -1);
	ATF_CHECK_EQ(r.supervision_timeout, 0x0c80);
	/* Every octet changed: the checksum. */
	for (i = 0; i < len; i++) {
		memcpy(x, s, len);
		x[i] ^= 0x01;
		ATF_CHECK_EQ_MSG(sdp_hid_restore(x, len, &r), -1, "%zu", i);
	}
	/* Cut, or one more octet. */
	for (i = 0; i < len; i++)
		ATF_CHECK_EQ(sdp_hid_restore(s, i, &r), -1);
	memcpy(x, s, len);
	x[len] = 0;
	reseal(x, len + 1);
	ATF_CHECK_EQ(sdp_hid_restore(x, len + 1, &r), -1);
	/* Each part wrong, re-sealed. */
	memcpy(x, s, len); x[0] = 'X'; reseal(x, len);
	ATF_CHECK_EQ(sdp_hid_restore(x, len, &r), -1);		/* magic */
	memcpy(x, s, len); x[4] = 2; reseal(x, len);
	ATF_CHECK_EQ(sdp_hid_restore(x, len, &r), -1);		/* version */
	memcpy(x, s, len); x[5] = 0x19; reseal(x, len);
	ATF_CHECK_EQ(sdp_hid_restore(x, len, &r), -1);		/* Control */
	memcpy(x, s, len); x[7] = 0x15; reseal(x, len);
	ATF_CHECK_EQ(sdp_hid_restore(x, len, &r), -1);		/* Interrupt */
	for (i = 13; i < 18; i++) {
		memcpy(x, s, len); x[i] = 2; reseal(x, len);
		ATF_CHECK_EQ(sdp_hid_restore(x, len, &r), -1);	/* flags */
	}
	memcpy(x, s, len); x[20]++; reseal(x, len);
	ATF_CHECK_EQ(sdp_hid_restore(x, len, &r), -1);		/* length */
	/* Unusable or not fitting: not saved. */
	ATF_CHECK_EQ(sdp_hid_save(&h, s, len - 1), 0);
	r = h;
	r.interrupt_psm = 0x15;
	ATF_CHECK_EQ(sdp_hid_save(&r, s, sizeof(s)), 0);
	r = h;
	r.descriptor_len = 0;
	ATF_CHECK_EQ(sdp_hid_save(&r, s, sizeof(s)), 0);
	r = h;
	r.descriptor = NULL;
	ATF_CHECK_EQ(sdp_hid_save(&r, s, sizeof(s)), 0);
	r = h;
	r.battery_power = 2;
	ATF_CHECK_EQ(sdp_hid_save(&r, s, sizeof(s)), 0);
	/* The largest descriptor fits SDP_SAVED_MAX. */
	{
		static uint8_t big[4096];

		r = h;
		r.descriptor = big;
		r.descriptor_len = sizeof(big);
		len = sdp_hid_save(&r, s, sizeof(s));
		ATF_CHECK_EQ(len, SDP_SAVED_MAX);
		ATF_CHECK_EQ(sdp_hid_restore(s, len, &r), 0);
	}
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, saved);
	ATF_TP_ADD_TC(tp, request);
	ATF_TP_ADD_TC(tp, new_refuses);
	ATF_TP_ADD_TC(tp, whole);
	ATF_TP_ADD_TC(tp, continued);
	ATF_TP_ADD_TC(tp, damaged_responses);
	ATF_TP_ADD_TC(tp, server_error);
	ATF_TP_ADD_TC(tp, unasked);
	ATF_TP_ADD_TC(tp, timeout);
	ATF_TP_ADD_TC(tp, send_fails);
	ATF_TP_ADD_TC(tp, too_much);
	ATF_TP_ADD_TC(tp, elements);
	ATF_TP_ADD_TC(tp, element_bounds);
	ATF_TP_ADD_TC(tp, values);
	ATF_TP_ADD_TC(tp, hid_records);
	ATF_TP_ADD_TC(tp, hid_framing);
	ATF_TP_ADD_TC(tp, hid_alternative);
	ATF_TP_ADD_TC(tp, pnp);
	ATF_TP_ADD_TC(tp, hostile);
	return (atf_no_error());
}
