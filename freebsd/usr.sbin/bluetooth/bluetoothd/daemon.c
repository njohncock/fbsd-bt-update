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

#define	DEVS_MAX	(DEVICE_STORE_DEVICES_MAX + DAEMON_FOUND_MAX)
#define	SERVICES_MAX	8	/* hogp.c's limit */
#define	EREQS_MAX	64
#define	RECONNECT_MAX	32	/* the kernel's auto-connect list */
#define	KQ_WAKE		1	/* EVFILT_USER */
#define	KQ_CHECK	2	/* EVFILT_TIMER: is the adapter still there? */
#define	CHECK_MS	5000	/* every 5 seconds (D107) */

struct dev {
	bool			used;
	bool			known;		/* rec is a saved record */
	uint32_t		num;		/* the engine's device number */
	struct device_store_device rec;	/* found: id, address, name */
	bool			connected;
	bool			secured;
	bool			key_refused;	/* until the daemon restarts */
	bool			held;		/* disconnect: off the list */
	bool			drop;		/* its link ends once it is */
	bool			has_appearance;
	uint16_t		appearance;
	bool			has_class;	/* found by inquiry (G2a) */
	uint32_t		class_of_device;
	bool			seen_classic;	/* found by inquiry */
	bool			seen_le;	/* found advertising */
	int8_t			rssi;
	int64_t			linked_ms;	/* this link's, 0 once told */
	int64_t			secured_ms;
	time_t			found_at;
	time_t			found_until;	/* found: 0 while scanned */
	int			nsvc;
	struct engine_hid_service *svc[SERVICES_MAX];
	int			battery;	/* this link's, or -1 (F6a) */
};

enum ekind { E_START, E_SCAN, E_RECONNECT, E_PAIR, E_SEND, E_DISCONNECT,
    E_CONNECT, E_CLASSIC_START, E_CLASSIC_SCAN, E_GATT_LIST, E_GATT_READ,
    E_GATT_WRITE };

struct ereq {
	bool		used;
	uint32_t	num;
	enum ekind	kind;
	uint32_t	req;		/* the client's, for scan and connect */
	uint32_t	dev;		/* connect, disconnect: the device */
	bool		on;
	bool		answered;	/* gatt read: the value was told */
};

struct pairing {
	bool			active;
	uint32_t		req, ereq, num;
	bool			agreed;
	bool			refused;	/* we said no for want of it */
	bool			have_keys;
	bool			code_shown;	/* a show-code question came */
	bool			classic;	/* by classic.c (G2b2a) */
	bool			can_enter;	/* the client gives a PIN */
	struct engine_keys	keys;
};

struct daemon {
	struct le		*le;		/* NULL while there is no adapter */
	struct classic		*classic;	/* NULL: none, or not started */
	bool			 classic_ready;	/* set up for inquiry */
	bool			 classic_starting;
	bool			 reconnect_waits; /* for the Classic set-up */
	struct hid		*hid;
	int			 kq;
	int			 dirfd;		/* -1 until the first attach */
	int			 storefd;
	char			 adapter[16];
	bool			 named;		/* local_name */
	char			 name[ENGINE_NAME_MAX + 1];
	char			 default_name[ENGINE_NAME_MAX + 1];
	struct device_store_adapter saved;	/* the adapter file */
	bool			 saved_newer;	/* a newer one: kept */
	bool			 on;		/* off until restart (D123) */
	bool			 refreshed;	/* last_refresh is set */
	time_t			 last_refresh;
	bool			 have_addr;
	uint8_t			 addr[ENGINE_ADDR_SIZE];
	bool			 said_waiting;	/* logged once */
	int			 attach_error;	/* last one logged */
	daemon_event_fn		*fn;
	void			*arg;
	uint32_t		 next_num, next_ereq;
	struct dev		 devs[DEVS_MAX];
	struct ereq		 ereqs[EREQS_MAX];
	struct pairing		 p;
	struct engine_event	*eq;		/* from the engine */
	size_t			 neq, eqcap;
	struct daemon_event	*q;		/* to the client */
	size_t			 nq, qcap;
};

static time_t
real_clock(void)
{
	struct timespec ts;

	(void)clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

/* Milliseconds on a clock that only goes forward. */
static int64_t
real_ms(void)
{
	struct timespec ts;

	(void)clock_gettime(CLOCK_MONOTONIC, &ts);
	return ((int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

#ifdef DAEMON_TESTING
time_t	(*daemon_clock)(void) = real_clock;
int64_t	(*daemon_ms)(void) = real_ms;
#define	NOW()	daemon_clock()
#define	NOW_MS()	daemon_ms()
#else
#define	NOW()	real_clock()
#define	NOW_MS()	real_ms()
#endif

static const uint8_t	zero_addr[ENGINE_ADDR_SIZE];
static engine_event_fn	on_engine;
static hid_send_fn	hid_send;
static void	handle(struct daemon *, const struct engine_event *);
static void	pair_done(struct daemon *, int);

/* Queues an event for the client, given by daemon_run(). */
static void
tell(struct daemon *d, const struct daemon_event *ev)
{
	struct daemon_event *q;
	struct kevent k;
	size_t cap;

	if (d->nq == d->qcap) {
		cap = d->qcap == 0 ? 16 : 2 * d->qcap;
		if ((q = reallocarray(d->q, cap, sizeof(*q))) == NULL) {
			log_msg(LOG_ERR, "out of memory; an event is lost");
			return;
		}
		d->q = q;
		d->qcap = cap;
	}
	d->q[d->nq++] = *ev;
	EV_SET(&k, KQ_WAKE, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	(void)kevent(d->kq, &k, 1, NULL, 0, NULL);
}

static void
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

static void
reply(struct daemon *d, uint32_t req, int error)
{
	reply_warn(d, req, error, DAEMON_W_NONE);
}

const char *
daemon_kind_word(bool has_appearance, uint16_t appearance)
{
	if (!has_appearance || (appearance >> 6) != 0x00f)
		return ("unknown");
	switch (appearance & 0x3f) {
	case 0x01:
		return ("keyboard");
	case 0x02:
		return ("mouse");
	case 0x03:
		return ("joystick");
	case 0x04:
		return ("gamepad");
	case 0x05:
		return ("tablet");
	default:
		return ("hid");
	}
}

/*
 * Class of Device (Assigned Numbers 2.8.2): the Major Device Class in
 * bits 12 to 8, the Minor in bits 7 to 2.  Audio/Video minors 0x01
 * Wearable Headset, 0x02 Hands-free, 0x05 Loudspeaker, 0x06 Headphones;
 * Peripheral bits 7 and 6 keyboard and pointing, bits 5 to 2 joystick
 * 0x1, gamepad 0x2, digitizer tablet 0x5.
 */
const char *
daemon_class_word(uint32_t class_of_device)
{
	unsigned major = (class_of_device >> 8) & 0x1f;
	unsigned minor = (class_of_device >> 2) & 0x3f;

	switch (major) {
	case 0x01:
		return ("computer");
	case 0x02:
		return ("phone");
	case 0x04:
		switch (minor) {
		case 0x01:
		case 0x02:
			return ("headset");
		case 0x05:
			return ("speaker");
		case 0x06:
			return ("headphones");
		default:
			return ("audio");
		}
	case 0x05:
		switch (minor >> 4) {
		case 0x1:
		case 0x3:
			return ("keyboard");
		case 0x2:
			return ("mouse");
		}
		switch (minor & 0x0f) {
		case 0x1:
			return ("joystick");
		case 0x2:
			return ("gamepad");
		case 0x5:
			return ("tablet");
		default:
			return ("hid");
		}
	default:
		return ("unknown");
	}
}

static void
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
	o->rssi = v->rssi;
	o->battery = v->connected ? v->battery : -1;
	if (v->known) {
		(void)strlcpy(o->kind, v->rec.kind, sizeof(o->kind));
		(void)strlcpy(o->abilities, v->rec.abilities,
		    sizeof(o->abilities));
	}
}

static void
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
static void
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

static void
adapter_info(const struct daemon *d, struct daemon_adapter *o)
{
	memset(o, 0, sizeof(*o));
	memcpy(o->addr, d->addr, sizeof(o->addr));
	(void)strlcpy(o->unit, d->adapter, sizeof(o->unit));
	name_now(d, o->name);
	o->on = d->on;
	o->ssp_off = d->saved.ssp_off != 0;
}

static void
tell_adapter(struct daemon *d, bool removed)
{
	struct daemon_event ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = DAEMON_ADAPTER;
	adapter_info(d, &ev.adapter);
	ev.removed = removed;
	tell(d, &ev);
}

static struct dev *
by_num(struct daemon *d, uint32_t num)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && d->devs[i].num == num)
			return (&d->devs[i]);
	return (NULL);
}

/*
 * A found device whose scan ended DAEMON_FOUND_KEEP seconds ago, and is
 * not being paired, is gone (D129).
 */
static bool
expired(const struct daemon *d, const struct dev *v)
{
	return (!v->known && !v->connected && v->found_until != 0 &&
	    v->found_until <= NOW() && (!d->p.active || v->num != d->p.num));
}

static struct dev *
by_id(struct daemon *d, const uint8_t id[DAEMON_ID_SIZE])
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used &&
		    memcmp(d->devs[i].rec.id, id, DAEMON_ID_SIZE) == 0)
			return (expired(d, &d->devs[i]) ? NULL : &d->devs[i]);
	return (NULL);
}

static struct dev *
by_addr(struct daemon *d, uint8_t type, const uint8_t *addr)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && d->devs[i].rec.addr_type == type &&
		    memcmp(d->devs[i].rec.addr, addr, ENGINE_ADDR_SIZE) == 0)
			return (&d->devs[i]);
	return (NULL);
}

static void
services_free(struct dev *v)
{
	int i;

	for (i = 0; i < v->nsvc; i++)
		free(v->svc[i]);
	v->nsvc = 0;
}

static void
dev_free(struct dev *v)
{
	services_free(v);
	explicit_bzero(v, sizeof(*v));
}

static struct dev *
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

static struct ereq *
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

static struct ereq *
ereq_find(struct daemon *d, uint32_t num)
{
	int i;

	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].num == num)
			return (&d->ereqs[i]);
	return (NULL);
}

static void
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
static void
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

static void
store_found(void *arg, const struct device_store_device *rec)
{
	struct daemon *d = arg;
	struct dev *v;

	if ((v = dev_new(d)) == NULL)
		return;
	v->known = true;
	v->rec = *rec;
}

static void
store_log(void *arg, const char *file, const char *what)
{
	(void)arg;
	log_msg(LOG_WARNING, "store: %s: %s", file, what);
}

/*
 * The devices of the adapter at addr, from its directory in the store.
 * A different adapter in the same place (another dongle as ubt0) has
 * its own devices, so those of the last one are let go first.
 */
static int
load_devices(struct daemon *d, const uint8_t addr[ENGINE_ADDR_SIZE])
{
	char dir[2 * ENGINE_ADDR_SIZE + 1];
	int i, fd;

	if (d->have_addr && memcmp(d->addr, addr, ENGINE_ADDR_SIZE) == 0)
		return (0);
	(void)snprintf(dir, sizeof(dir), "%02x%02x%02x%02x%02x%02x",
	    addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
	if (mkdirat(d->storefd, dir, 0700) != 0 && errno != EEXIST)
		return (-1);
	if ((fd = openat(d->storefd, dir,
	    O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0)
		return (-1);
	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used) {
			hid_remove(d->hid, d->devs[i].num);
			dev_free(&d->devs[i]);
		}
	if (d->dirfd >= 0)
		close(d->dirfd);
	d->dirfd = fd;
	memcpy(d->addr, addr, ENGINE_ADDR_SIZE);
	d->have_addr = true;
	d->saved_newer = device_store_adapter_load(d->dirfd, geteuid(),
	    &d->saved, store_log, d) == DEVICE_STORE_NEWER;
	if (device_store_load(d->dirfd, geteuid(), store_found, store_log,
	    d) < 0)
		return (-1);
	return (0);
}

/*
 * GATT caches (store.md section 5, task F4b, D147): the engine keeps
 * them while it runs, the store across runs.  Each new engine is given
 * those of the paired devices.
 */
static void
give_caches(struct daemon *d)
{
	static uint8_t buf[ENGINE_CACHE_MAX];
	ssize_t n;
	int i;

	for (i = 0; i < DEVS_MAX; i++) {
		struct dev *v = &d->devs[i];

		if (!v->used || !v->known || !v->rec.ltk.have)
			continue;
		n = device_store_cache_load(d->dirfd, geteuid(), v->rec.id,
		    buf, sizeof(buf), store_log, d);
		if (n > 0 && le_cache_set(d->le, v->num, buf, (size_t)n) != 0)
			log_msg(LOG_WARNING, "a GATT cache not used: %m");
	}
	explicit_bzero(buf, sizeof(buf));
}

/* The engine's cache of v changed: saved, or deleted if it has none. */
static void
cache_changed(struct daemon *d, struct dev *v)
{
	static uint8_t buf[ENGINE_CACHE_MAX];
	size_t len;

	if (!v->known || d->le == NULL || d->dirfd < 0)
		return;
	if ((len = le_cache_get(d->le, v->num, buf)) > 0) {
		if (device_store_cache_save(d->dirfd, v->rec.id, buf,
		    len) != 0)
			log_msg(LOG_WARNING, "a GATT cache not saved: %m");
	} else if (device_store_cache_delete(d->dirfd, v->rec.id) != 0)
		log_msg(LOG_WARNING, "a GATT cache not deleted: %m");
}

/*
 * Attaches to the adapter's graph, as /etc/rc.d/bluetooth built it
 * (D103).  0, or an errno: ENXIO while there is no graph.
 */
/*
 * The Classic engine beside le.c (task G2a).  Without it, as on an adapter
 * that refuses its set-up, LE goes on alone.
 */
/* The saved link keys, for the Classic engine's Link Key Requests. */
static void
classic_keys_now(struct daemon *d)
{
	struct classic_key *k;
	size_t i, n = 0;

	if (d->classic == NULL)
		return;
	if ((k = calloc(DEVS_MAX, sizeof(*k))) == NULL) {
		log_msg(LOG_ERR, "link keys not given: out of memory");
		return;
	}
	for (i = 0; i < DEVS_MAX && n < DEVS_MAX; i++) {
		struct dev *v = &d->devs[i];

		if (!v->used || !v->known || !v->rec.link.have ||
		    (v->rec.transport & DEVICE_STORE_CLASSIC) == 0)
			continue;
		memcpy(k[n].addr, v->rec.addr, sizeof(k[n].addr));
		memcpy(k[n].key, v->rec.link.key, sizeof(k[n].key));
		n++;
	}
	classic_keys(d->classic, k, n);
	explicit_bzero(k, DEVS_MAX * sizeof(*k));
	free(k);
}

static void
classic_attach_now(struct daemon *d)
{
	struct kevent k;
	struct ereq *r;

	if ((r = ereq_new(d, E_CLASSIC_START)) == NULL)
		return;
	if ((d->classic = classic_new(d->adapter, r->num, on_engine,
	    d)) == NULL) {
		log_msg(LOG_WARNING, "%s: no Classic engine: %s", d->adapter,
		    strerror(errno));
		r->used = false;
		return;
	}
	classic_ssp(d->classic, d->saved.ssp_off == 0);	/* G2b2b, D165 */
	EV_SET(&k, classic_fd(d->classic), EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(d->kq, &k, 1, NULL, 0, NULL) != 0) {
		log_msg(LOG_WARNING, "%s: no Classic engine: %s", d->adapter,
		    strerror(errno));
		classic_free(d->classic);	/* its start: ECANCELED */
		d->classic = NULL;
		return;
	}
	d->classic_starting = true;
}

static int
attach(struct daemon *d)
{
	uint8_t addr[ENGINE_ADDR_SIZE];
	struct kevent k;
	struct ereq *r;
	int error;

	if ((r = ereq_new(d, E_START)) == NULL)
		return (ENOMEM);
	if ((d->le = le_new(d->adapter, r->num, on_engine, d)) == NULL) {
		error = errno;
		r->used = false;
		return (error);
	}
	le_addr(d->le, addr);
	/*
	 * No address yet: not set up, whatever the node says.  Taken as an
	 * adapter it would look like another one, and its devices would be
	 * let go for an empty directory "000000000000" (K191).
	 */
	if (memcmp(addr, zero_addr, ENGINE_ADDR_SIZE) == 0) {
		error = ENXIO;
		goto fail;
	}
	if (load_devices(d, addr) != 0) {
		error = errno;
		log_msg(LOG_ERR, "%s: the store: %s", d->adapter,
		    strerror(error));
		goto fail;
	}
	give_caches(d);
	(void)strlcpy(d->default_name, le_name(d->le),
	    sizeof(d->default_name));
	if (d->named || d->saved.name_len > 0) {
		char name[ENGINE_NAME_MAX + 1];

		name_now(d, name);
		if ((error = le_set_name(d->le, name)) != 0)
			log_msg(LOG_WARNING, "name \"%s\" not used: %s",
			    name, strerror(error));
	}
	EV_SET(&k, le_fd(d->le), EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(d->kq, &k, 1, NULL, 0, NULL) != 0) {
		error = errno;
		goto fail;
	}
	classic_attach_now(d);
	d->attach_error = 0;
	return (0);
fail:
	le_free(d->le);
	d->le = NULL;
	d->neq = 0;	/* only the start, cancelled */
	r->used = false;
	return (error);
}

/*
 * The adapter has gone, or its graph was built again: everything on it
 * is let go as if each link had dropped, and what was asked of it fails.
 * The devices and the clients stay.
 */
static void
detach(struct daemon *d)
{
	size_t i;
	int j;

	classic_free(d->classic);	/* its last events, as le's */
	d->classic = NULL;
	d->classic_ready = false;
	d->classic_starting = false;
	d->reconnect_waits = false;
	le_free(d->le);		/* its last events, queued by on_engine */
	d->le = NULL;
	for (i = 0; i < d->neq; i++) {
		handle(d, &d->eq[i]);
		explicit_bzero(&d->eq[i], sizeof(d->eq[i]));
	}
	d->neq = 0;
	for (j = 0; j < EREQS_MAX; j++) {
		struct ereq *r = &d->ereqs[j], copy;

		if (!r->used)
			continue;
		copy = *r;
		r->used = false;
		if (copy.kind == E_SCAN || copy.kind == E_CONNECT ||
		    copy.kind == E_GATT_LIST || copy.kind == E_GATT_WRITE ||
		    (copy.kind == E_GATT_READ && !copy.answered))
			reply(d, copy.req, ENXIO);
		else if (copy.kind == E_PAIR && d->p.active &&
		    d->p.ereq == copy.num)
			pair_done(d, ENXIO);
	}
	for (j = 0; j < DEVS_MAX; j++) {
		struct dev *v = &d->devs[j];

		if (v->used)
			v->drop = false;	/* its link has gone too */
		if (!v->used || !v->connected)
			continue;
		v->connected = v->secured = false;
		services_free(v);
		hid_link_down(d->hid, v->num);
		if (v->known)
			tell_device(d, v, false, DAEMON_W_NONE);
	}
	tell_adapter(d, true);
}

static void	expire_found(struct daemon *);

void
daemon_check(struct daemon *d)
{
	uint32_t id;
	int error;

	expire_found(d);
	if (d->le != NULL) {
		if ((error = le_adapter_id(d->adapter, &id)) == 0 &&
		    id == le_node_id(d->le))
			return;
		if (error == 0)
			log_msg(LOG_INFO, "%s was set up again; attaching "
			    "again", d->adapter);
		else if (error == ENXIO)
			log_msg(LOG_INFO, "%s has gone; waiting for it",
			    d->adapter);
		else {
			/* The service can't tell: try again next time. */
			log_msg(LOG_WARNING, "%s: %s", d->adapter,
			    strerror(error));
			return;
		}
		detach(d);
		d->said_waiting = true;
	}
	if ((error = attach(d)) == 0) {
		if (d->said_waiting)
			log_msg(LOG_INFO, "%s is back", d->adapter);
		d->said_waiting = false;
		tell_adapter(d, false);
		return;
	}
	if (error == ENXIO) {
		if (!d->said_waiting)
			log_msg(LOG_INFO, "waiting for %s", d->adapter);
		d->said_waiting = true;
	} else if (error != d->attach_error)
		log_msg(LOG_WARNING, "%s not attached: %s", d->adapter,
		    strerror(error));
	d->attach_error = error;
}

struct daemon *
daemon_new(const char *adapter, int storefd, const char *name,
    daemon_event_fn *fn, void *arg)
{
	struct daemon *d;
	struct kevent k[2];
	int error;

	if ((d = calloc(1, sizeof(*d))) == NULL)
		return (NULL);
	d->fn = fn;
	d->arg = arg;
	d->kq = d->dirfd = d->storefd = -1;	/* nothing to close yet */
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
	if (d->eq != NULL) {
		explicit_bzero(d->eq, d->eqcap * sizeof(d->eq[0]));
		free(d->eq);
	}
	free(d->q);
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

/*
 * The engine's events are copied and handled once le_run() has
 * returned, so that the handlers may call the engine.
 */
static void
on_engine(void *arg, const struct engine_event *ev)
{
	struct daemon *d = arg;
	struct engine_event *eq;
	size_t cap;

	if (d->neq == d->eqcap) {
		cap = d->eqcap == 0 ? 16 : 2 * d->eqcap;
		if ((eq = calloc(cap, sizeof(*eq))) == NULL) {
			log_msg(LOG_ERR, "out of memory; an event is lost");
			return;
		}
		if (d->neq > 0)
			memcpy(eq, d->eq, d->neq * sizeof(*eq));
		if (d->eq != NULL) {
			explicit_bzero(d->eq, d->eqcap * sizeof(*eq));
			free(d->eq);
		}
		d->eq = eq;
		d->eqcap = cap;
	}
	d->eq[d->neq++] = *ev;
}

static void
hid_send(void *arg, uint32_t dev, int index, const uint8_t *report,
    size_t len)
{
	struct daemon *d = arg;
	struct ereq *r;

	if (d->le == NULL || (r = ereq_new(d, E_SEND)) == NULL)
		return;
	if (le_hid_send(d->le, r->num, dev, index, report, len) != 0)
		r->used = false;
}

static void
found(struct daemon *d, const struct engine_found *f)
{
	struct dev *v, *old;
	time_t now;
	int i, nfound;

	if ((v = by_addr(d, f->addr_type, f->addr)) == NULL) {
		old = NULL;
		nfound = 0;
		for (i = 0; i < DEVS_MAX; i++) {
			struct dev *w = &d->devs[i];

			if (!w->used || w->known)
				continue;
			nfound++;
			if ((!d->p.active || w->num != d->p.num) &&
			    (old == NULL || w->found_at < old->found_at))
				old = w;
		}
		if (nfound >= DAEMON_FOUND_MAX) {
			if (old == NULL)
				return;
			dev_free(old);
		}
		if ((v = dev_new(d)) == NULL)
			return;
		device_store_new_id(v->rec.id);
		v->rec.addr_type = f->addr_type;
		memcpy(v->rec.addr, f->addr, ENGINE_ADDR_SIZE);
		v->found_at = NOW() - 1;
	}
	if (!v->known)
		v->found_until = 0;	/* kept while this scan runs */
	if (!v->known && f->name_len > 0) {
		memcpy(v->rec.name, f->name, f->name_len);
		v->rec.name_len = f->name_len;
	}
	if (f->has_appearance) {
		v->has_appearance = true;
		v->appearance = f->appearance;
	}
	if (f->has_class) {
		v->has_class = true;
		v->class_of_device = f->class_of_device;
	}
	if (f->classic)
		v->seen_classic = true;
	else
		v->seen_le = true;
	if (f->classic && f->rssi == 127 && v->rssi != 127)
		;			/* a name only: the signal stays */
	else
		v->rssi = f->rssi;
	/* At most once a second for each device (client.md, 7). */
	now = NOW();
	if (now == v->found_at)
		return;
	v->found_at = now;
	{
		struct daemon_event ev;

		memset(&ev, 0, sizeof(ev));
		ev.kind = DAEMON_FOUND;
		info(v, &ev.device);
		tell(d, &ev);
	}
}

/*
 * Found devices outlive their scan by DAEMON_FOUND_KEEP seconds (D129):
 * a device's pairing mode outlasts a short scan, and its address
 * changes only when pairing mode starts again, so its ID is still good.
 */
static void
scan_ended(struct daemon *d)
{
	time_t until = NOW() + DAEMON_FOUND_KEEP;
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && !d->devs[i].known &&
		    d->devs[i].found_until == 0)
			d->devs[i].found_until = until;
}

static void
expire_found(struct daemon *d)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && expired(d, &d->devs[i]))
			dev_free(&d->devs[i]);
}

/*
 * Saves what a pairing gave, before success is told (engine.md, 5):
 * 0 or an errno.  The record keeps the found device's ID.  A device that
 * gave an identity address is saved under it, in the record that already
 * has it if there is one.
 */
static int
save_paired(struct daemon *d, struct dev *v)
{
	struct device_store_device r;
	const struct engine_keys *k = &d->p.keys;
	struct dev *t;
	int error;

	t = v;
	if (k->has_id && (t = by_addr(d, k->id_type, k->id_addr)) == NULL)
		t = v;
	if (t != v && !t->known)
		t = v;
	if (t->known)
		r = t->rec;
	else {
		memset(&r, 0, sizeof(r));
		memcpy(r.id, v->rec.id, sizeof(r.id));
		memcpy(r.name, v->rec.name, v->rec.name_len);
		r.name_len = v->rec.name_len;
		r.reconnect = 1;
	}
	r.transport |= DEVICE_STORE_LE;
	if (r.transport == DEVICE_STORE_BOTH && r.last == 0)
		r.last = DEVICE_STORE_LE;
	/* What it advertised itself as, kept past a restart (D144). */
	if (v->has_appearance && strcmp(daemon_kind_word(true,
	    v->appearance), "unknown") != 0)
		(void)strlcpy(r.kind, daemon_kind_word(true, v->appearance),
		    sizeof(r.kind));
	if (k->has_id) {
		r.addr_type = k->id_type;
		memcpy(r.addr, k->id_addr, sizeof(r.addr));
	} else {
		r.addr_type = v->rec.addr_type;
		memcpy(r.addr, v->rec.addr, sizeof(r.addr));
	}
	memset(&r.ltk, 0, sizeof(r.ltk));
	if (k->key.present) {
		r.ltk.have = 1;
		memcpy(r.ltk.key, k->key.ltk, sizeof(r.ltk.key));
		r.ltk.size = k->key.size;
		r.ltk.authenticated = k->key.authenticated;
		r.ltk.sc = k->key.sc;
		r.ltk.ediv = k->key.ediv;
		memcpy(r.ltk.rand, k->key.rand, sizeof(r.ltk.rand));
	}
	memset(&r.irk, 0, sizeof(r.irk));
	if (k->has_irk) {
		r.irk.have = 1;
		memcpy(r.irk.key, k->irk, sizeof(r.irk.key));
	}
	if (device_store_save(d->dirfd, &r) != 0) {
		error = errno;
		log_msg(LOG_ERR, "pairing not saved: %s", strerror(error));
		explicit_bzero(&r, sizeof(r));
		return (error);
	}
	/* A new bond: the device may have been reset (D147). */
	if (device_store_cache_delete(d->dirfd, r.id) != 0)
		log_msg(LOG_WARNING, "a GATT cache not deleted: %m");
	if (d->le != NULL) {
		(void)le_cache_set(d->le, v->num, NULL, 0);
		(void)le_cache_set(d->le, t->num, NULL, 0);
	}
	if (t != v) {
		/* The link is v's: the record takes its number. */
		t->num = v->num;
		t->connected = v->connected;
		t->secured = v->secured;
		dev_free(v);
	}
	t->rec = r;
	t->known = true;
	t->key_refused = false;
	explicit_bzero(&r, sizeof(r));
	return (0);
}

/*
 * A Classic pairing's record (G2b2a): the device's own address, public
 * (Vol 2 Part B, 1.2), and the link key with what its Key_Type says
 * (Vol 4 Part E 7.7.24: 0x05 and 0x08 authenticated, 0x07 and 0x08 made
 * from P-256).
 */
static int
save_paired_classic(struct daemon *d, struct dev *v)
{
	struct device_store_device r;
	const struct engine_keys *k = &d->p.keys;
	int error;

	if (v->known)
		r = v->rec;
	else {
		memset(&r, 0, sizeof(r));
		memcpy(r.id, v->rec.id, sizeof(r.id));
		memcpy(r.name, v->rec.name, v->rec.name_len);
		r.name_len = v->rec.name_len;
		r.reconnect = 1;
		r.addr_type = DEVICE_STORE_ADDR_PUBLIC;
		memcpy(r.addr, v->rec.addr, sizeof(r.addr));
	}
	r.transport |= DEVICE_STORE_CLASSIC;
	if (r.transport == DEVICE_STORE_BOTH && r.last == 0)
		r.last = DEVICE_STORE_CLASSIC;
	if (r.kind[0] == '\0' && v->has_class &&
	    strcmp(daemon_class_word(v->class_of_device), "unknown") != 0)
		(void)strlcpy(r.kind, daemon_class_word(v->class_of_device),
		    sizeof(r.kind));
	memset(&r.link, 0, sizeof(r.link));
	r.link.have = 1;
	memcpy(r.link.key, k->link, sizeof(r.link.key));
	r.link.authenticated = k->link_type == 0x05 || k->link_type == 0x08;
	r.link.sc = k->link_type == 0x07 || k->link_type == 0x08;
	if (device_store_save(d->dirfd, &r) != 0) {
		error = errno;
		log_msg(LOG_ERR, "pairing not saved: %s", strerror(error));
		explicit_bzero(&r, sizeof(r));
		return (error);
	}
	v->rec = r;
	v->known = true;
	v->key_refused = false;
	explicit_bzero(&r, sizeof(r));
	return (0);
}

static void
pair_done(struct daemon *d, int error)
{
	enum daemon_warning w = DAEMON_W_NONE;
	struct dev *v;

	if (error == EPERM && d->p.refused)
		error = ENEEDAUTH;	/* client.md: needs-confirmation */
	if (error == ECANCELED && !d->on)
		error = ENETDOWN;	/* ended by turning it off */
	v = by_num(d, d->p.num);
	if (error == 0 && (v == NULL || !d->p.have_keys))
		error = EPROTO;
	if (error == 0 && d->p.classic && !d->p.keys.has_link)
		error = EPROTO;
	if (error == 0) {
		error = d->p.classic ? save_paired_classic(d, v) :
		    save_paired(d, v);
		v = by_num(d, d->p.num);
	}
	/*
	 * A keyboard by its own claim that typed no code (client.md
	 * section 6, K258): not "an unauthenticated key", which Legacy
	 * Pairing gives even with a code (Core Vol 3 Part H, Table 2.8).
	 */
	if (error == 0 && v != NULL && !d->p.code_shown &&
	    strcmp(v->rec.kind, "keyboard") == 0)
		w = DAEMON_W_KEYBOARD_WITHOUT_CODE;
	reply_warn(d, d->p.req, error, w);
	if (error == 0 && d->p.classic)
		classic_keys_now(d);
	explicit_bzero(&d->p, sizeof(d->p));
	if (error == 0 && v != NULL) {
		reconnect(d);
		tell_device(d, v, false, DAEMON_W_NONE);
	}
}

/* A device's link is down: told to its input devices and to clients. */
static void
link_down(struct daemon *d, struct dev *v)
{
	if (!v->known && v->connected)	/* found, as after a scan (F6b1) */
		v->found_until = NOW() + DAEMON_FOUND_KEEP;
	v->connected = v->secured = false;
	v->battery = -1;		/* not saved: it would mislead */
	services_free(v);
	hid_link_down(d->hid, v->num);
	if (v->known)
		tell_device(d, v, false, DAEMON_W_NONE);
}

/*
 * A GATT request's end (task F6b1, D169).  The engine's ENOENT, a handle
 * not in the layout, is the client's mistake: EINVAL.  A device's own
 * ATT error is EIO, with the error in code.
 */
static void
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

static void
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
 * A connect's end, as client.md, section 8 words it: what the engine
 * gives for a device that never answered (the channel's own error, or
 * ENOTCONN if the link dropped) is unreachable.
 */
static void
connect_done(struct daemon *d, const struct ereq *r, int error)
{
	struct dev *v;

	if (d->le == NULL)
		error = ENXIO;		/* the adapter went */
	else if (error == ECANCELED && !d->on)
		error = ENETDOWN;	/* ended by turning it off */
	switch (error) {
	case 0:
	case EALREADY:
		error = 0;
		/* The saved key worked again: it may reconnect again. */
		if ((v = by_num(d, r->dev)) != NULL && v->known &&
		    v->key_refused) {
			v->key_refused = false;
			reconnect(d);
			tell_device(d, v, false, DAEMON_W_NONE);
		}
		break;
	case EAUTH:
	case ECANCELED:
	case ENXIO:
	case ENETDOWN:
	case EIO:
	case ENOMEM:
	case ENOBUFS:
		break;
	default:
		error = ENOTCONN;
		break;
	}
	/* A found device not linked goes as after a scan (F6b1). */
	if (error != 0 && (v = by_num(d, r->dev)) != NULL && !v->known &&
	    !v->connected && v->found_until == 0)
		v->found_until = NOW() + DAEMON_FOUND_KEEP;
	reply(d, r->req, error);
}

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
		reply(d, copy.req, ev->error);
		break;
	case E_CLASSIC_START:
		/* LE goes on without it; classic.c has said why. */
		d->classic_ready = ev->error == 0;
		d->classic_starting = false;
		if (d->classic_ready)
			classic_keys_now(d);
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
			gatt_done(d, &copy, ev);
		break;
	case E_PAIR:
		if (d->p.active && d->p.ereq == copy.num)
			pair_done(d, ev->error);
		break;
	case E_SEND:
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

/* The ID given to /dev/bthid: the record's, and the service's index. */
static void
device_id(const struct dev *v, int index, char out[HID_DEVICE_ID_SIZE])
{
	char *p;
	int i;

	p = out;
	for (i = 0; i < DEVICE_STORE_ID_SIZE; i++, p += 2)
		(void)snprintf(p, 3, "%02x", v->rec.id[i]);
	(void)snprintf(p, HID_DEVICE_ID_SIZE - 2 * DEVICE_STORE_ID_SIZE,
	    "-%d", index);
}

/*
 * The abilities the device's Report Maps declare, saved and told to
 * clients when they differ from those saved; abilities-changed only
 * when a saved set gains one (D144).
 */
static void
abilities_seen(struct daemon *d, struct dev *v, unsigned int ab)
{
	struct device_store_device r;
	enum daemon_warning w;
	unsigned int old;
	char text[DEVICE_STORE_ABILITIES_MAX + 1];

	hid_abilities_text(ab, text, sizeof(text));
	if (strcmp(text, v->rec.abilities) == 0)
		return;
	old = hid_abilities_parse(v->rec.abilities);
	w = v->rec.abilities[0] != '\0' && (ab & ~old) != 0 ?
	    DAEMON_W_ABILITIES_CHANGED : DAEMON_W_NONE;
	r = v->rec;
	(void)strlcpy(r.abilities, text, sizeof(r.abilities));
	if (device_store_save(d->dirfd, &r) == 0)
		v->rec = r;
	else
		log_msg(LOG_WARNING, "abilities not saved: %m");
	explicit_bzero(&r, sizeof(r));
	tell_device(d, v, false, w);
}

static void
hid_ready(struct daemon *d, struct dev *v, const struct engine_event *ev)
{
	char id[HID_DEVICE_ID_SIZE];
	const struct engine_hid_service *s;
	const uint8_t *name;
	size_t name_len;
	unsigned int ab;
	int i;

	if (ev->error != 0) {
		log_msg(LOG_WARNING, "HID setup failed: %s",
		    strerror(ev->error));
		goto out;
	}
	if (!v->known || !v->secured)
		goto out;
	/*
	 * How long this link took to become usable (task F4a, D146): from
	 * its LE Connection Complete to encryption, then to the HID
	 * services read.  Once for each link.
	 */
	if (v->linked_ms != 0 && v->secured_ms >= v->linked_ms) {
		char hex[2 * DAEMON_ID_SIZE + 1];
		int64_t now = NOW_MS();

		for (i = 0; i < DAEMON_ID_SIZE; i++)
			(void)snprintf(hex + 2 * i, 3, "%02x", v->rec.id[i]);
		log_msg(LOG_INFO, "%s: usable %jd ms after its link came up: "
		    "encrypted in %jd ms, HID services read in %jd ms", hex,
		    (intmax_t)(now - v->linked_ms),
		    (intmax_t)(v->secured_ms - v->linked_ms),
		    (intmax_t)(now - v->secured_ms));
		v->linked_ms = 0;
	}
	name = v->rec.alias_len > 0 ? v->rec.alias : v->rec.name;
	name_len = v->rec.alias_len > 0 ? v->rec.alias_len : v->rec.name_len;
	ab = 0;
	for (i = 0; i < v->nsvc; i++) {
		s = v->svc[i];
		if (s->index < 0 || s->index > 999)
			continue;
		if (s->map_len <= sizeof(s->map))	/* as hid.c checks */
			ab |= hid_abilities(s->map, s->map_len);
		device_id(v, s->index, id);
		(void)hid_attach(d->hid, v->num, id, name, name_len, s);
		/* Vendor numbers issued by USB are saved (bthid.md, 4). */
		if (s->has_pnp && s->vendor_source == 2 &&
		    (!v->rec.have_hid || v->rec.hid_vendor != s->vendor ||
		    v->rec.hid_product != s->product ||
		    v->rec.hid_version != s->version)) {
			struct device_store_device r = v->rec;

			r.have_hid = 1;
			r.hid_vendor = s->vendor;
			r.hid_product = s->product;
			r.hid_version = s->version;
			if (device_store_save(d->dirfd, &r) == 0)
				v->rec = r;
			else
				log_msg(LOG_WARNING, "vendor numbers not "
				    "saved: %m");
			explicit_bzero(&r, sizeof(r));
		}
	}
	if (v->nsvc > 0)
		abilities_seen(d, v, ab);
out:
	services_free(v);
}

static void
handle(struct daemon *d, const struct engine_event *ev)
{
	struct engine_hid_service *s;
	struct dev *v;

	if (ev->kind == ENGINE_DONE) {
		done(d, ev);
		return;
	}
	if (ev->kind == ENGINE_FOUND) {
		found(d, &ev->found);
		return;
	}
	if (ev->kind == ENGINE_GATT_VALUE) {
		gatt_value(d, ev);
		return;
	}
	if ((v = by_num(d, ev->dev)) == NULL)
		return;		/* forgotten, or never known */
	switch (ev->kind) {
	case ENGINE_CONNECTED:
		v->connected = true;
		v->linked_ms = NOW_MS();
		v->secured_ms = 0;
		services_free(v);
		if (v->known)
			tell_device(d, v, false, DAEMON_W_NONE);
		break;
	case ENGINE_SECURED:
		v->connected = v->secured = true;
		if (v->secured_ms == 0)
			v->secured_ms = NOW_MS();
		break;
	case ENGINE_KEY_REFUSED:
		/* The key is kept; only a user pairs again (engine.md 5). */
		log_msg(LOG_WARNING, "a device refused its key");
		if (!v->known)
			break;
		v->key_refused = true;
		reconnect(d);
		tell_device(d, v, false, DAEMON_W_KEY_REFUSED);
		break;
	case ENGINE_DISCONNECTED:
		link_down(d, v);
		break;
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
		hid_ready(d, v, ev);
		break;
	case ENGINE_HID_REPORT:
		if (ev->report.len <= sizeof(ev->report.data))
			hid_input(d->hid, v->num, ev->report.index,
			    ev->report.data, ev->report.len);
		break;
	case ENGINE_CACHE:
		cache_changed(d, v);
		break;
	default:
		break;
	}
}

void
daemon_run(struct daemon *d)
{
	struct timespec zero = { 0, 0 };
	struct kevent k[16];
	size_t i, n;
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
				for (i = 0; i < d->neq; i++) {
					handle(d, &d->eq[i]);
					explicit_bzero(&d->eq[i],
					    sizeof(d->eq[i]));
				}
				d->neq = 0;
			} else
				(void)hid_io(d->hid, (int)k[j].ident,
				    (k[j].flags & EV_EOF) != 0);
		}
		if (m < 16)
			break;
	}
	/* Events queued from now on wait for the next turn. */
	if ((n = d->nq) == 0)
		return;
	for (i = 0; i < n; i++) {
		struct daemon_event ev = d->q[i];	/* fn may queue */

		d->fn(d->arg, &ev);
	}
	memmove(d->q, d->q + n, (d->nq - n) * sizeof(d->q[0]));
	d->nq -= n;
}

int
daemon_scan(struct daemon *d, uint32_t req, bool on)
{
	struct ereq *r;
	int error;

	if (d->le == NULL)
		return (ENXIO);
	if (on && !d->on)
		return (ENETDOWN);
	if ((r = ereq_new(d, E_SCAN)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->on = on;
	if ((error = le_scan(d->le, r->num, on)) != 0) {
		r->used = false;
		return (error);
	}
	/* Classic inquiry beside it, when the adapter was set up (G2a). */
	if (d->classic != NULL && d->classic_ready &&
	    (r = ereq_new(d, E_CLASSIC_SCAN)) != NULL &&
	    classic_scan(d->classic, r->num, on) != 0)
		r->used = false;
	return (0);
}

/* A Classic pairing, through classic.c (G2b2a). */
static int
pair_classic(struct daemon *d, uint32_t req, struct dev *v, bool agreed,
    bool can_enter)
{
	struct ereq *r;
	int error;

	if (d->classic == NULL || !d->classic_ready) {
		reply(d, req, ENOTSUP);
		return (0);
	}
	if ((r = ereq_new(d, E_PAIR)) == NULL)
		return (ENOMEM);
	if ((error = classic_pair(d->classic, r->num, v->num,
	    v->rec.addr)) != 0) {
		r->used = false;
		return (error);
	}
	d->p.active = true;
	d->p.classic = true;
	d->p.req = req;
	d->p.ereq = r->num;
	d->p.num = v->num;
	d->p.agreed = agreed;
	d->p.can_enter = can_enter;
	return (0);
}

int
daemon_pair(struct daemon *d, uint32_t req, const uint8_t id[DAEMON_ID_SIZE],
    bool can_show, bool agreed)
{
	return (daemon_pair_entering(d, req, id, can_show, can_show, agreed));
}

int
daemon_pin(struct daemon *d, uint32_t req, const char *pin, size_t len)
{
	if (!d->p.active || !d->p.classic || req != d->p.req ||
	    d->classic == NULL)
		return (ENOENT);
	return (classic_pin(d->classic, d->p.ereq, pin, len));
}

int
daemon_adapter_ssp(struct daemon *d, uint32_t req, bool on)
{
	struct device_store_adapter a;

	if (d->le == NULL) {
		reply(d, req, ENXIO);
		return (0);
	}
	if ((d->saved.ssp_off == 0) == on) {
		reply(d, req, 0);
		return (0);
	}
	if (d->saved_newer) {
		log_msg(LOG_WARNING, "setting not saved: the adapter file is "
		    "a newer version's");
		reply(d, req, EEXIST);
		return (0);
	}
	a = d->saved;
	a.ssp_off = on ? 0 : 1;
	if (device_store_adapter_save(d->dirfd, &a) != 0) {
		int error = errno;

		log_msg(LOG_ERR, "setting not saved: %s", strerror(error));
		reply(d, req, error);
		return (0);
	}
	d->saved = a;
	log_msg(LOG_INFO, "%s: Secure Simple Pairing set %s, from the next "
	    "start of the Classic engine%s", d->adapter, on ? "on" : "off",
	    on ? "" : "; if on now, until the adapter is reset");
	tell_adapter(d, false);
	reply(d, req, 0);
	return (0);
}

int
daemon_pair_entering(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], bool can_show, bool can_enter,
    bool agreed)
{
	struct engine_device e;
	struct ereq *r;
	struct dev *v;
	int error;

	if (d->le == NULL) {
		reply(d, req, ENXIO);
		return (0);
	}
	if (!d->on) {
		reply(d, req, ENETDOWN);
		return (0);
	}
	if (d->p.active) {
		reply(d, req, EBUSY);
		return (0);
	}
	if ((v = by_id(d, id)) == NULL) {
		reply(d, req, ENOENT);
		return (0);
	}
	/* Found by inquiry, or saved as Classic only: classic.c (G2b2a). */
	if ((v->seen_classic && !v->seen_le && !(v->known &&
	    (v->rec.transport & DEVICE_STORE_LE) != 0)) || (v->known &&
	    v->rec.transport == DEVICE_STORE_CLASSIC))
		return (pair_classic(d, req, v, agreed, can_enter));
	if ((r = ereq_new(d, E_PAIR)) == NULL)
		return (ENOMEM);
	memset(&e, 0, sizeof(e));
	e.dev = v->num;
	e.addr_type = v->rec.addr_type;
	memcpy(e.addr, v->rec.addr, sizeof(e.addr));
	if ((error = le_pair(d->le, r->num, &e, can_show)) != 0) {
		r->used = false;
		return (error);
	}
	d->p.active = true;
	d->p.req = req;
	d->p.ereq = r->num;
	d->p.num = v->num;
	d->p.agreed = agreed;
	d->p.can_enter = can_enter;
	return (0);
}

int
daemon_cancel(struct daemon *d, uint32_t req)
{
	int i;

	if (d->le == NULL)
		return (ENOENT);
	if (d->p.active && d->p.req == req)
		return (d->p.classic ? (d->classic != NULL ?
		    classic_cancel(d->classic, d->p.ereq) : ENOENT) :
		    le_cancel(d->le, d->p.ereq));
	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_CONNECT &&
		    d->ereqs[i].req == req)
			return (le_cancel(d->le, d->ereqs[i].num));
	return (ENOENT);
}

int
daemon_forget(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE])
{
	struct ereq *r;
	struct dev *v;

	if ((v = by_id(d, id)) == NULL || !v->known) {
		reply(d, req, ENOENT);
		return (0);
	}
	if (d->p.active && d->p.num == v->num) {
		reply(d, req, EBUSY);
		return (0);
	}
	if (device_store_forget(d->dirfd, v->rec.id) != 0) {
		reply(d, req, errno);
		return (0);
	}
	hid_remove(d->hid, v->num);
	if (d->le != NULL)
		(void)le_cache_set(d->le, v->num, NULL, 0);
	/* A forgotten device keeps no link (store.md, section 6). */
	if (d->le == NULL)
		;		/* no adapter, no link */
	else if ((r = ereq_new(d, E_DISCONNECT)) == NULL)
		log_msg(LOG_ERR, "link not let go: too many requests");
	else if (le_disconnect(d->le, r->num, v->num) != 0)
		r->used = false;
	tell_device(d, v, true, DAEMON_W_NONE);
	dev_free(v);
	reconnect(d);
	classic_keys_now(d);		/* its link key no longer answered */
	reply(d, req, 0);
	return (0);
}

int
daemon_connect(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE])
{
	struct engine_device e;
	struct ereq *r;
	struct dev *v;
	int error;

	/*
	 * A known device, or one found advertising, which is kept while
	 * its link is up (F6b1, D169; no record is made).
	 */
	if ((v = by_id(d, id)) == NULL || (!v->known && !v->seen_le)) {
		reply(d, req, ENOENT);
		return (0);
	}
	if (!d->on) {
		reply(d, req, ENETDOWN);
		return (0);
	}
	if (v->held) {
		v->held = v->drop = false;
		reconnect(d);
	}
	if (d->le == NULL) {
		reply(d, req, ENXIO);
		return (0);
	}
	if (d->p.active && d->p.num == v->num) {
		reply(d, req, EBUSY);
		return (0);
	}
	if (v->connected && (v->secured || !v->known)) {
		reply(d, req, 0);
		return (0);
	}
	if ((r = ereq_new(d, E_CONNECT)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->dev = v->num;
	to_engine(v, &e);
	error = le_connect(d->le, r->num, &e);
	explicit_bzero(&e, sizeof(e));
	if (error != 0) {
		r->used = false;
		return (error);
	}
	if (!v->known)
		v->found_until = 0;	/* kept while it connects */
	return (0);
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
		reply(d, req, ENETDOWN);
		return (NULL);
	}
	if (d->le == NULL) {
		reply(d, req, ENXIO);
		return (NULL);
	}
	if ((v = by_id(d, id)) == NULL) {
		reply(d, req, ENOENT);
		return (NULL);
	}
	if (!v->connected) {
		reply(d, req, ENOTCONN);
		return (NULL);
	}
	return (v);
}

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

int
daemon_disconnect(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE])
{
	struct ereq *r;
	struct dev *v;
	int i;

	if ((v = by_id(d, id)) == NULL || (!v->known && !v->seen_le)) {
		reply(d, req, ENOENT);
		return (0);
	}
	/* A connect still waiting ends first, cancelled. */
	for (i = 0; i < EREQS_MAX && d->le != NULL; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_CONNECT &&
		    d->ereqs[i].dev == v->num)
			(void)le_cancel(d->le, d->ereqs[i].num);
	if (!v->known) {
		/* Not on the reconnect list: its link is ended at once. */
		if (v->connected && (r = ereq_new(d, E_DISCONNECT)) != NULL &&
		    le_disconnect(d->le, r->num, v->num) != 0)
			r->used = false;
		if (v->found_until == 0)
			v->found_until = NOW() + DAEMON_FOUND_KEEP;
		reply(d, req, 0);
		return (0);
	}
	v->held = true;
	v->drop = true;
	reconnect(d);		/* the link ends once the list is set */
	reply(d, req, 0);
	return (0);
}

int
daemon_device_set(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], const uint8_t *alias, size_t alias_len,
    int reconnect_on)
{
	struct device_store_device r;
	struct dev *v;
	bool changed;
	int error;

	if ((alias != NULL && alias_len > DEVICE_STORE_NAME_MAX) ||
	    reconnect_on < -1 || reconnect_on > 1)
		return (EINVAL);
	if ((v = by_id(d, id)) == NULL || !v->known) {
		reply(d, req, ENOENT);
		return (0);
	}
	r = v->rec;
	if (alias != NULL) {
		memset(r.alias, 0, sizeof(r.alias));
		memcpy(r.alias, alias, alias_len);
		r.alias_len = alias_len;
	}
	changed = reconnect_on != -1 && r.reconnect != (uint8_t)reconnect_on;
	if (reconnect_on != -1)
		r.reconnect = (uint8_t)reconnect_on;
	if (device_store_save(d->dirfd, &r) != 0) {
		error = errno;
		log_msg(LOG_ERR, "settings not saved: %s", strerror(error));
		explicit_bzero(&r, sizeof(r));
		reply(d, req, error);
		return (0);
	}
	v->rec = r;
	explicit_bzero(&r, sizeof(r));
	if (changed)
		reconnect(d);	/* an open link stays (settings.md) */
	tell_device(d, v, false, DAEMON_W_NONE);
	reply(d, req, 0);
	return (0);
}

/*
 * Off (D123): what waits ends, the list is emptied, and every link is
 * ended once the empty list is set, as disconnect does.  The adapter
 * keeps its power: HCI has no command to take it away.
 */
static void
turn_off(struct daemon *d)
{
	int i;

	d->on = false;
	if (d->p.active)
		(void)le_cancel(d->le, d->p.ereq);
	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_CONNECT)
			(void)le_cancel(d->le, d->ereqs[i].num);
	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && d->devs[i].connected)
			d->devs[i].drop = true;
	reconnect(d);
}

int
daemon_adapter_set(struct daemon *d, uint32_t req, const uint8_t *name,
    size_t name_len, int on)
{
	struct device_store_adapter a;
	bool changed = false;
	int error;

	if (name_len > DEVICE_STORE_NAME_MAX ||
	    (name != NULL && memchr(name, '\0', name_len) != NULL) ||
	    on < -1 || on > 1)
		return (EINVAL);
	if (d->le == NULL) {
		reply(d, req, ENXIO);
		return (0);
	}
	if (name != NULL) {
		char now[ENGINE_NAME_MAX + 1];

		if (d->saved_newer) {
			log_msg(LOG_WARNING, "name not saved: the adapter "
			    "file is a newer version's");
			reply(d, req, EEXIST);
			return (0);
		}
		a = d->saved;			/* keeps ssp_off */
		memset(a.name, 0, sizeof(a.name));
		memcpy(a.name, name, name_len);
		a.name_len = name_len;
		if (device_store_adapter_save(d->dirfd, &a) != 0) {
			error = errno;
			log_msg(LOG_ERR, "name not saved: %s",
			    strerror(error));
			reply(d, req, error);
			return (0);
		}
		d->saved = a;
		name_now(d, now);
		if ((error = le_set_name(d->le, now)) != 0)
			log_msg(LOG_WARNING, "name \"%s\" not used: %s",
			    now, strerror(error));
		changed = true;
	}
	if (on != -1 && (on == 1) != d->on) {
		if (on == 1) {
			d->on = true;
			reconnect(d);
		} else
			turn_off(d);
		log_msg(LOG_INFO, "%s turned %s", d->adapter,
		    on ? "on" : "off");
		changed = true;
	}
	if (changed)
		tell_adapter(d, false);
	reply(d, req, 0);
	return (0);
}

int
daemon_refresh(struct daemon *d, uint32_t req, const char *reason)
{
	time_t now = NOW();

	/* At most once a second, so that a client cannot keep it busy. */
	if (!d->refreshed || d->last_refresh != now) {
		d->refreshed = true;
		d->last_refresh = now;
		log_msg(LOG_INFO, "refresh (%s)", reason);
		daemon_check(d);
	}
	reply(d, req, 0);
	return (0);
}

bool
daemon_adapter(const struct daemon *d, struct daemon_adapter *out)
{
	if (d->le == NULL)
		return (false);
	adapter_info(d, out);
	return (true);
}

void
daemon_addr(const struct daemon *d, uint8_t addr[ENGINE_ADDR_SIZE])
{
	/* The last adapter's while there is none; zero before the first. */
	memcpy(addr, d->addr, ENGINE_ADDR_SIZE);
}

size_t
daemon_devices(const struct daemon *d, struct daemon_device *out,
    size_t max)
{
	size_t i, n;

	for (i = n = 0; i < DEVS_MAX; i++) {
		if (!d->devs[i].used || !d->devs[i].known)
			continue;
		if (n < max)
			info(&d->devs[i], &out[n]);
		n++;
	}
	return (n);
}

#ifdef DAEMON_TESTING
int
daemon_inputs(struct daemon *d, const uint8_t id[DAEMON_ID_SIZE])
{
	struct dev *v;

	if ((v = by_id(d, id)) == NULL)
		return (-1);
	return (hid_count(d->hid, v->num));
}
#endif

/*
 * One value as sh(1) would read it without expanding anything: a word,
 * or text in single or double quotes, then nothing but a comment.
 * Anything that would need a shell is refused.
 */
static int
conf_value(const char *s, char *out, size_t size)
{
	const char *end;
	size_t n;

	if (*s == '"' || *s == '\'') {
		if ((end = strchr(s + 1, *s)) == NULL)
			return (-1);
		n = (size_t)(end - s - 1);
		if (*s == '"' && strcspn(s + 1, "$`\\") < n)
			return (-1);
		s++;
		end++;
	} else {
		n = strcspn(s, " \t#");
		if (strcspn(s, "$`\\\"';&|<>(){}*?[]~") < n)
			return (-1);
		end = s + n;
	}
	while (*end == ' ' || *end == '\t')
		end++;
	if (*end != '\0' && *end != '#')
		return (-1);
	if (n == 0 || n >= size || memchr(s, '\0', n) != NULL)
		return (-1);
	memcpy(out, s, n);
	out[n] = '\0';
	return (1);
}

int
daemon_conf_name(FILE *f, char *name, size_t size)
{
	char line[512], value[ENGINE_NAME_MAX + 1], last[ENGINE_NAME_MAX + 1];
	const char *s;
	size_t n;
	int result;

	result = 0;
	while (fgets(line, sizeof(line), f) != NULL) {
		n = strlen(line);
		while (n > 0 && isspace((unsigned char)line[n - 1]))
			line[--n] = '\0';
		for (s = line; *s == ' ' || *s == '\t'; s++)
			;
		if (strncmp(s, "local_name=", 11) != 0)
			continue;
		if (conf_value(s + 11, value, sizeof(value)) != 1 ||
		    strlen(value) >= size) {
			log_msg(LOG_WARNING, "local_name not understood: %s",
			    s);
			result = -1;	/* the last line is the one used */
			continue;
		}
		(void)strlcpy(last, value, sizeof(last));
		result = 1;
	}
	if (result == 1)
		(void)strlcpy(name, last, size);
	return (result);
}
