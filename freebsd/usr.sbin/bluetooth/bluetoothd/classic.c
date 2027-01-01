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
 * The Classic engine, task G2a (D153).  Constants from Core v7.0, Vol 4
 * Part E (K276 and the entry that brought this file).
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/event.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "ad.h"
#include "classic_impl.h"
#include "clock.h"
#include "evq.h"
#include "hci.h"
#include "hci_codes.h"
#include "log.h"
#include "priv.h"

#ifdef CLASSIC_TESTING
int (*classic_attach)(const char *, int *, bool *, uint32_t *) =
    priv_adapter_attach;
int (*classic_l2cap)(const uint8_t *, const uint8_t *, int, int, bool,
    int *) = priv_l2cap_connect;
int (*classic_sockerror)(int) = classic_sys_sockerror;
int (*classic_listen)(const uint8_t *, int, int *) = priv_l2cap_listen;
int (*classic_accept)(int, int *, uint8_t *) = classic_sys_accept;
#define	ATTACH		classic_attach
#else
#define	ATTACH		priv_adapter_attach
#endif

/* Commands and events, by ng_hci.h's names or hci_codes.h's (review C1) */
#define	LINK(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_LINK_CONTROL, ocf)
#define	BASEBAND(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_HC_BASEBAND, ocf)
#define	STATUS(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_STATUS, ocf)
#define	OP_INQUIRY		LINK(NG_HCI_OCF_INQUIRY)	/* 7.1.1 */
#define	OP_INQUIRY_CANCEL	LINK(NG_HCI_OCF_INQUIRY_CANCEL)	/* 7.1.2 */
#define	OP_NAME			LINK(NG_HCI_OCF_REMOTE_NAME_REQ) /* 7.1.19 */
#define	OP_CONNECT		LINK(NG_HCI_OCF_CREATE_CON)	/* 7.1.5 */
#define	OP_DISCONNECT		LINK(NG_HCI_OCF_DISCON)		/* 7.1.6 */
#define	OP_KEY_REPLY		LINK(NG_HCI_OCF_LINK_KEY_REP)	/* 7.1.10 */
#define	OP_KEY_NEG		LINK(NG_HCI_OCF_LINK_KEY_NEG_REP) /* 7.1.11 */
#define	OP_PIN_REPLY		LINK(NG_HCI_OCF_PIN_CODE_REP)	/* 7.1.12 */
#define	OP_PIN_NEG		LINK(NG_HCI_OCF_PIN_CODE_NEG_REP) /* 7.1.13 */
#define	OP_AUTH			LINK(NG_HCI_OCF_AUTH_REQ)	/* 7.1.15 */
#define	OP_ENCRYPT		LINK(NG_HCI_OCF_SET_CON_ENCRYPTION) /* 7.1.16 */
#define	OP_IO_REPLY		LINK(NG_HCI_IO_CAPABILITY_REQUEST_REPLY) /* 7.1.29 */
#define	OP_CONFIRM		LINK(NG_HCI_USER_CONFIRMATION_REQUEST_REPLY)
					/* 7.1.30 */
#define	OP_CONFIRM_NEG		\
    LINK(NG_HCI_USER_CONFIRMATION_REQUEST_NEGATIVE_REPLY)	/* 7.1.31 */
#define	OP_PASSKEY_NEG		LINK(HCI_OCF_PASSKEY_NEG_REPLY)	/* 7.1.33 */
#define	OP_OOB_NEG		LINK(HCI_OCF_OOB_NEG_REPLY)	/* 7.1.35 */
#define	OP_IO_NEG		\
    LINK(NG_HCI_IO_CAPABILITY_REQUEST_NEGATIVE_REPLY)		/* 7.1.36 */
#define	OP_INQUIRY_MODE		BASEBAND(HCI_OCF_WRITE_INQUIRY_MODE) /* 7.3.50 */
#define	OP_SSP_READ		BASEBAND(HCI_OCF_READ_SIMPLE_PAIRING) /* 7.3.58 */
#define	OP_SSP_WRITE		BASEBAND(NG_HCI_OCF_WRITE_SIMPLE_PAIRING)
					/* 7.3.59 */
#define	OP_SCAN_READ		BASEBAND(NG_HCI_OCF_READ_SCAN_ENABLE) /* 7.3.17 */
#define	OP_KEY_SIZE		STATUS(HCI_OCF_READ_ENC_KEY_SIZE) /* 7.5.7 */
#define	OP_SCAN_WRITE		BASEBAND(NG_HCI_OCF_WRITE_SCAN_ENABLE)
					/* 7.3.18 */

#define	EV_INQUIRY_DONE		NG_HCI_EVENT_INQUIRY_COMPL	/* 7.7.1 */
#define	EV_CONN_DONE		NG_HCI_EVENT_CON_COMPL		/* 7.7.3 */
#define	EV_DISCONN_DONE		NG_HCI_EVENT_DISCON_COMPL	/* 7.7.5 */
#define	EV_AUTH_DONE		NG_HCI_EVENT_AUTH_COMPL		/* 7.7.6 */
#define	EV_NAME			NG_HCI_EVENT_REMOTE_NAME_REQ_COMPL /* 7.7.7 */
#define	EV_PIN_REQ		NG_HCI_EVENT_PIN_CODE_REQ	/* 7.7.22 */
#define	EV_KEY_REQ		NG_HCI_EVENT_LINK_KEY_REQ	/* 7.7.23 */
#define	EV_KEY_NOTE		NG_HCI_EVENT_LINK_KEY_NOTIFICATION /* 7.7.24 */
#define	EV_IO_REQ		HCI_EVENT_IO_CAPABILITY_REQ
#define	EV_IO_RESP		HCI_EVENT_IO_CAPABILITY_RESP
#define	EV_CONFIRM_REQ		HCI_EVENT_USER_CONFIRM_REQ
#define	EV_PASSKEY_REQ		HCI_EVENT_USER_PASSKEY_REQ
#define	EV_OOB_REQ		HCI_EVENT_REMOTE_OOB_REQ
#define	EV_SSP_DONE		HCI_EVENT_SIMPLE_PAIRING_COMPL
#define	EV_PASSKEY_NOTE		HCI_EVENT_USER_PASSKEY_NOTIFY
#define	EV_INQUIRY_RSSI		HCI_EVENT_INQUIRY_RESULT_RSSI
#define	EV_INQUIRY_EIR		HCI_EVENT_EXT_INQUIRY_RESULT

#define	GIAC			0x9e8b33	/* Assigned Numbers */
#define	INQUIRY_LENGTH		0x08	/* × 1.28 s: 10.24 s */
#define	INQUIRY_MODE_EIR	0x02
#define	EIR_SIZE		240
#define	LEN_EIR			(1 + 6 + 1 + 1 + 3 + 2 + 1 + EIR_SIZE)
#define	LEN_RSSI_ONE		(6 + 1 + 1 + 3 + 2 + 1)
#define	LEN_NAME		(1 + 6 + 248)
#define	NAME_SIZE		248
#define	CLOCK_VALID		0x8000	/* Clock_Offset_Valid_Flag */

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
#define	PAIR_MS			60000	/* from the link to its end */

#define	EVENTS_MAX		256

/*
 * The smallest encryption key size a link may keep, in octets: GAP (Core
 * v7.0 Vol 3 Part C 5.2.2.8) asks at least 7 and advises 16; 16 as the
 * LE engine asks in pairing (LE_PAIRING_MIN_KEY_SIZE).  Not a setting:
 * Vol 2 Part H 3 (K501, D501).
 */
#define	KEY_SIZE_MIN		16



static void	next_step(struct classic *);
static bool	known(const struct classic *, const uint8_t *);
static void	secure(struct classic *, uint16_t);
static void	sec_drop(struct classic *, uint16_t);
static void	name_next(struct classic *);
static void	pair_go(struct classic *);
static void	cancelled(void *, int, uint8_t, const uint8_t *, size_t);
static void	ignored(void *, int, uint8_t, const uint8_t *, size_t);

/* --- Events for the daemon, delivered from classic_run() --- */

static void
wake(struct classic *c)
{
	struct kevent k;

	EV_SET(&k, KQ_WAKE, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	(void)kevent(c->kq, &k, 1, NULL, 0, NULL);
}

static void
queue(struct classic *c, const struct engine_event *e)
{
	/* Found again at the next inquiry. */
	bool droppable = e->kind == ENGINE_FOUND;

	switch (evq_push(&c->ev, e, droppable)) {
	case 0:
		wake(c);
		break;
	case ENOMEM:
		if (droppable)
			break;
		log_msg(LOG_CRIT, "classic: out of memory for an event");
		abort();	/* a request would never end */
	default:
		break;		/* past EVENTS_MAX: dropped */
	}
}

static void
done(struct classic *c, uint32_t req, int error)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = req;
	e.error = error;
	queue(c, &e);
}

void
classic_queue(struct classic *c, const struct engine_event *e)
{

	queue(c, e);
}

void
classic_done(struct classic *c, uint32_t req, int error)
{

	done(c, req, error);
}

int
classic_sys_sockerror(int fd)
{
	socklen_t len;
	int error;

	len = sizeof(error);
	if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) != 0)
		return (errno);
	return (error);
}

/* An accepted channel, non-blocking, and its device's address. */
int
classic_sys_accept(int lfd, int *fd, uint8_t addr[6])
{
	struct sockaddr_l2cap sa;
	socklen_t len = sizeof(sa);

	memset(&sa, 0, sizeof(sa));
	*fd = accept4(lfd, (struct sockaddr *)&sa, &len,
	    SOCK_NONBLOCK | SOCK_CLOEXEC);
	if (*fd < 0)
		return (errno);
	if (len < offsetof(struct sockaddr_l2cap, l2cap_bdaddr) +
	    sizeof(sa.l2cap_bdaddr)) {
		close(*fd);
		*fd = -1;
		return (EPROTO);
	}
	memcpy(addr, &sa.l2cap_bdaddr, 6);
	return (0);
}

static void
deliver(struct classic *c)
{
	struct engine_event e;
	size_t n;

	for (n = evq_len(&c->ev); n > 0 && evq_pop(&c->ev, &e); n--) {
		c->fn(c->arg, &e);
		explicit_bzero(&e, sizeof(e));	/* it may hold keys */
	}
	if (evq_len(&c->ev) > 0)
		wake(c);
}

static void
rearm(struct classic *c)
{
	struct kevent k;
	int t, ct;

	t = hci_timeout(c->hci);
	ct = cconn_timeout(c);
	if (ct >= 0 && (t < 0 || ct < t))
		t = ct;
	if (c->ps == P_AUTH || c->ps == P_CLOSE) {
		uint64_t now = NOW();
		uint64_t end = c->asking && c->ask_until < c->deadline ?
		    c->ask_until : c->deadline;
		int p = end <= now ? 0 : (int)(end - now);

		if (t < 0 || p < t)
			t = p;
	}
	if (t == 0)
		wake(c);
	else if (t > 0) {
		EV_SET(&k, KQ_TIMER, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, t,
		    NULL);
		(void)kevent(c->kq, &k, 1, NULL, 0, NULL);
	}
}

/* --- Set-up --- */

static void
setup_done(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;
	bool ok = error == 0 && status == 0;

	if (c->freeing)
		return;
	switch (c->step) {
	case S_SSP:
		c->ssp_off = false;
		if (ok && len >= 2 && ret[1] <= 1) {
			if (ret[1] == 0 && c->ssp_unwanted)
				log_msg(LOG_INFO, "classic: Secure Simple "
				    "Pairing left off, as set: PIN pairing");
			else if (ret[1] == 0)
				c->ssp_off = true;
			else if (c->ssp_unwanted)
				log_msg(LOG_NOTICE, "classic: Secure Simple "
				    "Pairing is set off, but on in the adapter "
				    "until it is reset");
			else
				log_msg(LOG_INFO, "classic: Secure Simple "
				    "Pairing is on in the adapter");
		} else
			log_msg(LOG_NOTICE, "classic: Secure Simple Pairing "
			    "mode not read (status %#x)", status);
		break;
	case S_SCAN_READ:
		/* Not read: the write is tried as it is. */
		c->scan_known = ok && len >= 2 && ret[1] <= 3;
		if (c->scan_known)
			c->scan = ret[1];
		break;
	case S_SCAN_OFF:
		if (!ok)		/* still connectable: nothing to undo */
			c->scan_known = false;
		break;
	case S_SSP_WRITE:
		if (ok)
			log_msg(LOG_INFO, "classic: Secure Simple Pairing "
			    "turned on");
		else
			log_msg(LOG_WARNING, "classic: the adapter refused "
			    "Secure Simple Pairing (status %#x): PIN pairing "
			    "only until it is reset", status);
		break;
	case S_SCAN_BACK:
		if (!ok)
			log_msg(LOG_WARNING, "classic: scanning not put back "
			    "to %#x (status %#x): not connectable over Classic "
			    "until the adapter is reset", c->scan, status);
		break;
	default:			/* S_MODE */
		if (error == 0 && status != 0)
			error = EIO;
		if (error != 0) {
			log_msg(LOG_WARNING, "classic: the adapter refused "
			    "extended inquiry (status %#x): no Classic devices",
			    status);
			c->step = S_NONE;
			done(c, c->start_req, error);
			return;
		}
		break;
	}
	next_step(c);
}

static void
next_step(struct classic *c)
{
	uint8_t p[1];
	uint16_t op;
	size_t n = 0;
	int error;

	switch (c->step) {
	case S_NONE:
		c->step = S_SSP;
		op = OP_SSP_READ;
		break;
	case S_SSP:
		if (c->ssp_off) {
			c->scan_known = false;
			c->step = S_SCAN_READ;
			op = OP_SCAN_READ;
			break;
		}
		goto mode;
	case S_SCAN_READ:
		if (c->scan_known && c->scan != 0) {
			c->step = S_SCAN_OFF;
			op = OP_SCAN_WRITE;
			p[0] = 0x00;		/* no scans */
			n = 1;
			break;
		}
		c->scan_known = false;		/* nothing to put back */
		/* FALLTHROUGH */
	case S_SCAN_OFF:
		/* 7.3.59: Simple_Pairing_Mode 0x01, enabled */
		c->step = S_SSP_WRITE;
		op = OP_SSP_WRITE;
		p[0] = 0x01;
		n = 1;
		break;
	case S_SSP_WRITE:
		if (c->scan_known) {
			/* Back as it was, whether the write took or not. */
			c->step = S_SCAN_BACK;
			op = OP_SCAN_WRITE;
			p[0] = c->scan;
			n = 1;
			break;
		}
		/* FALLTHROUGH */
	case S_SCAN_BACK:
	mode:
		c->step = S_MODE;
		op = OP_INQUIRY_MODE;
		p[0] = INQUIRY_MODE_EIR;
		n = 1;
		break;
	default:
		c->step = S_NONE;
		c->ready = true;
		done(c, c->start_req, 0);
		cconn_listen(c);
		classic_page_check(c);
		return;
	}
	if ((error = hci_cmd(c->hci, op, n > 0 ? p : NULL, n, setup_done,
	    c)) != 0) {
		c->step = S_NONE;
		done(c, c->start_req, error);
	}
}

/* --- Inquiry --- */

static void
found(struct classic *c, const uint8_t *addr, uint32_t cod, int8_t rssi,
    const uint8_t *eir, size_t eir_len, uint8_t psrm, uint16_t clock)
{
	struct engine_event e;
	size_t i;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.classic = true;
	e.found.has_class = true;
	e.found.class_of_device = cod;
	e.found.addr_type = 0;
	memcpy(e.found.addr, addr, ENGINE_ADDR_SIZE);
	e.found.rssi = rssi;
	e.found.connectable = true;
	if (eir != NULL)
		ad_parse(eir, eir_len, &e.found);
	queue(c, &e);
	for (i = 0; i < c->nseen; i++)
		if (memcmp(c->seen[i].addr, addr, 6) == 0)
			break;
	if (i == c->nseen) {
		if (c->nseen < NAMES_MAX)
			c->nseen++;
		else
			i = c->seen_next++ % NAMES_MAX;
	}
	memcpy(c->seen[i].addr, addr, 6);
	c->seen[i].psrm = psrm;
	c->seen[i].clock = (clock & 0x7fff) | CLOCK_VALID;
	c->seen[i].cod = cod;
	if (e.found.name_len > 0)
		return;
	/* No name in the inquiry data: asked once in each scan. */
	for (i = 0; i < c->nasked; i++)
		if (memcmp(c->asked[i].addr, addr, 6) == 0)
			return;
	for (i = 0; i < c->nnames; i++)
		if (memcmp(c->names[i].addr, addr, 6) == 0)
			return;
	if (c->nnames == NAMES_MAX)
		return;
	memcpy(c->names[c->nnames].addr, addr, 6);
	c->names[c->nnames].psrm = psrm;
	c->names[c->nnames].clock = (clock & 0x7fff) | CLOCK_VALID;
	c->names[c->nnames].cod = cod;
	c->nnames++;
}

static uint32_t
get_cod(const uint8_t *p)
{
	return ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16);
}

/*
 * Inquiry Result with RSSI (7.7.33): Num_Responses, then each parameter
 * for all responses in turn, as the [i] of the specification says.
 */
static void
on_rssi(struct classic *c, const uint8_t *p, size_t len)
{
	size_t n, i;
	const uint8_t *ad, *ps, *cd, *ck, *rs;

	if (len < 1 || (n = p[0]) == 0 || len != 1 + n * LEN_RSSI_ONE)
		return;
	ad = p + 1;
	ps = ad + 6 * n;
	cd = ps + 2 * n;		/* after Reserved[i] */
	ck = cd + 3 * n;
	rs = ck + 2 * n;
	for (i = 0; i < n; i++)
		found(c, ad + 6 * i, get_cod(cd + 3 * i), (int8_t)rs[i], NULL,
		    0, ps[i], le16dec(ck + 2 * i));
}

/* Extended Inquiry Result (7.7.38): one response, always. */
static void
on_eir(struct classic *c, const uint8_t *p, size_t len)
{

	if (len != LEN_EIR || p[0] != 1)
		return;
	found(c, p + 1, get_cod(p + 9), (int8_t)p[14], p + 15, EIR_SIZE,
	    p[7], le16dec(p + 12));
}

static void
scan_end(struct classic *c, int error)
{

	c->scan_busy = false;
	done(c, c->scan_req, error);
}

/*
 * An inquiry or a name lookup running, or an inquiry asked for and not yet
 * acknowledged (K485): the adapter is not to be paged meanwhile (K480).
 */
static bool
radio_busy(const struct classic *c)
{

	return (c->inquiring || c->naming || c->inq_pending);
}

/* No inquiry or names now: for a pairing, or connections (G7e). */
static bool
paused(const struct classic *c)
{

	return (c->ps != P_NONE || c->conn_hold > 0);
}

/* The inquiry and names have stopped: whoever waits for them goes on. */
static void
radio_free(struct classic *c)
{

	if (radio_busy(c))
		return;
	if (c->ps == P_WAIT)
		pair_go(c);
	cconn_go(c);
}

static void
inquiry_started(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing)
		return;
	c->inq_pending = false;
	if (error == 0 && status != 0)
		error = EIO;
	c->inquiring = error == 0;
	if (error != 0) {
		log_msg(LOG_WARNING, "classic: inquiry not started (status "
		    "%#x)", status);
		c->want = false;
	}
	if (c->scan_busy)
		scan_end(c, error);
	/*
	 * Started after a pairing or a connection began to wait, or the
	 * scan was turned off meanwhile (K485): cancelled now.
	 */
	if (c->inquiring && (paused(c) || !c->want)) {
		if (hci_cmd(c->hci, OP_INQUIRY_CANCEL, NULL, 0, cancelled,
		    c) != 0) {
			c->inquiring = false;
			if (paused(c))
				radio_free(c);
		}
	} else if (!c->inquiring && paused(c))
		radio_free(c);
}

static void
inquire(struct classic *c)
{
	uint8_t p[5];
	int error;

	if (paused(c)) {		/* for a pairing or a connection */
		if (c->scan_busy)
			scan_end(c, 0);	/* the next one follows */
		return;
	}
	p[0] = GIAC & 0xff;
	p[1] = (GIAC >> 8) & 0xff;
	p[2] = (GIAC >> 16) & 0xff;
	p[3] = INQUIRY_LENGTH;
	p[4] = 0;			/* unlimited responses */
	if ((error = hci_cmd(c->hci, OP_INQUIRY, p, sizeof(p),
	    inquiry_started, c)) != 0) {
		c->want = false;
		if (c->scan_busy)
			scan_end(c, error);
	} else
		c->inq_pending = true;
}

static void
cancelled(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)status;
	(void)ret;
	(void)len;
	if (c->freeing)
		return;
	/* Already over (Command Disallowed) is as good as cancelled. */
	c->inquiring = false;
	if (c->scan_busy)
		scan_end(c, error);
	if (paused(c))
		radio_free(c);
	else if (c->want && !c->naming)
		inquire(c);		/* a pairing cancelled meanwhile */
}

/* Inquiry Complete (7.7.1): names, then the next inquiry. */
static void
inquiry_over(struct classic *c)
{

	c->inquiring = false;
	if (paused(c)) {
		c->nnames = 0;
		radio_free(c);
		return;
	}
	if (c->nnames > 0 && !c->naming)
		name_next(c);
	else if (!c->naming && c->want)
		inquire(c);
}

/* --- Names (7.1.19, 7.7.7) --- */

static void
name_started(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing || (error == 0 && status == 0))
		return;
	c->naming = false;		/* no Complete will come */
	name_next(c);
}

static void
name_next(struct classic *c)
{
	uint8_t p[10];
	struct named *n;

	if (paused(c)) {		/* for a pairing or a connection */
		c->nnames = 0;
		c->naming = false;
		radio_free(c);
		return;
	}
	if (c->nnames == 0 || !c->want) {
		c->nnames = 0;
		c->naming = false;
		if (c->want && !c->inquiring)
			inquire(c);
		return;
	}
	n = &c->names[0];
	if (c->nasked < NAMES_MAX)
		c->asked[c->nasked++] = *n;
	memcpy(p, n->addr, 6);
	p[6] = n->psrm;
	p[7] = 0;			/* Reserved */
	le16enc(p + 8, n->clock);
	c->naming = true;
	if (hci_cmd(c->hci, OP_NAME, p, sizeof(p), name_started, c) != 0)
		c->naming = false;
	c->names[0] = c->names[--c->nnames];
}

static void
on_name(struct classic *c, const uint8_t *p, size_t len)
{
	struct engine_event e;
	size_t i, n;

	if (len != LEN_NAME)
		return;
	c->naming = false;
	if (p[0] == 0 && (n = strnlen((const char *)p + 7, NAME_SIZE)) > 0) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_FOUND;
		e.found.classic = true;
		memcpy(e.found.addr, p + 1, ENGINE_ADDR_SIZE);
		e.found.rssi = 127;		/* not measured */
		e.found.connectable = true;
		for (i = 0; i < c->nasked; i++)
			if (memcmp(c->asked[i].addr, p + 1, 6) == 0) {
				e.found.has_class = true;
				e.found.class_of_device = c->asked[i].cod;
			}
		e.found.name_len = (uint8_t)(n > ENGINE_NAME_MAX ?
		    ENGINE_NAME_MAX : n);
		memcpy(e.found.name, p + 7, e.found.name_len);
		queue(c, &e);
	}
	name_next(c);
}

/* --- Pairing (G2b2a, D157; Vol 4 Part E) --- */

static void
ignored(void *arg, int error, uint8_t status, const uint8_t *ret, size_t len)
{
	(void)arg;
	(void)error;
	(void)status;
	(void)ret;
	(void)len;
}

/* A reply that carries only BD_ADDR. */
static void
send_addr(struct classic *c, uint16_t op, const uint8_t *addr)
{
	(void)hci_cmd(c->hci, op, addr, 6, ignored, c);
}

static bool
pairing_with(const struct classic *c, const uint8_t *addr)
{
	return ((c->ps == P_CONNECT || c->ps == P_AUTH) &&
	    memcmp(c->paddr, addr, 6) == 0);
}

static void
fail_once(struct classic *c, int error)
{
	if (c->perror == 0)
		c->perror = error;
}

static void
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
static void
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

static void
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
static void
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

/* --- The links the engine has seen (G7b part 4b) --- */

static struct clink *
link_by_handle(struct classic *c, uint16_t handle)
{
	size_t i;

	for (i = 0; i < LINKS_MAX; i++)
		if (c->links[i].used && c->links[i].handle == handle)
			return (&c->links[i]);
	return (NULL);
}

const struct clink *
classic_link(const struct classic *c, const uint8_t addr[6])
{
	size_t i;

	for (i = 0; i < LINKS_MAX; i++)
		if (c->links[i].used && memcmp(c->links[i].addr, addr, 6) == 0)
			return (&c->links[i]);
	return (NULL);
}

/* --- Each encrypted link's key size (task H1, D501) --- */

/* "device N" from the keys given, for the logs, which name no address. */
static const char *
link_who(const struct classic *c, const uint8_t addr[6], char *buf,
    size_t size)
{
	size_t i;

	for (i = 0; i < c->nkeys; i++)
		if (memcmp(c->keys[i].addr, addr, 6) == 0) {
			(void)snprintf(buf, size, "device %u", c->keys[i].dev);
			return (buf);
		}
	return (c->ps != P_NONE && memcmp(c->paddr, addr, 6) == 0 ?
	    "the device being paired" : "a device without a key");
}

/* Not kept: told to whoever waits, and Authentication Failure. */
static void
link_refuse(struct classic *c, struct clink *l)
{
	uint8_t q[3];

	l->encrypted = false;
	cconn_link_secured(c, l->addr, false);
	le16enc(q, l->handle);
	q[2] = ERR_AUTH_FAILURE;
	(void)hci_cmd(c->hci, OP_DISCONNECT, q, sizeof(q), ignored, c);
}

/* Read_Encryption_Key_Size's end: the oldest one sent. */
static void
key_read(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;
	struct clink *l;
	uint16_t handle;
	uint32_t gen;
	const char *who;
	char buf[32];

	if (c->ksn == 0)
		return;
	handle = c->ksq[0].handle;
	gen = c->ksq[0].gen;
	memmove(&c->ksq[0], &c->ksq[1], --c->ksn * sizeof(c->ksq[0]));
	if (c->freeing || (l = link_by_handle(c, handle)) == NULL ||
	    !l->checking || l->kgen != gen)
		return;			/* gone, or a newer read follows */
	l->checking = false;
	who = link_who(c, l->addr, buf, sizeof(buf));
	/* Command Complete: Status, Connection_Handle, Key_Size */
	if (error != 0 || status != 0 || len < 4 ||
	    (le16dec(ret + 1) & 0x0fff) != handle) {
		log_msg(LOG_NOTICE, "classic: %s: key size not read (%s, "
		    "status %#x): disconnected", who,
		    error != 0 ? strerror(error) : "answered", status);
		link_refuse(c, l);
		return;
	}
	if (ret[3] < KEY_SIZE_MIN) {
		log_msg(LOG_WARNING, "classic: %s encrypted with a key of %u "
		    "octets, fewer than %d: disconnected", who, ret[3],
		    KEY_SIZE_MIN);
		link_refuse(c, l);
		return;
	}
	log_msg(LOG_INFO, "classic: %s encrypted, key size %u", who, ret[3]);
	if (!l->encrypted) {
		l->encrypted = true;
		cconn_link_secured(c, l->addr, true);
	}
}

/*
 * Encryption on: the key size read (Vol 3 Part C 5.2.2.8 asks the host to
 * check it); the link counts as encrypted only once it is enough.
 */
static void
key_check(struct classic *c, struct clink *l)
{
	uint8_t q[2];

	if (l->checking)
		return;
	if (c->ksn == nitems(c->ksq)) {
		log_msg(LOG_WARNING, "classic: too many key sizes to read");
		link_refuse(c, l);
		return;
	}
	le16enc(q, l->handle);
	if (hci_cmd(c->hci, OP_KEY_SIZE, q, sizeof(q), key_read, c) != 0) {
		log_msg(LOG_NOTICE, "classic: a key size not asked for");
		link_refuse(c, l);
		return;
	}
	l->checking = true;
	l->kgen = ++c->kgen;
	c->ksq[c->ksn].handle = l->handle;
	c->ksq[c->ksn].gen = l->kgen;
	c->ksn++;
}

static void
link_up(struct classic *c, uint16_t handle, const uint8_t *addr,
    bool encrypted)
{
	struct clink *l;
	size_t i;

	if ((l = link_by_handle(c, handle)) == NULL)
		for (i = 0; i < LINKS_MAX && l == NULL; i++)
			if (!c->links[i].used)
				l = &c->links[i];
	if (l == NULL) {
		log_msg(LOG_WARNING, "classic: too many links to follow");
		return;
	}
	l->used = true;
	l->handle = handle;
	memcpy(l->addr, addr, 6);
	l->encrypted = false;
	l->checking = false;
	if (encrypted)			/* at its set-up: checked the same */
		key_check(c, l);
}

/* Connection Complete (7.7.3): Status, handle, BD_ADDR, type, enc. */
static void
on_conn(struct classic *c, const uint8_t *p, size_t len)
{
	uint8_t q[3];

	if (len != 11 || p[9] != 0x01)		/* ACL only */
		return;
	if (p[0] == 0)
		link_up(c, le16dec(p + 1) & 0x0fff, p + 3, p[10] != 0);
	if (c->stray && memcmp(c->stray_addr, p + 3, 6) == 0) {
		/* Cancelled while connecting: not left open. */
		c->stray = false;
		if (p[0] == 0) {
			memcpy(q, p + 1, 2);
			q[2] = ERR_USER_ENDED;
			(void)hci_cmd(c->hci, OP_DISCONNECT, q, sizeof(q),
			    ignored, c);
		}
		return;
	}
	if (c->ps != P_CONNECT || memcmp(c->paddr, p + 3, 6) != 0) {
		if (p[0] == 0 && known(c, p + 3))
			secure(c, le16dec(p + 1) & 0x0fff);
		return;
	}
	if (p[0] != 0) {
		log_msg(LOG_NOTICE, "classic: not connected (status %#x)",
		    p[0]);
		pair_end(c, ENOTCONN);
		return;
	}
	c->handle = le16dec(p + 1) & 0x0fff;
	c->ps = P_AUTH;
	c->deadline = NOW() + PAIR_MS;
	le16enc(q, c->handle);
	if (hci_cmd(c->hci, OP_AUTH, q, 2, auth_started, c) != 0)
		pair_close(c, EIO);
}

static void
on_disconnected(void *arg, uint16_t handle, uint8_t status, uint8_t reason)
{
	struct classic *c = arg;
	struct clink *l;

	(void)reason;
	if (!c->freeing && status == 0)
		sec_drop(c, handle);
	if (!c->freeing && status == 0 &&
	    (l = link_by_handle(c, handle)) != NULL) {
		uint8_t addr[6];

		memcpy(addr, l->addr, 6);
		l->used = false;
		cconn_link_down(c, addr);
	}
	if (c->freeing || status != 0 || handle != c->handle ||
	    (c->ps != P_AUTH && c->ps != P_CLOSE))
		return;
	if (c->ps == P_AUTH)
		fail_once(c, ENOTCONN);		/* dropped on the way */
	pair_end(c, c->perror);
}

/* --- Page scan, for devices that reconnect by themselves (G7c) --- */

/*
 * HIDP 5.4.2: a device with HIDReconnectInitiate TRUE pages the host,
 * which must then be in page scan. Base rc.d/bluetooth turns it on
 * (K284); if it is off, page scan is turned on and inquiry scan left as
 * it was (Scan_Enable, 7.3.17 and 7.3.18: bit 0 inquiry, bit 1 page).
 * Read once in each run, once a record's device reconnects by itself;
 * never turned off here.
 */
static void
page_written(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing)
		return;
	c->page_busy = false;
	if (error == 0 && status == 0)
		log_msg(LOG_NOTICE, "classic: page scan turned on, for "
		    "devices that reconnect by themselves");
	else
		log_msg(LOG_WARNING, "classic: page scan not turned on "
		    "(status %#x): devices cannot reconnect by themselves",
		    status);
}

static void
page_read(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;
	uint8_t p[1];

	if (c->freeing)
		return;
	c->page_busy = false;
	if (error != 0 || status != 0 || len < 2 || ret[1] > 3) {
		log_msg(LOG_NOTICE, "classic: page scan not read (status "
		    "%#x)", status);
		return;
	}
	if ((ret[1] & 0x02) != 0)
		return;
	p[0] = ret[1] | 0x02;
	c->page_busy = true;
	if (hci_cmd(c->hci, OP_SCAN_WRITE, p, 1, page_written, c) != 0)
		c->page_busy = false;
}

bool
classic_hold(struct classic *c)
{

	c->conn_hold++;
	/* Paging and inquiry together are not asked of the adapter (K480) */
	if (c->inquiring && hci_cmd(c->hci, OP_INQUIRY_CANCEL, NULL, 0,
	    cancelled, c) != 0)
		c->inquiring = false;
	rearm(c);
	return (!radio_busy(c));
}

void
classic_unhold(struct classic *c)
{

	if (c->conn_hold > 0)
		c->conn_hold--;
	if (!c->freeing && !paused(c) && c->want && !radio_busy(c))
		inquire(c);		/* the scan goes on */
}

void
classic_page_check(struct classic *c)
{

	if (!c->ready || c->step != S_NONE || c->page_checked ||
	    c->page_busy || !classic_page_wanted(c))
		return;
	c->page_checked = true;
	c->page_busy = true;
	if (hci_cmd(c->hci, OP_SCAN_READ, NULL, 0, page_read, c) != 0)
		c->page_busy = false;
}

/* --- Links to paired devices, secured (K293) --- */

/*
 * A device that has a bond with us may expect the side that connected to
 * authenticate and encrypt (GAP, security mode 4); the kernel does not
 * for a Classic L2CAP channel, nor virtual_oss.  So each link to a
 * paired device that we did not open for a pairing is authenticated
 * (7.1.15), answered from the saved keys, then encrypted (7.1.16).
 */
static struct secure *
sec_find(struct classic *c, uint16_t handle, int step)
{
	size_t i;

	for (i = 0; i < SECURE_MAX; i++)
		if (c->sec[i].step != SEC_FREE && c->sec[i].handle == handle &&
		    (step < 0 || (int)c->sec[i].step == step))
			return (&c->sec[i]);
	return (NULL);
}

static void
sec_drop(struct classic *c, uint16_t handle)
{
	struct secure *s;

	if ((s = sec_find(c, handle, -1)) != NULL)
		s->step = SEC_FREE;
}

/* Command Status of 7.1.15 or 7.1.16: only a refusal matters. */
static void
sec_started(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct secure *s = arg;

	(void)ret;
	(void)len;
	if (s->c->freeing || s->step == SEC_FREE ||
	    (error == 0 && status == 0))
		return;
	log_msg(LOG_NOTICE, "classic: a link to a paired device not %s "
	    "(status %#x)", s->step == SEC_AUTH ? "authenticated" :
	    "encrypted", status);
	s->step = SEC_FREE;
}

static void
secure(struct classic *c, uint16_t handle)
{
	struct secure *s = NULL;
	uint8_t q[2];
	size_t i;

	if (sec_find(c, handle, -1) != NULL)
		return;
	for (i = 0; i < SECURE_MAX && s == NULL; i++)
		if (c->sec[i].step == SEC_FREE)
			s = &c->sec[i];
	if (s == NULL) {
		log_msg(LOG_NOTICE, "classic: too many links being secured");
		return;
	}
	s->c = c;
	s->handle = handle;
	s->step = SEC_AUTH;
	le16enc(q, handle);
	if (hci_cmd(c->hci, OP_AUTH, q, 2, sec_started, s) != 0)
		s->step = SEC_FREE;
}

/* Encryption Change (7.7.8), decoded by hci.c. */
static void
on_encryption(void *arg, uint16_t handle, uint8_t status, bool on)
{
	struct classic *c = arg;
	struct secure *s;
	struct clink *l;

	if (!c->freeing && (l = link_by_handle(c, handle)) != NULL) {
		if (status == 0 && on)
			key_check(c, l);	/* also after a key refresh */
		else {
			l->encrypted = false;
			cconn_link_secured(c, l->addr, false);
		}
	}
	if (c->freeing || (s = sec_find(c, handle, SEC_ENCRYPT)) == NULL)
		return;
	if (status == 0 && on)
		log_msg(LOG_INFO, "classic: a link to a paired device "
		    "encrypted");
	else
		log_msg(LOG_NOTICE, "classic: a link to a paired device not "
		    "encrypted (status %#x)", status);
	s->step = SEC_FREE;
}

/*
 * A paired device refused its saved key (task G9b): ENGINE_KEY_REFUSED for
 * it, the user to be told (GAP 5.2.2.3, Table 5.2, K576), and a connection
 * waiting on the link refused.  The key is kept (engine.md, section 5).
 */
static void
key_refused(struct classic *c, const uint8_t addr[6])
{
	struct engine_event e;
	size_t i;

	for (i = 0; i < c->nkeys; i++)
		if (memcmp(c->keys[i].addr, addr, 6) == 0) {
			memset(&e, 0, sizeof(e));
			e.kind = ENGINE_KEY_REFUSED;
			e.dev = c->keys[i].dev;
			classic_queue(c, &e);
			break;
		}
	cconn_link_secured(c, addr, false);
}

/* Authentication Complete (7.7.6): Status, handle. */
static void
on_auth(struct classic *c, const uint8_t *p, size_t len)
{
	struct secure *s;
	struct clink *l;
	uint8_t q[3];

	if (len != 3)
		return;
	if ((s = sec_find(c, le16dec(p + 1) & 0x0fff, SEC_AUTH)) != NULL) {
		if (p[0] != 0) {
			/*
			 * HIDP 5.4.3.4.3: a wrong or missing key ends the
			 * link, and no pairing is started (on_io_req
			 * declines one); for any paired device, whose link
			 * is of no use unauthenticated (G7c).  Authentication
			 * Failure or PIN or Key Missing (Vol 1 Part F, 2.5,
			 * 2.6; K571, K573): the saved key refused.
			 */
			log_msg(LOG_NOTICE, "classic: a link to a paired "
			    "device not authenticated (status %#x): "
			    "disconnected", p[0]);
			s->step = SEC_FREE;
			if ((p[0] == ERR_AUTH_FAILURE ||
			    p[0] == ERR_KEY_MISSING) &&
			    (l = link_by_handle(c, s->handle)) != NULL)
				key_refused(c, l->addr);
			le16enc(q, s->handle);
			q[2] = ERR_AUTH_FAILURE;
			(void)hci_cmd(c->hci, OP_DISCONNECT, q, sizeof(q),
			    ignored, c);
			return;
		}
		le16enc(q, s->handle);
		q[2] = 0x01;			/* on */
		s->step = SEC_ENCRYPT;
		if (hci_cmd(c->hci, OP_ENCRYPT, q, 3, sec_started, s) != 0)
			s->step = SEC_FREE;
		return;
	}
	if (c->ps != P_AUTH || (le16dec(p + 1) & 0x0fff) != c->handle) {
		/* Not our pairing's: only told (G2b2a, K290). */
		if (p[0] != 0)
			log_msg(LOG_NOTICE, "classic: authentication of a "
			    "link failed (status %#x)", p[0]);
		return;
	}
	if (p[0] == 0 && c->keyed)
		pair_close(c, 0);
	else
		pair_close(c, c->perror != 0 ? c->perror : EAUTH);
}

/* A device whose link key was given by classic_keys(). */
bool
classic_known(const struct classic *c, const uint8_t addr[6])
{

	return (known(c, addr));
}

static bool
known(const struct classic *c, const uint8_t *addr)
{
	size_t i;

	for (i = 0; i < c->nkeys; i++)
		if (memcmp(c->keys[i].addr, addr, 6) == 0)
			return (true);
	return (false);
}

/* Link Key Request (7.7.23): a fresh key while pairing, else the store. */
static void
on_key_req(struct classic *c, const uint8_t *p, size_t len)
{
	uint8_t q[6 + ENGINE_KEY_SIZE];
	size_t i;

	if (len != 6)
		return;
	if (pairing_with(c, p)) {
		send_addr(c, OP_KEY_NEG, p);
		return;
	}
	/* Told, without the address or the key (G2b2a, K290). */
	for (i = 0; i < c->nkeys; i++)
		if (memcmp(c->keys[i].addr, p, 6) == 0) {
			memcpy(q, p, 6);
			memcpy(q + 6, c->keys[i].key, ENGINE_KEY_SIZE);
			(void)hci_cmd(c->hci, OP_KEY_REPLY, q, sizeof(q),
			    ignored, c);
			explicit_bzero(q, sizeof(q));
			log_msg(LOG_INFO, "classic: a paired device asked for "
			    "its link key: given");
			return;
		}
	log_msg(LOG_INFO, "classic: an unknown device asked for a link "
	    "key: declined");
	send_addr(c, OP_KEY_NEG, p);
}

/* IO Capability Request (7.7.40): answered only in our pairing. */
static void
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
static void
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
static void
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
static void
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
static void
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
static void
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
static void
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
static void
on_ssp_done(struct classic *c, const uint8_t *p, size_t len)
{
	if (len == 7 && p[0] != 0 && c->ps == P_AUTH &&
	    memcmp(c->paddr, p + 1, 6) == 0) {
		log_msg(LOG_NOTICE, "classic: pairing failed (status %#x)",
		    p[0]);
		fail_once(c, EAUTH);
	}
}

static void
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

static void
on_event(void *arg, uint8_t code, const uint8_t *p, size_t len)
{
	struct classic *c = arg;

	if (c->freeing)
		return;
	switch (code) {
	case EV_INQUIRY_DONE:
		if (c->inquiring)
			inquiry_over(c);
		break;
	case EV_INQUIRY_RSSI:
		if (c->want)
			on_rssi(c, p, len);
		break;
	case EV_INQUIRY_EIR:
		if (c->want)
			on_eir(c, p, len);
		break;
	case EV_NAME:
		if (c->naming)
			on_name(c, p, len);
		break;
	case EV_CONN_DONE:
		on_conn(c, p, len);
		break;
	case EV_AUTH_DONE:
		on_auth(c, p, len);
		break;
	case EV_KEY_REQ:
		on_key_req(c, p, len);
		break;
	case EV_KEY_NOTE:
		on_key(c, p, len);
		break;
	case EV_IO_REQ:
		on_io_req(c, p, len);
		break;
	case EV_CONFIRM_REQ:
		on_confirm_req(c, p, len);
		break;
	case EV_PIN_REQ:
		on_pin_req(c, p, len);
		break;
	case EV_PASSKEY_REQ:
		on_refused(c, OP_PASSKEY_NEG, p, len, "a passkey");
		break;
	case EV_OOB_REQ:
		on_refused(c, OP_OOB_NEG, p, len, "out-of-band data");
		break;
	case EV_SSP_DONE:
		on_ssp_done(c, p, len);
		break;
	case EV_IO_RESP:
		on_io_resp(c, p, len);
		break;
	case EV_PASSKEY_NOTE:
		on_passkey_note(c, p, len);
		break;
	}
}

static const struct hci_ops ops = { NULL, on_disconnected, on_encryption,
    NULL, on_event, NULL };

/* --- Calls --- */

struct classic *
classic_new(const char *adapter, uint32_t req, engine_event_cb *fn,
    void *arg)
{
	static const uint8_t codes[] = {
		EV_INQUIRY_DONE, EV_NAME, EV_INQUIRY_RSSI, EV_INQUIRY_EIR,
		EV_CONN_DONE, EV_AUTH_DONE, EV_PIN_REQ, EV_KEY_REQ,
		EV_KEY_NOTE, EV_IO_REQ, EV_CONFIRM_REQ, EV_PASSKEY_REQ,
		EV_OOB_REQ, EV_SSP_DONE, EV_IO_RESP, EV_PASSKEY_NOTE
	};
	struct classic *c;
	struct kevent k;
	uint32_t id;
	bool created;
	int fd = -1, error;

	if (adapter == NULL || fn == NULL) {
		errno = EINVAL;
		return (NULL);
	}
	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	evq_init(&c->ev, sizeof(struct engine_event), EVENTS_MAX);
	c->fn = fn;
	c->arg = arg;
	c->start_req = req;
	c->lctl = c->lintr = -1;
	if ((c->kq = kqueue()) < 0)
		goto fail;
	EV_SET(&k, KQ_WAKE, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	if (kevent(c->kq, &k, 1, NULL, 0, NULL) != 0)
		goto fail;
	if ((error = ATTACH(adapter, &fd, &created, &id)) != 0) {
		errno = error;
		goto fail;
	}
	if ((c->hci = hci_new(fd, &ops, c)) == NULL) {
		close(fd);
		goto fail;
	}
	c->hci_fd = fd;
	if ((error = hci_listen(c->hci, codes, sizeof(codes))) != 0) {
		errno = error;
		goto fail;
	}
	EV_SET(&k, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(c->kq, &k, 1, NULL, 0, NULL) != 0)
		goto fail;
	next_step(c);
	rearm(c);
	return (c);
fail:
	error = errno;
	hci_free(c->hci);
	if (c->kq >= 0)
		close(c->kq);
	free(c);
	errno = error;
	return (NULL);
}

void
classic_free(struct classic *c)
{
	struct engine_event e;

	if (c == NULL)
		return;
	deliver(c);
	c->freeing = true;
	if (c->step != S_NONE)
		done(c, c->start_req, ECANCELED);
	if (c->scan_busy)
		done(c, c->scan_req, ECANCELED);
	if (c->ps != P_NONE)
		done(c, c->preq, ECANCELED);
	cconn_cancel_all(c);
	cconn_unlisten(c);
	hci_free(c->hci);	/* no callbacks: freeing */
	while (evq_pop(&c->ev, &e)) {
		c->fn(c->arg, &e);
		explicit_bzero(&e, sizeof(e));
	}
	evq_free(&c->ev);
	close(c->kq);
	explicit_bzero(c->keys, sizeof(c->keys));
	free(c);
}

int
classic_fd(const struct classic *c)
{

	return (c->kq);
}

void
classic_run(struct classic *c)
{
	struct kevent evs[8];
	struct timespec zero = { 0, 0 };
	int n, i;

	while ((n = kevent(c->kq, NULL, 0, evs, nitems(evs), &zero)) > 0)
		for (i = 0; i < n; i++) {
			if (evs[i].filter == EVFILT_READ &&
			    (int)evs[i].ident == c->hci_fd)
				hci_input(c->hci);
			else if (evs[i].filter == EVFILT_READ &&
			    c->lctl >= 0 && (int)evs[i].ident == c->lctl)
				cconn_accept(c, c->lctl);
			else if (evs[i].filter == EVFILT_READ &&
			    c->lintr >= 0 && (int)evs[i].ident == c->lintr)
				cconn_accept(c, c->lintr);
			else if (evs[i].filter == EVFILT_READ)
				cconn_input(c, (int)evs[i].ident);
			else if (evs[i].filter == EVFILT_WRITE)
				cconn_ready(c, (int)evs[i].ident);
		}
	hci_timer(c->hci);
	pair_timer(c);
	cconn_timer(c);
	deliver(c);
	rearm(c);
}

int
classic_scan(struct classic *c, uint32_t req, bool on)
{

	if (c->scan_busy) {
		done(c, req, EBUSY);
		return (0);
	}
	if (!c->ready) {
		done(c, req, ENOTSUP);
		return (0);
	}
	if (on == c->want) {
		done(c, req, 0);
		return (0);
	}
	c->want = on;
	c->scan_busy = true;
	c->scan_req = req;
	if (on) {
		c->nasked = 0;
		if (radio_busy(c))
			scan_end(c, 0);		/* the next one follows */
		else
			inquire(c);
	} else {
		c->nnames = 0;
		if (c->inquiring) {
			if (hci_cmd(c->hci, OP_INQUIRY_CANCEL, NULL, 0,
			    cancelled, c) != 0) {
				c->inquiring = false;
				scan_end(c, 0);
			}
		} else
			scan_end(c, 0);
	}
	rearm(c);
	return (0);
}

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

void
classic_ssp(struct classic *c, bool on)
{
	c->ssp_unwanted = !on;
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

void
classic_keys(struct classic *c, const struct classic_key *k, size_t n)
{

	if (n > KEYS_MAX) {
		log_msg(LOG_WARNING, "classic: %zu link keys, only %d kept",
		    n, KEYS_MAX);
		n = KEYS_MAX;
	}
	explicit_bzero(c->keys, sizeof(c->keys));
	if (n > 0)
		memcpy(c->keys, k, n * sizeof(*k));
	c->nkeys = n;
}
