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
 * The daemon's decisions for one adapter, as daemon.h describes; the
 * rules are those of docs/engine.md, section 5.
 */

#include <sys/types.h>
#include <sys/event.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "classic.h"
#include "daemon.h"
#include "daemon_impl.h"
#include "hid.h"
#include "le.h"
#include "log.h"

/* --- Telling the client --- */

/* Queues an event for the client, given by daemon_run(). */
void
tell(struct daemon *d, const struct daemon_event *ev)
{
	struct kevent k;

	if (evq_push(&d->q, ev, false) != 0) {
		log_msg(LOG_ERR, "out of memory; an event is lost");
		return;
	}
	EV_SET(&k, KQ_WAKE, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	(void)kevent(d->kq, &k, 1, NULL, 0, NULL);
}

void
reply_warn(struct daemon *d, uint32_t req, int error, enum daemon_warning w)
{
	struct daemon_event ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = DAEMON_REPLY;
	ev.req = req;
	ev.error = error;
	ev.warning = w;
	tell(d, &ev);
}

void
daemon_reply(struct daemon *d, uint32_t req, int error)
{
	reply_warn(d, req, error, DAEMON_W_NONE);
}

void
info(const struct dev *v, struct daemon_device *o)
{
	memset(o, 0, sizeof(*o));
	memcpy(o->id, v->rec.id, sizeof(o->id));
	o->addr_type = v->rec.addr_type;
	memcpy(o->addr, v->rec.addr, sizeof(o->addr));
	memcpy(o->name, v->rec.name, v->rec.name_len);
	o->name_len = v->rec.name_len;
	memcpy(o->alias, v->rec.alias, v->rec.alias_len);
	o->alias_len = v->rec.alias_len;
	o->paired = v->known && (v->rec.ltk.have || v->rec.link.have);
	o->connected = v->connected;
	o->reconnect = v->known && v->rec.reconnect;
	o->key_refused = v->key_refused;
	o->has_appearance = v->has_appearance;
	o->appearance = v->appearance;
	o->has_class = v->has_class;
	o->class_of_device = v->class_of_device;
	o->classic = v->seen_classic || (v->known &&
	    (v->rec.transport & DEVICE_STORE_CLASSIC) != 0);
	o->le = v->seen_le || (v->known &&
	    (v->rec.transport & DEVICE_STORE_LE) != 0);
	o->rssi = v->rssi;
	o->battery = v->connected ? v->battery : -1;
	if (v->known) {
		(void)strlcpy(o->kind, v->rec.kind, sizeof(o->kind));
		(void)strlcpy(o->abilities, v->rec.abilities,
		    sizeof(o->abilities));
	}
}

void
tell_device(struct daemon *d, const struct dev *v, bool removed,
    enum daemon_warning w)
{
	struct daemon_event ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = DAEMON_DEVICE;
	info(v, &ev.device);
	ev.removed = removed;
	ev.warning = w;
	tell(d, &ev);
}

/*
 * The name the GATT server gives: the one set with adapter-set, else
 * local_name, else the engine's own, "host (ubt0)" (D84, D123).
 */
void
name_now(const struct daemon *d, char out[ENGINE_NAME_MAX + 1])
{
	if (d->saved.name_len > 0) {
		memcpy(out, d->saved.name, d->saved.name_len);
		out[d->saved.name_len] = '\0';
	} else if (d->named)
		(void)strlcpy(out, d->name, ENGINE_NAME_MAX + 1);
	else
		(void)strlcpy(out, d->default_name, ENGINE_NAME_MAX + 1);
}

void
adapter_info(const struct daemon *d, struct daemon_adapter *o)
{
	memset(o, 0, sizeof(*o));
	memcpy(o->addr, d->addr, sizeof(o->addr));
	(void)strlcpy(o->unit, d->adapter, sizeof(o->unit));
	name_now(d, o->name);
	o->on = d->on;
	o->ssp_off = d->saved.ssp_off != 0;
}

void
tell_adapter(struct daemon *d, bool removed)
{
	struct daemon_event ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = DAEMON_ADAPTER;
	adapter_info(d, &ev.adapter);
	ev.removed = removed;
	tell(d, &ev);
}

/* --- The device table --- */

/*
 * A found device whose scan ended DAEMON_FOUND_KEEP seconds ago, and is
 * not being paired, is gone (D129).
 */
bool
expired(const struct daemon *d, const struct dev *v)
{
	return (!v->known && !v->connected && v->found_until != 0 &&
	    v->found_until <= NOW() && (!d->p.active || v->num != d->p.num));
}

struct dev *
by_num(struct daemon *d, uint32_t num)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && d->devs[i].num == num)
			return (&d->devs[i]);
	return (NULL);
}

/* A store ID in hex, for the log. */
void
id_hex(const uint8_t id[DAEMON_ID_SIZE], char hex[2 * DAEMON_ID_SIZE + 1])
{
	int i;

	for (i = 0; i < DAEMON_ID_SIZE; i++)
		(void)snprintf(hex + 2 * i, 3, "%02x", id[i]);
}

struct dev *
by_id(struct daemon *d, const uint8_t id[DAEMON_ID_SIZE])
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used &&
		    memcmp(d->devs[i].rec.id, id, DAEMON_ID_SIZE) == 0)
			return (expired(d, &d->devs[i]) ? NULL : &d->devs[i]);
	return (NULL);
}

struct dev *
by_addr(struct daemon *d, uint8_t type, const uint8_t *addr)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && d->devs[i].rec.addr_type == type &&
		    memcmp(d->devs[i].rec.addr, addr, ENGINE_ADDR_SIZE) == 0)
			return (&d->devs[i]);
	return (NULL);
}

void
services_free(struct dev *v)
{
	int i;

	for (i = 0; i < v->nsvc; i++)
		free(v->svc[i]);
	v->nsvc = 0;
}

void
dev_free(struct dev *v)
{
	services_free(v);
	explicit_bzero(v, sizeof(*v));
}

struct dev *
dev_new(struct daemon *d)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (!d->devs[i].used) {
			memset(&d->devs[i], 0, sizeof(d->devs[i]));
			d->devs[i].used = true;
			d->devs[i].battery = -1;
			d->devs[i].num = d->next_num++;
			if (d->next_num == 0)
				d->next_num = 1;
			return (&d->devs[i]);
		}
	return (NULL);
}

/* --- Requests to the engines --- */

struct ereq *
ereq_new(struct daemon *d, enum ekind kind)
{
	int i;

	for (i = 0; i < EREQS_MAX; i++)
		if (!d->ereqs[i].used) {
			memset(&d->ereqs[i], 0, sizeof(d->ereqs[i]));
			d->ereqs[i].used = true;
			d->ereqs[i].kind = kind;
			d->ereqs[i].num = d->next_ereq++;
			if (d->next_ereq == 0)
				d->next_ereq = 1;
			return (&d->ereqs[i]);
		}
	return (NULL);
}

struct ereq *
ereq_find(struct daemon *d, uint32_t num)
{
	int i;

	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].num == num)
			return (&d->ereqs[i]);
	return (NULL);
}

void
to_engine(const struct dev *v, struct engine_device *e)
{
	memset(e, 0, sizeof(*e));
	e->dev = v->num;
	e->addr_type = v->rec.addr_type;
	memcpy(e->addr, v->rec.addr, ENGINE_ADDR_SIZE);
	if (v->known && v->rec.ltk.have) {
		e->key.present = true;
		memcpy(e->key.ltk, v->rec.ltk.key, ENGINE_KEY_SIZE);
		e->key.ediv = v->rec.ltk.ediv;
		memcpy(e->key.rand, v->rec.ltk.rand, sizeof(e->key.rand));
		e->key.size = v->rec.ltk.size;
		e->key.authenticated = v->rec.ltk.authenticated;
		e->key.sc = v->rec.ltk.sc;
	}
	if (v->known && v->rec.irk.have) {
		e->has_irk = true;
		memcpy(e->irk, v->rec.irk.key, ENGINE_KEY_SIZE);
	}
}

/*
 * The links of devices that disconnect kept away are ended, now that
 * the reconnect list without them is set, or could not be: ended
 * before, the adapter could take them back from the old list.
 */
static void
drop_held(struct daemon *d)
{
	struct ereq *r;
	int i;

	for (i = 0; i < DEVS_MAX; i++) {
		struct dev *v = &d->devs[i];

		if (!v->used || !v->drop)
			continue;
		v->drop = false;
		if (d->le == NULL)
			continue;	/* no adapter, no link */
		if ((r = ereq_new(d, E_DISCONNECT)) == NULL)
			log_msg(LOG_ERR, "link not let go: too many requests");
		else {
			r->dev = v->num;
			if (le_disconnect(d->le, r->num, v->num) != 0)
				r->used = false;
		}
	}
}

/*
 * The whole reconnect list: known LE devices with a key, set to
 * reconnect, whose key was not refused, and not kept away by disconnect;
 * none while the adapter is off.
 */
void
reconnect(struct daemon *d)
{
	struct engine_device list[RECONNECT_MAX];
	struct ereq *r;
	size_t n;
	int i, error;

	if (d->le == NULL) {
		drop_held(d);
		return;		/* set again when the adapter is back */
	}
	n = 0;
	/* Off: an empty list (D123). */
	for (i = 0; d->on && i < DEVS_MAX; i++) {
		struct dev *v = &d->devs[i];

		if (!v->used || !v->known || !v->rec.reconnect ||
		    !v->rec.ltk.have || v->key_refused || v->held ||
		    (v->rec.transport & DEVICE_STORE_LE) == 0)
			continue;
		if (n == RECONNECT_MAX) {
			log_msg(LOG_WARNING, "more than %d devices to "
			    "reconnect; the rest wait", RECONNECT_MAX);
			break;
		}
		to_engine(v, &list[n++]);
	}
	if ((r = ereq_new(d, E_RECONNECT)) == NULL) {
		log_msg(LOG_ERR, "reconnect list not set: too many requests");
		explicit_bzero(list, sizeof(list));
		drop_held(d);
		return;
	}
	if ((error = le_reconnect_set(d->le, r->num, list, n)) != 0) {
		log_msg(LOG_ERR, "reconnect list not set: %s",
		    strerror(error));
		r->used = false;
		drop_held(d);
	}
	explicit_bzero(list, sizeof(list));
}

/* A device whose input comes from the Classic engine (G7b). */
static bool
classic_dev(struct daemon *d, uint32_t dev)
{
	struct dev *v = by_num(d, dev);

	return (v != NULL && v->rec.transport == DEVICE_STORE_CLASSIC);
}

static void
hid_send(void *arg, uint32_t dev, int index, const uint8_t *report,
    size_t len)
{
	struct daemon *d = arg;
	struct ereq *r;
	int error;

	if (classic_dev(d, dev)) {
		if (d->classic == NULL || (r = ereq_new(d, E_SEND)) == NULL)
			return;
		error = classic_hid_send(d->classic, r->num, dev, report,
		    len);
	} else {
		if (d->le == NULL || (r = ereq_new(d, E_SEND)) == NULL)
			return;
		error = le_hid_send(d->le, r->num, dev, index, report, len);
	}
	if (error != 0)
		r->used = false;
}

/* SET and GET from the kernel: Classic devices only (G7b part 4b). */
static int
hid_ask(void *arg, uint32_t dev, int index, uint32_t sequence, bool get,
    uint8_t type, uint8_t id, const uint8_t *data, size_t len)
{
	struct daemon *d = arg;
	struct ereq *r;
	int error;

	if (!classic_dev(d, dev))
		return (EOPNOTSUPP);
	if (d->classic == NULL)
		return (ENOTCONN);
	if ((r = ereq_new(d, E_HID_ASK)) == NULL)
		return (ENOMEM);
	r->dev = dev;
	r->index = index;
	r->sequence = sequence;
	r->on = get;
	r->answered = false;
	error = get ? classic_hid_get(d->classic, r->num, dev, type, id) :
	    classic_hid_set(d->classic, r->num, dev, type, data, len);
	if (error != 0)
		r->used = false;
	return (error);
}

/*
 * The engine's events are copied and handled once le_run() has
 * returned, so that the handlers may call the engine.
 */
void
on_engine(void *arg, const struct engine_event *ev)
{
	struct daemon *d = arg;

	if (evq_push(&d->eq, ev, false) != 0)
		log_msg(LOG_ERR, "out of memory; an event is lost");
}

/* --- Events from the engines --- */

static void
done(struct daemon *d, const struct engine_event *ev)
{
	struct ereq *r, copy;
	struct dev *v;

	if ((r = ereq_find(d, ev->req)) == NULL)
		return;
	copy = *r;
	r->used = false;
	switch (copy.kind) {
	case E_START:
		if (ev->error == ECANCELED)
			break;		/* the adapter went first */
		if (ev->error != 0)
			log_msg(LOG_ERR, "adapter not started: %s",
			    strerror(ev->error));
		else if (d->classic_starting)
			/*
			 * Simple Pairing Mode is written before links come
			 * up (GAP, security mode 4; G2b1, D155).
			 */
			d->reconnect_waits = true;
		else
			reconnect(d);
		break;
	case E_SCAN:
		if (ev->error == 0 && !copy.on)
			scan_ended(d);
		daemon_reply(d, copy.req, ev->error);
		break;
	case E_CLASSIC_START:
		/* LE goes on without it; classic.c has said why. */
		d->classic_ready = ev->error == 0;
		d->classic_starting = false;
		if (d->classic_ready) {
			daemon_classic_keys_now(d);
			give_sdp_records(d);	/* G7b part 4c */
		}
		if (d->reconnect_waits && ev->error != ECANCELED) {
			d->reconnect_waits = false;
			reconnect(d);
		}
		break;
	case E_CLASSIC_SCAN:
		/* Its own failures are logged; LE's scan answers. */
		break;
	case E_RECONNECT:
		if (ev->error != 0 && ev->error != ECANCELED)
			log_msg(LOG_WARNING, "reconnect list: %s",
			    strerror(ev->error));
		/* Replaced by a newer list: that one's end drops them. */
		if (ev->error != ECANCELED)
			drop_held(d);
		break;
	case E_CONNECT:
		connect_done(d, &copy, ev->error);
		break;
	case E_GATT_LIST:
	case E_GATT_READ:
	case E_GATT_WRITE:
		if (!copy.answered)
			daemon_gatt_done(d, &copy, ev);
		break;
	case E_GATT_WATCH:
		daemon_gatt_watch_done(d, &copy, ev);
		break;
	case E_PAIR:
		if (d->p.active && d->p.ereq == copy.num)
			pair_done(d, ev->error);
		break;
	case E_SEND:
		break;
	case E_HID_ASK:
		if (!copy.answered)
			hid_answer(d->hid, copy.dev, copy.index, copy.sequence,
			    ev->error != 0 ? ev->error : copy.on ? EIO : 0,
			    NULL, 0);
		break;
	case E_DISCONNECT:
		if (ev->error != 0 && ev->error != ENOTCONN)
			log_msg(LOG_WARNING, "link not let go: %s",
			    strerror(ev->error));
		/*
		 * The engine ends a link it was asked to end without an
		 * ENGINE_DISCONNECTED: its Disconnection Complete finds
		 * no connection (le_disconnect()).  So the link is down
		 * now, as it is when the engine had none (K216).
		 */
		else if ((v = by_num(d, copy.dev)) != NULL && v->connected)
			link_down(d, v);
		break;
	}
}

void
handle(struct daemon *d, const struct engine_event *ev)
{
	char hex[2 * DAEMON_ID_SIZE + 1];
	struct engine_hid_service *s;
	struct dev *v;

	if (ev->kind == ENGINE_DONE) {
		done(d, ev);
		return;
	}
	if (ev->kind == ENGINE_FOUND) {
		daemon_found(d, &ev->found);
		return;
	}
	if (ev->kind == ENGINE_GATT_VALUE) {
		daemon_gatt_value(d, ev);
		return;
	}
	if (ev->kind == ENGINE_PAIR_FROM) {
		daemon_pair_from(d, ev);
		return;
	}
	/* A pairing the device started carries dev 0 (G14). */
	if ((v = by_num(d, ev->dev == 0 && d->p.active && d->p.incoming &&
	    ev->req == d->p.ereq ? d->p.num : ev->dev)) == NULL)
		return;		/* forgotten, or never known */
	switch (ev->kind) {
	case ENGINE_CONNECTED:
		v->connected = true;
		v->linked_ms = NOW_MS();
		v->secured_ms = 0;
		services_free(v);
		if (v->rec.transport == DEVICE_STORE_CLASSIC) {
			/* Its links are secured first: the key worked (G9b) */
			v->key_refused = false;
			daemon_classic_hid_up(d, v);
		}
		if (v->known)
			tell_device(d, v, false, DAEMON_W_NONE);
		break;
	case ENGINE_HID_ANSWER: {
		struct ereq *r = ereq_find(d, ev->req);

		if (r != NULL && r->kind == E_HID_ASK && !r->answered &&
		    ev->report.len <= sizeof(ev->report.data)) {
			r->answered = true;
			hid_answer(d->hid, r->dev, r->index, r->sequence, 0,
			    ev->report.data, ev->report.len);
		}
		break;
	}
	case ENGINE_SECURED:
		v->connected = v->secured = true;
		if (v->secured_ms == 0)
			v->secured_ms = NOW_MS();
		break;
	case ENGINE_KEY_REFUSED:
		/* The key is kept; only a user pairs again (engine.md 5). */
		if (!v->known) {
			log_msg(LOG_WARNING, "a device refused its key");
			break;
		}
		id_hex(v->rec.id, hex);
		log_msg(LOG_WARNING, "%s: refused its saved key; the key is "
		    "kept and the device not reconnected", hex);
		v->key_refused = true;
		reconnect(d);
		tell_device(d, v, false, DAEMON_W_KEY_REFUSED);
		break;
	case ENGINE_DISCONNECTED:
		link_down(d, v);
		break;
	case ENGINE_UNPLUGGED: {
		int error;

		/* HIDP 3.1.2.2.3: its bond deleted, as a forget does */
		if (!v->known)
			break;
		if (d->p.active && d->p.num == v->num) {
			log_msg(LOG_NOTICE, "a device unplugged itself while "
			    "being paired: kept");
			break;
		}
		if ((error = forget_dev(d, v, true)) != 0)
			log_msg(LOG_ERR, "a device unplugged itself, and was "
			    "not forgotten: %s", strerror(error));
		else
			log_msg(LOG_NOTICE, "a device unplugged itself: "
			    "forgotten");
		break;
	}
	case ENGINE_BATTERY:
		/* Task F6a, D167: only while connected, told on change */
		if (!v->connected || ev->code > 100 ||
		    v->battery == (int)ev->code)
			break;
		v->battery = (int)ev->code;
		tell_device(d, v, false, DAEMON_W_NONE);
		break;
	case ENGINE_NEEDS_AGREEMENT:
		if (!d->p.active || ev->req != d->p.ereq)
			break;
		if (!d->p.agreed)
			d->p.refused = true;
		if (d->p.classic && d->classic != NULL)
			(void)classic_answer(d->classic, d->p.ereq,
			    d->p.agreed);
		else if (!d->p.classic && d->le != NULL)
			(void)le_answer(d->le, d->p.ereq, d->p.agreed);
		break;
	case ENGINE_QUESTION:
		if (d->p.active && ev->req == d->p.ereq &&
		    ev->question == ENGINE_Q_ENTER_PIN && !d->p.can_enter) {
			log_msg(LOG_NOTICE, "a device asked for a PIN, and the "
			    "client cannot give one");
			if (d->classic != NULL)
				(void)classic_pin(d->classic, d->p.ereq, NULL, 0);
			break;
		}
		if (d->p.active && ev->req == d->p.ereq) {
			struct daemon_event q;

			if (ev->question == ENGINE_Q_SHOW_CODE)
				d->p.code_shown = true;
			memset(&q, 0, sizeof(q));
			q.kind = DAEMON_QUESTION;
			q.req = d->p.req;
			q.question = ev->question;
			q.code = ev->code;
			q.seconds = ev->seconds;
			info(v, &q.device);
			tell(d, &q);
		}
		break;
	case ENGINE_KEYS:
		if (d->p.active && ev->req == d->p.ereq) {
			d->p.keys = ev->keys;
			d->p.have_keys = true;
		}
		break;
	case ENGINE_HID_SERVICE:
		if (v->nsvc == SERVICES_MAX ||
		    (s = malloc(sizeof(*s))) == NULL)
			break;
		*s = ev->hid;
		v->svc[v->nsvc++] = s;
		break;
	case ENGINE_HID_READY:
		daemon_hid_ready(d, v, ev);
		break;
	case ENGINE_HID_REPORT:
		if (ev->report.len <= sizeof(ev->report.data))
			hid_input(d->hid, v->num, ev->report.index,
			    ev->report.data, ev->report.len);
		break;
	case ENGINE_CACHE:
		cache_changed(d, v);
		break;
	case ENGINE_SDP:
		daemon_sdp_changed(d, v, ev);
		break;
	case ENGINE_GATT_NOTIFY:
		daemon_gatt_notify(d, v, ev);
		break;
	case ENGINE_GATT_CHANGED:
		daemon_gatt_watches_end(d, v, true);
		break;
	default:
		break;
	}
}

/* --- Calls --- */

struct daemon *
daemon_new(const char *adapter, int storefd, const char *name,
    daemon_event_cb *fn, void *arg)
{
	struct daemon *d;
	struct kevent k[2];
	int error;

	if ((d = calloc(1, sizeof(*d))) == NULL)
		return (NULL);
	d->fn = fn;
	d->arg = arg;
	d->kq = d->dirfd = d->storefd = -1;	/* nothing to close yet */
	evq_init(&d->eq, sizeof(struct engine_event), 0);
	evq_init(&d->q, sizeof(struct daemon_event), 0);
	d->next_num = d->next_ereq = 1;
	d->on = true;
	if (strlcpy(d->adapter, adapter, sizeof(d->adapter)) >=
	    sizeof(d->adapter)) {
		errno = EINVAL;
		goto fail;
	}
	if (name != NULL) {
		d->named = true;
		(void)strlcpy(d->name, name, sizeof(d->name));
	}
	if ((d->kq = kqueue()) < 0)
		goto fail;
	/* Kept: an adapter that comes later, or another one (load_devices). */
	if ((d->storefd = dup(storefd)) < 0)
		goto fail;
	if ((d->hid = hid_new(d->kq, hid_send, d)) == NULL)
		goto fail;
	hid_set_ask(d->hid, hid_ask);
	EV_SET(&k[0], KQ_CHECK, EVFILT_TIMER, EV_ADD, 0, CHECK_MS, NULL);
	EV_SET(&k[1], KQ_WAKE, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	if (kevent(d->kq, k, 2, NULL, 0, NULL) != 0)
		goto fail;
	/* No graph yet, as at boot before devd has run: wait for it. */
	if ((error = attach(d)) == ENXIO) {
		log_msg(LOG_INFO, "waiting for %s", d->adapter);
		d->said_waiting = true;
	} else if (error != 0) {
		errno = error;
		goto fail;
	}
	return (d);
fail:
	error = errno;
	daemon_free(d);
	errno = error;
	return (NULL);
}

void
daemon_free(struct daemon *d)
{
	size_t i;

	if (d == NULL)
		return;
	classic_free(d->classic);
	if (d->le != NULL)
		le_free(d->le);	/* its last events are dropped below */
	hid_free(d->hid);
	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used)
			dev_free(&d->devs[i]);
	evq_free(&d->eq);
	evq_free(&d->q);
	explicit_bzero(&d->p, sizeof(d->p));
	if (d->dirfd >= 0)
		close(d->dirfd);
	if (d->storefd >= 0)
		close(d->storefd);
	if (d->kq >= 0)
		close(d->kq);
	free(d);
}

int
daemon_fd(const struct daemon *d)
{
	return (d->kq);
}

void
daemon_run(struct daemon *d)
{
	struct timespec zero = { 0, 0 };
	struct kevent k[16];
	struct engine_event e;
	struct daemon_event ev;
	size_t n;
	int j, m;

	while ((m = kevent(d->kq, NULL, 0, k, 16, &zero)) > 0) {
		for (j = 0; j < m; j++) {
			if (k[j].filter == EVFILT_USER)
				continue;
			if (k[j].filter == EVFILT_TIMER) {
				daemon_check(d);
				continue;
			}
			if ((d->le != NULL &&
			    (int)k[j].ident == le_fd(d->le)) ||
			    (d->classic != NULL &&
			    (int)k[j].ident == classic_fd(d->classic))) {
				/* Either engine: its events, then handled. */
				if (d->le != NULL &&
				    (int)k[j].ident == le_fd(d->le))
					le_run(d->le);
				else
					classic_run(d->classic);
				while (evq_pop(&d->eq, &e)) {
					handle(d, &e);
					explicit_bzero(&e, sizeof(e));
				}
			} else
				(void)hid_io(d->hid, (int)k[j].ident,
				    (k[j].flags & EV_EOF) != 0);
		}
		if (m < 16)
			break;
	}
	/* Events queued from now on, as fn may, wait for the next turn. */
	for (n = evq_len(&d->q); n > 0 && evq_pop(&d->q, &ev); n--) {
		d->fn(d->arg, &ev);
		explicit_bzero(&ev, sizeof(ev));
	}
}
