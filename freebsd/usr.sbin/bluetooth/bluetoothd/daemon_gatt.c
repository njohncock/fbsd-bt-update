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
 * The daemon's GATT for clients: the layout of a connected device, and
 * reads and writes (daemon.h; client.md).
 */

#include <sys/types.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include "daemon.h"
#include "daemon_impl.h"
#include "le.h"

/* --- Replies and values --- */

/*
 * A GATT request's end (task F6b1, D169).  The engine's ENOENT, a handle
 * not in the layout, is the client's mistake: EINVAL.  A device's own
 * ATT error is EIO, with the error in code.
 */
void
daemon_gatt_done(struct daemon *d, const struct ereq *r,
    const struct engine_event *ev)
{
	struct daemon_event e;

	memset(&e, 0, sizeof(e));
	e.kind = DAEMON_REPLY;
	e.req = r->req;
	e.error = ev->error;
	if (d->le == NULL)
		e.error = ENXIO;
	else if (e.error == ENOENT || e.error == EMSGSIZE)
		e.error = EINVAL;
	else if (e.error == EIO)
		e.code = ev->reason;
	tell(d, &e);
}

void
daemon_gatt_value(struct daemon *d, const struct engine_event *ev)
{
	struct daemon_event e;
	struct ereq *r;

	if ((r = ereq_find(d, ev->req)) == NULL || r->kind != E_GATT_READ ||
	    r->answered)
		return;
	r->answered = true;
	memset(&e, 0, sizeof(e));
	e.kind = DAEMON_REPLY;
	e.req = r->req;
	e.value_len = ev->report.len < sizeof(e.value) ? ev->report.len :
	    sizeof(e.value);
	memcpy(e.value, ev->report.data, e.value_len);
	tell(d, &e);
}

/*
 * The whole layout of a connected device (task F6b1, D169).  The HID
 * Service's attributes are listed, marked; they cannot be read.
 */
static struct dev *
gatt_dev(struct daemon *d, uint32_t req, const uint8_t id[DAEMON_ID_SIZE])
{
	struct dev *v;

	if (!d->on) {
		daemon_reply(d, req, ENETDOWN);
		return (NULL);
	}
	if (d->le == NULL) {
		daemon_reply(d, req, ENXIO);
		return (NULL);
	}
	if ((v = by_id(d, id)) == NULL) {
		daemon_reply(d, req, ENOENT);
		return (NULL);
	}
	if (!v->connected) {
		daemon_reply(d, req, ENOTCONN);
		return (NULL);
	}
	return (v);
}

/* --- Calls --- */

int
daemon_gatt_list(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE])
{
	struct ereq *r;
	struct dev *v;
	int error;

	if ((v = gatt_dev(d, req, id)) == NULL)
		return (0);
	if ((r = ereq_new(d, E_GATT_LIST)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->dev = v->num;
	if ((error = le_gatt_list(d->le, r->num, v->num)) != 0)
		r->used = false;
	return (error);
}

const struct engine_attr *
daemon_gatt_attrs(struct daemon *d, const uint8_t id[DAEMON_ID_SIZE],
    size_t *n, uint32_t *gen)
{
	struct dev *v;

	if (d->le == NULL || (v = by_id(d, id)) == NULL || !v->connected)
		return (NULL);
	return (le_gatt_attrs(d->le, v->num, n, gen));
}

int
daemon_gatt_read(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], uint32_t gen, uint16_t handle)
{
	struct ereq *r;
	struct dev *v;
	int error;

	if ((v = gatt_dev(d, req, id)) == NULL)
		return (0);
	if ((r = ereq_new(d, E_GATT_READ)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->dev = v->num;
	if ((error = le_gatt_read(d->le, r->num, v->num, gen, handle)) != 0)
		r->used = false;
	return (error);
}

int
daemon_gatt_write(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], uint32_t gen, uint16_t handle,
    const uint8_t *value, size_t len, bool response)
{
	struct ereq *r;
	struct dev *v;
	int error;

	if ((v = gatt_dev(d, req, id)) == NULL)
		return (0);
	if ((r = ereq_new(d, E_GATT_WRITE)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->dev = v->num;
	if ((error = le_gatt_write(d->le, r->num, v->num, gen, handle, value,
	    len, response)) != 0)
		r->used = false;
	return (error);
}

/* --- Watches (task F6b2b, D201) --- */

/* v's watch of handle, or a free one to take if make. */
static struct dwatch *
watch_of(struct dev *v, uint16_t handle, bool make)
{
	struct dwatch *spare = NULL;
	int i;

	for (i = 0; i < DAEMON_WATCHES_MAX; i++) {
		if (v->watch[i].count > 0 && v->watch[i].handle == handle)
			return (&v->watch[i]);
		if (v->watch[i].count == 0 && spare == NULL)
			spare = &v->watch[i];
	}
	if (!make || spare == NULL)
		return (NULL);
	spare->handle = handle;
	return (spare);
}

/* One watch of v's handle taken back; the last one stops the engine's. */
static void
unwatch(struct daemon *d, struct dev *v, uint16_t handle)
{
	struct dwatch *w;

	if ((w = watch_of(v, handle, false)) == NULL || --w->count > 0)
		return;
	if (d->le != NULL && v->connected)
		(void)le_gatt_watch(d->le, 0, v->num, 0, handle, false);
}

void
daemon_gatt_watch_done(struct daemon *d, const struct ereq *r,
    const struct engine_event *ev)
{
	struct dev *v;

	/* Failed, or its client went: taken back, unless the link went. */
	if ((ev->error != 0 || r->cancelled) && !r->ended && r->on &&
	    (v = by_num(d, r->dev)) != NULL)
		unwatch(d, v, r->handle);
	if (!r->cancelled)
		daemon_gatt_done(d, r, ev);
}

void
daemon_gatt_notify(struct daemon *d, struct dev *v,
    const struct engine_event *ev)
{
	struct daemon_event e;

	if (ev->code > UINT16_MAX || watch_of(v, (uint16_t)ev->code,
	    false) == NULL)
		return;			/* nobody watches it now */
	memset(&e, 0, sizeof(e));
	e.kind = DAEMON_VALUE;
	memcpy(e.device.id, v->rec.id, sizeof(e.device.id));
	e.handle = (uint16_t)ev->code;
	e.value_len = ev->report.len < sizeof(e.value) ? ev->report.len :
	    sizeof(e.value);
	memcpy(e.value, ev->report.data, e.value_len);
	tell(d, &e);
}

/*
 * v's link has gone, or its layout changed (task F6b2c), and with it
 * every watch on it: the counts go, and the answers still to come for
 * its watches leave them alone.
 */
void
daemon_gatt_watches_end(struct daemon *d, struct dev *v, bool changed)
{
	struct daemon_event e;
	bool any = false;
	int i;

	for (i = 0; i < DAEMON_WATCHES_MAX; i++) {
		if (v->watch[i].count > 0)
			any = true;
		v->watch[i].count = 0;
	}
	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_GATT_WATCH &&
		    d->ereqs[i].dev == v->num)
			d->ereqs[i].ended = true;
	if (!any)
		return;
	memset(&e, 0, sizeof(e));
	e.kind = changed ? DAEMON_GATT_CHANGED : DAEMON_GATT_ENDED;
	memcpy(e.device.id, v->rec.id, sizeof(e.device.id));
	tell(d, &e);
}

int
daemon_gatt_watch(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], uint32_t gen, uint16_t handle, bool on)
{
	struct dwatch *w;
	struct ereq *r;
	struct dev *v;
	int error;

	if (!on) {
		if ((v = by_id(d, id)) != NULL)
			unwatch(d, v, handle);
		if (req != 0)
			daemon_reply(d, req, 0);
		return (0);
	}
	if ((v = gatt_dev(d, req, id)) == NULL)
		return (0);
	if ((w = watch_of(v, handle, true)) == NULL)
		return (EBUSY);
	if ((r = ereq_new(d, E_GATT_WATCH)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->dev = v->num;
	r->handle = handle;
	r->on = true;
	w->count++;
	if ((error = le_gatt_watch(d->le, r->num, v->num, gen, handle,
	    true)) != 0) {
		r->used = false;
		w->count--;
	}
	return (error);
}

