/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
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
 * The HOGP Report Host of hogp.h.  "HOGP" is the Bluetooth SIG's HID over
 * GATT Profile v1.2, "HIDS" its HID Service v1.1.
 *
 * Setup runs in phases.  Each phase starts its GATT procedures at once
 * (gatt.c queues them) and counts them; when the last one completes the
 * next phase starts.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/fnv_hash.h>	/* public domain, Peter Wemm */
#include <stdlib.h>
#include <string.h>

#include "gatt.h"
#include "hogp.h"

/* UUIDs, Assigned Numbers */
#define	UUID_HID_SERVICE		0x1812
#define	UUID_DEVICE_INFORMATION		0x180a
#define	UUID_BATTERY_SERVICE		0x180f
#define	UUID_BATTERY_LEVEL		0x2a19	/* Assigned Numbers */
#define	UUID_REPORT			0x2a4d
#define	UUID_REPORT_MAP			0x2a4b
#define	UUID_HID_INFORMATION		0x2a4a
#define	UUID_PNP_ID			0x2a50
#define	UUID_REPORT_REFERENCE		0x2908
#define	UUID_EXTERNAL_REPORT_REFERENCE	0x2907
#define	UUID_GATT_SERVICE		0x1801
#define	UUID_SERVICE_CHANGED		0x2a05	/* Core Vol 3 Part G 7.1 */
#define	UUID_DATABASE_HASH		0x2b2a	/* Part G 7.3 */
#define	HASH_SIZE			16	/* uint128, Table 7.8 */

#define	MAX_CHARS	64
#define	MAX_EXT_REFS	8

enum svc_kind { SVC_HID, SVC_DIS, SVC_BATTERY, SVC_GATT };

enum phase {
	PH_IDLE,
	PH_CHECK,		/* from a cache: its Database Hash */
	PH_SERVICES,
	PH_CHARACTERISTICS,
	PH_DESCRIPTORS,
	PH_READS,
	PH_NOTIFICATIONS,
	PH_DONE,
};

/* One HID Service */
struct hhid {
	struct hogp		*h;
	int			 index;
	uint16_t		 map_vh, map_end, info_vh;
	uint16_t		 ext_refs[MAX_EXT_REFS];
	int			 next_refs;
	uint8_t			*map;
	struct hogp_service	 info;
};

struct hsvc {
	struct hogp	*h;
	enum svc_kind	 kind;
	uint16_t	 start, end;
	int		 first_char;	/* index of its first in chars[] */
	struct hhid	*hid;		/* SVC_HID only */
};

struct hchar {
	uint16_t	 decl, vh, end;
	uint8_t		 props;
	uint16_t	 uuid;		/* 0 for 128-bit UUIDs */
	enum svc_kind	 kind;
	struct hhid	*hid;		/* SVC_HID only */
};

struct hreport {
	struct hhid	*hid;
	uint16_t	 vh, end;
	uint16_t	 cccd, ref;
	uint8_t		 props;
	uint8_t		 id, type;
	int		 usable;	/* its Report Reference was read */
	struct gatt_sub	*sub;		/* its notifications, once enabled */
};

struct hogp {
	struct gatt_client	*gc;
	const struct hogp_ops	*ops;
	void			*arg;
	enum phase		 phase;
	enum phase		 ended_in;	/* where setup ended */
	int			 pending;
	int			 error;

	struct hsvc		 svcs[HOGP_MAX_SERVICES];
	int			 nsvcs;
	struct hhid		 hids[HOGP_MAX_SERVICES];
	int			 nhids;		/* kept: indexes 0 to nhids-1 */
	struct hchar		 chars[MAX_CHARS];
	int			 nchars;
	struct hreport		 reports[HOGP_MAX_REPORTS];
	int			 nreports;
	uint16_t		 pnp_vh;
	struct hogp_info	 info;

	/* Battery Level of the first Battery Service (task F6a, D167) */
	uint16_t		 bat_vh, bat_cccd;
	uint8_t			 bat_props;
	struct gatt_sub		*bat_sub;

	/* The GATT service (Part G 7) and the cache (D147) */
	uint16_t		 sc_vh, sc_cccd, hash_vh;
	int			 have_hash;
	uint8_t			 hash[HASH_SIZE];
	struct gatt_sub		*sc_sub;
	int			 from_cache;	/* this setup was not discovery */
	int			 stale;		/* Service Changed came */
	int			 v_pending, v_differs, v_broken;	/* verify */
	hogp_verify_cb		*v_cb;
	void			*v_arg;
};

static void	next_phase(struct hogp *h);

struct hogp *
hogp_new(struct gatt_client *gc, const struct hogp_ops *ops, void *arg)
{
	struct hogp *h;
	int i;

	if ((h = calloc(1, sizeof(*h))) == NULL)
		return (NULL);
	h->gc = gc;
	h->ops = ops;
	h->arg = arg;
	for (i = 0; i < HOGP_MAX_SERVICES; i++) {
		h->hids[i].h = h;
		h->hids[i].index = i;
	}
	return (h);
}

void
hogp_free(struct hogp *h)
{
	int i;

	if (h == NULL)
		return;
	for (i = 0; i < h->nreports; i++)
		gatt_unsubscribe(h->gc, h->reports[i].sub);
	gatt_unsubscribe(h->gc, h->sc_sub);
	gatt_unsubscribe(h->gc, h->bat_sub);
	for (i = 0; i < h->nhids; i++)
		free(h->hids[i].map);
	free(h);
}

int
hogp_discovered(const struct hogp *h)
{

	return (h->phase == PH_DONE && !h->from_cache);
}

const struct hogp_info *
hogp_info(const struct hogp *h)
{

	return (&h->info);
}

const char *
hogp_phase(const struct hogp *h)
{
	static const char *const names[] = {
		[PH_IDLE] = "start", [PH_CHECK] = "check",
		[PH_SERVICES] = "services",
		[PH_CHARACTERISTICS] = "characteristics",
		[PH_DESCRIPTORS] = "descriptors", [PH_READS] = "reads",
		[PH_NOTIFICATIONS] = "notifications", [PH_DONE] = "done",
	};

	return (names[h->ended_in]);
}

const struct hogp_service *
hogp_service(const struct hogp *h, int index)
{

	if (index < 0 || index >= h->nhids)
		return (NULL);
	return (&h->hids[index].info);
}

static void	rediscover(struct hogp *h);

static void
finish(struct hogp *h, int error)
{

	/* Service Changed during setup: what was found may be void. */
	if (h->stale && error == 0) {
		rediscover(h);
		return;
	}
	h->ended_in = h->phase;
	h->phase = PH_DONE;
	h->ops->ready(h->arg, error);
}

/* A procedure of the current phase ended. */
static void
done(struct hogp *h, int error)
{

	if (error != 0 && h->error == 0)
		h->error = error;
	if (--h->pending == 0)
		next_phase(h);
}

static void
on_done(void *arg, int error)
{

	done(arg, error);
}

/*
 * Start a procedure, counted before it starts: gatt.c may complete it
 * before returning (a send error, a characteristic with no descriptors).
 * The phase's own hold on the count (see next_phase) keeps such an early
 * completion from ending the phase.
 */
#define	START(h, call) do {						\
	(h)->pending++;							\
	if ((call) != 0) {						\
		(h)->pending--;						\
		if ((h)->error == 0)					\
			(h)->error = GATT_ERR_CLOSED;			\
	}								\
} while (0)

/* --- Phase 1: services (HOGP 4.5.1-4.5.3) --- */

static void
on_service(void *arg, uint16_t start, uint16_t end,
    const struct gatt_uuid *uuid)
{
	struct hogp *h = arg;
	struct hsvc *s;
	uint16_t u;

	if (!gatt_uuid_get16(uuid, &u))
		return;
	if (u == UUID_HID_SERVICE)
		h->info.nservices++;
	if (u == UUID_BATTERY_SERVICE)
		h->info.have_battery = 1;
	if (h->nsvcs == HOGP_MAX_SERVICES)
		return;
	if (u == UUID_GATT_SERVICE) {
		s = &h->svcs[h->nsvcs++];
		s->h = h;
		s->kind = SVC_GATT;
		s->start = start;
		s->end = end;
		s->hid = NULL;
		return;
	}
	/*
	 * Services arrive in handle order, so a HID Service's index is the
	 * number found before it.  Once one is left out for lack of room,
	 * those after it are too, so that no index is skipped.
	 */
	if (u == UUID_HID_SERVICE && h->nhids != h->info.nservices - 1)
		return;
	switch (u) {
	case UUID_HID_SERVICE:
	case UUID_DEVICE_INFORMATION:
	case UUID_BATTERY_SERVICE:
		s = &h->svcs[h->nsvcs++];
		s->h = h;
		s->kind = u == UUID_HID_SERVICE ? SVC_HID :
		    u == UUID_DEVICE_INFORMATION ? SVC_DIS : SVC_BATTERY;
		s->start = start;
		s->end = end;
		s->hid = u == UUID_HID_SERVICE ? &h->hids[h->nhids++] : NULL;
		break;
	}
}

static void
start_discovery(struct hogp *h)
{

	h->from_cache = 0;
	h->phase = PH_SERVICES;
	h->pending = 1;			/* held until everything is started */
	START(h, gatt_discover_services(h->gc, on_service, on_done, h));
	done(h, 0);
}

int
hogp_start(struct hogp *h)
{

	if (h->phase != PH_IDLE)
		return (-1);
	start_discovery(h);
	return (0);
}

/* --- Phase 2: characteristics (HOGP 4.6.1-4.6.3) --- */

static void
on_char(void *arg, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *uuid)
{
	struct hsvc *s = arg;
	struct hogp *h = s->h;
	struct hchar *c;
	uint16_t u;

	if (h->nchars == MAX_CHARS)
		return;
	/*
	 * gatt.c runs the discoveries one after another, so a service's
	 * characteristics arrive together.  The previous characteristic of
	 * the same service ends before this declaration.
	 */
	if (s->first_char < 0)
		s->first_char = h->nchars;
	else
		h->chars[h->nchars - 1].end = decl - 1;
	c = &h->chars[h->nchars++];
	c->decl = decl;
	c->vh = vh;
	c->end = s->end;
	c->props = props;
	c->uuid = gatt_uuid_get16(uuid, &u) ? u : 0;
	c->kind = s->kind;
	c->hid = s->hid;
}

static void
on_svc_done(void *arg, int error)
{
	struct hsvc *s = arg;

	done(s->h, error);
}

static void
start_characteristics(struct hogp *h)
{
	struct hsvc *s;
	int i;

	for (i = 0; i < h->nsvcs; i++) {
		s = &h->svcs[i];
		s->first_char = -1;
		START(h, gatt_discover_characteristics(h->gc, s->start,
		    s->end, on_char, on_svc_done, s));
	}
}

/* --- Phase 3: descriptors --- */

static void
on_report_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct hreport *r = arg;

	if (gatt_uuid_is16(uuid, GATT_UUID_CCC))
		r->cccd = handle;
	else if (gatt_uuid_is16(uuid, UUID_REPORT_REFERENCE))
		r->ref = handle;
}

static void
on_report_done(void *arg, int error)
{
	struct hreport *r = arg;

	done(r->hid->h, error);
}

static void
on_map_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct hhid *hid = arg;

	if (gatt_uuid_is16(uuid, UUID_EXTERNAL_REPORT_REFERENCE) &&
	    hid->next_refs < MAX_EXT_REFS)
		hid->ext_refs[hid->next_refs++] = handle;
}

static void
on_hid_done(void *arg, int error)
{
	struct hhid *hid = arg;

	done(hid->h, error);
}

static void
on_sc_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct hogp *h = arg;

	if (gatt_uuid_is16(uuid, GATT_UUID_CCC))
		h->sc_cccd = handle;
}

static void
on_bat_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct hogp *h = arg;

	if (gatt_uuid_is16(uuid, GATT_UUID_CCC) && h->bat_cccd == 0)
		h->bat_cccd = handle;
}

/* The battery's procedures: a device that refuses them still works. */
static void
on_bat_done(void *arg, int error)
{

	done(arg, error < 0 ? error : 0);
}

static void
start_descriptors(struct hogp *h)
{
	struct hchar *c;
	struct hreport *r;
	struct hhid *hid;
	int i;

	for (i = 0; i < h->nchars; i++) {
		c = &h->chars[i];
		if (c->kind == SVC_GATT && c->uuid == UUID_SERVICE_CHANGED &&
		    h->sc_vh == 0) {
			h->sc_vh = c->vh;
			START(h, gatt_discover_descriptors(h->gc, c->vh + 1,
			    c->end, on_sc_desc, on_done, h));
			continue;
		}
		if (c->kind == SVC_GATT && c->uuid == UUID_DATABASE_HASH) {
			h->hash_vh = c->vh;
			continue;
		}
		if (c->kind == SVC_DIS && c->uuid == UUID_PNP_ID) {
			h->pnp_vh = c->vh;
			continue;
		}
		/* BAS 3.1: the first Battery Service's only, D167 */
		if (c->kind == SVC_BATTERY && c->uuid == UUID_BATTERY_LEVEL &&
		    h->bat_vh == 0) {
			h->bat_vh = c->vh;
			h->bat_props = c->props;
			if (c->props & GATT_PROP_NOTIFY)
				START(h, gatt_discover_descriptors(h->gc,
				    c->vh + 1, c->end, on_bat_desc,
				    on_bat_done, h));
			continue;
		}
		if (c->kind != SVC_HID)
			continue;
		if (c->uuid == UUID_REPORT && h->nreports < HOGP_MAX_REPORTS) {
			r = &h->reports[h->nreports++];
			r->hid = c->hid;
			r->vh = c->vh;
			r->end = c->end;
			r->props = c->props;
		} else if (c->uuid == UUID_REPORT_MAP) {
			c->hid->map_vh = c->vh;
			c->hid->map_end = c->end;
		} else if (c->uuid == UUID_HID_INFORMATION)
			c->hid->info_vh = c->vh;
	}

	/* HOGP 4.6.1.2: each Report's CCC and Report Reference */
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		START(h, gatt_discover_descriptors(h->gc, r->vh + 1, r->end,
		    on_report_desc, on_report_done, r));
	}
	/* HOGP 4.6.1.1: each Report Map's External Report References */
	for (i = 0; i < h->nhids; i++) {
		hid = &h->hids[i];
		if (hid->map_vh != 0)
			START(h, gatt_discover_descriptors(h->gc,
			    hid->map_vh + 1, hid->map_end, on_map_desc,
			    on_hid_done, hid));
	}
}

/* --- Phase 4: reads --- */

static void
on_ref(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hreport *r = arg;

	/* HIDS Table 2.7; a report without one cannot be routed */
	if (error == 0 && len == 2 && v[1] >= HOGP_REPORT_INPUT &&
	    v[1] <= HOGP_REPORT_FEATURE) {
		r->id = v[0];
		r->type = v[1];
		r->usable = 1;
	}
	done(r->hid->h, 0);
}

static void
on_info(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hhid *hid = arg;

	/* HIDS Table 2.16 */
	if (error == 0 && len >= 4) {
		hid->info.bcd_hid = le16dec(&v[0]);
		hid->info.country_code = v[2];
		hid->info.flags = v[3];
	}
	done(hid->h, 0);
}

static void
on_pnp(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	/*
	 * PnP ID (Device Information Service): source, vendor, product,
	 * version.
	 */
	if (error == 0 && len >= 7) {
		h->info.have_pnp = 1;
		h->info.vendor_id_source = v[0];
		h->info.vendor_id = le16dec(&v[1]);
		h->info.product_id = le16dec(&v[3]);
		h->info.version = le16dec(&v[5]);
	}
	done(h, 0);
}

static void
on_ext_ref(void *arg, int error __unused, const uint8_t *v __unused,
    size_t len __unused)
{
	struct hhid *hid = arg;

	/* Read as HOGP 4.7 asks; reports in other services are not used. */
	done(hid->h, 0);
}

static void
on_map(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hhid *hid = arg;

	/*
	 * A device's refusal (an ATT error, above 0) leaves only this
	 * service without a map, and so unusable; the end of the bearer
	 * (below 0) ends setup.
	 */
	if (error == 0 && len > 0 && (hid->map = malloc(len)) != NULL) {
		memcpy(hid->map, v, len);
		hid->info.report_map = hid->map;
		hid->info.report_map_len = len;
	}
	done(hid->h, error < 0 ? error : 0);
}

/* The Database Hash, if the device has one (Part G 7.3). */
static void
on_hash(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	if (error == 0 && len == HASH_SIZE) {
		memcpy(h->hash, v, HASH_SIZE);
		h->have_hash = 1;
	}
	done(h, error < 0 ? error : 0);
}

static void
start_reads(struct hogp *h)
{
	struct hreport *r;
	struct hhid *hid;
	int i, j;

	/* Part G 7.3: always by its UUID, over the whole range */
	if (h->hash_vh != 0)
		START(h, gatt_read_uuid(h->gc, 0x0001, 0xffff,
		    UUID_DATABASE_HASH, on_hash, h));
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (r->ref != 0)
			START(h, gatt_read(h->gc, r->ref, on_ref, r));
	}
	if (h->pnp_vh != 0)
		START(h, gatt_read(h->gc, h->pnp_vh, on_pnp, h));
	for (i = 0; i < h->nhids; i++) {
		hid = &h->hids[i];
		if (hid->info_vh != 0)
			START(h, gatt_read(h->gc, hid->info_vh, on_info, hid));
		for (j = 0; j < hid->next_refs; j++)
			START(h, gatt_read(h->gc, hid->ext_refs[j], on_ext_ref,
			    hid));
		if (hid->map_vh != 0)
			START(h, gatt_read(h->gc, hid->map_vh, on_map, hid));
	}
}

/* --- Phase 5: notifications (HOGP 4.8) --- */

static void	on_report(void *arg, uint16_t handle, const uint8_t *value,
		    size_t len, int indication);

/*
 * Service Changed (Part G 2.5.2): what was found is void.  During setup
 * the setup ends first; afterwards the device is found again at once,
 * and ready() is called again.
 */
static void
on_changed(void *arg, uint16_t start __unused, uint16_t end __unused)
{
	struct hogp *h = arg;

	h->stale = 1;
	if (h->phase == PH_DONE && h->ended_in == PH_NOTIFICATIONS)
		rediscover(h);
}

/*
 * The end of a procedure not waited for (task S1, D198): the Service
 * Changed and Battery Level CCC writes.  A device that refuses one still
 * works, and a closed link ends the connection anyway.  It may end after
 * ready(), even after rediscover(), so it never touches the count.
 */
static void
on_late_done(void *arg __unused, int error __unused)
{
}

/* GSS 3.30: one uint8, 0 to 100; other values are reserved. */
static void
battery_value(struct hogp *h, const uint8_t *v, size_t len)
{

	if (len == 1 && v[0] <= 100 && h->ops->battery != NULL)
		h->ops->battery(h->arg, v[0]);
}

static void
on_bat_read(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	/* Not waited for either: no done() (task S1) */
	if (error == 0)
		battery_value(h, v, len);
}

static void
on_bat_notify(void *arg, uint16_t handle __unused, const uint8_t *v,
    size_t len, int indication __unused)
{

	battery_value(arg, v, len);
}

/*
 * The Battery Level, read at every setup, from the cache too, and
 * notified if the device can (BAS 3.1.1).  Not counted: see
 * start_notifications().
 */
static void
start_battery(struct hogp *h)
{

	if (h->bat_vh == 0 || h->ops->battery == NULL)
		return;
	if (h->bat_props & GATT_PROP_READ)
		(void)gatt_read(h->gc, h->bat_vh, on_bat_read, h);
	if ((h->bat_props & GATT_PROP_NOTIFY) && h->bat_cccd != 0 &&
	    h->bat_sub == NULL)
		h->bat_sub = gatt_subscribe(h->gc, h->bat_vh, h->bat_cccd,
		    GATT_CCC_NOTIFY, on_bat_notify, h, on_late_done, h);
}

/*
 * Enable the Input Reports of every service that has a Report Map.  A
 * service without one, or without an Input Report, is left out, and the
 * device is used if any service is left.
 *
 * Then the Service Changed watch and the battery, queued after the Input
 * Reports and not counted, so that ready() waits only for the Input
 * Reports: ATT has one request outstanding at a time (Core Vol 3 Part F
 * 3.3.2), and each would cost a round trip (task S1, D198).  The watch is
 * still in place before any answer can arrive, since nothing is received
 * until this returns.
 */
static void
start_notifications(struct hogp *h)
{
	struct hreport *r;
	struct hhid *hid;
	int i, usable = 0;

	for (i = 0; i < h->nhids; i++)
		h->hids[i].info.ninput = h->hids[i].info.noutput =
		    h->hids[i].info.usable = 0;
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		hid = r->hid;
		if (!r->usable || hid->map == NULL)
			continue;
		if (r->type == HOGP_REPORT_OUTPUT)
			hid->info.noutput++;
		if (r->type != HOGP_REPORT_INPUT || r->cccd == 0)
			continue;
		hid->info.ninput++;
		hid->info.usable = 1;
		usable = 1;
		/* Counted first, as in START: the CCC write may end at once. */
		h->pending++;
		r->sub = gatt_subscribe(h->gc, r->vh, r->cccd, GATT_CCC_NOTIFY,
		    on_report, r, on_done, h);
		if (r->sub == NULL) {
			h->pending--;
			if (h->error == 0)
				h->error = GATT_ERR_CLOSED;
		}
	}
	if (h->sc_vh != 0 && h->sc_cccd != 0 && h->sc_sub == NULL)
		h->sc_sub = gatt_watch_changed(h->gc, h->sc_vh, h->sc_cccd,
		    on_changed, h, on_late_done, h);
	start_battery(h);
	if (!usable && h->error == 0)
		h->error = HOGP_ERR_NO_REPORTS;
}

static void
next_phase(struct hogp *h)
{

	if (h->error != 0) {
		finish(h, h->error);
		return;
	}
	/*
	 * Service Changed, or a cache whose hash differs: nothing more is
	 * asked of handles that may be void (Part G 2.5.2).
	 */
	if (h->stale) {
		rediscover(h);
		return;
	}
	/* Hold the count at 1 while starting, so nothing ends the phase */
	h->pending = 1;
	switch (h->phase) {
	case PH_CHECK:
		h->phase = PH_NOTIFICATIONS;
		start_notifications(h);
		break;
	case PH_SERVICES:
		if (h->info.nservices == 0) {
			finish(h, HOGP_ERR_NO_HID_SERVICE);
			return;
		}
		h->phase = PH_CHARACTERISTICS;
		start_characteristics(h);
		break;
	case PH_CHARACTERISTICS:
		h->phase = PH_DESCRIPTORS;
		start_descriptors(h);
		break;
	case PH_DESCRIPTORS:
		h->phase = PH_READS;
		start_reads(h);
		break;
	case PH_READS:
		h->phase = PH_NOTIFICATIONS;
		start_notifications(h);
		break;
	case PH_NOTIFICATIONS:
		finish(h, 0);
		return;
	default:
		return;
	}
	done(h, 0);
}

/* --- Reports --- */

/*
 * A notification of one of the Input Reports subscribed to above.  Other
 * handles, Boot reports among them, reach no subscriber here and are
 * ignored (HOGP 4.14).
 */
static void
on_report(void *arg, uint16_t handle __unused, const uint8_t *value,
    size_t len, int indication __unused)
{
	uint8_t report[1 + GATT_MAX_VALUE];
	struct hreport *r = arg;
	struct hogp *h = r->hid->h;
	size_t n;

	/* HOGP 4.8.1: the Report ID goes in front, if there is one */
	n = 0;
	if (r->id != 0)
		report[n++] = r->id;
	len = MIN(len, (size_t)GATT_MAX_VALUE);
	memcpy(&report[n], value, len);
	h->ops->input(h->arg, r->hid->index, report, n + len);
}

int
hogp_output(struct hogp *h, int index, const uint8_t *report, size_t len)
{
	struct hreport *r, *out = NULL;
	struct hhid *hid;
	const uint8_t *data;
	int i, with_ids = 0;

	if (index < 0 || index >= h->nhids || len < 1)
		return (-1);
	hid = &h->hids[index];
	if (!hid->info.usable)
		return (-1);
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (r->hid == hid && r->usable &&
		    r->type == HOGP_REPORT_OUTPUT && r->id != 0)
			with_ids = 1;
	}
	/* HOGP 4.8.1: the Report ID is removed before sending */
	data = with_ids ? report + 1 : report;
	len -= with_ids ? 1 : 0;
	for (i = 0; i < h->nreports && out == NULL; i++) {
		r = &h->reports[i];
		if (r->hid == hid && r->usable &&
		    r->type == HOGP_REPORT_OUTPUT &&
		    (!with_ids || r->id == report[0]))
			out = r;
	}
	if (out == NULL)
		return (-1);
	/* HIDS Table 2.5: Write Without Response is Data Output */
	if (out->props & GATT_PROP_WRITE_NO_RSP)
		return (gatt_write_cmd(h->gc, out->vh, data, len));
	return (gatt_write(h->gc, out->vh, data, len, NULL, NULL));
}

/* --- Finding the device again, and the cache (task F4b, D147) --- */

/* Back to nothing found, keeping the Service Changed watch. */
static void
reset(struct hogp *h)
{
	int i;

	for (i = 0; i < h->nreports; i++)
		gatt_forget(h->gc, h->reports[i].sub);
	gatt_forget(h->gc, h->bat_sub);
	h->bat_sub = NULL;
	h->bat_vh = h->bat_cccd = 0;
	h->bat_props = 0;
	for (i = 0; i < h->nhids; i++)
		free(h->hids[i].map);
	memset(h->svcs, 0, sizeof(h->svcs));
	memset(h->chars, 0, sizeof(h->chars));
	memset(h->reports, 0, sizeof(h->reports));
	for (i = 0; i < HOGP_MAX_SERVICES; i++) {
		memset(&h->hids[i], 0, sizeof(h->hids[i]));
		h->hids[i].h = h;
		h->hids[i].index = i;
	}
	h->nsvcs = h->nhids = h->nchars = h->nreports = 0;
	h->pnp_vh = h->hash_vh = 0;
	h->have_hash = 0;
	memset(&h->info, 0, sizeof(h->info));
	h->error = 0;
	h->stale = 0;
}

static void
rediscover(struct hogp *h)
{

	reset(h);
	start_discovery(h);
}

/*
 * The cache, little-endian: "BTHC", version 2, flags (bit 0: a hash),
 * the hash, the Service Changed value and CCC handles, nservices,
 * have_battery, the PnP ID (have, source, vendor, product, version);
 * the Battery Level's value and CCC handles and properties (version 2,
 * task F6a);
 * nhids, and for each: bcdHID, country, flags, the Report Map's value
 * handle, length and bytes; nreports, and for each usable one: its
 * service, value handle, CCC handle, Report Reference handle,
 * properties, Report ID and type; then FNV-1 of all before it.  Read
 * back only if every part holds.
 */
#define	CACHE_MAGIC	"BTHC"
#define	CACHE_VERSION	2	/* 1: before task F6a */

struct cbuf {
	uint8_t		*p;
	size_t		 size, len;
	int		 bad;
};

static void
put(struct cbuf *b, const void *v, size_t n)
{

	if (b->bad || n > b->size - b->len) {
		b->bad = 1;
		return;
	}
	memcpy(b->p + b->len, v, n);
	b->len += n;
}

static void
put8(struct cbuf *b, uint8_t v)
{

	put(b, &v, 1);
}

static void
put16(struct cbuf *b, uint16_t v)
{
	uint8_t e[2];

	le16enc(e, v);
	put(b, e, 2);
}

size_t
hogp_cache(const struct hogp *h, uint8_t *buf, size_t size)
{
	struct cbuf b = { buf, size, 0, 0 };
	const struct hreport *r;
	const struct hhid *hid;
	uint8_t sum[4];
	int i, n;

	if (!hogp_discovered(h))
		return (0);
	put(&b, CACHE_MAGIC, 4);
	put8(&b, CACHE_VERSION);
	put8(&b, h->have_hash ? 1 : 0);
	put(&b, h->hash, HASH_SIZE);
	put16(&b, h->sc_vh);
	put16(&b, h->sc_cccd);
	put8(&b, (uint8_t)MIN(h->info.nservices, 255));
	put8(&b, h->info.have_battery ? 1 : 0);
	put8(&b, h->info.have_pnp ? 1 : 0);
	put8(&b, h->info.vendor_id_source);
	put16(&b, h->info.vendor_id);
	put16(&b, h->info.product_id);
	put16(&b, h->info.version);
	put16(&b, h->bat_vh);
	put16(&b, h->bat_cccd);
	put8(&b, h->bat_props);
	put8(&b, (uint8_t)h->nhids);
	for (i = 0; i < h->nhids; i++) {
		hid = &h->hids[i];
		put16(&b, hid->info.bcd_hid);
		put8(&b, hid->info.country_code);
		put8(&b, hid->info.flags);
		put16(&b, hid->map_vh);
		put16(&b, hid->map != NULL ?
		    (uint16_t)hid->info.report_map_len : 0);
		if (hid->map != NULL)
			put(&b, hid->map, hid->info.report_map_len);
	}
	for (i = n = 0; i < h->nreports; i++)
		n += h->reports[i].usable ? 1 : 0;
	put8(&b, (uint8_t)n);
	for (i = 0; i < h->nreports; i++) {
		r = &h->reports[i];
		if (!r->usable)
			continue;
		put8(&b, (uint8_t)r->hid->index);
		put16(&b, r->vh);
		put16(&b, r->cccd);
		put16(&b, r->ref);
		put8(&b, r->props);
		put8(&b, r->id);
		put8(&b, r->type);
	}
	if (b.bad)
		return (0);
	le32enc(sum, fnv_32_buf(buf, b.len, FNV1_32_INIT));
	put(&b, sum, 4);
	return (b.bad ? 0 : b.len);
}

struct cread {
	const uint8_t	*p;
	size_t		 len, pos;
	int		 bad;
};

static const uint8_t *
take(struct cread *c, size_t n)
{
	const uint8_t *v;

	if (c->bad || n > c->len - c->pos) {
		c->bad = 1;
		return (NULL);
	}
	v = c->p + c->pos;
	c->pos += n;
	return (v);
}

static uint8_t
take8(struct cread *c)
{
	const uint8_t *v = take(c, 1);

	return (v != NULL ? v[0] : 0);
}

static uint16_t
take16(struct cread *c)
{
	const uint8_t *v = take(c, 2);

	return (v != NULL ? le16dec(v) : 0);
}

/* Fills h from a cache, or returns -1 leaving h as it was found. */
static int
load(struct hogp *h, const uint8_t *cache, size_t len)
{
	struct cread c = { cache, len, 0, 0 };
	struct hreport *r;
	struct hhid *hid;
	const uint8_t *v;
	uint16_t ml;
	int i, n, flags;

	if (len < 4 + 4 || le32dec(cache + len - 4) !=
	    fnv_32_buf(cache, len - 4, FNV1_32_INIT))
		return (-1);
	c.len = len - 4;
	if ((v = take(&c, 4)) == NULL || memcmp(v, CACHE_MAGIC, 4) != 0 ||
	    take8(&c) != CACHE_VERSION)
		return (-1);
	flags = take8(&c);
	if ((v = take(&c, HASH_SIZE)) == NULL || (flags & ~1) != 0)
		return (-1);
	h->have_hash = flags & 1;
	memcpy(h->hash, v, HASH_SIZE);
	h->sc_vh = take16(&c);
	h->sc_cccd = take16(&c);
	h->info.nservices = take8(&c);
	h->info.have_battery = take8(&c) != 0;
	h->info.have_pnp = take8(&c) != 0;
	h->info.vendor_id_source = take8(&c);
	h->info.vendor_id = take16(&c);
	h->info.product_id = take16(&c);
	h->info.version = take16(&c);
	h->bat_vh = take16(&c);
	h->bat_cccd = take16(&c);
	h->bat_props = take8(&c);
	n = take8(&c);
	if (c.bad || n < 1 || n > HOGP_MAX_SERVICES || n > h->info.nservices)
		goto bad;
	for (i = 0; i < n; i++) {
		hid = &h->hids[i];
		hid->info.bcd_hid = take16(&c);
		hid->info.country_code = take8(&c);
		hid->info.flags = take8(&c);
		hid->map_vh = take16(&c);
		ml = take16(&c);
		if (ml > GATT_MAX_VALUE || (v = take(&c, ml)) == NULL)
			goto bad;
		if (ml > 0) {
			if ((hid->map = malloc(ml)) == NULL)
				goto bad;
			memcpy(hid->map, v, ml);
			hid->info.report_map = hid->map;
			hid->info.report_map_len = ml;
		}
		h->nhids = i + 1;
	}
	n = take8(&c);
	if (c.bad || n > HOGP_MAX_REPORTS)
		goto bad;
	for (i = 0; i < n; i++) {
		r = &h->reports[i];
		if ((v = take(&c, 1)) == NULL || v[0] >= h->nhids)
			goto bad;
		r->hid = &h->hids[v[0]];
		r->vh = take16(&c);
		r->cccd = take16(&c);
		r->ref = take16(&c);
		r->props = take8(&c);
		r->id = take8(&c);
		r->type = take8(&c);
		r->usable = 1;
		h->nreports = i + 1;
		if (c.bad || r->vh == 0 || r->type < HOGP_REPORT_INPUT ||
		    r->type > HOGP_REPORT_FEATURE)
			goto bad;
	}
	if (c.pos != c.len)
		goto bad;
	return (0);
bad:
	reset(h);
	h->sc_vh = h->sc_cccd = 0;
	memset(h->hash, 0, sizeof(h->hash));
	return (-1);
}

/* The hash now, against the one the cache was made with. */
static void
on_check(void *arg, int error, const uint8_t *v, size_t len)
{
	struct hogp *h = arg;

	if (error < 0) {
		done(h, error);
		return;
	}
	if (error != 0 || len != HASH_SIZE ||
	    memcmp(v, h->hash, HASH_SIZE) != 0)
		h->stale = 1;		/* finish() discovers instead */
	done(h, 0);
}

int
hogp_start_cached(struct hogp *h, const uint8_t *cache, size_t len)
{

	if (h->phase != PH_IDLE || load(h, cache, len) != 0)
		return (-1);
	h->from_cache = 1;
	h->phase = PH_CHECK;
	h->pending = 1;
	if (h->have_hash)
		START(h, gatt_read_uuid(h->gc, 0x0001, 0xffff,
		    UUID_DATABASE_HASH, on_check, h));
	done(h, 0);
	return (0);
}

/*
 * The check of a setup from the cache (store.md section 5, D147): the
 * Database Hash leaves out the Report Map and Report References (K54),
 * so they are read again, once the device is in use.
 */
static void
verify_one(struct hogp *h)
{

	if (--h->v_pending > 0)
		return;
	if (!h->v_broken && h->v_differs && h->phase == PH_DONE) {
		h->v_cb(h->v_arg, 1);
		h->from_cache = 0;
		rediscover(h);
	} else
		h->v_cb(h->v_arg, 0);
}

static void
on_verify_map(void *arg, int error, const uint8_t *val, size_t len)
{
	struct hhid *hid = arg;

	if (error < 0)
		hid->h->v_broken = 1;
	else if (error != 0 || len != hid->info.report_map_len ||
	    memcmp(val, hid->map, len) != 0)
		hid->h->v_differs = 1;
	verify_one(hid->h);
}

static void
on_verify_ref(void *arg, int error, const uint8_t *val, size_t len)
{
	struct hreport *r = arg;

	if (error < 0)
		r->hid->h->v_broken = 1;
	else if (error != 0 || len != 2 || val[0] != r->id ||
	    val[1] != r->type)
		r->hid->h->v_differs = 1;
	verify_one(r->hid->h);
}

/* One read; a handle the cache lacks counts as a difference. */
static void
verify_read(struct hogp *h, uint16_t handle, gatt_read_cb *cb, void *what)
{

	if (handle == 0) {
		h->v_differs = 1;
		return;
	}
	h->v_pending++;
	if (gatt_read(h->gc, handle, cb, what) != 0) {
		h->v_pending--;
		h->v_broken = 1;
	}
}

int
hogp_verify(struct hogp *h, hogp_verify_cb *cb, void *arg)
{
	int i;

	if (h->phase != PH_DONE || !h->from_cache ||
	    h->ended_in != PH_NOTIFICATIONS || h->v_pending > 0)
		return (-1);
	h->v_cb = cb;
	h->v_arg = arg;
	h->v_differs = h->v_broken = 0;
	h->v_pending = 1;		/* held until all are started */
	for (i = 0; i < h->nhids; i++)
		if (h->hids[i].map != NULL)
			verify_read(h, h->hids[i].map_vh, on_verify_map,
			    &h->hids[i]);
	for (i = 0; i < h->nreports; i++)
		verify_read(h, h->reports[i].ref, on_verify_ref,
		    &h->reports[i]);
	verify_one(h);
	return (0);
}
