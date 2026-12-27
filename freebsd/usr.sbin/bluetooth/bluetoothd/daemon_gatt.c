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
#include <sys/event.h>
#include <sys/stat.h>

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "daemon.h"
#include "hid.h"
#include "hid_abilities.h"
#include "classic.h"
#include "le.h"
#include "log.h"
#include "daemon_impl.h"

/* --- Replies and values --- */

/*
 * A GATT request's end (task F6b1, D169).  The engine's ENOENT, a handle
 * not in the layout, is the client's mistake: EINVAL.  A device's own
 * ATT error is EIO, with the error in code.
 */
void
gatt_done(struct daemon *d, const struct ereq *r, const struct engine_event *ev)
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
gatt_value(struct daemon *d, const struct engine_event *ev)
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
