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
 * The LE engine's HID over GATT set-up, through hogp.c, the GATT cache of
 * paired devices, and le_hid_send() (le.h).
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

/* --- The GATT cache of paired devices --- */

static struct lcache *
cache_of(struct le *l, uint32_t dev)
{
	int i;

	for (i = 0; i < HCI_RECONNECT_MAX; i++)
		if (l->caches[i].dev == dev && dev != 0)
			return (&l->caches[i]);
	return (NULL);
}

void
cache_drop(struct lcache *k)
{

	free(k->buf);
	memset(k, 0, sizeof(*k));
}

static int
cache_put(struct le *l, uint32_t dev, const uint8_t *buf, size_t len,
    bool checked)
{
	struct lcache *k;
	uint8_t *copy;
	int i;

	if (dev == 0 || len > ENGINE_CACHE_MAX) {
		errno = EINVAL;
		return (-1);
	}
	k = cache_of(l, dev);
	if (len == 0) {
		if (k != NULL)
			cache_drop(k);
		return (0);
	}
	for (i = 0; i < HCI_RECONNECT_MAX && k == NULL; i++)
		if (l->caches[i].dev == 0)
			k = &l->caches[i];
	if (k == NULL) {
		errno = ENOSPC;
		return (-1);
	}
	if ((copy = malloc(len)) == NULL)
		return (-1);
	memcpy(copy, buf, len);
	free(k->buf);
	k->dev = dev;
	k->buf = copy;
	k->len = len;
	k->checked = checked;
	return (0);
}

static void
cache_told(struct le *l, uint32_t dev)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_CACHE;
	e.dev = dev;
	le_queue(l, &e);
}

/* --- HID set-up, through hogp.c --- */

/* hogp.c's result as an errno, for ENGINE_HID_READY. */
static int
hid_error(int error, uint8_t *reason)
{
	*reason = 0;
	switch (error) {
	case 0:
		return (0);
	case HOGP_ERR_NO_HID_SERVICE:
	case HOGP_ERR_NO_REPORTS:
		return (ENOENT);
	case GATT_ERR_TIMEOUT:
		return (ETIMEDOUT);
	default:
		if (error > 0 && error <= 0xff)
			*reason = (uint8_t)error;	/* the device's */
		return (EIO);
	}
}

/* The check of a cache given by the daemon: unchanged, or found again. */
static void
h_verified(void *arg, int changed)
{
	struct conn *c = arg;
	struct lcache *k;

	if (!changed && (k = cache_of(c->l, c->d.dev)) != NULL)
		k->checked = true;
}

/* After a setup that worked: a new cache kept, or one to check. */
static void
cache_after(struct conn *c)
{
	uint8_t buf[ENGINE_CACHE_MAX];
	struct lcache *k;
	size_t len;

	if (!c->d.key.present)
		return;		/* paired devices only (D146) */
	if (hogp_discovered(c->hp)) {
		if ((len = hogp_cache(c->hp, buf, sizeof(buf))) > 0 &&
		    cache_put(c->l, c->d.dev, buf, len, true) == 0)
			cache_told(c->l, c->d.dev);
		return;
	}
	if ((k = cache_of(c->l, c->d.dev)) != NULL && !k->checked)
		(void)hogp_verify(c->hp, h_verified, c);
}

/* Setup is over: each usable service, then ready. */
static void
h_ready(void *arg, int error)
{
	struct conn *c = arg;
	const struct hogp_info *info;
	const struct hogp_service *s;
	struct engine_event e;
	int i;

	/* The device's own code, which the errno below loses. */
	if (error != 0)
		log_msg(LOG_WARNING, "le: device %u: HID setup ended in %s: "
		    "%s %d (0x%02x)", c->d.dev, hogp_phase(c->hp),
		    error > 0 ? "ATT error" : "error", error,
		    (unsigned)(error & 0xff));
	if (error == 0) {
		info = hogp_info(c->hp);
		for (i = 0; i < info->nservices; i++) {
			if ((s = hogp_service(c->hp, i)) == NULL || !s->usable)
				continue;
			memset(&e, 0, sizeof(e));
			e.kind = ENGINE_HID_SERVICE;
			e.dev = c->d.dev;
			e.hid.index = i;
			e.hid.has_pnp = info->have_pnp != 0;
			e.hid.vendor_source = info->vendor_id_source;
			e.hid.vendor = info->vendor_id;
			e.hid.product = info->product_id;
			e.hid.version = info->version;
			e.hid.bcd_hid = s->bcd_hid;
			e.hid.country = s->country_code;
			e.hid.flags = s->flags;
			e.hid.ninput = s->ninput;
			e.hid.noutput = s->noutput;
			e.hid.map_len = (uint16_t)MIN(s->report_map_len,
			    sizeof(e.hid.map));
			memcpy(e.hid.map, s->report_map, e.hid.map_len);
			le_queue(c->l, &e);
		}
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_HID_READY;
	e.dev = c->d.dev;
	e.error = hid_error(error, &e.reason);
	le_queue(c->l, &e);
	c->hid_ready = error == 0;
	if (error == 0)
		cache_after(c);
}

static void
h_input(void *arg, int index, const uint8_t *report, size_t len)
{
	struct conn *c = arg;
	struct engine_event e;

	if (!c->hid_ready || len > sizeof(e.report.data))
		return;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_HID_REPORT;
	e.dev = c->d.dev;
	e.report.index = index;
	e.report.len = (uint16_t)len;
	memcpy(e.report.data, report, len);
	le_queue(c->l, &e);
}

/* BAS 3.1: the level, as hogp.c checked it (task F6a, D167). */
static void
h_battery(void *arg, int level)
{
	struct conn *c = arg;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_BATTERY;
	e.dev = c->d.dev;
	e.code = (uint32_t)level;
	le_queue(c->l, &e);
}

static const struct hogp_ops hogp_ops = { h_ready, h_input, h_battery };

/* From the cache if there is one that holds together (D147). */
static int
hogp_begin(struct conn *c)
{
	struct lcache *k;

	if (c->d.key.present && (k = cache_of(c->l, c->d.dev)) != NULL) {
		if (hogp_start_cached(c->hp, k->buf, k->len) == 0)
			return (0);
		cache_drop(k);		/* not one: the daemon deletes it */
		cache_told(c->l, c->d.dev);
	}
	return (hogp_start(c->hp));
}

/* The link is secured: HID over GATT, once per link (engine.md, 5). */
void
hid_start(struct le *l, struct conn *c)
{
	struct engine_event e;

	if (c->hp != NULL)
		return;
	if (c->gc == NULL || (c->hp = hogp_new(c->gc, &hogp_ops, c)) == NULL) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_HID_READY;
		e.dev = c->d.dev;
		e.error = ENOMEM;
		le_queue(l, &e);
	} else if (hogp_begin(c) != 0)
		h_ready(c, GATT_ERR_CLOSED);
}

/* --- Calls --- */

int
le_cache_set(struct le *l, uint32_t dev, const uint8_t *cache, size_t len)
{

	return (cache_put(l, dev, cache, len, false));
}

size_t
le_cache_get(struct le *l, uint32_t dev, uint8_t *buf)
{
	struct lcache *k;

	if ((k = cache_of(l, dev)) == NULL)
		return (0);
	memcpy(buf, k->buf, k->len);
	return (k->len);
}

int
le_hid_send(struct le *l, uint32_t req, uint32_t dev, int index,
    const uint8_t *report, size_t len)
{
	struct conn *c;

	if (report == NULL || len == 0 || len > ENGINE_HID_MAX || index < 0)
		return (EINVAL);
	if ((c = conn_by_dev(l, dev)) == NULL || !c->hid_ready)
		le_done(l, req, ENOTCONN);
	else
		le_done(l, req, hogp_output(c->hp, index, report, len) == 0 ?
		    0 : EIO);
	le_rearm(l);
	return (0);
}
