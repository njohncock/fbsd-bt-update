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
#include <stdlib.h>
#include <string.h>

#include "gatt.h"
#include "hogp.h"

/* UUIDs, Assigned Numbers */
#define	UUID_HID_SERVICE		0x1812
#define	UUID_DEVICE_INFORMATION		0x180a
#define	UUID_BATTERY_SERVICE		0x180f
#define	UUID_REPORT			0x2a4d
#define	UUID_REPORT_MAP			0x2a4b
#define	UUID_HID_INFORMATION		0x2a4a
#define	UUID_PNP_ID			0x2a50
#define	UUID_REPORT_REFERENCE		0x2908
#define	UUID_EXTERNAL_REPORT_REFERENCE	0x2907

#define	MAX_CHARS	64
#define	MAX_EXT_REFS	8

enum svc_kind { SVC_HID, SVC_DIS, SVC_BATTERY };

enum phase {
	PH_IDLE,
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
	for (i = 0; i < h->nhids; i++)
		free(h->hids[i].map);
	free(h);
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
		[PH_IDLE] = "start", [PH_SERVICES] = "services",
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

static void
finish(struct hogp *h, int error)
{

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

int
hogp_start(struct hogp *h)
{

	if (h->phase != PH_IDLE)
		return (-1);
	h->phase = PH_SERVICES;
	h->pending = 1;			/* held until everything is started */
	START(h, gatt_discover_services(h->gc, on_service, on_done, h));
	done(h, 0);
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
start_descriptors(struct hogp *h)
{
	struct hchar *c;
	struct hreport *r;
	struct hhid *hid;
	int i;

	for (i = 0; i < h->nchars; i++) {
		c = &h->chars[i];
		if (c->kind == SVC_DIS && c->uuid == UUID_PNP_ID) {
			h->pnp_vh = c->vh;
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

static void
start_reads(struct hogp *h)
{
	struct hreport *r;
	struct hhid *hid;
	int i, j;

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
 * Enable the Input Reports of every service that has a Report Map.  A
 * service without one, or without an Input Report, is left out, and the
 * device is used if any service is left.
 */
static void
start_notifications(struct hogp *h)
{
	struct hreport *r;
	struct hhid *hid;
	int i, usable = 0;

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
	/* Hold the count at 1 while starting, so nothing ends the phase */
	h->pending = 1;
	switch (h->phase) {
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
