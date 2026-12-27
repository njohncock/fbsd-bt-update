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
 * The LE engine's GATT for clients: the whole layout of a connected
 * device, and reads and writes (le.h).
 * Section numbers are those of Bluetooth Core v7.0, Vol 4, Part E, unless
 * another part is named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/event.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "ad.h"
#include "gatt.h"
#include "hci.h"
#include "hogp.h"
#include "le.h"
#include "le_pairing.h"
#include "log.h"
#include "priv.h"
#include "le_impl.h"

static void	disc_next(struct le *l, struct conn *c);

/* --- Finding the layout --- */

static int
attr_cmp(const void *a, const void *b)
{
	const struct engine_attr *x = a, *y = b;

	return ((int)x->handle - (int)y->handle);
}

static struct engine_attr *
attr_add(struct conn *c, uint8_t type, uint16_t handle,
    const struct gatt_uuid *uuid)
{
	struct engine_attr *a;

	if (c->nattrs == ENGINE_ATTRS_MAX)
		return (NULL);
	a = &c->attrs[c->nattrs++];
	memset(a, 0, sizeof(*a));
	a->type = type;
	a->handle = handle;
	memcpy(a->uuid, uuid->b, sizeof(a->uuid));
	if (!gatt_uuid_get16(uuid, &a->uuid16))
		a->uuid16 = 0;
	return (a);
}

static void
disc_end(struct le *l, struct conn *c, int error)
{
	int i;

	c->disc = false;
	if (error == 0) {
		if (++l->next_gen == 0)
			l->next_gen = 1;
		c->gen = l->next_gen;
	} else
		c->nattrs = 0;
	for (i = 0; i < c->nlist; i++)
		le_done(l, c->list_req[i], error);
	c->nlist = 0;
}

static void
disc_service(void *arg, uint16_t start, uint16_t end,
    const struct gatt_uuid *uuid)
{
	struct conn *c = arg;
	struct engine_attr *a;

	if ((a = attr_add(c, ENGINE_ATTR_SERVICE, start, uuid)) != NULL) {
		a->end = end;
		a->hid = gatt_uuid_is16(uuid, 0x1812);	/* HID Service */
	}
}

static void
disc_char(void *arg, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *uuid)
{
	struct conn *c = arg;
	struct engine_attr *a;

	(void)decl;
	if ((a = attr_add(c, ENGINE_ATTR_CHARACTERISTIC, vh, uuid)) != NULL)
		a->props = props;
}

static void
disc_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct conn *c = arg;

	(void)attr_add(c, ENGINE_ATTR_DESCRIPTOR, handle, uuid);
}

static void
disc_step_done(void *arg, int error)
{
	struct conn *c = arg;

	if (error != 0 && c->disc_error == 0)
		c->disc_error = error;
	if (--c->disc_pending > 0)
		return;
	if (c->disc_error != 0) {
		disc_end(c->l, c, c->disc_error == GATT_ERR_TIMEOUT ?
		    ETIMEDOUT : c->disc_error < 0 ? ENOTCONN : EIO);
		return;
	}
	disc_next(c->l, c);
}

/*
 * Part G 4.4.1, 4.6.1, 4.7.1: the primary services, then each one's
 * characteristics, then each characteristic's descriptors, between its
 * value handle and the next declaration or its service's end.
 */
static void
disc_next(struct le *l, struct conn *c)
{
	struct engine_attr *a;
	size_t i, j, n;
	uint16_t end;

	qsort(c->attrs, c->nattrs, sizeof(c->attrs[0]), attr_cmp);
	n = c->nattrs;
	c->disc_pending = 1;		/* held while starting */
	switch (c->disc_phase++) {
	case 0:				/* the services are in */
		for (i = 0; i < n; i++) {
			a = &c->attrs[i];
			c->disc_pending++;
			if (gatt_discover_characteristics(c->gc, a->handle,
			    a->end, disc_char, disc_step_done, c) != 0) {
				c->disc_pending--;
				c->disc_error = GATT_ERR_CLOSED;
			}
		}
		break;
	case 1:				/* and their characteristics */
		for (i = 0; i < n; i++) {
			a = &c->attrs[i];
			if (a->type != ENGINE_ATTR_CHARACTERISTIC)
				continue;
			end = 0;
			for (j = i; j-- > 0; )
				if (c->attrs[j].type == ENGINE_ATTR_SERVICE) {
					end = c->attrs[j].end;
					break;
				}
			/* The next characteristic's declaration, before it */
			if (i + 1 < n && c->attrs[i + 1].type ==
			    ENGINE_ATTR_CHARACTERISTIC &&
			    c->attrs[i + 1].handle - 2 < end)
				end = c->attrs[i + 1].handle - 2;
			if (end <= a->handle)
				continue;
			c->disc_pending++;
			if (gatt_discover_descriptors(c->gc, a->handle + 1,
			    end, disc_desc, disc_step_done, c) != 0) {
				c->disc_pending--;
				c->disc_error = GATT_ERR_CLOSED;
			}
		}
		break;
	default:			/* all in: mark the HID Services' */
		for (i = 0; i < n; i++) {
			a = &c->attrs[i];
			if (a->type != ENGINE_ATTR_SERVICE || !a->hid)
				continue;
			for (j = 0; j < n; j++)
				if (c->attrs[j].handle >= a->handle &&
				    c->attrs[j].handle <= a->end)
					c->attrs[j].hid = true;
		}
		c->disc_pending = 0;
		disc_end(l, c, 0);
		return;
	}
	disc_step_done(c, 0);
}

void
disc_start(struct le *l, struct conn *c)
{

	if (c->attrs == NULL && (c->attrs = calloc(ENGINE_ATTRS_MAX,
	    sizeof(*c->attrs))) == NULL) {
		disc_end(l, c, ENOMEM);
		return;
	}
	c->disc = true;
	c->nattrs = 0;
	c->gen = 0;
	c->disc_error = 0;
	c->disc_phase = 0;
	c->disc_pending = 2;		/* held while starting */
	if (gatt_discover_services(c->gc, disc_service, disc_step_done,
	    c) != 0) {
		c->disc_pending--;
		c->disc_error = GATT_ERR_CLOSED;
	}
	disc_step_done(c, 0);
}

/* --- Reads and writes --- */

static void
gatt_read_done(void *arg, int error, const uint8_t *v, size_t len)
{
	struct gread *x = arg;
	struct conn *c = x->c;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.req = x->req;
	e.dev = c->d.dev;
	x->req = 0;
	if (error == 0) {
		e.kind = ENGINE_GATT_VALUE;
		e.report.len = (uint16_t)MIN(len, sizeof(e.report.data));
		memcpy(e.report.data, v, e.report.len);
		le_queue(c->l, &e);
		le_done(c->l, e.req, 0);
		return;
	}
	e.kind = ENGINE_DONE;
	if (error > 0 && error <= 0xff) {
		e.error = EIO;
		e.reason = (uint8_t)error;	/* the device's */
	} else
		e.error = error == GATT_ERR_TIMEOUT ? ETIMEDOUT : ENOTCONN;
	le_queue(c->l, &e);
}

/* A write with a response ends (task F6b2a, D177). */
static void
gatt_write_done(void *arg, int error)
{
	struct gread *x = arg;
	struct conn *c = x->c;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = x->req;
	e.dev = c->d.dev;
	x->req = 0;
	if (error > 0 && error <= 0xff) {
		e.error = EIO;
		e.reason = (uint8_t)error;	/* the device's */
	} else if (error != 0)
		e.error = error == GATT_ERR_TIMEOUT ? ETIMEDOUT : ENOTCONN;
	le_queue(c->l, &e);
}

/* The link goes: what waits on its GATT client ends with ENOTCONN. */
void
gatt_end(struct conn *c)
{
	size_t i;

	if (c->l == NULL)
		return;
	if (c->disc || c->nlist > 0)
		disc_end(c->l, c, ENOTCONN);
	for (i = 0; i < nitems(c->reads); i++)
		if (c->reads[i].req != 0) {
			le_done(c->l, c->reads[i].req, ENOTCONN);
			c->reads[i].req = 0;
		}
}

/* --- Calls --- */

int
le_gatt_list(struct le *l, uint32_t req, uint32_t dev)
{
	struct conn *c;

	if ((c = conn_by_dev(l, dev)) == NULL || c->gc == NULL ||
	    c->state == C_CONNECTING) {
		le_done(l, req, ENOTCONN);
		return (0);
	}
	if (c->gen != 0 && !c->disc) {
		le_done(l, req, 0);
		return (0);
	}
	if (c->nlist == (int)nitems(c->list_req))
		return (EBUSY);
	c->list_req[c->nlist++] = req;
	if (!c->disc && c->att_up)
		disc_start(l, c);
	return (0);
}

const struct engine_attr *
le_gatt_attrs(const struct le *l, uint32_t dev, size_t *n, uint32_t *gen)
{
	const struct conn *c;

	if ((c = conn_by_dev((struct le *)(uintptr_t)l, dev)) == NULL ||
	    c->gen == 0 || c->disc)
		return (NULL);
	*n = c->nattrs;
	*gen = c->gen;
	return (c->attrs);
}

int
le_gatt_read(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle)
{
	struct conn *c;
	struct gread *x;
	size_t i;

	if ((c = conn_by_dev(l, dev)) == NULL || c->gc == NULL) {
		le_done(l, req, ENOTCONN);
		return (0);
	}
	if (c->gen == 0 || c->disc || gen != c->gen) {
		le_done(l, req, ESTALE);
		return (0);
	}
	for (i = 0; i < c->nattrs && c->attrs[i].handle != handle; i++)
		;
	if (i == c->nattrs) {
		le_done(l, req, ENOENT);
		return (0);
	}
	if (c->attrs[i].hid) {
		le_done(l, req, EPERM);	/* closed to clients (client.md) */
		return (0);
	}
	for (i = 0; i < nitems(c->reads) && c->reads[i].req != 0; i++)
		;
	if (i == nitems(c->reads))
		return (EBUSY);
	x = &c->reads[i];
	x->c = c;
	x->req = req;
	if (gatt_read(c->gc, handle, gatt_read_done, x) != 0) {
		x->req = 0;
		le_done(l, req, ENOTCONN);
	}
	return (0);
}

/*
 * A client's write (task F6b2a, D177): the checks of le_gatt_read(), then
 * what the attribute allows.  A characteristic needs Write for a Write
 * Request and Write Without Response for a Write Command (Vol 3 Part G
 * 3.3.1.1); a descriptor is written only with a request (Part G 4.12.3),
 * and never the Client Characteristic Configuration, which is ours.
 */
int
le_gatt_write(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle, const uint8_t *value, size_t len, bool response)
{
	static const uint8_t none[1];
	const struct engine_attr *a;
	struct conn *c;
	struct gread *x;
	size_t i;

	if ((c = conn_by_dev(l, dev)) == NULL || c->gc == NULL) {
		le_done(l, req, ENOTCONN);
		return (0);
	}
	if (c->gen == 0 || c->disc || gen != c->gen) {
		le_done(l, req, ESTALE);
		return (0);
	}
	for (i = 0; i < c->nattrs && c->attrs[i].handle != handle; i++)
		;
	if (i == c->nattrs || c->attrs[i].type == ENGINE_ATTR_SERVICE) {
		le_done(l, req, ENOENT);
		return (0);
	}
	a = &c->attrs[i];
	if (a->hid || (a->type == ENGINE_ATTR_CHARACTERISTIC &&
	    (a->props & (response ? GATT_PROP_WRITE :
	    GATT_PROP_WRITE_NO_RSP)) == 0) ||
	    (a->type == ENGINE_ATTR_DESCRIPTOR &&
	    (!response || a->uuid16 == GATT_UUID_CCC))) {
		le_done(l, req, EPERM);
		return (0);
	}
	/* Part F 3.4.5.1 and 3.4.5.3: at most ATT_MTU-3 octets */
	if (len > (size_t)gatt_mtu(c->gc) - 3) {
		le_done(l, req, EMSGSIZE);
		return (0);
	}
	if (len == 0)
		value = none;
	if (!response) {
		le_done(l, req, gatt_write_cmd(c->gc, handle, value, len) == 0 ?
		    0 : ENOTCONN);
		return (0);
	}
	for (i = 0; i < nitems(c->reads) && c->reads[i].req != 0; i++)
		;
	if (i == nitems(c->reads))
		return (EBUSY);
	x = &c->reads[i];
	x->c = c;
	x->req = req;
	if (gatt_write(c->gc, handle, value, len, gatt_write_done, x) != 0) {
		x->req = 0;
		le_done(l, req, ENOTCONN);
	}
	return (0);
}
