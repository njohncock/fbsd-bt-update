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

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "le_impl.h"

#define	UUID_SERVICE_CHANGED	0x2a05	/* Vol 3 Part G 7.1 */

static void	disc_next(struct le *l, struct conn *c);
static void	sc_watch(struct conn *c);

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
	c->disc_again = false;
	if (error == 0) {
		if (++l->next_gen == 0)
			l->next_gen = 1;
		c->gen = l->next_gen;
		sc_watch(c);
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
	if (c->disc_again && c->disc_error == 0) {
		/* Service Changed came: found again from the start (2.5.2) */
		c->disc_again = false;
		disc_start(c->l, c);
		return;
	}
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
	if (x->stale) {
		/* Its handle changed meanwhile: the answer is void (2.5.2) */
		le_done(c->l, e.req, ESTALE);
		return;
	}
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
	if (x->stale)
		e.error = ESTALE;	/* written or not, it cannot say */
	else if (error > 0 && error <= 0xff) {
		e.error = EIO;
		e.reason = (uint8_t)error;	/* the device's */
	} else if (error != 0)
		e.error = error == GATT_ERR_TIMEOUT ? ETIMEDOUT : ENOTCONN;
	le_queue(c->l, &e);
}

/* --- Watches (task F6b2b, D201) --- */

/* Each request waiting for w's CCC write ends with error. */
static void
watch_tell(struct gwatch *w, int error, uint8_t reason)
{
	struct engine_event e;
	int i;

	for (i = 0; i < w->nwait; i++) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_DONE;
		e.req = w->wait[i];
		e.dev = w->c->d.dev;
		e.error = error;
		e.reason = reason;
		le_queue(w->c->l, &e);
	}
	w->nwait = 0;
}

/* A notified or indicated value; gatt.c has confirmed an indication. */
static void
watch_value(void *arg, uint16_t handle, const uint8_t *v, size_t len,
    int indication __unused)
{
	struct gwatch *w = arg;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_NOTIFY;
	e.dev = w->c->d.dev;
	e.code = handle;
	e.report.len = (uint16_t)MIN(len, sizeof(e.report.data));
	memcpy(e.report.data, v, e.report.len);
	le_queue(w->c->l, &e);
}

/*
 * The device answered the CCC write.  It may answer inside
 * gatt_subscribe(), before the slot has its subscription: then the
 * caller lets a failed one go.
 */
static void
watch_done(void *arg, int error)
{
	struct gwatch *w = arg;
	uint8_t reason = 0;
	int e = 0;

	w->pending = false;
	if (w->handle == 0)
		return;			/* off came first */
	if (error > 0 && error <= 0xff) {
		e = EIO;
		reason = (uint8_t)error;	/* the device's */
	} else if (error != 0)
		e = error == GATT_ERR_TIMEOUT ? ETIMEDOUT : ENOTCONN;
	watch_tell(w, e, reason);
	if (e == 0)
		return;
	if (w->sub == NULL) {
		w->failed = true;
		return;
	}
	gatt_forget(w->c->gc, w->sub);	/* nothing more is written */
	w->sub = NULL;
	w->handle = 0;
}

static struct gwatch *
watch_find(struct conn *c, uint16_t handle)
{
	size_t i;

	for (i = 0; i < nitems(c->watches); i++)
		if (c->watches[i].handle == handle)
			return (&c->watches[i]);
	return (NULL);
}

/* --- Service Changed (task F6b2c, D217) --- */

/*
 * Part G 2.5.2: the layout is void over start to end, and so is a
 * request waiting there.  The whole layout is dropped, so that the next
 * listing finds everything again with a new generation; every watch
 * ends, those in the range without writing to handles that may mean
 * something else now, the others turned off as usual.  Requests waiting
 * for a watch's CCC write end with ESTALE.  Called while gatt.c
 * delivers the indication, which lets subscribers leave.
 */
static void
sc_changed(void *arg, uint16_t start, uint16_t end)
{
	struct conn *c = arg;
	struct engine_event e;
	struct gwatch *w;
	size_t i;

	if (c->sc_handle >= start && c->sc_handle <= end) {
		gatt_forget(c->gc, c->sc_sub);	/* looked for again */
		c->sc_sub = NULL;
		c->sc_handle = 0;
	}
	if (c->disc) {
		c->disc_again = true;
		return;
	}
	if (c->gen == 0)
		return;			/* dropped already, and told */
	c->gen = 0;
	c->nattrs = 0;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_CHANGED;
	e.dev = c->d.dev;
	le_queue(c->l, &e);		/* before the ESTALEs below */
	for (i = 0; i < nitems(c->reads); i++)
		if (c->reads[i].req != 0 && c->reads[i].handle >= start &&
		    c->reads[i].handle <= end)
			c->reads[i].stale = true;
	for (i = 0; i < nitems(c->watches); i++) {
		w = &c->watches[i];
		if (w->handle == 0)
			continue;
		watch_tell(w, ESTALE, 0);
		if (w->handle >= start && w->handle <= end)
			gatt_forget(c->gc, w->sub);
		else
			gatt_unsubscribe(c->gc, w->sub);
		w->sub = NULL;
		w->handle = 0;
	}
}

/*
 * Once a layout is found: Service Changed (0x2A05), if it has Indicate,
 * is watched (Part G 7.1).  On a HID device gatt.c shares HOGP's
 * subscription.  The CCC write is not waited for: refused, things stay as
 * they were without it.  Without a CCC, as on an Android phone (K380),
 * nothing is written and an indication is acted on if one comes (D219).
 */
static void
sc_watch(struct conn *c)
{
	const struct engine_attr *a;
	uint16_t ccc = 0;
	size_t i, j;

	if (c->sc_sub != NULL)
		return;
	for (i = 0; i < c->nattrs; i++) {
		a = &c->attrs[i];
		if (a->type == ENGINE_ATTR_CHARACTERISTIC &&
		    a->uuid16 == UUID_SERVICE_CHANGED &&
		    (a->props & GATT_PROP_INDICATE) != 0)
			break;
	}
	if (i == c->nattrs)
		return;
	for (j = i + 1; j < c->nattrs &&
	    c->attrs[j].type == ENGINE_ATTR_DESCRIPTOR; j++)
		if (c->attrs[j].uuid16 == GATT_UUID_CCC) {
			ccc = c->attrs[j].handle;
			break;
		}
	c->sc_sub = gatt_watch_changed(c->gc, c->attrs[i].handle, ccc,
	    sc_changed, c, NULL, NULL);
	if (c->sc_sub != NULL)
		c->sc_handle = c->attrs[i].handle;
}

/* The link goes: what waits on its GATT client ends with ENOTCONN. */
void
le_gatt_end(struct conn *c)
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
	for (i = 0; i < nitems(c->watches); i++)
		if (c->watches[i].nwait > 0)
			watch_tell(&c->watches[i], ENOTCONN, 0);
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
	x->handle = handle;
	x->stale = false;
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
	x->handle = handle;
	x->stale = false;
	if (gatt_write(c->gc, handle, value, len, gatt_write_done, x) != 0) {
		x->req = 0;
		le_done(l, req, ENOTCONN);
	}
	return (0);
}

int
le_gatt_watch(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle, bool on)
{
	const struct engine_attr *a;
	struct gatt_sub *s;
	struct gwatch *w;
	struct conn *c;
	uint16_t ccc = 0;
	size_t i, j;

	c = conn_by_dev(l, dev);
	if (!on) {
		if (c != NULL && handle != 0 &&
		    (w = watch_find(c, handle)) != NULL) {
			gatt_unsubscribe(c->gc, w->sub);
			w->sub = NULL;
			watch_tell(w, ECANCELED, 0);
			w->handle = 0;
		}
		if (req != 0)
			le_done(l, req, 0);
		return (0);
	}
	if (c == NULL || c->gc == NULL) {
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
	a = &c->attrs[i];
	/* Its descriptors follow it, up to the next declaration. */
	for (j = i + 1; j < c->nattrs &&
	    c->attrs[j].type == ENGINE_ATTR_DESCRIPTOR; j++)
		if (c->attrs[j].uuid16 == GATT_UUID_CCC) {
			ccc = c->attrs[j].handle;
			break;
		}
	if (a->hid || a->type != ENGINE_ATTR_CHARACTERISTIC ||
	    (a->props & (GATT_PROP_NOTIFY | GATT_PROP_INDICATE)) == 0 ||
	    ccc == 0) {
		le_done(l, req, EPERM);
		return (0);
	}
	if ((w = watch_find(c, handle)) != NULL) {
		if (!w->pending) {
			le_done(l, req, 0);
			return (0);
		}
		if (w->nwait == (int)nitems(w->wait))
			return (EBUSY);
		w->wait[w->nwait++] = req;
		return (0);
	}
	/* A slot whose CCC write still waits is not free yet. */
	for (i = 0; i < nitems(c->watches) && (c->watches[i].handle != 0 ||
	    c->watches[i].pending); i++)
		;
	if (i == nitems(c->watches))
		return (EBUSY);
	w = &c->watches[i];
	memset(w, 0, sizeof(*w));
	w->c = c;
	w->handle = handle;
	w->pending = true;
	w->wait[w->nwait++] = req;
	/* Vol 3 Part G 3.3.3.3: Notify if it can, which needs no answer. */
	s = gatt_subscribe(c->gc, handle, ccc, (a->props & GATT_PROP_NOTIFY) ?
	    GATT_CCC_NOTIFY : GATT_CCC_INDICATE, watch_value, w, watch_done,
	    w);
	if (s == NULL) {		/* not even sent: nobody was told */
		int e = errno;

		w->pending = false;
		w->nwait = 0;
		w->handle = 0;
		if (e == EPIPE) {	/* the ATT channel has gone */
			le_done(l, req, ENOTCONN);
			return (0);
		}
		return (e == EBUSY ? EBUSY : ENOMEM);
	}
	if (w->failed) {		/* refused inside the call */
		gatt_forget(c->gc, s);
		w->failed = false;
		w->handle = 0;
		return (0);
	}
	w->sub = s;
	return (0);
}
