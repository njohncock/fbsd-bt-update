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

void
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

/* A Classic pairing, through classic.c (G2b2a). */
static int
pair_classic(struct daemon *d, uint32_t req, struct dev *v, bool agreed,
    bool can_enter)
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
daemon_pair_entering(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE], bool can_show, bool can_enter,
    bool agreed)
{
	struct engine_device e;
	struct ereq *r;
	struct dev *v;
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
