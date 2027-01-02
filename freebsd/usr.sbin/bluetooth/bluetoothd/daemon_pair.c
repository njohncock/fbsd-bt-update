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
 * The daemon's pairing: a pairing request, its questions, and the keys
 * saved once it ends (daemon.h; docs/engine.md, section 5).
 */

#include <sys/types.h>

#include <errno.h>
#include <string.h>
#include <syslog.h>

#include "classic.h"
#include "daemon.h"
#include "daemon_impl.h"
#include "le.h"
#include "log.h"

/* --- The end of a pairing --- */

/*
 * Saves what a pairing gave, before success is told (engine.md, 5):
 * 0 or an errno.  The record keeps the found device's ID.  A device that
 * gave an identity address is saved under it, in the record that already
 * has it if there is one: that record's key is replaced, but never by a
 * weaker one (EAUTH), since any device may claim any identity address.
 */
static int
save_paired(struct daemon *d, struct dev *v)
{
	struct device_store_device r;
	const struct engine_keys *k = &d->p.keys;
	struct dev *t;
	int error;
	bool fresh;

	t = v;
	if (k->has_id && (t = by_addr(d, k->id_type, k->id_addr)) == NULL)
		t = v;
	if (t != v && !t->known)
		t = v;
	if (t != v && t->rec.ltk.have && (!k->key.present ||
	    (t->rec.ltk.authenticated && !k->key.authenticated) ||
	    (t->rec.ltk.sc && !k->key.sc))) {
		log_msg(LOG_WARNING, "pairing refused: the device gave the "
		    "identity address of a paired device, with a weaker key; "
		    "forget that device first to pair it again");
		return (EAUTH);
	}
	if (t != v)
		log_msg(LOG_NOTICE, "pairing: the device gave the identity "
		    "address of a paired device, whose keys it replaces");
	fresh = !t->known;
	if (!fresh)
		r = t->rec;
	else {
		memset(&r, 0, sizeof(r));
		memcpy(r.id, v->rec.id, sizeof(r.id));
		memcpy(r.name, v->rec.name, v->rec.name_len);
		r.name_len = v->rec.name_len;
		/*
		 * Off until its HID services are set up (settings.md, "To
		 * begin with"; F8): only input devices come back by
		 * themselves.
		 */
		r.reconnect = 0;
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
	if (fresh)
		t->reconnect_pending = true;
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

void
pair_done(struct daemon *d, int error)
{
	enum daemon_warning w = DAEMON_W_NONE;
	struct dev *v;
	bool classic;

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
		daemon_classic_keys_now(d);
	classic = d->p.classic;
	explicit_bzero(&d->p, sizeof(d->p));
	if (error == 0 && v != NULL) {
		reconnect(d);
		tell_device(d, v, false, DAEMON_W_NONE);
		/*
		 * A Classic peripheral (Class of Device major 0x05, as
		 * daemon_class_word() reads it) is connected once now, while
		 * it still listens; later it connects to us (G7b part 4c).
		 */
		if (classic && v->has_class &&
		    ((v->class_of_device >> 8) & 0x1f) == 0x05 &&
		    daemon_classic_connect_now(d, 0, v) != 0)
			log_msg(LOG_WARNING, "not connected after pairing");
	}
}

/* --- A Classic pairing --- */

/* A Classic pairing, through classic.c (G2b2a). */
static int
pair_classic(struct daemon *d, uint32_t req, struct dev *v, bool agreed,
    bool can_show, bool can_enter)
{
	struct ereq *r;
	int error;

	if (d->classic == NULL || !d->classic_ready) {
		daemon_reply(d, req, ENOTSUP);
		return (0);
	}
	if ((r = ereq_new(d, E_PAIR)) == NULL)
		return (ENOMEM);
	if ((error = classic_pair(d->classic, r->num, v->num,
	    v->rec.addr, can_show)) != 0) {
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

/* --- Calls --- */

#ifdef DAEMON_TESTING
int
daemon_pair(struct daemon *d, uint32_t req, const uint8_t id[DAEMON_ID_SIZE],
    bool can_show, bool agreed)
{
	return (daemon_pair_entering(d, req, id, can_show, can_show, agreed,
	    DAEMON_T_ANY));
}
#endif

int
daemon_pair_entering(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], bool can_show, bool can_enter,
    bool agreed, int transport)
{
	struct engine_device e;
	struct ereq *r;
	struct dev *v;
	bool classic, le;
	int error;

	if (d->le == NULL) {
		daemon_reply(d, req, ENXIO);
		return (0);
	}
	if (!d->on) {
		daemon_reply(d, req, ENETDOWN);
		return (0);
	}
	if (d->p.active) {
		daemon_reply(d, req, EBUSY);
		return (0);
	}
	if ((v = by_id(d, id)) == NULL) {
		daemon_reply(d, req, ENOENT);
		return (0);
	}
	classic = v->seen_classic || (v->known &&
	    (v->rec.transport & DEVICE_STORE_CLASSIC) != 0);
	le = v->seen_le || (v->known &&
	    (v->rec.transport & DEVICE_STORE_LE) != 0);
	if ((transport == DAEMON_T_CLASSIC && !classic) ||
	    (transport == DAEMON_T_LE && !le)) {
		daemon_reply(d, req, EPROTOTYPE);
		return (0);
	}
	/*
	 * Found by inquiry and not saved as LE, or saved as Classic only:
	 * classic.c (G2b2a).  A device that also advertises, as headphones
	 * do, may not take LE connections at all (K540).
	 */
	if (transport == DAEMON_T_CLASSIC || (transport == DAEMON_T_ANY &&
	    ((v->seen_classic && !(v->known &&
	    (v->rec.transport & DEVICE_STORE_LE) != 0)) || (v->known &&
	    v->rec.transport == DEVICE_STORE_CLASSIC))))
		return (pair_classic(d, req, v, agreed, can_show, can_enter));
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
daemon_pair_incoming(struct daemon *d, uint32_t req, int seconds,
    bool can_show)
{
	struct ereq *r;
	int error;

	if (seconds < DAEMON_INCOMING_MIN || seconds > DAEMON_INCOMING_MAX)
		return (EINVAL);
	if (d->le == NULL) {
		daemon_reply(d, req, ENXIO);
		return (0);
	}
	if (!d->on) {
		daemon_reply(d, req, ENETDOWN);
		return (0);
	}
	if (d->p.active) {
		daemon_reply(d, req, EBUSY);
		return (0);
	}
	if (d->classic == NULL || !d->classic_ready) {
		daemon_reply(d, req, ENOTSUP);
		return (0);
	}
	if ((r = ereq_new(d, E_PAIR)) == NULL)
		return (ENOMEM);
	if ((error = classic_pair_incoming(d->classic, r->num, seconds,
	    can_show)) != 0) {
		r->used = false;
		return (error);
	}
	d->p.active = true;
	d->p.classic = true;
	d->p.incoming = true;
	d->p.req = req;
	d->p.ereq = r->num;
	d->p.num = 0;
	return (0);
}

/*
 * ENGINE_PAIR_FROM (G14): the device that started the pairing, added as
 * a found one, or taken as it is if already listed.
 */
void
daemon_pair_from(struct daemon *d, const struct engine_event *ev)
{
	struct dev *v;

	if (!d->p.active || !d->p.incoming || ev->req != d->p.ereq)
		return;
	daemon_found(d, &ev->found);
	if ((v = by_addr(d, ev->found.addr_type, ev->found.addr)) != NULL)
		d->p.num = v->num;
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
daemon_compare(struct daemon *d, uint32_t req, bool same)
{
	if (!d->p.active || !d->p.classic || req != d->p.req ||
	    d->classic == NULL)
		return (ENOENT);
	return (classic_answer(d->classic, d->p.ereq, same));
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
	/* A watch: taken back once the engine answers (F6b2b). */
	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_GATT_WATCH &&
		    d->ereqs[i].req == req && !d->ereqs[i].cancelled) {
			d->ereqs[i].cancelled = true;
			return (0);
		}
	return (ENOENT);
}
