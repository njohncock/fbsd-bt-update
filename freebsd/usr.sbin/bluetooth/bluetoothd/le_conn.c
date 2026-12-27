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
 * The LE engine's connections: links made, encrypted and lost, their
 * ATT and SMP channels, and the connect and disconnect calls (le.h).
 * Section numbers are those of Bluetooth Core v7.0, Vol 4, Part E, unless
 * another part is named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/event.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "ad.h"
#include "gatt.h"
#include "hci.h"
#include "hogp.h"
#include "le.h"
#include "le_pairing.h"
#include "log.h"
#include "priv.h"
#include "le_impl.h"

/* --- A connection's record --- */

struct conn *
conn_new(struct le *l, const struct engine_device *d, uint32_t req)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (!l->conns[i].used)
			break;
	if (i == LE_CONNS_MAX)
		return (NULL);
	memset(&l->conns[i], 0, sizeof(l->conns[i]));
	l->conns[i].used = true;
	l->conns[i].id = ++l->next_id;
	l->conns[i].l = l;
	l->conns[i].d = *d;
	l->conns[i].smp = l->conns[i].att = -1;
	l->conns[i].req = req;
	return (&l->conns[i]);
}

/*
 * The channels are closed first, so that hogp.c and gatt.c find the
 * bearer dead and send nothing more; hogp.c is freed before gatt.c, as
 * hogp.h asks.  Neither calls back while being freed.
 */
void
conn_free(struct conn *c)
{
	if (c->smp >= 0)
		close(c->smp);
	if (c->att >= 0)
		close(c->att);
	c->smp = c->att = -1;
	gatt_end(c);			/* gatt_free() tells nobody */
	hogp_free(c->hp);
	gatt_free(c->gc);
	le_pairing_conn_free(c->pc);
	free(c->attrs);
	explicit_bzero(c, sizeof(*c));
	c->smp = c->att = -1;
}

/* A request that ends with the connection's setup. */
void
conn_done(struct le *l, struct conn *c, int error)
{
	if (c->req != 0) {
		le_done(l, c->req, error);
		c->req = 0;
	}
}

/* Everything waiting on c ends with error. */
void
conn_fail(struct le *l, struct conn *c, int error)
{
	conn_done(l, c, error);
	le_pair_done(l, c, error, 0, false);
}

bool
device_ok(const struct engine_device *d)
{
	return (d->dev != 0 && d->addr_type <= ENGINE_ADDR_RANDOM &&
	    (!d->key.present || (d->key.size >= 7 && d->key.size <= 16)));
}

static int
peer_type(uint8_t addr_type)
{
	return (addr_type == ENGINE_ADDR_RANDOM ? PRIV_PEER_LE_RANDOM :
	    PRIV_PEER_LE_PUBLIC);
}

/* --- Its ATT and SMP channels --- */

static void
watch_write(struct le *l, int fd)
{
	struct kevent k;

	EV_SET(&k, fd, EVFILT_WRITE, EV_ADD | EV_ONESHOT, 0, 0,
	    (void *)(intptr_t)fd);
	(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
}

/*
 * Opens the SMP and ATT channels to c's device.  On a device with no link
 * this makes the kernel create one; on a linked one they join it.  ATT
 * passes no data until the link is encrypted, if there is a key.
 */
int
open_channels(struct le *l, struct conn *c, bool encrypted)
{
	int error;

	if ((error = L2CAP(l->addr, c->d.addr, peer_type(c->d.addr_type),
	    PRIV_CHANNEL_SMP, false, &c->smp)) != 0)
		return (error);
	watch_write(l, c->smp);
	if ((error = L2CAP(l->addr, c->d.addr, peer_type(c->d.addr_type),
	    PRIV_CHANNEL_ATT, encrypted, &c->att)) != 0)
		return (error);
	watch_write(l, c->att);
	return (0);
}

/* A channel's connect has finished, one way or the other. */
void
channel_ready(struct le *l, int fd)
{
	struct kevent k;
	struct conn *c;
	int error;

	if ((c = conn_by_fd(l, fd)) == NULL)
		return;
	if ((error = SOCKERROR(fd)) == 0) {
		EV_SET(&k, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
		(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
		if (fd == c->att) {
			c->att_up = true;
			if (c->state == C_SECURED)
				hid_start(l, c);	/* it waited */
			if (c->nlist > 0 && !c->disc)
				disc_start(l, c);	/* so did a list */
		}
		return;
	}
	close(fd);
	if (c->smp == fd)
		c->smp = -1;
	else
		c->att = -1;
	if (c->state == C_CONNECTING) {		/* no link came */
		conn_fail(l, c, error);
		conn_free(c);
	} else
		log_msg(LOG_WARNING, "le: a channel to device %u failed: %s",
		    c->d.dev, strerror(error));
}

static int
g_send(void *arg, const uint8_t *pdu, size_t len)
{
	struct conn *c = arg;

	if (c->att < 0)
		return (-1);
	if (SEND(c->att, pdu, len, MSG_NOSIGNAL) != (ssize_t)len) {
		/* gatt.c ends the bearer; say why, once (K180). */
		log_msg(LOG_WARNING, "le: device %u: ATT send failed: %s",
		    c->d.dev, strerror(errno));
		return (-1);
	}
	return (0);
}

static const struct gatt_ops gatt_ops = { g_send, NULL };

/*
 * The GATT client, with the GAP server every Central has, from the link
 * on.  ATT_MTU 23, the LE default (Vol 3 Part G, 5.2.1), as fbsd-ble has
 * it; Appearance 0x0000, Generic Unknown (Assigned Numbers).
 */
static void
gatt_link(struct le *l, struct conn *c)
{
	if ((c->gc = gatt_new(&gatt_ops, c, GATT_DEFAULT_MTU, l->name,
	    0x0000)) == NULL)
		log_msg(LOG_WARNING, "le: no GATT client for device %u",
		    c->d.dev);
}

/* The ATT channel is readable: each read is one PDU. */
void
att_read(struct le *l, struct conn *c)
{
	uint8_t b[ATT_MAX_PDU + 1];
	struct kevent k;
	ssize_t r;

	for (;;) {
		r = recv(c->att, b, sizeof(b), MSG_DONTWAIT);
		if (r < 0 && (errno == EAGAIN || errno == EINTR))
			break;
		if (r <= 0) {
			EV_SET(&k, c->att, EVFILT_READ, EV_DELETE, 0, 0, NULL);
			(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
			break;
		}
		if (c->gc == NULL)
			continue;	/* no link yet: not ours */
		/* att.c checks each length too (rule 5). */
		if ((size_t)r > ATT_MAX_PDU) {
			log_msg(LOG_NOTICE, "le: ATT PDU of %zd octets from " \
			    "device %u dropped", r, c->d.dev);
			continue;
		}
		gatt_input(c->gc, b, (size_t)r);
		if (!c->used)
			break;
	}
}

/* --- The link: up, encrypted, down --- */

/*
 * HCI_Disconnect (Vol 4 Part E, 7.1.6), Remote User Terminated: the
 * kernel ends only a link it made itself once its channels close
 * (ng_l2cap_con_unref()); one the controller made from the auto-connect
 * list stays up.
 */
static void
hang_up(struct le *l, struct conn *c)
{
	ng_hci_discon_cp cp;

	cp.con_handle = htole16(c->handle);
	cp.reason = ERR_USER_ENDED;
	if (command(l, X_DISCON, 0, 0, NG_HCI_OPCODE(NG_HCI_OGF_LINK_CONTROL,
	    NG_HCI_OCF_DISCON), &cp, sizeof(cp)) != 0)
		log_msg(LOG_WARNING, "le: link not ended");
}

/* LE Enable Encryption [v1] with the saved key (7.8.24). */
static void
encrypt(struct le *l, struct conn *c)
{
	ng_hci_le_start_encryption_cp cp;
	int error;

	memset(&cp, 0, sizeof(cp));
	cp.connection_handle = htole16(c->handle);
	memcpy(&cp.random_number, c->d.key.rand, sizeof(cp.random_number));
	cp.encrypted_diversifier = htole16(c->d.key.ediv);
	memcpy(cp.long_term_key, c->d.key.ltk, sizeof(cp.long_term_key));
	error = command(l, X_ENC, 0, c->id, NG_HCI_OPCODE(NG_HCI_OGF_LE,
	    NG_HCI_OCF_LE_START_ENCRYPTION), &cp, sizeof(cp));
	explicit_bzero(&cp, sizeof(cp));
	if (error != 0) {
		conn_done(l, c, error);
		return;
	}
	c->state = C_ENCRYPTING;
	c->enc_due = le_pairing_now() + LE_ENC_TIMEOUT;
}

/* The link is encrypted: tell, then set HID up. */
void
secured(struct le *l, struct conn *c)
{
	c->state = C_SECURED;
	dev_event(l, ENGINE_SECURED, c, 0);
	if (c->att_up)
		hid_start(l, c);	/* otherwise channel_ready() does */
}

/* c has a link: tell, then pair it, or secure it if there is a key. */
static void
linked(struct le *l, struct conn *c, uint16_t handle, bool encrypted)
{
	bool pairing = c->pair_req != 0;

	c->handle = handle;
	c->state = C_LINKED;
	dev_event(l, ENGINE_CONNECTED, c, 0);
	gatt_link(l, c);
	pair_link(l, c);
	if (pairing)
		return;		/* the old key is not used */
	if (encrypted && c->d.key.present) {
		secured(l, c);
		conn_done(l, c, 0);
	} else if (c->d.key.present)
		encrypt(l, c);
	else
		conn_done(l, c, 0);
}

static const struct engine_device *
listed(struct le *l, uint8_t type, const uint8_t *addr)
{
	size_t i;

	for (i = 0; i < l->nlist; i++)
		if (l->list[i].addr_type == type &&
		    memcmp(l->list[i].addr, addr, ENGINE_ADDR_SIZE) == 0)
			return (&l->list[i]);
	return (NULL);
}

/* A link that nobody here asked for, to a listed device: take it. */
static void
adopt(struct le *l, const struct engine_device *d, uint16_t handle,
    bool encrypted)
{
	struct conn *c;
	int error;

	if ((c = conn_new(l, d, 0)) == NULL) {
		log_msg(LOG_WARNING, "le: too many connections");
		return;
	}
	if ((error = open_channels(l, c, d->key.present)) != 0) {
		log_msg(LOG_WARNING, "le: no channels on a reconnected link: " \
		    "%s", strerror(error));
		conn_free(c);
		return;
	}
	linked(l, c, handle, encrypted);
}

void
on_le_connected(void *arg, const struct hci_le_conn *lc)
{
	struct le *l = arg;
	const struct engine_device *d;
	struct conn *c;
	size_t i;

	/* A failure carries no usable address; the channels will fail. */
	if (lc->status != 0 || lc->role != 0)
		return;
	for (i = 0; i < LE_CONNS_MAX; i++) {
		c = &l->conns[i];
		if (c->used && c->state == C_CONNECTING &&
		    c->d.addr_type == lc->peer_type &&
		    memcmp(c->d.addr, lc->peer, ENGINE_ADDR_SIZE) == 0) {
			linked(l, c, lc->handle, false);
			return;
		}
	}
	if ((d = listed(l, lc->peer_type, lc->peer)) != NULL &&
	    conn_by_dev(l, d->dev) == NULL)
		adopt(l, d, lc->handle, false);
}

void
le_on_encryption(void *arg, uint16_t handle, uint8_t status, bool on)
{
	struct le *l = arg;
	struct conn *c;

	if ((c = conn_by_handle(l, handle)) != NULL &&
	    c->state == C_PAIRING && c->pair_enc) {
		pair_encrypted(l, c, status != 0 ? status :
		    on ? 0 : ERR_UNSPECIFIED);
		return;
	}
	if (c == NULL || c->state != C_ENCRYPTING)
		return;
	if (status == 0 && on) {
		secured(l, c);
		conn_done(l, c, 0);
		return;
	}
	c->state = C_LINKED;
	/* The device has no key for us (Vol 6 Part B, 5.1.3.1.3). */
	if (status == ERR_KEY_MISSING) {
		dev_event(l, ENGINE_KEY_REFUSED, c, 0);
		conn_done(l, c, EAUTH);
	} else
		conn_done(l, c, EIO);
}

/*
 * No Encryption Change by LE_ENC_TIMEOUT (K226): the connect fails and
 * the link is ended, as it is in an unknown state; its Disconnection
 * Complete is the usual one.
 */
static void
enc_timeout(struct le *l, struct conn *c)
{
	log_msg(LOG_NOTICE, "le: device %u: no answer to encryption",
	    c->d.dev);
	c->state = C_LINKED;
	c->enc_due = 0;
	hang_up(l, c);
	conn_done(l, c, ETIMEDOUT);
}

void
le_on_disconnected(void *arg, uint16_t handle, uint8_t status, uint8_t reason)
{
	struct le *l = arg;
	struct conn *c;

	if (status != 0 || (c = conn_by_handle(l, handle)) == NULL)
		return;
	/* A different key on the device ends the link (5.1.3.1.3). */
	if (c->state == C_ENCRYPTING && reason == ERR_MIC_FAILURE) {
		dev_event(l, ENGINE_KEY_REFUSED, c, 0);
		conn_done(l, c, EAUTH);
	}
	dev_event(l, ENGINE_DISCONNECTED, c, reason);
	conn_fail(l, c, ENOTCONN);
	conn_free(c);
}

/* --- Timers --- */

/*
 * Each link's 30 s timers: pairing's (Vol 3 Part H, 3.4) and ATT's (Vol 3
 * Part F, 3.3.3).  Both clocks are CLOCK_MONOTONIC in seconds.
 */
void
conn_timers(struct le *l)
{
	time_t d;
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++) {
		if (l->conns[i].used && l->conns[i].pc != NULL &&
		    (d = le_pairing_deadline(l->conns[i].pc)) != 0 &&
		    d <= le_pairing_now())
			le_pairing_timeout(l->conns[i].pc);
		if (l->conns[i].used && l->conns[i].gc != NULL &&
		    (d = gatt_deadline(l->conns[i].gc)) != 0 &&
		    d <= att_now())
			gatt_timeout(l->conns[i].gc);
		if (l->conns[i].used && l->conns[i].state == C_ENCRYPTING &&
		    l->conns[i].enc_due != 0 &&
		    l->conns[i].enc_due <= le_pairing_now())
			enc_timeout(l, &l->conns[i]);
	}
}

/* Milliseconds to the next deadline; -1 if none. */
int
conn_timeout(struct le *l)
{
	time_t d, left;
	int best = -1;
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++) {
		if (!l->conns[i].used)
			continue;
		if (l->conns[i].pc != NULL &&
		    (d = le_pairing_deadline(l->conns[i].pc)) != 0) {
			left = d - le_pairing_now();
			left = left < 0 ? 0 : left * 1000;
			if (best < 0 || left < best)
				best = (int)left;
		}
		if (l->conns[i].gc != NULL &&
		    (d = gatt_deadline(l->conns[i].gc)) != 0) {
			left = d - att_now();
			left = left < 0 ? 0 : left * 1000;
			if (best < 0 || left < best)
				best = (int)left;
		}
		if (l->conns[i].state == C_ENCRYPTING &&
		    (d = l->conns[i].enc_due) != 0) {
			left = d - le_pairing_now();
			left = left < 0 ? 0 : left * 1000;
			if (best < 0 || left < best)
				best = (int)left;
		}
	}
	return (best);
}

/* --- Calls --- */

int
le_connect(struct le *l, uint32_t req, const struct engine_device *d)
{
	struct conn *c;
	int error;

	if (d == NULL || !device_ok(d))
		return (EINVAL);
	if (conn_by_dev(l, d->dev) != NULL)
		le_done(l, req, EALREADY);
	else if ((c = conn_new(l, d, req)) == NULL)
		le_done(l, req, ENOBUFS);
	else if ((error = open_channels(l, c, c->d.key.present)) != 0) {
		conn_done(l, c, error);
		conn_free(c);
	} else
		c->state = C_CONNECTING;
	le_rearm(l);
	return (0);
}

static void
list_done(void *arg, int error, size_t added __unused)
{
	struct ctx *x = arg;

	struct engine_event e;

	/* While freeing, hci_free() ends each list once: told at once. */
	if (x->l->freeing) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_DONE;
		e.req = x->req;
		e.error = error;
		x->l->fn(x->l->arg, &e);
	} else
		le_done(x->l, x->req, error);
	free(x);
}

int
le_reconnect_set(struct le *l, uint32_t req, const struct engine_device *devs,
    size_t n)
{
	struct hci_device hd[HCI_RECONNECT_MAX];
	struct hci_link links[HCI_LINKS_MAX];
	const struct engine_device *d;
	struct ctx *x;
	size_t i, j, nl;
	int error;

	if (n > HCI_RECONNECT_MAX || (n > 0 && devs == NULL))
		return (EINVAL);
	for (i = 0; i < n; i++) {
		if (!device_ok(&devs[i]))
			return (EINVAL);
		for (j = 0; j < i; j++)
			if (devs[j].dev == devs[i].dev)
				return (EINVAL);
	}
	if ((x = calloc(1, sizeof(*x))) == NULL)
		return (ENOMEM);
	explicit_bzero(l->list, sizeof(l->list));
	if (n > 0)
		memcpy(l->list, devs, n * sizeof(devs[0]));
	l->nlist = n;
	explicit_bzero(hd, sizeof(hd));
	for (i = 0; i < n; i++) {
		hd[i].type = devs[i].addr_type;
		memcpy(hd[i].addr, devs[i].addr, ENGINE_ADDR_SIZE);
		hd[i].has_irk = devs[i].has_irk;
		memcpy(hd[i].irk, devs[i].irk, HCI_IRK_SIZE);
	}
	x->l = l;
	x->kind = X_LIST;
	x->req = req;
	error = hci_reconnect_set(l->hci, hd, n, list_done, x);
	explicit_bzero(hd, sizeof(hd));
	if (error != 0) {
		free(x);
		le_done(l, req, error);
	}
	/* Links already open, as after a restart (K16): take the listed. */
	if (hci_links(l->hci, links, nitems(links), &nl) == 0)
		for (i = 0; i < nl; i++)
			if (links[i].role == 0 && (d = listed(l,
			    links[i].peer_type, links[i].peer)) != NULL &&
			    conn_by_dev(l, d->dev) == NULL &&
			    conn_by_handle(l, links[i].handle) == NULL)
				adopt(l, d, links[i].handle,
				    links[i].encrypted);
	le_rearm(l);
	return (0);
}

int
le_cancel(struct le *l, uint32_t req)
{
	struct conn *c;
	size_t i;

	if (req == 0)
		return (ENOENT);
	for (i = 0; i < LE_CONNS_MAX; i++) {
		c = &l->conns[i];
		if (!c->used || (c->req != req && c->pair_req != req))
			continue;
		if (c->req == req)
			conn_done(l, c, ECANCELED);
		else {
			le_pair_done(l, c, ECANCELED, 0, false);
			pair_abort(l, c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		}
		if (c->state == C_CONNECTING)
			conn_free(c);	/* closing the channels ends it */
		le_rearm(l);
		return (0);
	}
	return (ENOENT);
}

int
le_disconnect(struct le *l, uint32_t req, uint32_t dev)
{
	struct conn *c;

	if (dev == 0)
		return (EINVAL);
	if ((c = conn_by_dev(l, dev)) == NULL)
		le_done(l, req, ENOTCONN);
	else {
		/*
		 * A link with a handle is ended here (hang_up()); its
		 * Disconnection Complete finds no connection.
		 */
		if (c->state != C_CONNECTING)
			hang_up(l, c);
		conn_fail(l, c, ECANCELED);
		conn_free(c);	/* closing the channels */
		le_done(l, req, 0);
	}
	le_rearm(l);
	return (0);
}
