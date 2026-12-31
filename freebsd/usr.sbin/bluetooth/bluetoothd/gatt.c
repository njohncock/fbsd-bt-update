/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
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
 * The GATT client and the GAP Service server of gatt.h.  Section numbers
 * are those of Bluetooth Core v7.0, Vol 3, Part F (ATT) or Part G (GATT)
 * as named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/queue.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gatt.h"

#define	GAP_DEVICE_NAME_MAX		248	/* Part C 12.1 */

/*
 * What the response handlers return: 0, an ATT error code (1-255) or a
 * GATT_ERR_* value finishes the procedure; ATT_MORE sends its next
 * request.
 */

enum op_type {
	OP_MTU,
	OP_SERVICES,
	OP_CHARACTERISTICS,
	OP_DESCRIPTORS,
	OP_READ,
	OP_READ_UUID,
	OP_WRITE,
};

struct gatt_op {
	struct att_trans	 trans;		/* first: see op_of() */
	enum op_type		 type;
	uint16_t		 start;		/* next handle to ask for */
	uint16_t		 end;
	uint16_t		 handle;	/* read, write */
	union {
		gatt_service_cb	*service;
		gatt_char_cb	*characteristic;
		gatt_desc_cb	*descriptor;
	}			 found;
	gatt_done_cb		*done;
	gatt_read_cb		*read_done;
	void			*cbarg;
	uint8_t			*buf;		/* read value, write value */
	size_t			 len;
};

/* One attribute of the GAP Service we serve */
struct attr {
	uint16_t		 handle;
	uint16_t		 type;
	uint16_t		 group_end;	/* services: last handle */
	const uint8_t		*value;
	size_t			 len;
};

#define	NATTRS	5

/* A receiver of one handle's values */
struct gatt_sub {
	TAILQ_ENTRY(gatt_sub)	 next;
	uint16_t		 handle;
	uint16_t		 ccc_handle;	/* 0: not managed here */
	uint16_t		 ccc_bits;
	gatt_value_cb		*value;
	gatt_changed_cb		*changed;	/* or a Service Changed watch */
	void			*arg;
	int			 removed;	/* left during a delivery */
	int			 fresh;		/* came during a delivery */
};

/* What we last asked a value's CCC to be */
struct gatt_ccc {
	TAILQ_ENTRY(gatt_ccc)	 next;
	uint16_t		 handle;	/* value handle */
	uint16_t		 ccc_handle;
	uint16_t		 requested;	/* or CCC_UNKNOWN */
};

#define	CCC_UNKNOWN		0xffff	/* a write failed: write again */

/* A CCC write in flight */
struct ccc_write {
	struct gatt_client	*c;
	uint16_t		 handle;
	uint16_t		 bits;
	gatt_done_cb		*done;
	void			*cbarg;
};

struct gatt_client {
	const struct gatt_ops	*ops;
	void			*arg;
	struct att_bearer	*att;
	int			 mtu_requested;
	TAILQ_HEAD(, gatt_sub)	 subs;
	TAILQ_HEAD(, gatt_ccc)	 cccs;
	int			 delivering;

	/* The GAP Service (Part C 12): handles 1-5 */
	struct attr		 attrs[NATTRS];
	uint8_t			 gap_uuid[2];
	uint8_t			 name_decl[5];
	uint8_t			 appearance_decl[5];
	uint8_t			 name[GAP_DEVICE_NAME_MAX];
	uint8_t			 appearance[2];
};

static const uint8_t base_uuid[16] = {	/* Part B 2.5.1, LSO first */
	0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
	0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static int	op_response(struct att_bearer *b, struct att_trans *t,
		    int error, const uint8_t *p, size_t n);
static void	serve(void *arg, const uint8_t *p, size_t n);
static void	ccc_written(void *arg, int error);

void
gatt_uuid16(struct gatt_uuid *uuid, uint16_t v)
{

	memcpy(uuid->b, base_uuid, sizeof(uuid->b));
	le16enc(&uuid->b[12], v);
}

int
gatt_uuid_get16(const struct gatt_uuid *uuid, uint16_t *v)
{

	if (memcmp(uuid->b, base_uuid, 12) != 0 ||
	    uuid->b[14] != 0 || uuid->b[15] != 0)
		return (0);
	*v = le16dec(&uuid->b[12]);
	return (1);
}

int
gatt_uuid_is16(const struct gatt_uuid *uuid, uint16_t v)
{
	uint16_t u;

	return (gatt_uuid_get16(uuid, &u) && u == v);
}

/* A UUID of 2 or 16 octets from a PDU */
static void
get_uuid(struct gatt_uuid *uuid, const uint8_t *p, size_t len)
{

	if (len == 2)
		gatt_uuid16(uuid, le16dec(p));
	else
		memcpy(uuid->b, p, sizeof(uuid->b));
}

static int
att_send_cb(void *arg, const uint8_t *pdu, size_t len)
{
	struct gatt_client *c = arg;

	return (c->ops->send(c->arg, pdu, len));
}

/* Deliver a value to the general receiver, then to each subscriber. */
static void
att_value_cb(void *arg, uint16_t handle, const uint8_t *value, size_t len,
    int indication)
{
	struct gatt_client *c = arg;
	struct gatt_sub *s, *t;
	uint16_t start, end;

	if (c->ops->value != NULL)
		c->ops->value(c->arg, handle, value, len, indication);
	c->delivering++;
	TAILQ_FOREACH(s, &c->subs, next) {
		if (s->removed || s->fresh || s->handle != handle)
			continue;
		if (s->value != NULL) {
			s->value(s->arg, handle, value, len, indication);
			continue;
		}
		/* Service Changed: two handles, indicated (Part G 7.1) */
		if (!indication || len != 4)
			continue;
		start = le16dec(&value[0]);
		end = le16dec(&value[2]);
		if (start != 0 && start <= end)
			s->changed(s->arg, start, end);
	}
	if (--c->delivering > 0)
		return;
	TAILQ_FOREACH_SAFE(s, &c->subs, next, t) {
		s->fresh = 0;
		if (s->removed) {
			TAILQ_REMOVE(&c->subs, s, next);
			free(s);
		}
	}
}

static const struct att_ops att_ops = {
	.send = att_send_cb,
	.value = att_value_cb,
	.request = serve,
};

struct gatt_client *
gatt_new(const struct gatt_ops *ops, void *arg, uint16_t rx_mtu,
    const char *name, uint16_t appearance)
{
	struct gatt_client *c;
	size_t n;

	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	c->ops = ops;
	c->arg = arg;
	if ((c->att = att_new(&att_ops, c, rx_mtu)) == NULL) {
		free(c);
		return (NULL);
	}
	TAILQ_INIT(&c->subs);
	TAILQ_INIT(&c->cccs);

	le16enc(c->gap_uuid, GATT_UUID_GAP_SERVICE);
	c->name_decl[0] = GATT_PROP_READ;
	le16enc(&c->name_decl[1], 3);
	le16enc(&c->name_decl[3], GATT_UUID_DEVICE_NAME);
	c->appearance_decl[0] = GATT_PROP_READ;
	le16enc(&c->appearance_decl[1], 5);
	le16enc(&c->appearance_decl[3], GATT_UUID_APPEARANCE);
	n = MIN(strlen(name), sizeof(c->name));
	memcpy(c->name, name, n);
	le16enc(c->appearance, appearance);

	c->attrs[0] = (struct attr){ 1, GATT_UUID_PRIMARY_SERVICE, 5,
	    c->gap_uuid, sizeof(c->gap_uuid) };
	c->attrs[1] = (struct attr){ 2, GATT_UUID_CHARACTERISTIC, 2,
	    c->name_decl, sizeof(c->name_decl) };
	c->attrs[2] = (struct attr){ 3, GATT_UUID_DEVICE_NAME, 3,
	    c->name, n };
	c->attrs[3] = (struct attr){ 4, GATT_UUID_CHARACTERISTIC, 4,
	    c->appearance_decl, sizeof(c->appearance_decl) };
	c->attrs[4] = (struct attr){ 5, GATT_UUID_APPEARANCE, 5,
	    c->appearance, sizeof(c->appearance) };

	return (c);
}

static struct gatt_op *
op_of(struct att_trans *t)
{

	return ((struct gatt_op *)(void *)t);
}

static void
op_free(struct gatt_op *op)
{

	free(op->buf);
	free(op);
}

/*
 * A transaction still queued when the client is freed: no callback is
 * called (gatt_free() tells nobody), so a CCC write's own record, which
 * only ccc_written() frees, is freed here (K530).
 */
static void
op_release(struct att_trans *t)
{
	struct gatt_op *op = op_of(t);

	if (op->done == ccc_written)
		free(op->cbarg);
	op_free(op);
}

/* Must not be called from one of this client's callbacks. */
void
gatt_free(struct gatt_client *c)
{

	struct gatt_sub *s;
	struct gatt_ccc *e;

	if (c == NULL)
		return;
	att_free(c->att, op_release);
	while ((s = TAILQ_FIRST(&c->subs)) != NULL) {
		TAILQ_REMOVE(&c->subs, s, next);
		free(s);
	}
	while ((e = TAILQ_FIRST(&c->cccs)) != NULL) {
		TAILQ_REMOVE(&c->cccs, e, next);
		free(e);
	}
	free(c);
}

uint16_t
gatt_mtu(const struct gatt_client *c)
{

	return (att_mtu(c->att));
}

#ifdef GATT_TESTING
int
gatt_dead(const struct gatt_client *c)
{

	return (att_dead(c->att));
}
#endif

time_t
gatt_deadline(const struct gatt_client *c)
{

	return (att_deadline(c->att));
}

/* Report a procedure's result; it is no longer queued. */
static void
op_done(struct att_bearer *b __unused, struct att_trans *t, int error)
{
	struct gatt_op *op = op_of(t);

	if (op->type == OP_READ || op->type == OP_READ_UUID) {
		if (error == 0)
			op->read_done(op->cbarg, 0, op->buf, op->len);
		else
			op->read_done(op->cbarg, error, NULL, 0);
	} else if (op->done != NULL)
		op->done(op->cbarg, error);
	op_free(op);
}

/* Send the next request of the first procedure, or finish it. */
static int
op_start(struct att_bearer *b, struct att_trans *t)
{
	struct gatt_op *op = op_of(t);
	uint8_t pdu[ATT_MAX_PDU];

	switch (op->type) {
	case OP_MTU:
		pdu[0] = ATT_EXCHANGE_MTU_REQ;
		le16enc(&pdu[1], att_rx_mtu(b));
		att_request(b, pdu, 3);
		break;
	case OP_SERVICES:
	case OP_CHARACTERISTICS:
		pdu[0] = op->type == OP_SERVICES ?
		    ATT_READ_BY_GROUP_TYPE_REQ : ATT_READ_BY_TYPE_REQ;
		le16enc(&pdu[1], op->start);
		le16enc(&pdu[3], op->end);
		le16enc(&pdu[5], op->type == OP_SERVICES ?
		    GATT_UUID_PRIMARY_SERVICE : GATT_UUID_CHARACTERISTIC);
		att_request(b, pdu, 7);
		break;
	case OP_DESCRIPTORS:
		/* A characteristic may have no descriptors (Part G 4.7.1). */
		if (op->start == 0 || op->start > op->end)
			return (0);
		pdu[0] = ATT_FIND_INFORMATION_REQ;
		le16enc(&pdu[1], op->start);
		le16enc(&pdu[3], op->end);
		att_request(b, pdu, 5);
		break;
	case OP_READ:
		if (op->len == 0) {
			pdu[0] = ATT_READ_REQ;
			le16enc(&pdu[1], op->handle);
			att_request(b, pdu, 3);
		} else {
			pdu[0] = ATT_READ_BLOB_REQ;
			le16enc(&pdu[1], op->handle);
			le16enc(&pdu[3], op->len);
			att_request(b, pdu, 5);
		}
		break;
	case OP_READ_UUID:
		/* Part G 4.8.2: Read By Type over the range, the UUID */
		pdu[0] = ATT_READ_BY_TYPE_REQ;
		le16enc(&pdu[1], op->start);
		le16enc(&pdu[3], op->end);
		le16enc(&pdu[5], op->handle);
		att_request(b, pdu, 7);
		break;
	case OP_WRITE:
		pdu[0] = ATT_WRITE_REQ;
		le16enc(&pdu[1], op->handle);
		memcpy(&pdu[3], op->buf, op->len);
		att_request(b, pdu, 3 + op->len);
		break;
	}

	return (1);
}

static struct gatt_op *
op_new(struct gatt_client *c, enum op_type type, void *cbarg)
{
	struct gatt_op *op;

	if (att_dead(c->att)) {
		errno = EPIPE;
		return (NULL);
	}
	if ((op = calloc(1, sizeof(*op))) == NULL)
		return (NULL);
	op->trans.start = op_start;
	op->trans.response = op_response;
	op->trans.done = op_done;
	op->type = type;
	op->cbarg = cbarg;
	return (op);
}

/* Queue a procedure; it may finish before this returns. */
static int
op_queue(struct gatt_client *c, struct gatt_op *op)
{

	if (att_queue(c->att, &op->trans) != 0) {
		op_free(op);
		return (-1);
	}
	return (0);
}

int
gatt_exchange_mtu(struct gatt_client *c, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	/* Only once per connection (Part G 4.3.1) */
	if (c->mtu_requested) {
		errno = EALREADY;
		return (-1);
	}
	if ((op = op_new(c, OP_MTU, cbarg)) == NULL)
		return (-1);
	c->mtu_requested = 1;
	op->done = done;
	return (op_queue(c, op));
}

int
gatt_discover_services(struct gatt_client *c, gatt_service_cb *found,
    gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if ((op = op_new(c, OP_SERVICES, cbarg)) == NULL)
		return (-1);
	op->start = 0x0001;
	op->end = 0xffff;
	op->found.service = found;
	op->done = done;
	return (op_queue(c, op));
}

int
gatt_discover_characteristics(struct gatt_client *c, uint16_t start,
    uint16_t end, gatt_char_cb *found, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if (start == 0 || start > end) {
		errno = EINVAL;
		return (-1);
	}
	if ((op = op_new(c, OP_CHARACTERISTICS, cbarg)) == NULL)
		return (-1);
	op->start = start;
	op->end = end;
	op->found.characteristic = found;
	op->done = done;
	return (op_queue(c, op));
}

int
gatt_discover_descriptors(struct gatt_client *c, uint16_t start,
    uint16_t end, gatt_desc_cb *found, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if ((op = op_new(c, OP_DESCRIPTORS, cbarg)) == NULL)
		return (-1);
	op->start = start;
	op->end = end;
	op->found.descriptor = found;
	op->done = done;
	return (op_queue(c, op));
}

int
gatt_read(struct gatt_client *c, uint16_t handle, gatt_read_cb *done,
    void *cbarg)
{
	struct gatt_op *op;

	if (handle == 0) {
		errno = EINVAL;
		return (-1);
	}
	if ((op = op_new(c, OP_READ, cbarg)) == NULL)
		return (-1);
	if ((op->buf = malloc(GATT_MAX_VALUE)) == NULL) {
		op_free(op);
		return (-1);
	}
	op->handle = handle;
	op->read_done = done;
	return (op_queue(c, op));
}

int
gatt_read_uuid(struct gatt_client *c, uint16_t start, uint16_t end,
    uint16_t uuid, gatt_read_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if (start == 0 || start > end) {
		errno = EINVAL;
		return (-1);
	}
	if ((op = op_new(c, OP_READ_UUID, cbarg)) == NULL)
		return (-1);
	if ((op->buf = malloc(GATT_MAX_VALUE)) == NULL) {
		op_free(op);
		return (-1);
	}
	op->start = start;
	op->end = end;
	op->handle = uuid;
	op->read_done = done;
	return (op_queue(c, op));
}

int
gatt_write(struct gatt_client *c, uint16_t handle, const uint8_t *value,
    size_t len, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	/* Part F 3.4.5.1: the value is 0 to (ATT_MTU-3) octets */
	/* ATT_MTU only grows, so this still holds when the write is sent */
	if (handle == 0 || len > (size_t)gatt_mtu(c) - 3) {
		errno = handle == 0 ? EINVAL : EMSGSIZE;
		return (-1);
	}
	if ((op = op_new(c, OP_WRITE, cbarg)) == NULL)
		return (-1);
	if (len > 0 && (op->buf = malloc(len)) == NULL) {
		op_free(op);
		return (-1);
	}
	if (len > 0)
		memcpy(op->buf, value, len);
	op->len = len;
	op->handle = handle;
	op->done = done;
	return (op_queue(c, op));
}

/* Write Without Response (Part G 4.9.1): a command, sent at once. */
int
gatt_write_cmd(struct gatt_client *c, uint16_t handle, const uint8_t *value,
    size_t len)
{
	uint8_t pdu[ATT_MAX_PDU];

	if (handle == 0 || len > (size_t)gatt_mtu(c) - 3) {
		errno = handle == 0 ? EINVAL : EMSGSIZE;
		return (-1);
	}
	if (att_dead(c->att)) {
		errno = EPIPE;
		return (-1);
	}
	pdu[0] = ATT_WRITE_CMD;
	le16enc(&pdu[1], handle);
	memcpy(&pdu[3], value, len);
	return (att_send(c->att, pdu, 3 + len));
}

void
gatt_timeout(struct gatt_client *c)
{

	att_timeout(c->att);
}

/* --- Responses to our requests --- */

/* Read By Group Type, Primary Service (Part G 4.4.1) */
static int
got_services(struct gatt_op *op, const uint8_t *p, size_t n)
{
	struct gatt_uuid uuid;
	uint16_t h, e, last = 0;
	size_t len, i;

	if (n < 2)
		return (GATT_ERR_PROTOCOL);
	len = p[1];
	if ((len != 4 + 2 && len != 4 + 16) || n < 2 + len ||
	    (n - 2) % len != 0)
		return (GATT_ERR_PROTOCOL);
	for (i = 2; i < n; i += len) {
		h = le16dec(&p[i]);
		e = le16dec(&p[i + 2]);
		if (h < op->start || e < h || (last != 0 && h <= last))
			return (GATT_ERR_PROTOCOL);
		get_uuid(&uuid, &p[i + 4], len - 4);
		op->found.service(op->cbarg, h, e, &uuid);
		last = e;
	}
	if (last == 0xffff)
		return (0);
	op->start = last + 1;
	return (ATT_MORE);
}

/* Read By Type, Characteristic (Part G 4.6.1) */
static int
got_characteristics(struct gatt_op *op, const uint8_t *p, size_t n)
{
	struct gatt_uuid uuid;
	uint16_t h, vh, last = 0;
	size_t len, i;

	if (n < 2)
		return (GATT_ERR_PROTOCOL);
	len = p[1];
	if ((len != 2 + 5 && len != 2 + 19) || n < 2 + len ||
	    (n - 2) % len != 0)
		return (GATT_ERR_PROTOCOL);
	for (i = 2; i < n; i += len) {
		h = le16dec(&p[i]);
		vh = le16dec(&p[i + 3]);
		if (h < op->start || h > op->end || (last != 0 && h <= last) ||
		    vh <= h)
			return (GATT_ERR_PROTOCOL);
		get_uuid(&uuid, &p[i + 5], len - 5);
		op->found.characteristic(op->cbarg, h, p[i + 2], vh, &uuid);
		last = h;
	}
	if (last >= op->end)
		return (0);
	op->start = last + 1;
	return (ATT_MORE);
}

/* Find Information (Part G 4.7.1) */
static int
got_descriptors(struct gatt_op *op, const uint8_t *p, size_t n)
{
	struct gatt_uuid uuid;
	uint16_t h, last = 0;
	size_t len, i;

	if (n < 2)
		return (GATT_ERR_PROTOCOL);
	if (p[1] == 0x01)
		len = 2 + 2;
	else if (p[1] == 0x02)
		len = 2 + 16;
	else
		return (GATT_ERR_PROTOCOL);
	if (n < 2 + len || (n - 2) % len != 0)
		return (GATT_ERR_PROTOCOL);
	for (i = 2; i < n; i += len) {
		h = le16dec(&p[i]);
		if (h < op->start || h > op->end || (last != 0 && h <= last))
			return (GATT_ERR_PROTOCOL);
		get_uuid(&uuid, &p[i + 2], len - 2);
		op->found.descriptor(op->cbarg, h, &uuid);
		last = h;
	}
	if (last >= op->end)
		return (0);
	op->start = last + 1;
	return (ATT_MORE);
}

/* Read and Read Long (Part G 4.8.1, 4.8.3) */
static int
got_value(struct att_bearer *b, struct gatt_op *op, const uint8_t *p,
    size_t n)
{
	size_t part = n - 1;

	if (op->len + part > GATT_MAX_VALUE)
		return (GATT_ERR_PROTOCOL);
	memcpy(op->buf + op->len, &p[1], part);
	op->len += part;
	/* A full part means there may be more (Part F 3.4.4.5) */
	if (part == (size_t)att_mtu(b) - 1 && op->len < GATT_MAX_VALUE)
		return (ATT_MORE);
	return (0);
}

/*
 * A response to a procedure's request, already matched to it by att.c:
 * error is 0, or the code of an Error Response.
 */
static int
op_response(struct att_bearer *b, struct att_trans *t, int error,
    const uint8_t *p, size_t n)
{
	struct gatt_op *op = op_of(t);

	if (error != 0) {
		if (error == ATT_ERR_ATTRIBUTE_NOT_FOUND &&
		    (op->type == OP_SERVICES ||
		    op->type == OP_CHARACTERISTICS ||
		    op->type == OP_DESCRIPTORS))
			return (0);	/* the end of a discovery */
		if (op->type == OP_READ && op->len > 0 &&
		    (error == ATT_ERR_ATTRIBUTE_NOT_LONG ||
		    error == ATT_ERR_INVALID_OFFSET))
			return (0);	/* the end of a long value */
		if (op->type == OP_MTU &&
		    error == ATT_ERR_REQUEST_NOT_SUPPORTED)
			return (0);	/* default MTU stays (Part G 4.3.1) */
		return (error);
	}

	switch (op->type) {
	case OP_MTU:
		if (n != 3)
			return (GATT_ERR_PROTOCOL);
		att_mtu_offered(b, le16dec(&p[1]));	/* Part F 3.4.2.2 */
		return (0);
	case OP_SERVICES:
		return (got_services(op, p, n));
	case OP_CHARACTERISTICS:
		return (got_characteristics(op, p, n));
	case OP_DESCRIPTORS:
		return (got_descriptors(op, p, n));
	case OP_READ:
		return (got_value(b, op, p, n));
	case OP_READ_UUID:
		/*
		 * Part F 3.4.4.2: Length, then whole handle-value pairs of
		 * that length; the first pair's value is the one read.
		 */
		if (n < 2 || p[1] < 2 || n < 2 + (size_t)p[1] ||
		    p[1] - 2 > GATT_MAX_VALUE)
			return (GATT_ERR_PROTOCOL);
		/* Its handle in the range asked for (K361 item 7) */
		if (le16dec(&p[2]) < op->start || le16dec(&p[2]) > op->end)
			return (GATT_ERR_PROTOCOL);
		op->len = p[1] - 2;
		memcpy(op->buf, &p[4], op->len);
		return (0);
	case OP_WRITE:
		return (n == 1 ? 0 : GATT_ERR_PROTOCOL);
	}
	return (GATT_ERR_PROTOCOL);
}

/* --- Our GAP Service, for the peer's requests (Part F 3.4) --- */

static const struct attr *
attr_get(const struct gatt_client *c, uint16_t handle)
{

	if (handle == 0 || handle > NATTRS)
		return (NULL);
	return (&c->attrs[handle - 1]);
}

/* A 2- or 16-octet attribute type from a request, as a 16-bit UUID */
static int
req_type(const uint8_t *p, size_t len, uint16_t *type)
{
	struct gatt_uuid uuid;

	get_uuid(&uuid, p, len);
	return (gatt_uuid_get16(&uuid, type));
}

static void
serve(void *arg, const uint8_t *p, size_t n)
{
	struct gatt_client *c = arg;
	uint8_t rsp[ATT_MAX_PDU];
	const struct attr *a;
	size_t pos, vl, tl, l, i;
	uint16_t start = 0, end = 0, type = 0, off, mtu;
	int known;

	/* Handle range checks shared by the range requests */
	switch (p[0]) {
	case ATT_FIND_INFORMATION_REQ:
	case ATT_FIND_BY_TYPE_VALUE_REQ:
	case ATT_READ_BY_TYPE_REQ:
	case ATT_READ_BY_GROUP_TYPE_REQ:
		if (n < 5)
			goto invalid_pdu;
		start = le16dec(&p[1]);
		end = le16dec(&p[3]);
		break;
	}

	mtu = att_mtu(c->att);
	pos = 0;
	switch (p[0]) {
	case ATT_FIND_INFORMATION_REQ:
		if (n != 5)
			goto invalid_pdu;
		if (start == 0 || start > end)
			goto invalid_handle;
		rsp[0] = ATT_FIND_INFORMATION_RSP;
		rsp[1] = 0x01;		/* 16-bit UUIDs */
		pos = 2;
		for (i = 0; i < NATTRS; i++) {
			a = &c->attrs[i];
			if (a->handle < start || a->handle > end)
				continue;
			if (pos + 4 > mtu)
				break;
			le16enc(&rsp[pos], a->handle);
			le16enc(&rsp[pos + 2], a->type);
			pos += 4;
		}
		if (pos == 2)
			goto not_found;
		break;

	case ATT_FIND_BY_TYPE_VALUE_REQ:
		if (n < 7)
			goto invalid_pdu;
		if (start == 0 || start > end)
			goto invalid_handle;
		type = le16dec(&p[5]);
		rsp[0] = ATT_FIND_BY_TYPE_VALUE_RSP;
		pos = 1;
		for (i = 0; i < NATTRS; i++) {
			a = &c->attrs[i];
			if (a->handle < start || a->handle > end ||
			    a->type != type || a->len != n - 7 ||
			    memcmp(a->value, &p[7], a->len) != 0)
				continue;
			if (pos + 4 > mtu)
				break;
			le16enc(&rsp[pos], a->handle);
			le16enc(&rsp[pos + 2], a->group_end);
			pos += 4;
		}
		if (pos == 1)
			goto not_found;
		break;

	case ATT_READ_BY_TYPE_REQ:
	case ATT_READ_BY_GROUP_TYPE_REQ:
		if (n != 7 && n != 21)
			goto invalid_pdu;
		if (start == 0 || start > end)
			goto invalid_handle;
		known = req_type(&p[5], n - 5, &type);
		if (p[0] == ATT_READ_BY_GROUP_TYPE_REQ && (!known ||
		    (type != GATT_UUID_PRIMARY_SERVICE &&
		    type != GATT_UUID_SECONDARY_SERVICE))) {
			att_send_error(c->att, p[0], start,
			    ATT_ERR_UNSUPPORTED_GROUP_TYPE);
			return;
		}
		if (!known)
			goto not_found;
		l = p[0] == ATT_READ_BY_TYPE_REQ ? 2 : 4; /* before value */
		rsp[0] = p[0] + 1;
		pos = 2;
		vl = 0;
		for (i = 0; i < NATTRS; i++) {
			a = &c->attrs[i];
			if (a->handle < start || a->handle > end ||
			    a->type != type)
				continue;
			/* Part F 3.4.4.2, 3.4.4.10: values cut to fit */
			tl = MIN(a->len, MIN((size_t)mtu - 2 - l, 255 - l));
			if (pos != 2 && tl != vl)
				break;	/* all pairs have one length */
			vl = tl;
			if (pos + l + vl > mtu)
				break;
			le16enc(&rsp[pos], a->handle);
			if (l == 4)
				le16enc(&rsp[pos + 2], a->group_end);
			memcpy(&rsp[pos + l], a->value, vl);
			pos += l + vl;
		}
		if (pos == 2)
			goto not_found;
		rsp[1] = l + vl;
		break;

	case ATT_READ_REQ:
		if (n != 3)
			goto invalid_pdu;
		start = le16dec(&p[1]);
		if ((a = attr_get(c, start)) == NULL)
			goto invalid_handle;
		rsp[0] = ATT_READ_RSP;
		vl = MIN(a->len, (size_t)mtu - 1);
		memcpy(&rsp[1], a->value, vl);
		pos = 1 + vl;
		break;

	case ATT_READ_BLOB_REQ:
		if (n != 5)
			goto invalid_pdu;
		start = le16dec(&p[1]);
		off = le16dec(&p[3]);
		if ((a = attr_get(c, start)) == NULL)
			goto invalid_handle;
		if (off > a->len) {
			att_send_error(c->att, p[0], start,
			    ATT_ERR_INVALID_OFFSET);
			return;
		}
		rsp[0] = ATT_READ_BLOB_RSP;
		vl = MIN(a->len - off, (size_t)mtu - 1);
		memcpy(&rsp[1], a->value + off, vl);
		pos = 1 + vl;
		break;

	default:
		/* Part F 3.3: other requests are not supported */
		att_send_error(c->att, p[0], 0, ATT_ERR_REQUEST_NOT_SUPPORTED);
		return;
	}

	att_send(c->att, rsp, pos);
	return;

invalid_pdu:
	att_send_error(c->att, p[0], 0, ATT_ERR_INVALID_PDU);
	return;
invalid_handle:
	att_send_error(c->att, p[0], start, ATT_ERR_INVALID_HANDLE);
	return;
not_found:
	att_send_error(c->att, p[0], start, ATT_ERR_ATTRIBUTE_NOT_FOUND);
}

/* --- Subscriptions --- */

static struct gatt_ccc *
ccc_find(struct gatt_client *c, uint16_t handle)
{
	struct gatt_ccc *e;

	TAILQ_FOREACH(e, &c->cccs, next)
		if (e->handle == handle)
			return (e);
	return (NULL);
}

/* The CCC bits all present subscribers to a handle want */
static uint16_t
ccc_wanted(struct gatt_client *c, uint16_t handle)
{
	struct gatt_sub *s;
	uint16_t bits = 0;

	TAILQ_FOREACH(s, &c->subs, next)
		if (!s->removed && s->handle == handle && s->ccc_handle != 0)
			bits |= s->ccc_bits;
	return (bits);
}

/* Forget a CCC that is off and wanted by nobody. */
static void
ccc_tidy(struct gatt_client *c, struct gatt_ccc *e)
{

	if (e->requested == 0 && ccc_wanted(c, e->handle) == 0) {
		TAILQ_REMOVE(&c->cccs, e, next);
		free(e);
	}
}

static void
ccc_written(void *arg, int error)
{
	struct ccc_write *w = arg;
	struct gatt_ccc *e;

	if (error != 0 && (e = ccc_find(w->c, w->handle)) != NULL &&
	    e->requested == w->bits)
		e->requested = CCC_UNKNOWN;
	if (w->done != NULL)
		w->done(w->cbarg, error);
	free(w);
}

/*
 * Bring a handle's CCC to what its subscribers want, writing it only if
 * that differs from what we last asked for.  Returns 0, or -1 if the
 * write could not be queued.
 */
static int
ccc_update(struct gatt_client *c, uint16_t handle, uint16_t ccc_handle,
    gatt_done_cb *done, void *cbarg)
{
	struct gatt_ccc *e;
	struct ccc_write *w;
	uint16_t want, old;
	uint8_t v[2];

	want = ccc_wanted(c, handle);
	if ((e = ccc_find(c, handle)) == NULL) {
		if (want == 0) {
			if (done != NULL)
				done(cbarg, 0);
			return (0);
		}
		if ((e = calloc(1, sizeof(*e))) == NULL)
			return (-1);
		e->handle = handle;
		e->ccc_handle = ccc_handle;
		TAILQ_INSERT_TAIL(&c->cccs, e, next);
	}
	if (want == e->requested) {
		ccc_tidy(c, e);
		if (done != NULL)
			done(cbarg, 0);
		return (0);
	}
	if ((w = calloc(1, sizeof(*w))) == NULL) {
		ccc_tidy(c, e);
		return (-1);
	}
	w->c = c;
	w->handle = handle;
	w->bits = want;
	w->done = done;
	w->cbarg = cbarg;
	old = e->requested;
	e->requested = want;
	le16enc(v, want);
	if (gatt_write(c, e->ccc_handle, v, sizeof(v), ccc_written, w) != 0) {
		e->requested = old;
		ccc_tidy(c, e);
		free(w);
		return (-1);
	}
	/*
	 * The write may already have failed and been reported, and the
	 * report may have changed the subscriptions: look the CCC up again.
	 */
	if ((e = ccc_find(c, handle)) != NULL)
		ccc_tidy(c, e);
	return (0);
}

static struct gatt_sub *
subscribe(struct gatt_client *c, uint16_t handle, uint16_t ccc_handle,
    uint16_t ccc_bits, gatt_value_cb *cb, gatt_changed_cb *changed,
    void *arg, gatt_done_cb *done, void *cbarg)
{
	struct gatt_sub *s;
	struct gatt_ccc *e;
	int saved;

	if (handle == 0 || (ccc_handle != 0 && (ccc_bits == 0 ||
	    (ccc_bits & ~(GATT_CCC_NOTIFY | GATT_CCC_INDICATE)) != 0)) ||
	    (ccc_handle != 0 && (e = ccc_find(c, handle)) != NULL &&
	    e->ccc_handle != ccc_handle)) {
		errno = EINVAL;
		return (NULL);
	}
	if (att_dead(c->att)) {
		errno = EPIPE;
		return (NULL);
	}
	if ((s = calloc(1, sizeof(*s))) == NULL)
		return (NULL);
	s->handle = handle;
	s->ccc_handle = ccc_handle;
	s->ccc_bits = ccc_handle != 0 ? ccc_bits : 0;
	s->value = cb;
	s->changed = changed;
	s->arg = arg;
	s->fresh = c->delivering > 0;
	TAILQ_INSERT_TAIL(&c->subs, s, next);
	if (ccc_handle == 0) {
		if (done != NULL)
			done(cbarg, 0);
		return (s);
	}
	if (ccc_update(c, handle, ccc_handle, done, cbarg) != 0) {
		saved = errno;
		TAILQ_REMOVE(&c->subs, s, next);
		free(s);
		errno = saved;
		return (NULL);
	}
	return (s);
}

struct gatt_sub *
gatt_subscribe(struct gatt_client *c, uint16_t handle, uint16_t ccc_handle,
    uint16_t ccc_bits, gatt_value_cb *cb, void *arg, gatt_done_cb *done,
    void *cbarg)
{

	if (cb == NULL) {
		errno = EINVAL;
		return (NULL);
	}
	return (subscribe(c, handle, ccc_handle, ccc_bits, cb, NULL, arg,
	    done, cbarg));
}

struct gatt_sub *
gatt_watch_changed(struct gatt_client *c, uint16_t handle,
    uint16_t ccc_handle, gatt_changed_cb *changed, void *arg,
    gatt_done_cb *done, void *cbarg)
{

	if (changed == NULL) {
		errno = EINVAL;
		return (NULL);
	}
	return (subscribe(c, handle, ccc_handle, GATT_CCC_INDICATE, NULL,
	    changed, arg, done, cbarg));
}

/*
 * Stop a subscription.  The last one leaving a CCC turns it off at the
 * device, if the bearer still works; that write's result is not
 * reported.
 */
void
gatt_unsubscribe(struct gatt_client *c, struct gatt_sub *s)
{
	struct gatt_ccc *e;
	uint16_t handle, ccc_handle;

	if (s == NULL || s->removed)
		return;
	handle = s->handle;
	ccc_handle = s->ccc_handle;
	if (c->delivering > 0)
		s->removed = 1;
	else {
		TAILQ_REMOVE(&c->subs, s, next);
		free(s);
	}
	if (ccc_handle == 0)
		return;
	if (!att_dead(c->att) &&
	    ccc_update(c, handle, ccc_handle, NULL, NULL) == 0)
		return;
	if ((e = ccc_find(c, handle)) != NULL) {
		e->requested = CCC_UNKNOWN;
		if (ccc_wanted(c, handle) == 0) {
			TAILQ_REMOVE(&c->cccs, e, next);
			free(e);
		}
	}
}

void
gatt_forget(struct gatt_client *c, struct gatt_sub *s)
{
	struct gatt_ccc *e;
	uint16_t handle;

	if (s == NULL || s->removed)
		return;
	handle = s->handle;
	if (c->delivering > 0)
		s->removed = 1;
	else {
		TAILQ_REMOVE(&c->subs, s, next);
		free(s);
	}
	/* Nothing is written: the handles may mean something else now. */
	if ((e = ccc_find(c, handle)) != NULL && ccc_wanted(c, handle) == 0) {
		TAILQ_REMOVE(&c->cccs, e, next);
		free(e);
	}
}

/* --- Input --- */

void
gatt_input(struct gatt_client *c, const uint8_t *p, size_t n)
{

	att_input(c->att, p, n);
}
