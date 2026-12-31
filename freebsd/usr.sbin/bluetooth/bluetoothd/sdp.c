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
 * The SDP client of sdp.h.  References are to Core v7.0, Vol 3, Part B,
 * as read in K457, and to HIDP (K450) and DI for the records read.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/fnv_hash.h>	/* public domain, Peter Wemm */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "clock.h"
#include "sdp.h"

#define	SDP_HEADER	5	/* PDU ID, TransactionID, ParameterLength */
#define	PSM_CONTROL	0x0011	/* HID Control and Interrupt, sdp.h */
#define	PSM_INTERRUPT	0x0013
#define	SDP_MAX_CONT	16	/* InfoLength, 4.3 */
#define	SDP_MAX_REQ	(SDP_HEADER + 5 + 2 + 2 + 5 * SDP_MAX_RANGES + \
			    1 + SDP_MAX_CONT)

struct sdp_query {
	const struct sdp_ops	*ops;
	void			*arg;
	uint16_t		 uuid16;
	uint32_t		 ranges[SDP_MAX_RANGES];
	size_t			 nranges;
	uint16_t		 max_count;	/* MaximumAttributeByteCount */
	uint16_t		 tid;
	uint8_t			 cont[SDP_MAX_CONT];
	uint8_t			 cont_len;
	int			 requests;
	bool			 started;
	bool			 pending;
	bool			 finished;
	time_t			 deadline;
	uint16_t		 server_error;
	uint8_t			*answer;
	size_t			 answer_len;
};

struct sdp_query *
sdp_query_new(const struct sdp_ops *ops, void *arg, uint16_t imtu,
    uint16_t uuid16, const uint32_t *ranges, size_t nranges)
{
	struct sdp_query *q;
	size_t i;

	/*
	 * Each response holds its header, AttributeListsByteCount and at
	 * most 17 octets of ContinuationState besides the attribute
	 * octets, and must fit the channel.  L2CAP's least MTU, 48
	 * (NG_L2CAP_MTU_MINIMUM), leaves 24 for attributes, more than
	 * 4.7.1's 7.
	 */
	if (ops == NULL || ops->send == NULL || ops->done == NULL ||
	    imtu < 48 ||
	    nranges == 0 || nranges > SDP_MAX_RANGES)
		return (NULL);
	for (i = 0; i < nranges; i++)
		if ((ranges[i] >> 16) > (ranges[i] & 0xffff) ||
		    (i > 0 && (ranges[i] >> 16) <= (ranges[i - 1] & 0xffff)))
			return (NULL);
	if ((q = calloc(1, sizeof(*q))) == NULL)
		return (NULL);
	if ((q->answer = malloc(SDP_MAX_ANSWER)) == NULL) {
		free(q);
		return (NULL);
	}
	q->ops = ops;
	q->arg = arg;
	q->uuid16 = uuid16;
	memcpy(q->ranges, ranges, nranges * sizeof(ranges[0]));
	q->nranges = nranges;
	q->max_count = imtu - (SDP_HEADER + 2 + 1 + SDP_MAX_CONT);
	q->tid = 1;
	return (q);
}

void
sdp_query_free(struct sdp_query *q)
{

	if (q == NULL)
		return;
	free(q->answer);
	free(q);
}

static void
finish(struct sdp_query *q, int error)
{

	q->pending = false;
	q->finished = true;
	/* Last: done() may free q. */
	if (error != 0)
		q->ops->done(q->arg, error, NULL, 0);
	else
		q->ops->done(q->arg, 0, q->answer, q->answer_len);
}

/* SDP_SERVICE_SEARCH_ATTR_REQ, 4.7.1. */
static int
send_request(struct sdp_query *q)
{
	uint8_t pdu[SDP_MAX_REQ], *p;
	size_t i;

	p = pdu + SDP_HEADER;
	*p++ = SDP_DE_SEQ << 3 | 5;		/* ServiceSearchPattern */
	*p++ = 3;
	*p++ = SDP_DE_UUID << 3 | 1;
	be16enc(p, q->uuid16);
	p += 2;
	be16enc(p, q->max_count);		/* MaximumAttributeByteCount */
	p += 2;
	*p++ = SDP_DE_SEQ << 3 | 5;		/* AttributeIDList */
	*p++ = (uint8_t)(5 * q->nranges);
	for (i = 0; i < q->nranges; i++) {
		*p++ = SDP_DE_UINT << 3 | 2;
		be32enc(p, q->ranges[i]);
		p += 4;
	}
	*p++ = q->cont_len;			/* ContinuationState */
	memcpy(p, q->cont, q->cont_len);
	p += q->cont_len;
	pdu[0] = SDP_SERVICE_SEARCH_ATTR_REQ;
	be16enc(pdu + 1, q->tid);
	be16enc(pdu + 3, (uint16_t)(p - pdu - SDP_HEADER));
	q->requests++;
	if (q->ops->send(q->arg, pdu, (size_t)(p - pdu)) != 0)
		return (ENOTCONN);
	q->pending = true;
	q->deadline = clock_s() + SDP_TIMEOUT;
	return (0);
}

int
sdp_query_start(struct sdp_query *q)
{

	if (q->started || q->finished)
		return (EALREADY);
	q->started = true;
	if (send_request(q) != 0) {
		q->finished = true;
		return (ENOTCONN);
	}
	return (0);
}

void
sdp_query_input(struct sdp_query *q, const uint8_t *pdu, size_t len)
{
	size_t plen, count, cont;
	int error;

	if (q->finished)
		return;
	/* Nothing was asked: a server that talks unasked is broken. */
	if (!q->pending || len < SDP_HEADER ||
	    be16dec(pdu + 1) != q->tid) {
		finish(q, EPROTO);
		return;
	}
	plen = be16dec(pdu + 3);
	if (plen != len - SDP_HEADER) {
		finish(q, EPROTO);
		return;
	}
	pdu += SDP_HEADER;
	switch (pdu[-SDP_HEADER]) {
	case SDP_ERROR_RSP:			/* 4.4.1 */
		if (plen < 2) {
			finish(q, EPROTO);
			return;
		}
		q->server_error = be16dec(pdu);
		finish(q, EIO);
		return;
	case SDP_SERVICE_SEARCH_ATTR_RSP:	/* 4.7.2 */
		break;
	default:
		finish(q, EPROTO);
		return;
	}
	if (plen < 2 + 1) {
		finish(q, EPROTO);
		return;
	}
	count = be16dec(pdu);
	if (count > q->max_count || 2 + count + 1 > plen) {
		finish(q, EPROTO);
		return;
	}
	cont = pdu[2 + count];
	if (cont > SDP_MAX_CONT || 2 + count + 1 + cont != plen) {
		finish(q, EPROTO);
		return;
	}
	if (count > SDP_MAX_ANSWER - q->answer_len) {
		finish(q, EMSGSIZE);
		return;
	}
	memcpy(q->answer + q->answer_len, pdu + 2, count);
	q->answer_len += count;
	q->pending = false;
	if (cont == 0) {
		finish(q, 0);
		return;
	}
	/* 4.3: the same request again, a new TransactionID, the state. */
	if (q->requests >= SDP_MAX_REQUESTS) {
		finish(q, EMSGSIZE);
		return;
	}
	memcpy(q->cont, pdu + 2 + count + 1, cont);
	q->cont_len = (uint8_t)cont;
	q->tid++;
	if ((error = send_request(q)) != 0)
		finish(q, error);
}

time_t
sdp_query_deadline(const struct sdp_query *q)
{

	return (q->pending ? q->deadline : 0);
}

void
sdp_query_timeout(struct sdp_query *q)
{

	if (q->pending && clock_s() >= q->deadline)
		finish(q, ETIMEDOUT);
}

uint16_t
sdp_query_server_error(const struct sdp_query *q)
{

	return (q->server_error);
}

/* Data elements, 3.2 and 3.3. */
int
sdp_elem_next(const uint8_t **p, const uint8_t *end, struct sdp_elem *e)
{
	static const size_t fixed[] = { 1, 2, 4, 8, 16 };
	const uint8_t *q;
	uint8_t type, idx;
	size_t len, avail;

	if (*p >= end)
		return (EPROTO);
	type = **p >> 3;
	idx = **p & 7;
	q = *p + 1;
	avail = (size_t)(end - q);
	switch (type) {
	case SDP_DE_NIL:
		if (idx != 0)
			return (EPROTO);
		len = 0;
		break;
	case SDP_DE_UINT:
	case SDP_DE_INT:
		if (idx > 4)
			return (EPROTO);
		len = fixed[idx];
		break;
	case SDP_DE_UUID:
		if (idx != 1 && idx != 2 && idx != 4)
			return (EPROTO);
		len = fixed[idx];
		break;
	case SDP_DE_BOOL:
		if (idx != 0)
			return (EPROTO);
		len = 1;
		break;
	case SDP_DE_TEXT:
	case SDP_DE_SEQ:
	case SDP_DE_ALT:
	case SDP_DE_URL:
		if (idx < 5)
			return (EPROTO);
		if (idx == 5) {
			if (avail < 1)
				return (EPROTO);
			len = q[0];
			q += 1;
			avail -= 1;
		} else if (idx == 6) {
			if (avail < 2)
				return (EPROTO);
			len = be16dec(q);
			q += 2;
			avail -= 2;
		} else {
			if (avail < 4)
				return (EPROTO);
			len = be32dec(q);
			q += 4;
			avail -= 4;
		}
		break;
	default:
		return (EPROTO);		/* reserved */
	}
	if (len > avail)
		return (EPROTO);
	e->type = type;
	e->data = q;
	e->len = len;
	*p = q + len;
	return (0);
}

int
sdp_elem_uint(const struct sdp_elem *e, uint32_t *v)
{

	if (e->type != SDP_DE_UINT)
		return (EPROTO);
	switch (e->len) {
	case 1:
		*v = e->data[0];
		return (0);
	case 2:
		*v = be16dec(e->data);
		return (0);
	case 4:
		*v = be32dec(e->data);
		return (0);
	}
	return (EPROTO);
}

int
sdp_elem_uuid16(const struct sdp_elem *e, uint16_t *v)
{
	/* The Base UUID after its first 32 bits, 2.5.1. */
	static const uint8_t base[12] = { 0x00, 0x00, 0x10, 0x00, 0x80,
	    0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb };

	if (e->type != SDP_DE_UUID)
		return (EPROTO);
	switch (e->len) {
	case 2:
		*v = be16dec(e->data);
		return (0);
	case 4:
		if (be16dec(e->data) != 0)
			return (ENOENT);
		*v = be16dec(e->data + 2);
		return (0);
	case 16:
		if (be16dec(e->data) != 0 ||
		    memcmp(e->data + 4, base, sizeof(base)) != 0)
			return (ENOENT);
		*v = be16dec(e->data + 2);
		return (0);
	}
	return (EPROTO);
}

int
sdp_elem_bool(const struct sdp_elem *e, bool *v)
{

	if (e->type != SDP_DE_BOOL || e->len != 1)
		return (EPROTO);
	*v = e->data[0] != 0;		/* 3.2: any other value is true */
	return (0);
}

/*
 * The records of a whole AttributeLists, 4.7.2: one sequence of
 * sequences of (attribute ID, value) pairs.  each() sees every pair of
 * one record, then the record ends with end(); a framing error anywhere
 * is EPROTO.
 */
struct walker {
	void	(*attr)(void *arg, uint16_t id, const struct sdp_elem *v);
	void	(*end)(void *arg);
	void	*arg;
};

static int
walk(const uint8_t *lists, size_t len, const struct walker *w)
{
	const uint8_t *p, *end, *rp, *rend;
	struct sdp_elem all, rec, id, val;
	uint32_t n;

	p = lists;
	end = lists + len;
	if (sdp_elem_next(&p, end, &all) != 0 || all.type != SDP_DE_SEQ ||
	    p != end)
		return (EPROTO);
	p = all.data;
	end = all.data + all.len;
	while (p < end) {
		if (sdp_elem_next(&p, end, &rec) != 0 ||
		    rec.type != SDP_DE_SEQ)
			return (EPROTO);
		rp = rec.data;
		rend = rec.data + rec.len;
		while (rp < rend) {
			if (sdp_elem_next(&rp, rend, &id) != 0 ||
			    sdp_elem_uint(&id, &n) != 0 || id.len != 2 ||
			    sdp_elem_next(&rp, rend, &val) != 0)
				return (EPROTO);
			w->attr(w->arg, (uint16_t)n, &val);
		}
		w->end(w->arg);
	}
	return (0);
}

/* Each element of a sequence, in turn; EPROTO for a framing error. */
#define	FOR_EACH(e, parent, p, end, err)				\
	for ((p) = (parent)->data, (end) = (parent)->data + (parent)->len, \
	    (err) = 0; (p) < (end) &&					\
	    ((err) = sdp_elem_next(&(p), (end), &(e))) == 0; )

/*
 * One protocol stack, 5.1.5: ((L2CAP, PSM), (HIDP, ...)).  An
 * alternative of stacks gives its first such stack.  0 and the PSM, or
 * ENOENT.
 */
static int
hid_stack(const struct sdp_elem *pdl, uint16_t *psm)
{
	const uint8_t *p, *end, *dp, *dend;
	struct sdp_elem s, d, x;
	uint32_t n;
	uint16_t uuid;
	int err, i;

	if (pdl->type == SDP_DE_ALT) {
		FOR_EACH(s, pdl, p, end, err)
			if (s.type == SDP_DE_SEQ && hid_stack(&s, psm) == 0)
				return (0);
		return (ENOENT);
	}
	if (pdl->type != SDP_DE_SEQ)
		return (ENOENT);
	i = 0;
	*psm = 0;
	FOR_EACH(d, pdl, p, end, err) {
		if (d.type != SDP_DE_SEQ)
			return (ENOENT);
		dp = d.data;
		dend = d.data + d.len;
		if (sdp_elem_next(&dp, dend, &x) != 0 ||
		    sdp_elem_uuid16(&x, &uuid) != 0)
			return (ENOENT);
		if (i == 0) {
			if (uuid != SDP_UUID_L2CAP ||
			    sdp_elem_next(&dp, dend, &x) != 0 ||
			    sdp_elem_uint(&x, &n) != 0 || x.len != 2)
				return (ENOENT);
			*psm = (uint16_t)n;
		} else if (i == 1 && uuid != SDP_UUID_HIDP)
			return (ENOENT);
		i++;
	}
	return (err == 0 && i >= 2 ? 0 : ENOENT);
}

/* HIDDescriptorList, HIDP 5.3.4.7: the first Report descriptor (0x22). */
static int
hid_descriptor(const struct sdp_elem *list, const uint8_t **desc,
    size_t *len)
{
	const uint8_t *p, *end, *dp, *dend;
	struct sdp_elem d, t, v;
	uint32_t n;
	int err;

	if (list->type != SDP_DE_SEQ)
		return (ENOENT);
	FOR_EACH(d, list, p, end, err) {
		if (d.type != SDP_DE_SEQ)
			continue;
		dp = d.data;
		dend = d.data + d.len;
		if (sdp_elem_next(&dp, dend, &t) != 0 ||
		    sdp_elem_uint(&t, &n) != 0 || n != 0x22 ||
		    sdp_elem_next(&dp, dend, &v) != 0 ||
		    v.type != SDP_DE_TEXT || v.len == 0 || v.len > 4096)
			continue;
		*desc = v.data;
		*len = v.len;
		return (0);
	}
	return (ENOENT);
}

struct hid_walk {
	struct sdp_hid	 cur;
	struct sdp_hid	*out;
	bool		 found;
};

static void
hid_clear(struct sdp_hid *h)
{

	memset(h, 0, sizeof(*h));
	h->virtual_cable = h->reconnect_initiate = h->battery_power =
	    h->normally_connectable = h->boot_device = -1;
}

static void
opt_bool(const struct sdp_elem *v, int8_t *out)
{
	bool b;

	if (sdp_elem_bool(v, &b) == 0)
		*out = b ? 1 : 0;
}

static void
opt_uint(const struct sdp_elem *v, uint32_t max, void *out, size_t size)
{
	uint32_t n;

	if (sdp_elem_uint(v, &n) != 0 || n > max)
		return;
	if (size == 1)
		*(uint8_t *)out = (uint8_t)n;
	else
		*(uint16_t *)out = (uint16_t)n;
}

static void
hid_attr(void *arg, uint16_t id, const struct sdp_elem *v)
{
	struct hid_walk *w = arg;
	const uint8_t *p, *end;
	struct sdp_elem first;
	int err;

	switch (id) {
	case SDP_ATTR_PROTOCOLS:
		(void)hid_stack(v, &w->cur.control_psm);
		break;
	case SDP_ATTR_MORE_PROTOCOLS:		/* 5.1.6: the first list */
		if (v->type != SDP_DE_SEQ)
			break;
		FOR_EACH(first, v, p, end, err) {
			(void)hid_stack(&first, &w->cur.interrupt_psm);
			break;
		}
		break;
	case SDP_ATTR_HID_PARSER_VERSION:
		opt_uint(v, 0xffff, &w->cur.parser_version, 2);
		break;
	case SDP_ATTR_HID_SUBCLASS:
		opt_uint(v, 0xff, &w->cur.subclass, 1);
		break;
	case SDP_ATTR_HID_COUNTRY:
		opt_uint(v, 0xff, &w->cur.country, 1);
		break;
	case SDP_ATTR_HID_VIRTUAL_CABLE:
		opt_bool(v, &w->cur.virtual_cable);
		break;
	case SDP_ATTR_HID_RECONNECT:
		opt_bool(v, &w->cur.reconnect_initiate);
		break;
	case SDP_ATTR_HID_DESCRIPTORS:
		(void)hid_descriptor(v, &w->cur.descriptor,
		    &w->cur.descriptor_len);
		break;
	case SDP_ATTR_HID_BATTERY:
		opt_bool(v, &w->cur.battery_power);
		break;
	case SDP_ATTR_HID_SUPERVISION:
		opt_uint(v, 0xffff, &w->cur.supervision_timeout, 2);
		break;
	case SDP_ATTR_HID_CONNECTABLE:
		opt_bool(v, &w->cur.normally_connectable);
		break;
	case SDP_ATTR_HID_BOOT:
		opt_bool(v, &w->cur.boot_device);
		break;
	}
}

static void
hid_end(void *arg)
{
	struct hid_walk *w = arg;

	if (!w->found && w->cur.control_psm == PSM_CONTROL &&
	    w->cur.interrupt_psm == PSM_INTERRUPT &&
	    w->cur.descriptor != NULL) {
		*w->out = w->cur;
		w->found = true;
	}
	hid_clear(&w->cur);
}

int
sdp_read_hid(const uint8_t *lists, size_t len, struct sdp_hid *h)
{
	struct hid_walk w;
	struct walker wk = { hid_attr, hid_end, &w };
	int error;

	hid_clear(&w.cur);
	w.out = h;
	w.found = false;
	if ((error = walk(lists, len, &wk)) != 0)
		return (error);
	return (w.found ? 0 : ENOENT);
}

struct pnp_walk {
	struct sdp_pnp	 cur;
	int		 have;		/* bits: vendor, product, version, source */
	struct sdp_pnp	*out;
	bool		 found;
	bool		 found_primary;
};

static void
pnp_attr(void *arg, uint16_t id, const struct sdp_elem *v)
{
	struct pnp_walk *w = arg;
	uint32_t n;
	bool b;

	if (id == SDP_ATTR_PNP_PRIMARY) {
		if (sdp_elem_bool(v, &b) == 0)
			w->cur.primary = b;
		return;
	}
	if (id < SDP_ATTR_PNP_VENDOR || id > SDP_ATTR_PNP_SOURCE ||
	    sdp_elem_uint(v, &n) != 0 || n > 0xffff)
		return;
	switch (id) {
	case SDP_ATTR_PNP_VENDOR:
		w->cur.vendor = (uint16_t)n;
		w->have |= 1;
		break;
	case SDP_ATTR_PNP_PRODUCT:
		w->cur.product = (uint16_t)n;
		w->have |= 2;
		break;
	case SDP_ATTR_PNP_VERSION:
		w->cur.version = (uint16_t)n;
		w->have |= 4;
		break;
	case SDP_ATTR_PNP_SOURCE:
		w->cur.source = (uint16_t)n;
		w->have |= 8;
		break;
	}
}

static void
pnp_end(void *arg)
{
	struct pnp_walk *w = arg;

	if (w->have == 15 && !w->found_primary &&
	    (!w->found || w->cur.primary)) {
		*w->out = w->cur;
		w->found = true;
		w->found_primary = w->cur.primary;
	}
	memset(&w->cur, 0, sizeof(w->cur));
	w->have = 0;
}

int
sdp_read_pnp(const uint8_t *lists, size_t len, struct sdp_pnp *p)
{
	struct pnp_walk w;
	struct walker wk = { pnp_attr, pnp_end, &w };
	int error;

	memset(&w, 0, sizeof(w));
	w.out = p;
	if ((error = walk(lists, len, &wk)) != 0)
		return (error);
	return (w.found ? 0 : ENOENT);
}

/* --- The saved record, "<id>.sdp" --- */

#define	SAVED_MAGIC	"BTSD"
#define	SAVED_VERSION	1

static bool
usable(const struct sdp_hid *h)
{

	return (h->control_psm == PSM_CONTROL &&
	    h->interrupt_psm == PSM_INTERRUPT &&
	    h->descriptor != NULL && h->descriptor_len >= 1 &&
	    h->descriptor_len <= 4096);
}

static bool
tristate(int8_t v)
{

	return (v == -1 || v == 0 || v == 1);
}

size_t
sdp_hid_save(const struct sdp_hid *h, uint8_t *buf, size_t size)
{
	const int8_t flags[5] = { h->virtual_cable, h->reconnect_initiate,
	    h->battery_power, h->normally_connectable, h->boot_device };
	uint8_t *p;
	size_t len, i;

	if (!usable(h))
		return (0);
	len = SDP_SAVED_FIXED + h->descriptor_len + 4;
	if (len > size)
		return (0);
	for (i = 0; i < nitems(flags); i++)
		if (!tristate(flags[i]))
			return (0);
	p = buf;
	memcpy(p, SAVED_MAGIC, 4);
	p += 4;
	*p++ = SAVED_VERSION;
	le16enc(p, h->control_psm);
	le16enc(p + 2, h->interrupt_psm);
	le16enc(p + 4, h->parser_version);
	p += 6;
	*p++ = h->subclass;
	*p++ = h->country;
	for (i = 0; i < nitems(flags); i++)
		*p++ = (uint8_t)flags[i];
	le16enc(p, h->supervision_timeout);
	le16enc(p + 2, (uint16_t)h->descriptor_len);
	p += 4;
	memcpy(p, h->descriptor, h->descriptor_len);
	p += h->descriptor_len;
	le32enc(p, fnv_32_buf(buf, (size_t)(p - buf), FNV1_32_INIT));
	return (len);
}

int
sdp_hid_restore(const uint8_t *buf, size_t len, struct sdp_hid *h)
{
	struct sdp_hid r;
	int8_t *flags[5];
	const uint8_t *p;
	size_t i, dlen;

	if (len < SDP_SAVED_FIXED + 1 + 4 || len > SDP_SAVED_MAX ||
	    le32dec(buf + len - 4) != fnv_32_buf(buf, len - 4, FNV1_32_INIT) ||
	    memcmp(buf, SAVED_MAGIC, 4) != 0 || buf[4] != SAVED_VERSION)
		return (-1);
	memset(&r, 0, sizeof(r));
	flags[0] = &r.virtual_cable;
	flags[1] = &r.reconnect_initiate;
	flags[2] = &r.battery_power;
	flags[3] = &r.normally_connectable;
	flags[4] = &r.boot_device;
	p = buf + 5;
	r.control_psm = le16dec(p);
	r.interrupt_psm = le16dec(p + 2);
	r.parser_version = le16dec(p + 4);
	p += 6;
	r.subclass = *p++;
	r.country = *p++;
	for (i = 0; i < nitems(flags); i++) {
		*flags[i] = (int8_t)*p++;
		if (!tristate(*flags[i]))
			return (-1);
	}
	r.supervision_timeout = le16dec(p);
	dlen = le16dec(p + 2);
	p += 4;
	if (SDP_SAVED_FIXED + dlen + 4 != len)
		return (-1);
	r.descriptor = p;
	r.descriptor_len = dlen;
	if (!usable(&r))
		return (-1);
	*h = r;
	return (0);
}

