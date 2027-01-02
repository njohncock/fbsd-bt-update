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
 * The daemon's adapter: attached when it appears, with its saved devices
 * and caches given to the engines, detached when it goes, and the check
 * for both (daemon.h).
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/stat.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "classic.h"
#include "daemon.h"
#include "daemon_impl.h"
#include "hcsecd_import.h"
#include "hid.h"
#include "le.h"
#include "log.h"
#include "priv.h"

static const uint8_t	zero_addr[ENGINE_ADDR_SIZE];

/* --- Saved devices and their caches --- */

static void
store_log(void *arg, const char *file, const char *what)
{
	(void)arg;
	log_msg(LOG_WARNING, "store: %s: %s", file, what);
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

/* --- The base stack's pairings (task G12, store.md section 6) --- */

int (*daemon_hcsecd_read_fn)(void **, size_t *, void **, size_t *) =
    priv_hcsecd_read;

#define	IMPORT_MARK	"imported-hcsecd"

static void
release(void *p, size_t len)
{
	if (p != NULL) {
		explicit_bzero(p, len);
		free(p);
	}
}

/*
 * Once for each adapter's folder: hcsecd's paired devices that are not
 * known here become Classic devices, their key taken as unauthenticated,
 * since hcsecd kept no key type (K595).  Devices with only a PIN pair
 * again.  The mark stops a device forgotten later coming back; it is not
 * made if a device could not be saved, nor if the files could not be
 * read, so that the next start tries again.  No address or key is logged.
 */
static void
import_hcsecd(struct daemon *d)
{
	static struct hcsecd_result r;
	struct device_store_device rec;
	struct hcsecd_entry *e;
	struct dev *v;
	void *conf, *keys;
	size_t clen, klen, i;
	unsigned made = 0, known = 0, pin = 0, failed = 0;
	int fd, error;

	if (faccessat(d->dirfd, IMPORT_MARK, F_OK, 0) == 0 || errno != ENOENT)
		return;
	if ((error = daemon_hcsecd_read_fn(&conf, &clen, &keys, &klen)) != 0) {
		log_msg(LOG_WARNING, "hcsecd's pairings not read: %s; tried "
		    "again at the next start", strerror(error));
		return;
	}
	hcsecd_parse(conf, clen, keys, klen, &r);
	release(conf, clen);
	release(keys, klen);
	if (r.conf_bad)
		log_msg(LOG_WARNING, "hcsecd.conf not understood: none of its "
		    "pairings imported");
	for (i = 0; i < r.n; i++) {
		e = &r.e[i];
		if (!e->has_key) {
			if (e->has_pin)
				pin++;
			continue;
		}
		if (by_addr(d, DEVICE_STORE_ADDR_PUBLIC, e->addr) != NULL) {
			known++;
			continue;
		}
		memset(&rec, 0, sizeof(rec));
		device_store_new_id(rec.id);
		memcpy(rec.name, e->name, e->name_len);
		rec.name_len = e->name_len;
		rec.reconnect = 1;
		rec.addr_type = DEVICE_STORE_ADDR_PUBLIC;
		memcpy(rec.addr, e->addr, sizeof(rec.addr));
		rec.transport = DEVICE_STORE_CLASSIC;
		rec.link.have = 1;
		memcpy(rec.link.key, e->key, sizeof(rec.link.key));
		if (device_store_save(d->dirfd, &rec) != 0 ||
		    (v = dev_new(d)) == NULL) {
			failed++;
			explicit_bzero(&rec, sizeof(rec));
			continue;
		}
		v->known = true;
		v->rec = rec;
		made++;
		explicit_bzero(&rec, sizeof(rec));
	}
	if (made > 0 || known > 0 || pin > 0 || r.bad_key > 0 ||
	    r.keys_bad > 0 || r.too_many > 0 || failed > 0 || r.example > 0)
		log_msg(LOG_INFO, "hcsecd's pairings: %u imported, %u already "
		    "known, %u with only a PIN, %u FreeBSD's example, %u keys "
		    "not understood, %u not saved", made, known, pin,
		    r.example, r.bad_key + r.keys_bad + r.too_many, failed);
	explicit_bzero(&r, sizeof(r));
	if (failed > 0)
		return;
	if ((fd = openat(d->dirfd, IMPORT_MARK,
	    O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600)) < 0)
		log_msg(LOG_WARNING, "hcsecd's import not marked done: %s",
		    strerror(errno));
	else
		close(fd);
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
	import_hcsecd(d);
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
void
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
 * The Classic engine read v's SDP records (G7b, D456): the HID record
 * saved as "<id>.sdp", and vendor numbers issued by USB in the device
 * file, as for LE (bthid.md, 4).
 */
void
daemon_sdp_changed(struct daemon *d, struct dev *v,
    const struct engine_event *ev)
{
	static uint8_t buf[DEVICE_STORE_SDP_MAX];
	struct engine_pnp pnp;
	ssize_t len;

	if (ev->error != 0 || !v->known || d->classic == NULL ||
	    d->dirfd < 0)
		return;
	if ((len = classic_sdp_get(d->classic, v->num, buf, sizeof(buf),
	    &pnp)) <= 0)
		return;
	if (device_store_sdp_save(d->dirfd, v->rec.id, buf, (size_t)len) != 0)
		log_msg(LOG_WARNING, "an SDP record not saved: %m");
	if (pnp.present && pnp.source == 2 &&
	    (!v->rec.have_hid || v->rec.hid_vendor != pnp.vendor ||
	    v->rec.hid_product != pnp.product ||
	    v->rec.hid_version != pnp.version)) {
		struct device_store_device r = v->rec;

		r.have_hid = 1;
		r.hid_vendor = pnp.vendor;
		r.hid_product = pnp.product;
		r.hid_version = pnp.version;
		if (device_store_save(d->dirfd, &r) == 0)
			v->rec = r;
		else
			log_msg(LOG_WARNING, "vendor numbers not saved: %m");
		explicit_bzero(&r, sizeof(r));
	}
	/* Read again while connected: the input device made anew if its
	   descriptor changed (hid_attach_map() compares, D456). */
	if (v->connected && v->rec.transport == DEVICE_STORE_CLASSIC)
		daemon_classic_hid_up(d, v);
}

/*
 * The saved SDP records of the paired Classic devices, given to the
 * Classic engine once it is set up (G7b part 4c), with the vendor
 * numbers of the device file: it connects from them, and reads each
 * again once connected (D456).
 */
void
give_sdp_records(struct daemon *d)
{
	static uint8_t buf[DEVICE_STORE_SDP_MAX];
	struct engine_pnp pnp;
	ssize_t n;
	int i;

	if (d->classic == NULL || d->dirfd < 0)
		return;
	for (i = 0; i < DEVS_MAX; i++) {
		struct dev *v = &d->devs[i];

		if (!v->used || !v->known ||
		    v->rec.transport != DEVICE_STORE_CLASSIC)
			continue;
		n = device_store_sdp_load(d->dirfd, geteuid(), v->rec.id,
		    buf, sizeof(buf), store_log, d);
		if (n <= 0)
			continue;
		memset(&pnp, 0, sizeof(pnp));
		if (v->rec.have_hid) {
			pnp.present = true;
			pnp.source = 2;		/* only USB's are saved */
			pnp.vendor = v->rec.hid_vendor;
			pnp.product = v->rec.hid_product;
			pnp.version = v->rec.hid_version;
		}
		if (classic_sdp_set(d->classic, v->num, v->rec.addr, buf,
		    (size_t)n, &pnp) != 0)
			log_msg(LOG_WARNING, "an SDP record not used");
	}
	explicit_bzero(buf, sizeof(buf));
}

/* --- The Classic engine --- */

/* The saved link keys, for the Classic engine's Link Key Requests. */
void
daemon_classic_keys_now(struct daemon *d)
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
		k[n].dev = v->num;
		memcpy(k[n].addr, v->rec.addr, sizeof(k[n].addr));
		memcpy(k[n].key, v->rec.link.key, sizeof(k[n].key));
		k[n].sc = v->rec.link.sc;
		n++;
	}
	classic_keys(d->classic, k, n);
	explicit_bzero(k, DEVS_MAX * sizeof(*k));
	free(k);
}

/*
 * The Classic engine beside le.c (task G2a).  Without it, as on an adapter
 * that refuses its set-up, LE goes on alone.
 */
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
	if (d->le != NULL) {
		uint8_t addr[ENGINE_ADDR_SIZE];

		le_addr(d->le, addr);
		classic_local(d->classic, addr);	/* G7b */
	}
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

/* --- Attaching and detaching --- */

/*
 * Attaches to the adapter's graph, as /etc/rc.d/bluetooth built it
 * (D103).  0, or an errno: ENXIO while there is no graph.
 */
int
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
	evq_clear(&d->eq);	/* only the start, cancelled */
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
	struct engine_event e;
	int j;

	classic_free(d->classic);	/* its last events, as le's */
	d->classic = NULL;
	d->classic_ready = false;
	d->classic_starting = false;
	d->reconnect_waits = false;
	le_free(d->le);		/* its last events, queued by on_engine */
	d->le = NULL;
	while (evq_pop(&d->eq, &e)) {
		handle(d, &e);
		explicit_bzero(&e, sizeof(e));
	}
	for (j = 0; j < EREQS_MAX; j++) {
		struct ereq *r = &d->ereqs[j], copy;

		if (!r->used)
			continue;
		copy = *r;
		r->used = false;
		if (copy.kind == E_SCAN || copy.kind == E_CONNECT ||
		    copy.kind == E_GATT_LIST || copy.kind == E_GATT_WRITE ||
		    (copy.kind == E_GATT_READ && !copy.answered) ||
		    (copy.kind == E_GATT_WATCH && !copy.cancelled))
			daemon_reply(d, copy.req, ENXIO);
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
		daemon_gatt_watches_end(d, v, false);
		if (v->known)
			tell_device(d, v, false, DAEMON_W_NONE);
	}
	tell_adapter(d, true);
}

/* --- Calls --- */

void
daemon_check(struct daemon *d)
{
	uint32_t id;
	int error;

	expire_found(d);
	if (d->le != NULL) {
		if ((error = le_adapter_id(d->adapter, &id)) == 0 &&
		    id == le_node_id(d->le)) {
			bool ready;

			/*
			 * The same graph, but reset by another program: the
			 * kernel carries nothing until rc.d/bluetooth sets it
			 * up again (G11, K590).  Let go and wait for that.
			 */
			if (le_ready(d->le, &ready) != 0 || ready)
				return;
			log_msg(LOG_WARNING, "%s was reset; to set it up "
			    "again: service bluetooth restart %s",
			    d->adapter, d->adapter);
			detach(d);
			d->said_waiting = true;
			return;
		}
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
	daemon_reply(d, req, 0);
	return (0);
}
