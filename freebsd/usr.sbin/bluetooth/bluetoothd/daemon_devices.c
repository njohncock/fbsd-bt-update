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
 * The daemon's devices: found ones and scanning; connecting,
 * disconnecting, forgetting and setting them; links going down; HID
 * set-up; the device lists and the words that describe a device
 * (daemon.h).
 */

#include <sys/types.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <syslog.h>

#include "classic.h"
#include "daemon.h"
#include "daemon_impl.h"
#include "hid.h"
#include "hid_abilities.h"
#include "le.h"
#include "log.h"
#include "sdp.h"

/* --- Found devices and scanning --- */

void
daemon_found(struct daemon *d, const struct engine_found *f)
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

void
expire_found(struct daemon *d)
{
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && expired(d, &d->devs[i]))
			dev_free(&d->devs[i]);
}

/*
 * Found devices outlive their scan by DAEMON_FOUND_KEEP seconds (D129):
 * a device's pairing mode outlasts a short scan, and its address
 * changes only when pairing mode starts again, so its ID is still good.
 */
void
scan_ended(struct daemon *d)
{
	time_t until = NOW() + DAEMON_FOUND_KEEP;
	int i;

	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && !d->devs[i].known &&
		    d->devs[i].found_until == 0)
			d->devs[i].found_until = until;
}

/* --- Links --- */

/*
 * A connect's end, as client.md, section 8 words it: what the engine
 * gives for a device that never answered (the channel's own error, or
 * ENOTCONN if the link dropped) is unreachable.
 */
void
connect_done(struct daemon *d, const struct ereq *r, int error)
{
	struct dev *v;

	if (d->le == NULL)
		error = ENXIO;		/* the adapter went */
	else if (error == ECANCELED && !d->on)
		error = ENETDOWN;	/* ended by turning it off */
	/* Classic (G7b part 4c): its own words for the same answers */
	if (error == EISCONN)
		error = 0;
	else if (error == EACCES)
		error = EAUTH;		/* not paired, or not encrypted */
	else if (error == ENOENT) {
		log_msg(LOG_NOTICE, "a Classic device without a HID record");
		error = EOPNOTSUPP;	/* "failed", the log saying why */
	}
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
	case EOPNOTSUPP:
		break;
	default:
		error = ENOTCONN;
		break;
	}
	/* A found device not linked goes as after a scan (F6b1). */
	if (error != 0 && (v = by_num(d, r->dev)) != NULL && !v->known &&
	    !v->connected && v->found_until == 0)
		v->found_until = NOW() + DAEMON_FOUND_KEEP;
	if (r->req == 0) {		/* ours, after a pairing (4c) */
		if (error != 0)
			log_msg(LOG_NOTICE, "not connected after pairing: %s",
			    strerror(error));
		return;
	}
	daemon_reply(d, r->req, error);
}

/* A device's link is down: told to its input devices and to clients. */
void
link_down(struct daemon *d, struct dev *v)
{
	if (!v->known && v->connected)	/* found, as after a scan (F6b1) */
		v->found_until = NOW() + DAEMON_FOUND_KEEP;
	v->connected = v->secured = false;
	v->battery = -1;		/* not saved: it would mislead */
	services_free(v);
	hid_link_down(d->hid, v->num);
	daemon_gatt_watches_end(d, v, false);
	if (v->known)
		tell_device(d, v, false, DAEMON_W_NONE);
}

/* --- HID set-up --- */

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

void
daemon_hid_ready(struct daemon *d, struct dev *v, const struct engine_event *ev)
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
	if (v->nsvc > 0 && v->reconnect_pending) {
		/* An input device: it comes back by itself (F8). */
		struct device_store_device r = v->rec;

		v->reconnect_pending = false;
		r.reconnect = 1;
		if (device_store_save(d->dirfd, &r) == 0) {
			v->rec = r;
			reconnect(d);
			tell_device(d, v, false, DAEMON_W_NONE);
		} else
			log_msg(LOG_WARNING, "reconnecting not saved: %m");
		explicit_bzero(&r, sizeof(r));
	}
	if (v->nsvc > 0)
		abilities_seen(d, v, ab);
out:
	services_free(v);
}

/*
 * A Classic HID device connected (G7b part 4b): its input device made
 * from the record the engine holds, which was read over SDP or given
 * back from "<id>.sdp"; vendor numbers if USB issued them.
 */
void
daemon_classic_hid_up(struct daemon *d, struct dev *v)
{
	static uint8_t buf[SDP_SAVED_MAX];
	char id[HID_DEVICE_ID_SIZE];
	struct engine_pnp pnp;
	struct sdp_hid h;
	const uint8_t *name;
	size_t name_len;
	ssize_t len;
	int error;

	if (d->classic == NULL || !v->known)
		return;
	v->secured = true;		/* the engine waited for it */
	if ((len = classic_sdp_get(d->classic, v->num, buf, sizeof(buf),
	    &pnp)) <= 0 || sdp_hid_restore(buf, (size_t)len, &h) != 0) {
		log_msg(LOG_WARNING, "a Classic HID device without its "
		    "record");
		return;
	}
	name = v->rec.alias_len > 0 ? v->rec.alias : v->rec.name;
	name_len = v->rec.alias_len > 0 ? v->rec.alias_len : v->rec.name_len;
	device_id(v, 0, id);
	if ((error = hid_attach_map(d->hid, v->num, id, name, name_len, 0,
	    h.descriptor, h.descriptor_len, pnp.present && pnp.source == 2,
	    pnp.vendor, pnp.product, pnp.version)) != 0)
		log_msg(LOG_WARNING, "no input device: %s", strerror(error));
	abilities_seen(d, v, hid_abilities(h.descriptor, h.descriptor_len));
	explicit_bzero(buf, sizeof(buf));
}

/* --- The words that describe a device --- */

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

/* --- Calls --- */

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

/*
 * A paired Classic device connected by the Classic engine (G7b part 4c);
 * req 0: by the daemon, after a pairing, with nobody to answer.
 */
int
daemon_classic_connect_now(struct daemon *d, uint32_t req, struct dev *v)
{
	struct ereq *r;
	int error;

	if (d->classic == NULL || !d->classic_ready) {
		if (req != 0)
			daemon_reply(d, req, ENXIO);
		return (0);
	}
	if ((r = ereq_new(d, E_CONNECT)) == NULL)
		return (ENOMEM);
	r->req = req;
	r->dev = v->num;
	if ((error = classic_connect(d->classic, r->num, v->num,
	    v->rec.addr)) != 0)
		r->used = false;
	return (error);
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
		daemon_reply(d, req, ENOENT);
		return (0);
	}
	if (!d->on) {
		daemon_reply(d, req, ENETDOWN);
		return (0);
	}
	if (v->held) {
		v->held = v->drop = false;
		reconnect(d);
	}
	if (d->le == NULL) {
		daemon_reply(d, req, ENXIO);
		return (0);
	}
	if (d->p.active && d->p.num == v->num) {
		daemon_reply(d, req, EBUSY);
		return (0);
	}
	if (v->connected && (v->secured || !v->known)) {
		daemon_reply(d, req, 0);
		return (0);
	}
	if (v->known && v->rec.transport == DEVICE_STORE_CLASSIC)
		return (daemon_classic_connect_now(d, req, v));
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

int
daemon_disconnect(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE])
{
	struct ereq *r;
	struct dev *v;
	int i;

	if ((v = by_id(d, id)) == NULL || (!v->known && !v->seen_le)) {
		daemon_reply(d, req, ENOENT);
		return (0);
	}
	/* Classic (G7b part 4c): the engine ends it, or gives it up. */
	if (v->known && v->rec.transport == DEVICE_STORE_CLASSIC) {
		if (d->classic != NULL &&
		    (r = ereq_new(d, E_DISCONNECT)) != NULL) {
			r->dev = v->num;
			if (classic_disconnect(d->classic, r->num,
			    v->num) != 0)
				r->used = false;
		}
		daemon_reply(d, req, 0);
		return (0);
	}
	/* A connect still waiting ends first, cancelled. */
	for (i = 0; i < EREQS_MAX && d->le != NULL; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_CONNECT &&
		    d->ereqs[i].dev == v->num)
			(void)le_cancel(d->le, d->ereqs[i].num);
	if (!v->known) {
		/*
		 * Not on the reconnect list: its link is ended at once.  The
		 * answer finds v by r->dev, and marks its link down (K382).
		 */
		if (v->connected && (r = ereq_new(d, E_DISCONNECT)) != NULL) {
			r->dev = v->num;
			if (le_disconnect(d->le, r->num, v->num) != 0)
				r->used = false;
		}
		if (v->found_until == 0)
			v->found_until = NOW() + DAEMON_FOUND_KEEP;
		daemon_reply(d, req, 0);
		return (0);
	}
	v->held = true;
	v->drop = true;
	reconnect(d);		/* the link ends once the list is set */
	daemon_reply(d, req, 0);
	return (0);
}

/*
 * A known device forgotten: by a client, or (unplugged) because it sent
 * VIRTUAL_CABLE_UNPLUG and its channels are closed already (G7d, HIDP
 * 3.1.2.2.3).  v is freed.  0, or errno if the store kept it.
 */
int
forget_dev(struct daemon *d, struct dev *v, bool unplugged)
{
	struct ereq *r;

	if (device_store_forget(d->dirfd, v->rec.id) != 0)
		return (errno);
	hid_remove(d->hid, v->num);
	if (d->le != NULL)
		(void)le_cache_set(d->le, v->num, NULL, 0);
	/* A forgotten device keeps no link (store.md, section 6). */
	if (v->rec.transport == DEVICE_STORE_CLASSIC) {
		if (d->classic != NULL) {	/* G7b part 4c */
			(void)classic_sdp_set(d->classic, v->num, NULL, NULL, 0,
			    NULL);
			/* Unplugged from us too, if it has a Virtual Cable */
			if (unplugged)
				;
			else if ((r = ereq_new(d, E_DISCONNECT)) == NULL)
				log_msg(LOG_ERR, "link not let go: too many "
				    "requests");
			else if (classic_unplug(d->classic, r->num,
			    v->num) != 0)
				r->used = false;
		}
	} else if (d->le == NULL)
		;		/* no adapter, no link */
	else if ((r = ereq_new(d, E_DISCONNECT)) == NULL)
		log_msg(LOG_ERR, "link not let go: too many requests");
	else if (le_disconnect(d->le, r->num, v->num) != 0)
		r->used = false;
	tell_device(d, v, true, DAEMON_W_NONE);
	dev_free(v);
	reconnect(d);
	/* its link key no longer answered */
	daemon_classic_keys_now(d);
	return (0);
}

int
daemon_forget(struct daemon *d, uint32_t req,
    const uint8_t id[DAEMON_ID_SIZE])
{
	struct dev *v;

	if ((v = by_id(d, id)) == NULL || !v->known) {
		daemon_reply(d, req, ENOENT);
		return (0);
	}
	if (d->p.active && d->p.num == v->num) {
		daemon_reply(d, req, EBUSY);
		return (0);
	}
	daemon_reply(d, req, forget_dev(d, v, false));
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
		daemon_reply(d, req, ENOENT);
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
		daemon_reply(d, req, error);
		return (0);
	}
	v->rec = r;
	explicit_bzero(&r, sizeof(r));
	if (reconnect_on != -1)
		v->reconnect_pending = false;	/* the user's choice (F8) */
	if (changed)
		reconnect(d);	/* an open link stays (settings.md) */
	tell_device(d, v, false, DAEMON_W_NONE);
	daemon_reply(d, req, 0);
	return (0);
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
