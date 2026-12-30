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
 * Connections to Classic HID devices (task G7b, parts 4a and 4b).
 *
 * The sdp channel is opened first, through bluetoothd.casper (K456): the
 * kernel pages the device and makes the link, and classic.c secures a
 * paired device's link as any other (K293).  Unless the engine holds the
 * device's record, the HID record (HIDP 5.3) and the PnP Information
 * record (DI 5) are read with sdp.c.  Once the link is encrypted (HIDP
 * 5.4.3: a bonded device's link), HID Control is opened, then HID
 * Interrupt (HIDP 5.2), and the sdp channel closed.  Input reports come
 * as DATA on Interrupt and output reports go the same way (HIDP 3.2.2);
 * GET_REPORT and SET_REPORT go on Control, one at a time, answered by
 * DATA or HANDSHAKE (HIDP 3.1.2, 3.2.1).  Report data is passed as bthid
 * passes it, the report ID first when the descriptor has IDs, as HIDP
 * lays out its payloads (K461); only the header octet is added or taken.
 */

#include <sys/param.h>
#include <sys/event.h>
#include <sys/socket.h>

#include <errno.h>
#include <limits.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "classic_impl.h"
#include "log.h"
#include "priv.h"
#include "sdp.h"

/*
 * Our own limits: on each step up to K_UP but the SDP questions (which
 * have sdp.c's own), and on an answer to GET_REPORT or SET_REPORT.  HIDP
 * sets neither; the kernel has its own, shorter ones for paging and
 * L2CAP, and these only catch a step that never ends.
 */
#define	STEP_MS		30000
#define	ASK_MS		5000
#define	SDP_MTU		672	/* the kernel's default incoming MTU (K456) */
#define	HIDP_MTU	672	/* HIDP 5.2.3.1; the kernel's default too */

/* HIDP 3.1.1, Table 3.1: the header octet, type in bits 7..4 */
#define	HIDP_HANDSHAKE		0x0
#define	HIDP_HID_CONTROL	0x1
#define	HIDP_GET_REPORT		0x4
#define	HIDP_SET_REPORT		0x5
#define	HIDP_DATA		0xa
#define	HIDP_UNPLUG		0x5	/* HID_CONTROL's VIRTUAL_CABLE_UNPLUG */
#define	HIDP_INPUT		0x1	/* report types, bits 1..0 */
#define	HIDP_OUTPUT		0x2
#define	HIDP_FEATURE		0x3

/* HIDP 5.3.3: the protocol lists, then HIDParserVersion to HIDBootDevice */
static const uint32_t hid_ranges[] = {
	(uint32_t)SDP_ATTR_PROTOCOLS << 16 | SDP_ATTR_PROTOCOLS,
	(uint32_t)SDP_ATTR_MORE_PROTOCOLS << 16 | SDP_ATTR_MORE_PROTOCOLS,
	(uint32_t)SDP_ATTR_HID_PARSER_VERSION << 16 | SDP_ATTR_HID_BOOT,
};
/* DI 5: VendorID to VendorIDSource */
static const uint32_t pnp_ranges[] = {
	(uint32_t)SDP_ATTR_PNP_VENDOR << 16 | SDP_ATTR_PNP_SOURCE,
};

static void	open_control(struct classic *, struct cconn *);

static struct cconn *
by_dev(struct classic *c, uint32_t dev)
{
	size_t i;

	for (i = 0; i < CONNS_MAX; i++)
		if (c->conns[i].state != K_FREE && c->conns[i].dev == dev)
			return (&c->conns[i]);
	return (NULL);
}

static struct cconn *
by_fd(struct classic *c, int fd)
{
	struct cconn *k;
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state != K_FREE && fd >= 0 &&
		    (k->sdp == fd || k->ctl == fd || k->intr == fd))
			return (k);
	}
	return (NULL);
}

static struct crecord *
rec_find(const struct classic *c, uint32_t dev)
{
	size_t i;

	for (i = 0; i < RECORDS_MAX; i++)
		if (c->recs[i].dev == dev && dev != 0)
			return ((struct crecord *)(uintptr_t)&c->recs[i]);
	return (NULL);
}

/* dev's slot, or a free one, or the one used longest ago. */
static struct crecord *
rec_slot(struct classic *c, uint32_t dev)
{
	struct crecord *r, *old = NULL;
	size_t i;

	if ((r = rec_find(c, dev)) != NULL)
		return (r);
	for (i = 0; i < RECORDS_MAX; i++) {
		if (c->recs[i].dev == 0)
			return (&c->recs[i]);
		if (old == NULL || c->recs[i].used < old->used)
			old = &c->recs[i];
	}
	return (old);
}

static void
rec_put(struct classic *c, uint32_t dev, const uint8_t *saved, size_t len,
    bool has_pnp, const struct sdp_pnp *pnp, bool verified)
{
	struct crecord *r = rec_slot(c, dev);

	r->dev = dev;
	r->verified = verified;
	r->used = NOW();
	memcpy(r->saved, saved, len);
	r->saved_len = len;
	r->has_pnp = has_pnp;
	if (has_pnp)
		r->pnp = *pnp;
	else
		memset(&r->pnp, 0, sizeof(r->pnp));
}

static void
close_fd(int *fd)
{

	if (*fd >= 0)
		close(*fd);		/* its kevents go with it */
	*fd = -1;
}

static void
queue_dev(struct classic *c, enum engine_event_kind kind, uint32_t dev,
    int error)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = kind;
	e.dev = dev;
	e.error = error;
	classic_queue(c, &e);
}

/* The SDP records' reading ended: ENGINE_SDP, the record kept if read. */
static void
sdp_end(struct classic *c, struct cconn *k, int error)
{

	sdp_query_free(k->q);
	k->q = NULL;
	if (!k->reading)
		return;
	k->reading = false;
	if (error == 0)
		rec_put(c, k->dev, k->saved, k->saved_len, k->has_pnp,
		    &k->pnp, true);
	else if (error != ENOENT)
		log_msg(LOG_NOTICE, "classic: device %u: SDP: %s", k->dev,
		    strerror(error));
	explicit_bzero(k->saved, sizeof(k->saved));
	queue_dev(c, ENGINE_SDP, k->dev, error);
}

/* A pending GET_REPORT or SET_REPORT answered with error. */
static void
ask_end(struct classic *c, struct cconn *k, int error)
{

	if (!k->asking)
		return;
	k->asking = false;
	classic_done(c, k->ask_req, error);
}

static void
release(struct cconn *k)
{

	close_fd(&k->intr);		/* Interrupt first, Control last */
	close_fd(&k->ctl);
	close_fd(&k->sdp);
	k->state = K_FREE;
}

/* A connection not made: why, for its request. */
static void
fail(struct classic *c, struct cconn *k, int error)
{
	uint32_t req = k->req;

	sdp_end(c, k, error);
	release(k);
	classic_done(c, req, error);
}

/* A connection made, ended: ENGINE_DISCONNECTED. */
static void
down(struct classic *c, struct cconn *k)
{
	uint32_t dev = k->dev;

	ask_end(c, k, ENOTCONN);
	sdp_end(c, k, ENOTCONN);	/* a reading again, if any */
	release(k);
	queue_dev(c, ENGINE_DISCONNECTED, dev, 0);
}

/* Ended, made or not. */
static void
end(struct classic *c, struct cconn *k, int error)
{

	if (k->state == K_UP)
		down(c, k);
	else
		fail(c, k, error);
}

static int
watch(struct classic *c, int fd, int filter, int flags)
{
	struct kevent ev;

	EV_SET(&ev, fd, filter, EV_ADD | flags, 0, 0, NULL);
	return (kevent(c->kq, &ev, 1, NULL, 0, NULL) != 0 ? errno : 0);
}

static int
s_send(void *arg, const uint8_t *pdu, size_t len)
{
	struct cconn *k = arg;

	return (send(k->sdp, pdu, len, 0) == (ssize_t)len ? 0 : -1);
}

static void
s_done(void *arg, int error, const uint8_t *lists, size_t len)
{
	struct cconn *k = arg;
	struct sdp_hid h;

	k->qdone = true;
	k->qerror = error;
	if (error != 0)
		return;
	if (k->state == K_HID || (k->state == K_UP && k->sstep == 1)) {
		if ((k->herror = sdp_read_hid(lists, len, &h)) == 0 &&
		    (k->saved_len = sdp_hid_save(&h, k->saved,
		    sizeof(k->saved))) == 0)
			k->herror = EPROTO;
	} else
		k->has_pnp = sdp_read_pnp(lists, len, &k->pnp) == 0;
}

static const struct sdp_ops s_ops = { s_send, s_done };

static int
ask(struct cconn *k, uint16_t uuid, const uint32_t *ranges, size_t n)
{

	sdp_query_free(k->q);
	k->qdone = false;
	k->qerror = 0;
	if ((k->q = sdp_query_new(&s_ops, k, SDP_MTU, uuid, ranges, n)) ==
	    NULL)
		return (ENOMEM);
	return (sdp_query_start(k->q));
}

/*
 * The background reading of a connection made from a record not read in
 * this run (part 4c, D456) has ended: ENGINE_SDP, the sdp channel closed;
 * the connection stays.
 */
static void
reread_end(struct classic *c, struct cconn *k, int error)
{

	sdp_end(c, k, error);
	close_fd(&k->sdp);
	k->sstep = 0;
}

/* The records are known: wait for the link to be encrypted. */
static void
secure_wait(struct classic *c, struct cconn *k)
{
	const struct clink *l;

	k->state = K_SECURE;
	k->deadline = NOW() + STEP_MS;
	if ((l = classic_link(c, k->addr)) != NULL && l->encrypted)
		open_control(c, k);
}

/* After the SDP question of the moment has ended: the next step. */
static void
step(struct classic *c, struct cconn *k)
{
	int error;

	if (k->state == K_FREE || !k->qdone)
		return;
	if (k->state == K_UP) {
		if (k->sstep == 1 && (k->qerror != 0 || k->herror != 0))
			reread_end(c, k, k->qerror != 0 ? k->qerror :
			    k->herror);
		else if (k->sstep == 1) {
			k->sstep = 2;
			if ((error = ask(k, SDP_UUID_PNP, pnp_ranges,
			    nitems(pnp_ranges))) != 0)
				reread_end(c, k, error);
		} else if (k->sstep == 2) {
			if (k->qerror != 0)
				k->has_pnp = false;
			reread_end(c, k, 0);
		}
		return;
	}
	if (k->state == K_HID) {
		if (k->qerror != 0 || k->herror != 0) {
			fail(c, k, k->qerror != 0 ? k->qerror : k->herror);
			return;
		}
		k->state = K_PNP;
		if ((error = ask(k, SDP_UUID_PNP, pnp_ranges,
		    nitems(pnp_ranges))) != 0)
			fail(c, k, error);
		return;
	}
	if (k->state != K_PNP)
		return;
	/* Without the PnP record the vendor is unknown, nothing more. */
	if (k->qerror != 0)
		k->has_pnp = false;
	sdp_end(c, k, 0);
	secure_wait(c, k);
}

static int
open_channel(struct classic *c, struct cconn *k, int channel, int *fd)
{
	int error;

	if ((error = L2CAP(c->local, k->addr, PRIV_PEER_CLASSIC, channel,
	    false, fd)) != 0) {
		*fd = -1;
		return (error);
	}
	return (watch(c, *fd, EVFILT_WRITE, EV_ONESHOT));
}

static void
open_control(struct classic *c, struct cconn *k)
{
	int error;

	k->state = K_CONTROL;
	k->deadline = NOW() + STEP_MS;
	if ((error = open_channel(c, k, PRIV_CHANNEL_HID_CONTROL,
	    &k->ctl)) != 0)
		fail(c, k, error);
}

int
classic_connect(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t addr[6])
{
	struct cconn *k = NULL;
	size_t i;
	int error;

	if (dev == 0)
		return (EINVAL);
	if (!c->ready) {
		classic_done(c, req, ENOTSUP);
		return (0);
	}
	if (!c->have_local) {
		classic_done(c, req, ENXIO);
		return (0);
	}
	if (!classic_known(c, addr)) {		/* HIDP 5.4.3: bonded */
		classic_done(c, req, EACCES);
		return (0);
	}
	if ((k = by_dev(c, dev)) != NULL) {
		classic_done(c, req, k->state == K_UP ? EISCONN : EBUSY);
		return (0);
	}
	for (i = 0; i < CONNS_MAX && k == NULL; i++)
		if (c->conns[i].state == K_FREE)
			k = &c->conns[i];
	if (k == NULL) {
		classic_done(c, req, ENOSPC);
		return (0);
	}
	memset(k, 0, sizeof(*k));
	k->sdp = k->ctl = k->intr = -1;
	k->req = req;
	k->dev = dev;
	memcpy(k->addr, addr, 6);
	{
		const struct crecord *r = rec_find(c, dev);

		k->reading = r == NULL;
		k->reread = r != NULL && !r->verified;
	}
	if ((error = L2CAP(c->local, addr, PRIV_PEER_CLASSIC,
	    PRIV_CHANNEL_SDP, false, &k->sdp)) != 0) {
		k->sdp = -1;
		k->reading = false;
		classic_done(c, req, error);
		return (0);
	}
	k->state = K_OPENING;
	k->deadline = NOW() + STEP_MS;
	if ((error = watch(c, k->sdp, EVFILT_WRITE, EV_ONESHOT)) != 0)
		fail(c, k, error);
	return (0);
}

/* A channel's connect has ended, one way or the other. */
void
cconn_ready(struct classic *c, int fd)
{
	struct cconn *k;
	int error;

	if ((k = by_fd(c, fd)) == NULL)
		return;
	if ((k->state == K_OPENING && fd != k->sdp) ||
	    (k->state == K_CONTROL && fd != k->ctl) ||
	    (k->state == K_INTERRUPT && fd != k->intr) ||
	    (k->state != K_OPENING && k->state != K_CONTROL &&
	    k->state != K_INTERRUPT))
		return;
	if ((error = SOCKERROR(fd)) != 0 ||
	    (error = watch(c, fd, EVFILT_READ, 0)) != 0) {
		fail(c, k, error);
		return;
	}
	switch (k->state) {
	case K_OPENING:
		if (!k->reading) {
			secure_wait(c, k);
			break;
		}
		k->state = K_HID;
		if ((error = ask(k, SDP_UUID_HID, hid_ranges,
		    nitems(hid_ranges))) != 0)
			fail(c, k, error);
		break;
	case K_CONTROL:
		k->state = K_INTERRUPT;
		k->deadline = NOW() + STEP_MS;
		if ((error = open_channel(c, k, PRIV_CHANNEL_HID_INTERRUPT,
		    &k->intr)) != 0)
			fail(c, k, error);
		break;
	default:			/* K_INTERRUPT: connected */
		k->state = K_UP;
		queue_dev(c, ENGINE_CONNECTED, k->dev, 0);
		classic_done(c, k->req, 0);
		if (!k->reread || k->sdp < 0) {
			close_fd(&k->sdp);
			break;
		}
		/* A saved record: read again, once, in the background. */
		k->reading = true;
		k->sstep = 1;
		if ((error = ask(k, SDP_UUID_HID, hid_ranges,
		    nitems(hid_ranges))) != 0)
			reread_end(c, k, error);
		break;
	}
}

/* HANDSHAKE results (HIDP 3.1.2.1, Table 3.2) as error numbers. */
static int
handshake_error(uint8_t result)
{

	switch (result) {
	case 0x0:			/* SUCCESSFUL */
		return (0);
	case 0x1:			/* NOT_READY */
		return (EBUSY);
	case 0x2:			/* ERR_INVALID_REPORT_ID */
	case 0x4:			/* ERR_INVALID_PARAMETER */
		return (EINVAL);
	case 0x3:			/* ERR_UNSUPPORTED_REQUEST */
		return (EOPNOTSUPP);
	default:			/* ERR_UNKNOWN, ERR_FATAL, reserved */
		return (EIO);
	}
}

static void
control_input(struct classic *c, struct cconn *k, const uint8_t *b, size_t n)
{
	struct engine_event e;
	uint8_t type = b[0] >> 4, param = b[0] & 0x0f;
	int error;

	if (type == HIDP_HID_CONTROL && param == HIDP_UNPLUG) {
		/* Its bond is G7d's; here the channels are closed (4.5). */
		log_msg(LOG_NOTICE, "classic: device %u unplugged itself",
		    k->dev);
		down(c, k);
		return;
	}
	if (!k->asking)
		return;
	if (type == HIDP_HANDSHAKE) {
		error = handshake_error(param);
		if (error == 0 && k->ask_get)
			error = EPROTO;		/* GET wants DATA */
		ask_end(c, k, error);
		return;
	}
	if (type != HIDP_DATA || !k->ask_get)
		return;
	if ((param & 0x3) != k->ask_type || n < 2) {
		ask_end(c, k, EPROTO);
		return;
	}
	if (n - 1 > ENGINE_HID_MAX) {
		ask_end(c, k, EMSGSIZE);
		return;
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_HID_ANSWER;
	e.req = k->ask_req;
	e.dev = k->dev;
	e.report.len = (uint16_t)(n - 1);
	memcpy(e.report.data, b + 1, n - 1);
	classic_queue(c, &e);
	ask_end(c, k, 0);
}

static void
interrupt_input(struct classic *c, struct cconn *k, const uint8_t *b,
    size_t n)
{
	struct engine_event e;

	if (b[0] != (HIDP_DATA << 4 | HIDP_INPUT) || n < 2)
		return;
	if (n - 1 > ENGINE_HID_MAX) {
		log_msg(LOG_NOTICE, "classic: device %u: a report of %zu "
		    "octets dropped", k->dev, n - 1);
		return;
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_HID_REPORT;
	e.dev = k->dev;
	e.report.index = 0;
	e.report.len = (uint16_t)(n - 1);
	memcpy(e.report.data, b + 1, n - 1);
	classic_queue(c, &e);
}

void
cconn_input(struct classic *c, int fd)
{
	uint8_t buf[HIDP_MTU];
	struct cconn *k;
	ssize_t n;

	if ((k = by_fd(c, fd)) == NULL)
		return;
	n = recv(fd, buf, sizeof(buf), 0);
	if (n < 0 && (errno == EAGAIN || errno == EINTR))
		return;
	if (n <= 0) {			/* the channel or the link is gone */
		if (fd == k->sdp && k->state == K_UP && k->reading) {
			reread_end(c, k, ENOTCONN);
			return;
		}
		if (fd == k->sdp && k->state >= K_SECURE) {
			/* Only the sdp channel: the link may stay. */
			close_fd(&k->sdp);
			return;
		}
		end(c, k, ENOTCONN);
		return;
	}
	if (fd == k->sdp) {
		if (k->q != NULL) {
			sdp_query_input(k->q, buf, (size_t)n);
			step(c, k);
		}
	} else if (k->state != K_UP)
		return;			/* nothing is said before */
	else if (fd == k->ctl)
		control_input(c, k, buf, (size_t)n);
	else
		interrupt_input(c, k, buf, (size_t)n);
}

void
cconn_timer(struct classic *c)
{
	struct cconn *k;
	uint64_t now = NOW();
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state == K_FREE)
			continue;
		if (k->state == K_UP) {
			if (k->asking && now >= k->ask_deadline)
				ask_end(c, k, ETIMEDOUT);
			if (k->q != NULL && !k->qdone) {
				sdp_query_timeout(k->q);
				step(c, k);
			}
		} else if (k->state != K_HID && k->state != K_PNP &&
		    now >= k->deadline)
			fail(c, k, ETIMEDOUT);
		else if (k->q != NULL && !k->qdone) {
			sdp_query_timeout(k->q);
			step(c, k);
		}
	}
}

/* ms until t, 0 if past; folded into *best, -1 meaning none yet. */
static void
sooner(int *best, uint64_t now, uint64_t t)
{
	int m = t <= now ? 0 : (int)MIN(t - now, (uint64_t)INT_MAX);

	if (*best < 0 || m < *best)
		*best = m;
}

int
cconn_timeout(const struct classic *c)
{
	const struct cconn *k;
	uint64_t now = NOW();
	time_t d, s;
	size_t i;
	int t = -1;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state == K_FREE)
			continue;
		/* Our own step limit, but while SDP has its own */
		if (k->state != K_UP && k->state != K_HID &&
		    k->state != K_PNP)
			sooner(&t, now, k->deadline);
		if (k->state == K_UP && k->asking)
			sooner(&t, now, k->ask_deadline);
		if (k->q != NULL && !k->qdone &&
		    (d = sdp_query_deadline(k->q)) != 0) {
			s = clock_s();
			sooner(&t, now, now + (d > s ?
			    (uint64_t)(d - s) * 1000 : 0));
		}
	}
	return (t);
}

void
cconn_link_secured(struct classic *c, const uint8_t addr[6], bool ok)
{
	struct cconn *k;
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state != K_SECURE || memcmp(k->addr, addr, 6) != 0)
			continue;
		if (ok)
			open_control(c, k);
		else
			fail(c, k, EACCES);
	}
}

void
cconn_link_down(struct classic *c, const uint8_t addr[6])
{
	struct cconn *k;
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state != K_FREE && memcmp(k->addr, addr, 6) == 0)
			end(c, k, ENOTCONN);
	}
}

/* Freed: requests cancelled; connections made end without events. */
void
cconn_cancel_all(struct classic *c)
{
	struct cconn *k;
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state == K_UP) {
			ask_end(c, k, ECANCELED);
			sdp_end(c, k, ECANCELED);
			release(k);
		} else if (k->state != K_FREE)
			fail(c, k, ECANCELED);
	}
}

/* --- Using a connection (part 4b) --- */

static struct cconn *
up(struct classic *c, uint32_t req, uint32_t dev)
{
	struct cconn *k;

	if ((k = by_dev(c, dev)) == NULL || k->state != K_UP) {
		classic_done(c, req, ENOTCONN);
		return (NULL);
	}
	return (k);
}

static int
hidp_send(int fd, uint8_t header, const uint8_t *data, size_t len)
{
	uint8_t b[HIDP_MTU];

	if (len >= sizeof(b))
		return (EMSGSIZE);
	b[0] = header;
	if (len > 0)
		memcpy(b + 1, data, len);
	if (send(fd, b, len + 1, 0) != (ssize_t)(len + 1))
		return (errno != 0 ? errno : EIO);
	return (0);
}

int
classic_hid_send(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t *report, size_t len)
{
	struct cconn *k;

	if (len == 0)
		return (EINVAL);
	if ((k = up(c, req, dev)) != NULL)
		classic_done(c, req, hidp_send(k->intr,
		    HIDP_DATA << 4 | HIDP_OUTPUT, report, len));
	return (0);
}

static int
start_ask(struct classic *c, struct cconn *k, uint32_t req, bool get,
    uint8_t type, const uint8_t *data, size_t len)
{
	int error;

	if (k->asking)
		return (EBUSY);
	if ((error = hidp_send(k->ctl, (uint8_t)((get ? HIDP_GET_REPORT :
	    HIDP_SET_REPORT) << 4 | type), data, len)) != 0)
		return (error);
	k->asking = true;
	k->ask_req = req;
	k->ask_get = get;
	k->ask_type = type;
	k->ask_deadline = NOW() + ASK_MS;
	(void)c;
	return (0);
}

int
classic_hid_get(struct classic *c, uint32_t req, uint32_t dev, uint8_t type,
    uint8_t id)
{
	struct cconn *k;
	int error;

	if (type < HIDP_INPUT || type > HIDP_FEATURE)
		return (EINVAL);
	if ((k = up(c, req, dev)) == NULL)
		return (0);
	/* HIDP 3.1.2.3: the ID only if the descriptor has IDs, not 0 */
	if ((error = start_ask(c, k, req, true, type, &id,
	    id != 0 ? 1 : 0)) != 0)
		classic_done(c, req, error);
	return (0);
}

int
classic_hid_set(struct classic *c, uint32_t req, uint32_t dev, uint8_t type,
    const uint8_t *data, size_t len)
{
	struct cconn *k;
	int error;

	if (type < HIDP_INPUT || type > HIDP_FEATURE || len == 0)
		return (EINVAL);
	if ((k = up(c, req, dev)) == NULL)
		return (0);
	if ((error = start_ask(c, k, req, false, type, data, len)) != 0)
		classic_done(c, req, error);
	return (0);
}

int
classic_disconnect(struct classic *c, uint32_t req, uint32_t dev)
{
	struct cconn *k;

	if ((k = by_dev(c, dev)) == NULL) {
		classic_done(c, req, ENOTCONN);
		return (0);
	}
	if (k->state == K_UP)
		down(c, k);
	else
		fail(c, k, ECANCELED);
	classic_done(c, req, 0);
	return (0);
}

void
classic_local(struct classic *c, const uint8_t addr[6])
{
	static const uint8_t zero[6];

	memcpy(c->local, addr, 6);
	c->have_local = memcmp(addr, zero, 6) != 0;
}

ssize_t
classic_sdp_get(const struct classic *c, uint32_t dev, uint8_t *buf,
    size_t size, struct engine_pnp *pnp)
{
	const struct crecord *r;

	if ((r = rec_find(c, dev)) == NULL) {
		errno = ENOENT;
		return (-1);
	}
	if (r->saved_len > size) {
		errno = ENOSPC;
		return (-1);
	}
	memcpy(buf, r->saved, r->saved_len);
	memset(pnp, 0, sizeof(*pnp));
	if (r->has_pnp) {
		pnp->present = true;
		pnp->source = r->pnp.source;
		pnp->vendor = r->pnp.vendor;
		pnp->product = r->pnp.product;
		pnp->version = r->pnp.version;
	}
	return ((ssize_t)r->saved_len);
}

int
classic_sdp_set(struct classic *c, uint32_t dev, const uint8_t *buf,
    size_t len, const struct engine_pnp *pnp)
{
	struct sdp_hid h;
	struct sdp_pnp p;

	if (dev != 0 && len == 0) {		/* dropped (4c) */
		struct crecord *r = rec_find(c, dev);

		if (r != NULL)
			explicit_bzero(r, sizeof(*r));
		return (0);
	}
	if (dev == 0 || sdp_hid_restore(buf, len, &h) != 0)
		return (EINVAL);
	memset(&p, 0, sizeof(p));
	if (pnp != NULL && pnp->present) {
		p.source = pnp->source;
		p.vendor = pnp->vendor;
		p.product = pnp->product;
		p.version = pnp->version;
	}
	rec_put(c, dev, buf, len, pnp != NULL && pnp->present, &p, false);
	return (0);
}
