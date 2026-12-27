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

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "ad.h"
#include "classic.h"
#include "hci.h"
#include "log.h"
#include "priv.h"

#ifdef CLASSIC_TESTING
int (*classic_attach)(const char *, int *, bool *, uint32_t *) =
    priv_adapter_attach;
#define	ATTACH		classic_attach
#else
#define	ATTACH		priv_adapter_attach
#endif

#define	OPCODE(ogf, ocf)	((uint16_t)(((ogf) << 10) | (ocf)))
#define	OGF_LINK		0x01
#define	OGF_BASEBAND		0x03
#define	OP_INQUIRY		OPCODE(OGF_LINK, 0x0001)	/* 7.1.1 */
#define	OP_INQUIRY_CANCEL	OPCODE(OGF_LINK, 0x0002)	/* 7.1.2 */
#define	OP_NAME			OPCODE(OGF_LINK, 0x0019)	/* 7.1.19 */
#define	OP_INQUIRY_MODE		OPCODE(OGF_BASEBAND, 0x0045)	/* 7.3.50 */
#define	OP_SSP_READ		OPCODE(OGF_BASEBAND, 0x0055)	/* 7.3.58 */
#define	OP_SSP_WRITE		OPCODE(OGF_BASEBAND, 0x0056)	/* 7.3.59 */
#define	OP_SCAN_READ		OPCODE(OGF_BASEBAND, 0x0019)	/* 7.3.17 */
#define	OP_SCAN_WRITE		OPCODE(OGF_BASEBAND, 0x001a)	/* 7.3.18 */

#define	EV_INQUIRY_DONE		0x01	/* 7.7.1 */
#define	EV_NAME			0x07	/* 7.7.7 */
#define	EV_INQUIRY_RSSI		0x22	/* 7.7.33 */
#define	EV_INQUIRY_EIR		0x2f	/* 7.7.38 */

#define	GIAC			0x9e8b33	/* Assigned Numbers */
#define	INQUIRY_LENGTH		0x08	/* × 1.28 s: 10.24 s */
#define	INQUIRY_MODE_EIR	0x02
#define	EIR_SIZE		240
#define	LEN_EIR			(1 + 6 + 1 + 1 + 3 + 2 + 1 + EIR_SIZE)
#define	LEN_RSSI_ONE		(6 + 1 + 1 + 3 + 2 + 1)
#define	LEN_NAME		(1 + 6 + 248)
#define	NAME_SIZE		248
#define	CLOCK_VALID		0x8000	/* Clock_Offset_Valid_Flag */
#define	NAMES_MAX		16
#define	EVENTS_MAX		256

#define	KQ_WAKE			1
#define	KQ_TIMER		2

/*
 * The set-up, in order (G2b1, D155, K284): Simple Pairing Mode read; if
 * off, Scan_Enable read and, if not 0, set to 0, since the adapter refuses
 * the write while it is connectable (GAP: "prior to entering Connectable
 * Mode"); the mode written; Scan_Enable put back; the inquiry mode.
 */
enum step { S_NONE, S_SSP, S_SCAN_READ, S_SCAN_OFF, S_SSP_WRITE,
    S_SCAN_BACK, S_MODE };

struct named {
	uint8_t		addr[6];
	uint8_t		psrm;
	uint16_t	clock;
	uint32_t	cod;
};

struct classic {
	engine_event_fn		*fn;
	void			*arg;
	struct hci		*hci;
	int			 kq;
	bool			 freeing;

	enum step		 step;
	uint32_t		 start_req;
	bool			 ready;
	bool			 ssp_off;	/* read as off: to be written */
	bool			 scan_known;	/* scan read, to be put back */
	uint8_t			 scan;		/* Scan_Enable as it was */

	bool			 want;		/* scanning asked for */
	bool			 inquiring;	/* Inquiry under way */
	bool			 scan_busy;
	uint32_t		 scan_req;

	/* Devices to ask their name, after the inquiry */
	struct named		 names[NAMES_MAX];
	size_t			 nnames;
	bool			 naming;
	struct named		 asked[NAMES_MAX];	/* this scan */
	size_t			 nasked;

	struct engine_event	*ev;
	size_t			 nev, evcap;
};

static void	next_step(struct classic *);
static void	inquire(struct classic *);
static void	name_next(struct classic *);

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
	struct engine_event *n;
	size_t cap;

	if (c->nev == c->evcap) {
		if (c->evcap >= EVENTS_MAX && e->kind == ENGINE_FOUND)
			return;		/* found again at the next inquiry */
		cap = c->evcap == 0 ? 16 : c->evcap * 2;
		if ((n = calloc(cap, sizeof(*n))) == NULL) {
			if (e->kind == ENGINE_FOUND)
				return;
			log_msg(LOG_CRIT, "classic: out of memory for an event");
			abort();	/* a request would never end */
		}
		if (c->nev > 0)
			memcpy(n, c->ev, c->nev * sizeof(*n));
		free(c->ev);
		c->ev = n;
		c->evcap = cap;
	}
	c->ev[c->nev++] = *e;
	wake(c);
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

static void
deliver(struct classic *c)
{
	struct engine_event e;
	size_t n;

	for (n = c->nev; n > 0 && c->nev > 0; n--) {
		e = c->ev[0];
		memmove(c->ev, c->ev + 1, --c->nev * sizeof(e));
		c->fn(c->arg, &e);
	}
	if (c->nev > 0)
		wake(c);
}

static void
rearm(struct classic *c)
{
	struct kevent k;
	int t;

	t = hci_timeout(c->hci);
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
			if (ret[1] == 0)
				c->ssp_off = true;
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

static void
inquiry_started(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct classic *c = arg;

	(void)ret;
	(void)len;
	if (c->freeing)
		return;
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
}

static void
inquire(struct classic *c)
{
	uint8_t p[5];
	int error;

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
	}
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
}

/* Inquiry Complete (7.7.1): names, then the next inquiry. */
static void
inquiry_over(struct classic *c)
{

	c->inquiring = false;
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
	}
}

static const struct hci_ops ops = { NULL, NULL, NULL, NULL, on_event };

/* --- Calls --- */

struct classic *
classic_new(const char *adapter, uint32_t req, engine_event_fn *fn,
    void *arg)
{
	static const uint8_t codes[] = {
		EV_INQUIRY_DONE, EV_NAME, EV_INQUIRY_RSSI, EV_INQUIRY_EIR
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
	c->fn = fn;
	c->arg = arg;
	c->start_req = req;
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
	hci_free(c->hci);	/* no callbacks: freeing */
	while (c->nev > 0) {
		e = c->ev[0];
		memmove(c->ev, c->ev + 1, --c->nev * sizeof(e));
		c->fn(c->arg, &e);
	}
	free(c->ev);
	close(c->kq);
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
		for (i = 0; i < n; i++)
			if (evs[i].filter == EVFILT_READ)
				hci_input(c->hci);
	hci_timer(c->hci);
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
		if (c->inquiring || c->naming)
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
