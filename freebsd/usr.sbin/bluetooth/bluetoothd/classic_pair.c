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
#define	AUTH_GENERAL		0x04	/* no MITM, general bonding (G14) */
#define	KEY_DEBUG		0x03	/* 7.7.24: Debug Combination Key */
#define	ANSWER_SECONDS		25	/* within the LMP response timeout */

/* A pairing started by the other device (G14) */
#define	HANDLE_NONE		0xffff	/* no link seen: matches none */
#define	NAME_WAIT_MS		3000	/* its name, before the IO reply */
#define	TGAP103_MS		30720	/* GAP Table A.1: discoverable */
#define	COD_LIMITED		(1u << 13) /* Assigned Numbers 2.8.1 */

static void	io_reply(struct classic *c);
static void	disc_back(struct classic *c, enum dstep from);
static void	disc_step(struct classic *c, enum dstep s);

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
	c->incoming = false;
	c->ssp_ok = false;
	c->bond_naming = false;
	c->io_pending = false;
	c->req_have = false;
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

/*
 * IO Capability Request Reply (7.1.29).  A display only when the client
 * can show a code (G2b2c): a device that needs a comparison then fails
 * the pairing rather than getting an authenticated key nobody compared.
 * A device pairing in the window gets general bonding without MITM
 * protection (G14, D625): one that asks for MITM protection still
 * compares, the IO capabilities deciding (Vol 3 Part C 5.2.2.6), and one
 * with no display pairs Just Works without a key to refuse.  One that
 * asks for no bonding is declined: nothing would be kept.
 */
static void
io_reply(struct classic *c)
{
	uint8_t q[9];

	c->io_pending = false;
	memcpy(q, c->paddr, 6);
	if (c->incoming && c->peer_known && c->peer_auth < AUTH_DEDICATED) {
		log_msg(LOG_NOTICE, "classic: the device asked to pair "
		    "without bonding: declined");
		q[6] = ERR_NOT_ALLOWED;
		(void)hci_cmd(c->hci, OP_IO_NEG, q, 7, ignored, c);
		pair_end(c, ENOTSUP);
		return;
	}
	q[6] = c->can_show ? IO_DISPLAY_YES_NO : IO_NO_INPUT_OUTPUT;
	q[7] = 0x00;			/* no OOB data */
	q[8] = c->incoming ? AUTH_GENERAL : AUTH_DEDICATED;
	(void)hci_cmd(c->hci, OP_IO_REPLY, q, 9, ignored, c);
}

static void
name_sent(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing || (error == 0 && status == 0) || !c->bond_naming)
		return;
	c->bond_naming = false;		/* no Complete will come */
	if (c->io_pending)
		io_reply(c);
}

/*
 * An unknown device starts pairing in the window (G14): the window's one
 * pairing, on the link it made.  Its name is asked (Remote Name Request,
 * 7.1.19), so that the question can show it; the IO reply waits up to
 * NAME_WAIT_MS for it, well inside the LMP response timeout.
 */
static void
incoming_start(struct classic *c, const uint8_t *addr)
{
	const struct clink *l;
	struct engine_event e;
	uint8_t q[10];

	c->ps = P_AUTH;
	c->incoming = true;
	memcpy(c->paddr, addr, 6);
	l = classic_link(c, addr);
	c->handle = l != NULL ? l->handle : HANDLE_NONE;
	c->deadline = NOW() + PAIR_MS;
	c->peer_known = false;
	c->asking = false;
	c->keyed = false;
	c->ssp_ok = false;
	c->perror = 0;
	log_msg(LOG_NOTICE, "classic: an unknown device asks to pair, in "
	    "the window btctl accept opened");
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_PAIR_FROM;
	e.req = c->preq;
	e.found.classic = true;
	memcpy(e.found.addr, addr, ENGINE_ADDR_SIZE);
	e.found.rssi = 127;		/* not measured */
	e.found.connectable = true;
	if (c->req_have && memcmp(c->req_addr, addr, 6) == 0) {
		e.found.has_class = true;	/* its Connection Request's */
		e.found.class_of_device = c->req_cod;
	}
	queue(c, &e);
	memcpy(q, addr, 6);
	q[6] = PSRM_R1;
	q[7] = 0;			/* Reserved */
	le16enc(q + 8, 0);		/* clock offset not valid */
	c->bond_naming = hci_cmd(c->hci, OP_NAME, q, sizeof(q), name_sent,
	    c) == 0;
	c->io_until = NOW() + NAME_WAIT_MS;
}

/* Remote Name Request Complete (7.7.7) for the device pairing (G14). */
bool
incoming_name(struct classic *c, const uint8_t *p, size_t len)
{
	struct engine_event e;
	size_t n;

	if (!c->bond_naming || len != LEN_NAME ||
	    memcmp(p + 1, c->paddr, 6) != 0)
		return (false);
	c->bond_naming = false;
	if (p[0] == 0 && (n = strnlen((const char *)p + 7, NAME_SIZE)) > 0) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_FOUND;
		e.found.classic = true;
		memcpy(e.found.addr, c->paddr, ENGINE_ADDR_SIZE);
		e.found.rssi = 127;
		e.found.connectable = true;
		e.found.name_len = (uint8_t)(n > ENGINE_NAME_MAX ?
		    ENGINE_NAME_MAX : n);
		memcpy(e.found.name, p + 7, e.found.name_len);
		queue(c, &e);
	}
	if (c->io_pending)
		io_reply(c);
	return (true);
}

/* IO Capability Request (7.7.40): answered only in our pairing. */
void
on_io_req(struct classic *c, const uint8_t *p, size_t len)
{
	uint8_t q[9];

	if (len != 6)
		return;
	memcpy(q, p, 6);
	if (c->ps == P_BOND && !known(c, p))
		incoming_start(c, p);
	if (c->ps == P_AUTH && memcmp(c->paddr, p, 6) == 0) {
		if (c->incoming && c->bond_naming) {
			c->io_pending = true;	/* its name first */
			rearm(c);
		} else
			io_reply(c);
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
	if (len != 9)
		return;
	/* A responder hears the device's first (G14). */
	if (c->ps == P_BOND && !known(c, p))
		incoming_start(c, p);
	if (c->ps != P_AUTH || memcmp(c->paddr, p, 6) != 0)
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
	} else if (c->incoming) {
		/* No code, and no agreement given before (G14). */
		e.kind = ENGINE_QUESTION;
		e.question = ENGINE_Q_INCOMING;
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
	if ((c->ps == P_AUTH && c->incoming && memcmp(c->paddr, p, 6) == 0) ||
	    (c->ps == P_BOND && !known(c, p))) {
		/* A deviation from GAP 4.3.2.1, agreed (G14, D625). */
		log_msg(LOG_NOTICE, "classic: a device without Secure Simple "
		    "Pairing asked to pair with a PIN: declined, as pairings "
		    "it starts take no PIN; pair it with btctl pair --pin");
		send_addr(c, OP_PIN_NEG, p);
		if (c->ps == P_AUTH)
			pair_end(c, ENOTSUP);
		return;
	}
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
		if (c->incoming)
			pair_close(c, EAUTH);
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
	/* The responder has no Authentication Complete (G14). */
	if (c->incoming && c->ssp_ok)
		pair_end(c, 0);
}

/*
 * Authentication Complete on the link of a device pairing in the window
 * (G14): not expected, the device being the initiator; taken as the end
 * if it comes.  The link is the device's, and stays.
 */
void
on_auth_incoming(struct classic *c, uint8_t status)
{
	if (status != 0) {
		fail_once(c, EAUTH);
		pair_end(c, c->perror);
	} else if (c->keyed)
		pair_end(c, 0);
}

/* Simple Pairing Complete (7.7.45): Status, BD_ADDR. */
void
on_ssp_done(struct classic *c, const uint8_t *p, size_t len)
{
	if (len != 7 || c->ps != P_AUTH || memcmp(c->paddr, p + 1, 6) != 0)
		return;
	if (p[0] != 0) {
		log_msg(LOG_NOTICE, "classic: pairing failed (status %#x)",
		    p[0]);
		fail_once(c, EAUTH);
		if (c->incoming)
			pair_end(c, c->perror);
	} else if (c->incoming) {
		c->ssp_ok = true;
		if (c->keyed)
			pair_end(c, 0);
	}
}

void
pair_timer(struct classic *c)
{
	uint64_t now;

	now = NOW();
	if (c->ps == P_BOND && now >= c->bond_until) {
		log_msg(LOG_NOTICE, "classic: no device paired in the window");
		pair_end(c, ETIMEDOUT);
	}
	if (c->io_pending && now >= c->io_until)
		io_reply(c);
	if (c->disc == D_ON && c->ps != P_BOND && now >= c->disc_min) {
		c->disc = D_CLOSING;
		disc_back(c, DS_SCAN_BACK);
	}
	if (c->ps != P_AUTH && c->ps != P_CLOSE)
		return;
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

/* ms until pair_timer() has work, or -1: none */
int
pair_timeout(const struct classic *c)
{
	uint64_t now = NOW(), end = UINT64_MAX;

	if (c->ps == P_AUTH || c->ps == P_CLOSE)
		end = c->asking && c->ask_until < c->deadline ?
		    c->ask_until : c->deadline;
	if (c->ps == P_BOND && c->bond_until < end)
		end = c->bond_until;
	if (c->io_pending && c->io_until < end)
		end = c->io_until;
	if (c->disc == D_ON && c->ps != P_BOND && c->disc_min < end)
		end = c->disc_min;
	if (end == UINT64_MAX)
		return (-1);
	return (end <= now ? 0 : (int)(end - now));
}

/* --- Discoverable for the window (G14; GAP 4.1) --- */

static void
put3(uint8_t *p, uint32_t v)
{
	p[0] = v & 0xff;
	p[1] = (v >> 8) & 0xff;
	p[2] = (v >> 16) & 0xff;
}

/* Scan_Enable afterwards: as it was, page scan kept if wanted (G7c). */
static uint8_t
scan_after(const struct classic *c)
{
	return (c->disc_scan | (classic_page_wanted(c) ? 0x02 : 0x00));
}

static void
disc_done(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;
	bool ok = error == 0 && status == 0;

	if (c->freeing)
		return;
	switch (c->dstep) {
	case DS_SCAN_READ:
		if (!ok || len < 2 || ret[1] > 3) {
			log_msg(LOG_WARNING, "classic: not made discoverable: "
			    "Scan_Enable not read (status %#x)", status);
			c->disc = D_OFF;
			c->dstep = DS_NONE;
			return;
		}
		c->disc_scan = ret[1];
		disc_step(c, DS_COD_READ);
		return;
	case DS_COD_READ:
		if (!ok || len < 4)
			break;
		c->disc_cod = (uint32_t)ret[1] | (uint32_t)ret[2] << 8 |
		    (uint32_t)ret[3] << 16;
		disc_step(c, DS_NIAC_READ);
		return;
	case DS_NIAC_READ:
		if (!ok || len < 2 || ret[1] < 2)
			break;		/* the GIAC only: general mode */
		disc_step(c, DS_IAC_READ);
		return;
	case DS_IAC_READ:
		if (!ok || len < 2 || ret[1] < 1 || ret[1] > IACS_SAVED_MAX ||
		    len < 2 + 3 * (size_t)ret[1])
			break;
		c->disc_niac = ret[1];
		memcpy(c->disc_iac, ret + 2, 3 * (size_t)ret[1]);
		disc_step(c, DS_IAC_WRITE);
		return;
	case DS_IAC_WRITE:
		if (!ok)
			break;
		c->iac_set = true;
		disc_step(c, DS_COD_WRITE);
		return;
	case DS_COD_WRITE:
		if (!ok)
			break;
		c->cod_set = true;
		c->limited = true;
		disc_step(c, DS_SCAN_WRITE);
		return;
	case DS_IAC_UNDO:
		if (!ok) {
			/* The LIAC stays: general mode must not answer it. */
			log_msg(LOG_WARNING, "classic: not made discoverable: "
			    "the inquiry access codes not put back (status "
			    "%#x)", status);
			c->disc = D_CLOSING;
			disc_back(c, DS_SCAN_BACK);
			return;
		}
		c->iac_set = false;
		disc_step(c, DS_SCAN_WRITE);
		return;
	case DS_SCAN_WRITE:
		if (!ok) {
			log_msg(LOG_WARNING, "classic: not made discoverable "
			    "(status %#x)", status);
			c->disc = D_CLOSING;
			disc_back(c, DS_COD_BACK);
			return;
		}
		c->scan_set = true;
		c->disc = D_ON;
		c->dstep = DS_NONE;
		c->disc_min = NOW() + TGAP103_MS;
		log_msg(LOG_NOTICE, "classic: discoverable, in %s "
		    "discoverable mode", c->limited ? "limited" : "general");
		rearm(c);
		return;
	case DS_SCAN_BACK:
		if (ok)
			c->scan_set = false;
		else
			log_msg(LOG_WARNING, "classic: Scan_Enable not put back "
			    "(status %#x)", status);
		disc_back(c, DS_COD_BACK);
		return;
	case DS_COD_BACK:
		if (ok)
			c->cod_set = false;
		else
			log_msg(LOG_WARNING, "classic: the Class of Device not "
			    "put back (status %#x)", status);
		disc_back(c, DS_IAC_BACK);
		return;
	case DS_IAC_BACK:
		if (ok)
			c->iac_set = false;
		else
			log_msg(LOG_WARNING, "classic: the inquiry access codes "
			    "not put back (status %#x)", status);
		disc_back(c, DS_NONE);
		return;
	default:
		return;
	}
	/* A step of limited mode failed: general discoverable mode. */
	log_msg(LOG_NOTICE, "classic: limited discoverable mode not set up "
	    "(status %#x): general discoverable mode", status);
	c->limited = false;
	disc_step(c, c->iac_set ? DS_IAC_UNDO : DS_SCAN_WRITE);
}

/* One step's command, its answer in disc_done(). */
static void
disc_step(struct classic *c, enum dstep s)
{
	static const uint16_t op[] = {
		[DS_SCAN_READ] = OP_SCAN_READ, [DS_COD_READ] = OP_COD_READ,
		[DS_NIAC_READ] = OP_NIAC_READ, [DS_IAC_READ] = OP_IAC_READ,
		[DS_IAC_WRITE] = OP_IAC_WRITE, [DS_COD_WRITE] = OP_COD_WRITE,
		[DS_IAC_UNDO] = OP_IAC_WRITE, [DS_SCAN_WRITE] = OP_SCAN_WRITE,
		[DS_SCAN_BACK] = OP_SCAN_WRITE, [DS_COD_BACK] = OP_COD_WRITE,
		[DS_IAC_BACK] = OP_IAC_WRITE,
	};
	uint8_t p[1 + 3 * IACS_SAVED_MAX];
	size_t len = 0;
	int error;

	switch (s) {
	case DS_IAC_WRITE:	/* 7.3.45: the LIAC and the GIAC */
		p[0] = 2;
		put3(p + 1, LIAC);
		put3(p + 4, GIAC);
		len = 7;
		break;
	case DS_COD_WRITE:	/* GAP 4.1.2.2: bit 13 */
		put3(p, c->disc_cod | COD_LIMITED);
		len = 3;
		break;
	case DS_COD_BACK:
		put3(p, c->disc_cod);
		len = 3;
		break;
	case DS_IAC_UNDO:
	case DS_IAC_BACK:
		p[0] = c->disc_niac;
		memcpy(p + 1, c->disc_iac, 3 * (size_t)c->disc_niac);
		len = 1 + 3 * (size_t)c->disc_niac;
		break;
	case DS_SCAN_WRITE:	/* inquiry and page scan (7.3.18) */
		p[0] = c->disc_scan | 0x03;
		len = 1;
		break;
	case DS_SCAN_BACK:
		p[0] = scan_after(c);
		len = 1;
		break;
	default:
		break;
	}
	c->dstep = s;
	if ((error = hci_cmd(c->hci, op[s], p, len, disc_done, c)) != 0)
		disc_done(c, error, 0, NULL, 0);
}

/* Puts back what was changed, from step from on, then D_OFF. */
static void
disc_back(struct classic *c, enum dstep from)
{
	if (from <= DS_SCAN_BACK && c->scan_set)
		disc_step(c, DS_SCAN_BACK);
	else if (from <= DS_COD_BACK && c->cod_set)
		disc_step(c, DS_COD_BACK);
	else if (from <= DS_IAC_BACK && c->iac_set)
		disc_step(c, DS_IAC_BACK);
	else {
		if (c->disc == D_CLOSING)
			log_msg(LOG_NOTICE, "classic: no longer discoverable");
		c->disc = D_OFF;
		c->dstep = DS_NONE;
		c->limited = false;
	}
}

/*
 * Stopping while discoverable: Scan_Enable put back if the adapter takes
 * the command now, nothing waited for.  The Class of Device bit and the
 * LIAC do nothing without inquiry scan.
 */
void
disc_free(struct classic *c)
{
	uint8_t v;

	if (!c->scan_set)
		return;
	log_msg(LOG_NOTICE, "classic: stopping while discoverable: "
	    "inquiry scan turned off if the adapter takes it");
	v = scan_after(c);
	(void)hci_cmd(c->hci, OP_SCAN_WRITE, &v, 1, ignored, c);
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
classic_pair_incoming(struct classic *c, uint32_t req, int seconds,
    bool can_show)
{

	if (seconds < INCOMING_MIN || seconds > INCOMING_MAX)
		return (EINVAL);
	if (!c->ready) {
		done(c, req, ENOTSUP);
		return (0);
	}
	if (c->ps != P_NONE || c->disc == D_CLOSING) {
		done(c, req, EBUSY);
		return (0);
	}
	c->preq = req;
	c->pdev = 0;
	memset(c->paddr, 0, sizeof(c->paddr));
	c->ps = P_BOND;
	c->perror = 0;
	c->keyed = false;
	c->asking = false;
	c->can_show = can_show;
	c->peer_known = false;
	c->incoming = false;
	c->bond_until = NOW() + (uint64_t)seconds * 1000;
	/* As in a pairing, no inquiry meanwhile. */
	if (c->inquiring && hci_cmd(c->hci, OP_INQUIRY_CANCEL, NULL, 0,
	    cancelled, c) != 0)
		c->inquiring = false;
	log_msg(LOG_NOTICE, "classic: a pairing started by another device "
	    "accepted for %d s", seconds);
	if (c->disc == D_OFF) {
		c->disc = D_OPENING;
		c->scan_set = c->cod_set = c->iac_set = false;
		c->limited = false;
		disc_step(c, DS_SCAN_READ);
	}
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
	case P_BOND:
		pair_end(c, ECANCELED);
		break;
	default:			/* P_CLOSE */
		c->perror = ECANCELED;
		break;
	}
	rearm(c);
	return (0);
}
