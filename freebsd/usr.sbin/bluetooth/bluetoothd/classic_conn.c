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
 * Connections to Classic devices (task G7b, part 4a): the sdp channel
 * opened through bluetoothd.casper (K456), which makes the kernel page
 * the device and make the link; the HID record (HIDP 5.3), then the PnP
 * Information record (DI 5), read with sdp.c; the channel closed.  A
 * link to a paired device is secured by classic.c as any other (K293):
 * SDP needs no security, the HID channels of part 4b will wait for it.
 */

#include <sys/param.h>
#include <sys/event.h>
#include <sys/socket.h>

#include <errno.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "classic_impl.h"
#include "log.h"
#include "priv.h"
#include "sdp.h"

/*
 * Our own limit on the channel's connect, paging and L2CAP together; the
 * kernel has its own, shorter ones, and this only catches a channel that
 * never ends.
 */
#define	OPEN_MS		30000
#define	SDP_MTU		672	/* the kernel's default incoming MTU (K456) */
#define	SDP_PSM_CHANNEL	PRIV_CHANNEL_SDP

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
	size_t i;

	for (i = 0; i < CONNS_MAX; i++)
		if (c->conns[i].state != K_FREE && c->conns[i].sdp == fd)
			return (&c->conns[i]);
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
    bool has_pnp, const struct sdp_pnp *pnp)
{
	struct crecord *r = rec_slot(c, dev);

	r->dev = dev;
	r->used = NOW();
	memcpy(r->saved, saved, len);
	r->saved_len = len;
	r->has_pnp = has_pnp;
	if (has_pnp)
		r->pnp = *pnp;
	else
		memset(&r->pnp, 0, sizeof(r->pnp));
}

/* The end of a connection: ENGINE_SDP for dev, ENGINE_DONE for req. */
static void
finish(struct classic *c, struct cconn *k, int error)
{
	struct engine_event e;
	uint32_t req = k->req;

	if (k->sdp >= 0)
		close(k->sdp);		/* its kevents go with it */
	k->sdp = -1;
	sdp_query_free(k->q);
	k->q = NULL;
	if (error == 0)
		rec_put(c, k->dev, k->saved, k->saved_len, k->has_pnp,
		    &k->pnp);
	else if (error != ENOENT)
		log_msg(LOG_NOTICE, "classic: device %u: SDP: %s", k->dev,
		    strerror(error));
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_SDP;
	e.dev = k->dev;
	e.error = error;
	classic_queue(c, &e);
	explicit_bzero(k->saved, sizeof(k->saved));
	k->state = K_FREE;
	classic_done(c, req, error);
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
	if (k->state == K_HID) {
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

/* After the query of the moment has ended: the next step, or the end. */
static void
step(struct classic *c, struct cconn *k)
{
	int error;

	if (k->state == K_FREE || !k->qdone)
		return;
	if (k->state == K_HID) {
		if (k->qerror != 0 || k->herror != 0) {
			finish(c, k, k->qerror != 0 ? k->qerror : k->herror);
			return;
		}
		k->state = K_PNP;
		if ((error = ask(k, SDP_UUID_PNP, pnp_ranges,
		    nitems(pnp_ranges))) != 0)
			finish(c, k, error);
		return;
	}
	/* K_PNP: without the record the vendor is unknown, nothing more. */
	if (k->qerror != 0)
		k->has_pnp = false;
	finish(c, k, 0);
}

int
classic_connect(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t addr[6])
{
	struct cconn *k = NULL;
	struct kevent ev;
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
	if (by_dev(c, dev) != NULL) {
		classic_done(c, req, EBUSY);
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
	k->sdp = -1;
	if ((error = L2CAP(c->local, addr, PRIV_PEER_CLASSIC,
	    SDP_PSM_CHANNEL, false, &k->sdp)) != 0) {
		k->sdp = -1;
		classic_done(c, req, error);
		return (0);
	}
	k->state = K_OPENING;
	k->req = req;
	k->dev = dev;
	memcpy(k->addr, addr, 6);
	k->deadline = NOW() + OPEN_MS;
	EV_SET(&ev, k->sdp, EVFILT_WRITE, EV_ADD | EV_ONESHOT, 0, 0, NULL);
	if (kevent(c->kq, &ev, 1, NULL, 0, NULL) != 0)
		finish(c, k, errno);
	return (0);
}

/* The channel's connect has ended, one way or the other. */
void
cconn_ready(struct classic *c, int fd)
{
	struct cconn *k;
	struct kevent ev;
	int error;

	if ((k = by_fd(c, fd)) == NULL || k->state != K_OPENING)
		return;
	if ((error = SOCKERROR(fd)) != 0) {
		finish(c, k, error);
		return;
	}
	EV_SET(&ev, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(c->kq, &ev, 1, NULL, 0, NULL) != 0) {
		finish(c, k, errno);
		return;
	}
	k->state = K_HID;
	if ((error = ask(k, SDP_UUID_HID, hid_ranges,
	    nitems(hid_ranges))) != 0)
		finish(c, k, error);
}

void
cconn_input(struct classic *c, int fd)
{
	uint8_t buf[SDP_MTU];
	struct cconn *k;
	ssize_t n;

	if ((k = by_fd(c, fd)) == NULL || k->q == NULL)
		return;
	n = recv(fd, buf, sizeof(buf), 0);
	if (n < 0 && (errno == EAGAIN || errno == EINTR))
		return;
	if (n <= 0) {			/* the channel or the link is gone */
		finish(c, k, ENOTCONN);
		return;
	}
	sdp_query_input(k->q, buf, (size_t)n);
	step(c, k);
}

void
cconn_timer(struct classic *c)
{
	struct cconn *k;
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state == K_OPENING && NOW() >= k->deadline)
			finish(c, k, ETIMEDOUT);
		else if (k->q != NULL && !k->qdone) {
			sdp_query_timeout(k->q);
			step(c, k);
		}
	}
}

int
cconn_timeout(const struct classic *c)
{
	const struct cconn *k;
	uint64_t now = NOW(), end;
	time_t d, s;
	size_t i;
	int t = -1, m;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state == K_OPENING)
			end = k->deadline;
		else if (k->q != NULL && !k->qdone &&
		    (d = sdp_query_deadline(k->q)) != 0) {
			s = clock_s();
			end = now + (d > s ? (uint64_t)(d - s) * 1000 : 0);
		} else
			continue;
		m = end <= now ? 0 : (int)(end - now);
		if (t < 0 || m < t)
			t = m;
	}
	return (t);
}

void
cconn_cancel_all(struct classic *c)
{
	struct cconn *k;
	size_t i;

	for (i = 0; i < CONNS_MAX; i++) {
		k = &c->conns[i];
		if (k->state != K_FREE)
			finish(c, k, ECANCELED);
	}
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

	if (dev == 0 || sdp_hid_restore(buf, len, &h) != 0)
		return (EINVAL);
	memset(&p, 0, sizeof(p));
	if (pnp != NULL && pnp->present) {
		p.source = pnp->source;
		p.vendor = pnp->vendor;
		p.product = pnp->product;
		p.version = pnp->version;
	}
	rec_put(c, dev, buf, len, pnp != NULL && pnp->present, &p);
	return (0);
}
