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
 * The Classic engine's pairing (G2b2a, D157), from classic.c (task Q10,
 * D603).  Constants from Core v7.0, Vol 4 Part E.
 */

#include <sys/endian.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <string.h>
#include <syslog.h>

#include "classic_impl.h"
#include "clock.h"
#include "hci.h"
#include "hci_codes.h"
#include "log.h"

/* Pairing (G2b2a, D157) */
#define	PACKET_TYPES		0xcc18	/* 7.1.5: DM1 DH1 DM3 DH3 DM5 DH5 */
#define	PSRM_R1			0x01	/* when not seen in an inquiry */
#define	IO_DISPLAY_YES_NO	0x01	/* 7.1.29, 7.7.41 */
#define	IO_NO_INPUT_OUTPUT	0x03	/* 7.1.29, 7.7.41 */
#define	AUTH_MITM		0x01	/* 7.7.41: set in 0x01, 0x03, 0x05 */
#define	AUTH_MAX		0x05	/* 7.7.41: the rest are reserved */
#define	PASSKEY_MAX		999999	/* 7.7.42, 7.7.48 */
#define	AUTH_DEDICATED		0x02	/* no MITM, dedicated bonding */
#define	KEY_DEBUG		0x03	/* 7.7.24: Debug Combination Key */
#define	ANSWER_SECONDS		25	/* within the LMP response timeout */

/* --- Pairing (G2b2a, D157; Vol 4 Part E) --- */

bool
pairing_with(const struct classic *c, const uint8_t *addr)
{
	return ((c->ps == P_CONNECT || c->ps == P_AUTH) &&
	    memcmp(c->paddr, addr, 6) == 0);
}

void
fail_once(struct classic *c, int error)
{
	if (c->perror == 0)
		c->perror = error;
}

void
pair_end(struct classic *c, int error)
{
	uint32_t req = c->preq;

	c->ps = P_NONE;
	c->asking = false;
	c->keyed = false;
	c->perror = 0;
	done(c, req, error);
	if (c->want && !radio_busy(c))
		inquire(c);		/* the scan goes on */
}

static void
closing(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	/* No Disconnection Complete will come: the link is gone already. */
	if (!c->freeing && c->ps == P_CLOSE && (error != 0 || status != 0))
		pair_end(c, c->perror);
}

/* Ends the pairing with result once the link is closed (7.1.6). */
void
pair_close(struct classic *c, int result)
{
	uint8_t p[3];

	if (c->asking) {
		send_addr(c, c->ask_neg, c->paddr);
		c->asking = false;
	}
	c->perror = result;
	c->ps = P_CLOSE;
	c->deadline = NOW() + 5000;
	le16enc(p, c->handle);
	p[2] = ERR_USER_ENDED;
	if (hci_cmd(c->hci, OP_DISCONNECT, p, sizeof(p), closing, c) != 0)
		pair_end(c, result);
}

void
auth_started(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing || c->ps != P_AUTH || (error == 0 && status == 0))
		return;
	log_msg(LOG_WARNING, "classic: authentication not started (status "
	    "%#x)", status);
	pair_close(c, EIO);
}

static void
connect_started(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing || c->ps != P_CONNECT || (error == 0 && status == 0))
		return;
	if (error == 0 && status == ERR_EXISTS)
		pair_end(c, EALREADY);	/* a link is up: not paired here */
	else
		pair_end(c, error != 0 ? error : ENOTCONN);
}

/* Create Connection (7.1.5), once the inquiry and names have stopped. */
void
pair_go(struct classic *c)
{
	uint8_t p[13];
	size_t i;
	int error;

	if (c->ps != P_WAIT || radio_busy(c))
		return;
	memcpy(p, c->paddr, 6);
	le16enc(p + 6, PACKET_TYPES);
	p[8] = PSRM_R1;
	p[9] = 0;			/* Reserved */
	le16enc(p + 10, 0);		/* clock offset not valid */
	for (i = 0; i < c->nseen; i++)
		if (memcmp(c->seen[i].addr, c->paddr, 6) == 0) {
			p[8] = c->seen[i].psrm;
			le16enc(p + 10, c->seen[i].clock);
		}
	p[12] = 0x01;			/* Allow_Role_Switch */
	c->ps = P_CONNECT;
	if ((error = hci_cmd(c->hci, OP_CONNECT, p, sizeof(p),
	    connect_started, c)) != 0)
		pair_end(c, error);
}

/* --- Pairing events (Vol 4 Part E 7.7) --- */

/* IO Capability Request (7.7.40): answered only in our pairing. */
void
on_io_req(struct classic *c, const uint8_t *p, size_t len)
{
	uint8_t q[9];

	if (len != 6)
		return;
	memcpy(q, p, 6);
	if (c->ps == P_AUTH && memcmp(c->paddr, p, 6) == 0) {
		/*
		 * A display only when the client can show a code (G2b2c): a
		 * device that needs a comparison then fails the pairing
		 * rather than getting an authenticated key nobody compared.
		 */
		q[6] = c->can_show ? IO_DISPLAY_YES_NO : IO_NO_INPUT_OUTPUT;
		q[7] = 0x00;			/* no OOB data */
		q[8] = AUTH_DEDICATED;
		(void)hci_cmd(c->hci, OP_IO_REPLY, q, 9, ignored, c);
	} else {
		log_msg(LOG_INFO, "classic: %s device asked to pair "
		    "outside a pairing: declined", known(c, p) ? "a paired" :
		    "an unknown");
		q[6] = ERR_NOT_ALLOWED;
		(void)hci_cmd(c->hci, OP_IO_NEG, q, 7, ignored, c);
	}
}

/*
 * IO Capability Response (7.7.41): BD_ADDR, IO_Capability,
 * OOB_Data_Present, Authentication_Requirements; kept for our pairing.
 */
void
on_io_resp(struct classic *c, const uint8_t *p, size_t len)
{
	if (len != 9 || c->ps != P_AUTH || memcmp(c->paddr, p, 6) != 0)
		return;
	c->peer_known = true;
	c->peer_io = p[6];
	c->peer_auth = p[8];
}

/*
 * Whether this pairing is Numeric Comparison with both displaying and
 * confirming (Vol 3 Part C 5.2.2.6, Table 5.7): we say DisplayYesNo, and
 * the device has a display and asks for MITM protection.  Otherwise it
 * is Just Works, the number meaningless.
 */
static bool
comparing(const struct classic *c)
{
	return (c->can_show && c->peer_known &&
	    c->peer_io == IO_DISPLAY_YES_NO && c->peer_auth <= AUTH_MAX &&
	    (c->peer_auth & AUTH_MITM) != 0);
}

/*
 * User Confirmation Request (7.7.42): BD_ADDR, Numeric_Value.  A host
 * with a display "shall display the Numeric_Value": in a comparison it
 * is asked as ENGINE_Q_COMPARE (G2b2c), otherwise agreement is asked.
 */
void
on_confirm_req(struct classic *c, const uint8_t *p, size_t len)
{
	struct engine_event e;
	uint32_t value;

	if (len != 10)
		return;
	if (c->ps != P_AUTH || memcmp(c->paddr, p, 6) != 0 || c->asking) {
		log_msg(LOG_INFO, "classic: a confirmation outside a "
		    "pairing: declined");
		send_addr(c, OP_CONFIRM_NEG, p);
		return;
	}
	memset(&e, 0, sizeof(e));
	e.req = c->preq;
	e.dev = c->pdev;
	e.seconds = ANSWER_SECONDS;
	if (comparing(c)) {
		if ((value = le32dec(p + 6)) > PASSKEY_MAX) {
			log_msg(LOG_WARNING, "classic: a number to compare "
			    "out of range: declined");
			send_addr(c, OP_CONFIRM_NEG, p);
			fail_once(c, EAUTH);
			return;
		}
		e.kind = ENGINE_QUESTION;
		e.question = ENGINE_Q_COMPARE;
		e.code = value;
	} else
		e.kind = ENGINE_NEEDS_AGREEMENT;
	c->asking = true;
	c->ask_neg = OP_CONFIRM_NEG;
	c->ask_until = NOW() + ANSWER_SECONDS * 1000;
	queue(c, &e);
	rearm(c);
}

/*
 * User Passkey Notification (7.7.48): BD_ADDR, Passkey.  We display, a
 * keyboard types it (Table 5.7): shown as ENGINE_Q_SHOW_CODE, as in LE
 * pairing (G2b2c, D210).  Nothing is answered.
 */
void
on_passkey_note(struct classic *c, const uint8_t *p, size_t len)
{
	struct engine_event e;
	uint32_t value;

	if (len != 10 || c->ps != P_AUTH || memcmp(c->paddr, p, 6) != 0)
		return;
	if ((value = le32dec(p + 6)) > PASSKEY_MAX) {
		log_msg(LOG_WARNING, "classic: a passkey out of range");
		return;
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = c->preq;
	e.dev = c->pdev;
	e.question = ENGINE_Q_SHOW_CODE;
	e.code = value;
	e.seconds = ANSWER_SECONDS;
	queue(c, &e);
}

/* PIN Code Request (7.7.22) during our pairing: asked (G2b2b, D165). */
void
on_pin_req(struct classic *c, const uint8_t *p, size_t len)
{
	struct engine_event e;

	if (len != 6)
		return;
	if (c->ps != P_AUTH || memcmp(c->paddr, p, 6) != 0 || c->asking) {
		log_msg(LOG_INFO, "classic: %s device asked for a PIN outside "
		    "a pairing: declined", known(c, p) ? "a paired" :
		    "an unknown");
		send_addr(c, OP_PIN_NEG, p);
		return;
	}
	c->asking = true;
	c->ask_neg = OP_PIN_NEG;
	c->ask_until = NOW() + ANSWER_SECONDS * 1000;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = c->preq;
	e.dev = c->pdev;
	e.question = ENGINE_Q_ENTER_PIN;
	e.seconds = ANSWER_SECONDS;
	queue(c, &e);
	rearm(c);
}

/* Methods not offered: a passkey, out-of-band data. */
void
on_refused(struct classic *c, uint16_t op, const uint8_t *p, size_t len,
    const char *what)
{
	if (len != 6)
		return;
	if (pairing_with(c, p)) {
		log_msg(LOG_WARNING, "classic: the device asked for %s, which "
		    "is not supported yet", what);
		fail_once(c, ENOTSUP);
	} else
		log_msg(LOG_INFO, "classic: %s device asked for %s outside "
		    "a pairing: declined", known(c, p) ? "a paired" :
		    "an unknown", what);
	send_addr(c, op, p);
}

/* Link Key Notification (7.7.24): BD_ADDR, Link_Key, Key_Type. */
void
on_key(struct classic *c, const uint8_t *p, size_t len)
{
	struct engine_event e;

	if (len != 6 + ENGINE_KEY_SIZE + 1 || c->ps != P_AUTH ||
	    memcmp(c->paddr, p, 6) != 0)
		return;
	if (p[6 + ENGINE_KEY_SIZE] == KEY_DEBUG) {
		log_msg(LOG_WARNING, "classic: a debug key was made: not "
		    "kept");
		fail_once(c, EAUTH);
		return;
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_KEYS;
	e.req = c->preq;
	e.dev = c->pdev;
	e.keys.has_link = true;
	memcpy(e.keys.link, p + 6, ENGINE_KEY_SIZE);
	e.keys.link_type = p[6 + ENGINE_KEY_SIZE];
	queue(c, &e);
	explicit_bzero(&e, sizeof(e));
	c->keyed = true;
}

/* Simple Pairing Complete (7.7.45): Status, BD_ADDR. */
void
on_ssp_done(struct classic *c, const uint8_t *p, size_t len)
{
	if (len == 7 && p[0] != 0 && c->ps == P_AUTH &&
	    memcmp(c->paddr, p + 1, 6) == 0) {
		log_msg(LOG_NOTICE, "classic: pairing failed (status %#x)",
		    p[0]);
		fail_once(c, EAUTH);
	}
}

void
pair_timer(struct classic *c)
{
	uint64_t now;

	if (c->ps != P_AUTH && c->ps != P_CLOSE)
		return;
	now = NOW();
	if (c->asking && now >= c->ask_until) {
		send_addr(c, c->ask_neg, c->paddr);
		c->asking = false;
		fail_once(c, ETIMEDOUT);
	}
	if (now < c->deadline)
		return;
	if (c->ps == P_AUTH)
		pair_close(c, ETIMEDOUT);
	else
		pair_end(c, c->perror);		/* no Disconnection Complete */
}

/* --- Calls --- */

int
classic_pair(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t addr[6], bool can_show)
{

	if (!c->ready) {
		done(c, req, ENOTSUP);
		return (0);
	}
	if (c->ps != P_NONE) {
		done(c, req, EBUSY);
		return (0);
	}
	c->preq = req;
	c->pdev = dev;
	memcpy(c->paddr, addr, 6);
	c->ps = P_WAIT;
	c->perror = 0;
	c->keyed = false;
	c->asking = false;
	c->can_show = can_show;
	c->peer_known = false;
	if (c->stray && memcmp(c->stray_addr, addr, 6) == 0)
		c->stray = false;
	/* Paging and inquiry together are not asked of the adapter. */
	if (c->inquiring && hci_cmd(c->hci, OP_INQUIRY_CANCEL, NULL, 0,
	    cancelled, c) != 0)
		c->inquiring = false;
	pair_go(c);
	rearm(c);
	return (0);
}

int
classic_answer(struct classic *c, uint32_t req, bool yes)
{

	if (c->ps != P_AUTH || req != c->preq || !c->asking ||
	    c->ask_neg != OP_CONFIRM_NEG)
		return (ENOENT);
	c->asking = false;
	if (yes)
		send_addr(c, OP_CONFIRM, c->paddr);
	else {
		send_addr(c, OP_CONFIRM_NEG, c->paddr);
		fail_once(c, EPERM);
	}
	rearm(c);
	return (0);
}

int
classic_pin(struct classic *c, uint32_t req, const char *pin, size_t len)
{
	uint8_t q[6 + 1 + 16];

	if (c->ps != P_AUTH || req != c->preq || !c->asking ||
	    c->ask_neg != OP_PIN_NEG)
		return (ENOENT);
	if (len > 16)
		return (EINVAL);
	c->asking = false;
	if (pin == NULL || len == 0) {
		send_addr(c, OP_PIN_NEG, c->paddr);
		fail_once(c, EPERM);
	} else {
		/* 7.1.12: BD_ADDR, PIN_Code_Length, PIN_Code (16 octets) */
		memset(q, 0, sizeof(q));
		memcpy(q, c->paddr, 6);
		q[6] = (uint8_t)len;
		memcpy(q + 7, pin, len);
		(void)hci_cmd(c->hci, OP_PIN_REPLY, q, sizeof(q), ignored, c);
		explicit_bzero(q, sizeof(q));
	}
	rearm(c);
	return (0);
}

int
classic_cancel(struct classic *c, uint32_t req)
{

	if (c->ps == P_NONE || req != c->preq)
		return (ENOENT);
	switch (c->ps) {
	case P_CONNECT:
		c->stray = true;
		memcpy(c->stray_addr, c->paddr, 6);
		/* FALLTHROUGH */
	case P_WAIT:
		pair_end(c, ECANCELED);
		break;
	case P_AUTH:
		pair_close(c, ECANCELED);
		break;
	default:			/* P_CLOSE */
		c->perror = ECANCELED;
		break;
	}
	rearm(c);
	return (0);
}
