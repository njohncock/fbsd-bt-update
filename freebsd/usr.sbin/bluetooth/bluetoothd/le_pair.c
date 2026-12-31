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
 * The LE engine's pairing, through le_pairing.c, and the pair and answer
 * calls (le.h).
 * Section numbers are those of Bluetooth Core v7.0, Vol 4, Part E, unless
 * another part is named.
 */

#include <sys/types.h>
#include <sys/endian.h>
#include <sys/event.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <string.h>
#include <syslog.h>

#include "le_impl.h"
#include "log.h"

/* --- The end of a pairing --- */

/* The pairing request ends; reason and remote for a Pairing Failed. */
void
le_pair_done(struct le *l, struct conn *c, int error, uint8_t reason,
    bool remote)
{
	struct engine_event e;

	if (c->pair_req == 0)
		return;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = c->pair_req;
	e.error = error;
	e.dev = c->d.dev;
	e.reason = reason;
	e.remote = remote;
	le_queue(l, &e);
	c->pair_req = 0;
	c->waiting = c->refused = false;
}

/* --- What le_pairing.c asks of the engine --- */

static int
p_send(void *arg, const uint8_t *pdu, size_t len)
{
	struct conn *c = arg;

	if (c->smp < 0 ||
	    send(c->smp, pdu, len, MSG_NOSIGNAL) != (ssize_t)len)
		return (-1);
	return (0);
}

/* LE Enable Encryption [v1] with the STK or LTK of pairing (7.8.24). */
static int
p_encrypt(void *arg, const uint8_t ltk[LE_CRYPTO_KEY_SIZE], uint16_t ediv,
    const uint8_t rand[8])
{
	struct conn *c = arg;
	ng_hci_le_start_encryption_cp cp;
	int error;

	memset(&cp, 0, sizeof(cp));
	cp.connection_handle = htole16(c->handle);
	memcpy(&cp.random_number, rand, sizeof(cp.random_number));
	cp.encrypted_diversifier = htole16(ediv);
	memcpy(cp.long_term_key, ltk, sizeof(cp.long_term_key));
	error = command(c->l, X_ENC, 0, c->id, NG_HCI_OPCODE(NG_HCI_OGF_LE,
	    NG_HCI_OCF_LE_START_ENCRYPTION), &cp, sizeof(cp));
	explicit_bzero(&cp, sizeof(cp));
	if (error != 0)
		return (-1);
	c->pair_enc = true;
	return (0);
}

static int
seconds_left(const struct conn *c)
{
	time_t d = le_pairing_deadline(c->pc), now = clock_s();

	return (d == 0 || d <= now ? 0 : (int)(d - now));
}

static void
p_passkey(void *arg, uint32_t passkey)
{
	struct conn *c = arg;
	struct engine_event e;

	if (c->pair_req == 0)
		return;
	if (!c->can_show) {
		/* After le_pairing.c has returned: see pair_after(). */
		c->abort_reason = LE_PAIRING_ERR_PASSKEY_ENTRY_FAILED;
		c->abort_error = ENOTSUP;
		return;
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = c->pair_req;
	e.dev = c->d.dev;
	e.question = ENGINE_Q_SHOW_CODE;
	e.code = passkey;
	e.seconds = seconds_left(c);
	le_queue(c->l, &e);
}

/* Just Works: stop until le_answer() (docs/engine.md; K53). */
static void
p_needs_agreement(void *arg)
{
	struct conn *c = arg;
	struct engine_event e;

	c->waiting = true;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_NEEDS_AGREEMENT;
	e.req = c->pair_req;
	e.dev = c->d.dev;
	e.seconds = seconds_left(c);
	le_queue(c->l, &e);
}

/*
 * Pairing starts only when a user asks (docs/engine.md, section 5).  A
 * device being secured with its key is answered by that; any other is
 * told Pairing Not Supported (Vol 3 Part H, 2.4.6).
 */
static void
p_security_request(void *arg, uint8_t auth_req)
{
	struct conn *c = arg;

	if (c->state == C_ENCRYPTING || c->state == C_SECURED ||
	    c->pair_req != 0)
		return;
	log_msg(LOG_INFO, "le: device %u asked to pair (AuthReq %#x); " \
	    "refused, nobody asked for it", c->d.dev, auth_req);
	(void)le_pairing_reject(c->pc, LE_PAIRING_ERR_PAIRING_NOT_SUPPORTED);
}

static void
p_paired(void *arg, const struct le_pairing_keys *k)
{
	struct conn *c = arg;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_KEYS;
	e.req = c->pair_req;
	e.dev = c->d.dev;
	e.keys.key.present = k->have_ltk != 0;
	memcpy(e.keys.key.ltk, k->ltk, ENGINE_KEY_SIZE);
	e.keys.key.ediv = k->ediv;
	memcpy(e.keys.key.rand, k->rand, sizeof(e.keys.key.rand));
	e.keys.key.size = k->key_size;
	e.keys.key.authenticated = k->authenticated != 0;
	e.keys.key.sc = k->sc != 0;
	e.keys.has_irk = k->have_irk != 0;
	memcpy(e.keys.irk, k->irk, ENGINE_KEY_SIZE);
	e.keys.has_id = k->have_id_addr != 0;
	e.keys.id_type = k->id_addr_type;
	memcpy(e.keys.id_addr, k->id_addr, ENGINE_ADDR_SIZE);
	explicit_bzero(&c->d.key, sizeof(c->d.key));
	c->d.key = e.keys.key;
	le_queue(c->l, &e);
	explicit_bzero(&e, sizeof(e));
	log_msg(LOG_INFO, "le: device %u paired, key size %u", c->d.dev,
	    k->key_size);
	secured(c->l, c);
	le_pair_done(c->l, c, 0, 0, false);
}

static void
p_failed(void *arg, int how, uint8_t reason)
{
	struct conn *c = arg;
	int error;

	c->pair_enc = false;
	if (c->state == C_PAIRING)
		c->state = C_LINKED;
	switch (how) {
	case LE_PAIRING_FAIL_LOCAL:
		error = c->refused ? EPERM : EAUTH;
		break;
	case LE_PAIRING_FAIL_REMOTE:
		error = EAUTH;
		break;
	case LE_PAIRING_FAIL_TIMEOUT:
		error = ETIMEDOUT;
		break;
	default:
		error = EIO;
		break;
	}
	if (reason == LE_PAIRING_ERR_ENCRYPTION_KEY_SIZE &&
	    how == LE_PAIRING_FAIL_LOCAL)	/* H1, D501 */
		log_msg(LOG_WARNING, "le: device %u offered a key of %u "
		    "octets, fewer than %d: pairing refused", c->d.dev,
		    le_pairing_key_size(c->pc), LE_PAIRING_MIN_KEY_SIZE);
	log_msg(LOG_INFO, "le: pairing with device %u failed: %s, reason %#x",
	    c->d.dev, strerror(error), reason);
	le_pair_done(c->l, c, error, reason, how == LE_PAIRING_FAIL_REMOTE);
}

static const struct le_pairing_ops pairing_ops = {
	.send = p_send,
	.encrypt = p_encrypt,
	.passkey = p_passkey,
	.needs_agreement = p_needs_agreement,
	.security_request = p_security_request,
	.paired = p_paired,
	.failed = p_failed,
};

/* Our address is the adapter's public one, as scanning says (7.8.10). */
static struct le_pairing_conn *
pc_new(struct le *l, struct conn *c)
{
	return (le_pairing_conn_new(&pairing_ops, c, 0, l->addr,
	    c->d.addr_type, c->d.addr));
}

/* --- A pairing's course --- */

/*
 * Ends a running pairing at once: Pairing Failed (Vol 3 Part H, 3.5.5),
 * then a fresh pairing state, since le_pairing_reject() can stop one only
 * while it waits for agreement.  The request has ended already.
 */
void
pair_abort(struct le *l, struct conn *c, uint8_t reason)
{
	uint8_t pdu[2] = { LE_PAIRING_PAIRING_FAILED, reason };

	if (c->pc == NULL)
		return;
	if (le_pairing_reject(c->pc, reason) != 0 &&
	    le_pairing_busy(c->pc)) {
		(void)p_send(c, pdu, sizeof(pdu));
		le_pairing_conn_free(c->pc);
		c->pc = pc_new(l, c);
	}
	c->pair_enc = c->waiting = false;
	if (c->state == C_PAIRING)
		c->state = C_LINKED;
}

/* What a callback left to do once le_pairing.c had returned. */
static void
pair_after(struct le *l, struct conn *c)
{
	int error = c->abort_error;
	uint8_t reason = c->abort_reason;

	if (error == 0)
		return;
	c->abort_error = 0;
	c->abort_reason = 0;
	le_pair_done(l, c, error, reason, false);
	pair_abort(l, c, reason);
}

static void
pair_start(struct le *l, struct conn *c)
{
	if (c->pc == NULL || le_pairing_start(c->pc) != 0) {
		le_pair_done(l, c, c->pc == NULL ? ENOMEM : EIO, 0, false);
		return;
	}
	c->state = C_PAIRING;
	pair_after(l, c);
}

/* c has just been linked: it can be paired, or asked to pair. */
void
pair_link(struct le *l, struct conn *c)
{
	if ((c->pc = pc_new(l, c)) == NULL)
		log_msg(LOG_WARNING, "le: no pairing state for device %u",
		    c->d.dev);
	if (c->pair_req != 0)
		pair_start(l, c);
}

/* The result of pairing's encryption; status as the event's (7.7.8). */
void
pair_encrypted(struct le *l, struct conn *c, uint8_t status)
{
	c->pair_enc = false;
	le_pairing_encrypted(c->pc, status);
	pair_after(l, c);
}

/* The SMP channel is readable: each read is one PDU. */
void
smp_input(struct le *l, struct conn *c)
{
	uint8_t b[LE_PAIRING_MAX_PDU + 1];
	struct kevent k;
	ssize_t r;

	for (;;) {
		r = recv(c->smp, b, sizeof(b), MSG_DONTWAIT);
		if (r < 0 && (errno == EAGAIN || errno == EINTR))
			break;
		if (r <= 0) {
			/* The link's end comes from hci.c. */
			EV_SET(&k, c->smp, EVFILT_READ, EV_DELETE, 0, 0, NULL);
			(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
			break;
		}
		if (c->pc == NULL)
			continue;	/* no link yet: not ours */
		/* le_pairing.c checks each length too (rule 5). */
		if ((size_t)r > LE_PAIRING_MAX_PDU) {
			log_msg(LOG_NOTICE, "le: SMP PDU of %zd octets from " \
			    "device %u dropped", r, c->d.dev);
			continue;
		}
		le_pairing_input(c->pc, b, (size_t)r);
		pair_after(l, c);
		if (!c->used)
			break;
	}
	explicit_bzero(b, sizeof(b));
}

/* --- Calls --- */

int
le_pair(struct le *l, uint32_t req, const struct engine_device *d,
    bool can_show)
{
	struct conn *c;
	size_t i;
	int error;

	if (d == NULL || !device_ok(d))
		return (EINVAL);
	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && l->conns[i].pair_req != 0) {
			le_done(l, req, EBUSY);	/* one at a time */
			return (0);
		}
	if ((c = conn_by_dev(l, d->dev)) != NULL) {
		if (c->state == C_SECURED)
			le_done(l, req, EALREADY);
		else if (c->state != C_LINKED || c->pc == NULL)
			le_done(l, req, EBUSY);
		else {
			c->pair_req = req;
			c->can_show = can_show;
			pair_start(l, c);
		}
	} else if ((c = conn_new(l, d, 0)) == NULL)
		le_done(l, req, ENOBUFS);
	else {
		c->pair_req = req;
		c->can_show = can_show;
		/* ATT waits for the encryption that pairing brings. */
		if ((error = open_channels(l, c, true)) != 0) {
			le_pair_done(l, c, error, 0, false);
			conn_free(c);
		} else
			c->state = C_CONNECTING;
	}
	le_rearm(l);
	return (0);
}

int
le_answer(struct le *l, uint32_t req, bool yes)
{
	struct conn *c;
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++) {
		c = &l->conns[i];
		if (!c->used || req == 0 || c->pair_req != req || !c->waiting)
			continue;
		c->waiting = false;
		if (yes)
			(void)le_pairing_agree(c->pc);
		else {
			/* MITM cannot be had: Table 3.7, 0x03. */
			c->refused = true;
			(void)le_pairing_reject(c->pc,
			    LE_PAIRING_ERR_AUTH_REQUIREMENTS);
		}
		pair_after(l, c);
		le_rearm(l);
		return (0);
	}
	return (ENOENT);
}
