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
 * The LE engine, as le.h describes.  Section numbers are those of
 * Bluetooth Core v7.0, Vol 4, Part E, unless another part is named.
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

#ifdef LE_TESTING
int (*le_attach)(const char *, int *, bool *, uint32_t *) =
    priv_adapter_attach;
int (*le_adapter_id_fn)(const char *, uint32_t *) = priv_adapter_id;
int (*le_l2cap)(const uint8_t *, const uint8_t *, int, int, bool, int *) =
    priv_l2cap_connect;
int (*le_sockerror)(int) = sys_sockerror;
ssize_t (*le_send)(int, const void *, size_t, int) = send;
#define	ATTACH		le_attach
#define	L2CAP		le_l2cap
#define	SOCKERROR	le_sockerror
#define	SEND		le_send
#define	ADAPTER_ID	le_adapter_id_fn
#else
#define	ATTACH		priv_adapter_attach
#define	L2CAP		priv_l2cap_connect
#define	SOCKERROR	sys_sockerror
#define	SEND		send
#define	ADAPTER_ID	priv_adapter_id
#endif

static void	cmd_done(void *arg, int error, uint8_t status,
	    const uint8_t *ret, size_t len);
static void	on_adv(void *arg, const uint8_t *p, size_t len);
static void	on_ext_adv(void *arg, const struct hci_ext_adv *r);

static const struct hci_ops hci_ops = {
	on_le_connected, le_on_disconnected, le_on_encryption, on_adv, NULL,
	on_ext_adv,
};

int
sys_sockerror(int fd)
{
	socklen_t len;
	int error;

	len = sizeof(error);
	if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) != 0)
		return (errno);
	return (error);
}

/* --- Events, delivered from le_run() --- */

static void
wake(struct le *l)
{
	struct kevent k;

	EV_SET(&k, KQ_WAKE, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
}

void
le_queue(struct le *l, const struct engine_event *e)
{
	struct engine_event *n;
	size_t cap;

	if (l->nev == l->evcap) {
		/* Found again at the next report; a report is lost. */
		if (l->evcap >= LE_EVENTS_MAX && (e->kind == ENGINE_FOUND ||
		    e->kind == ENGINE_HID_REPORT))
			return;
		cap = l->evcap == 0 ? 16 : l->evcap * 2;
		/* Not realloc(): the old copy may hold keys (rule 6). */
		if ((n = calloc(cap, sizeof(*n))) == NULL) {
			if (e->kind == ENGINE_FOUND ||
			    e->kind == ENGINE_HID_REPORT)
				return;
			log_msg(LOG_CRIT, "le: out of memory for an event");
			abort();	/* a request would never end */
		}
		if (l->nev > 0) {
			memcpy(n, l->ev, l->nev * sizeof(*n));
			explicit_bzero(l->ev, l->nev * sizeof(*n));
		}
		free(l->ev);
		l->ev = n;
		l->evcap = cap;
	}
	l->ev[l->nev++] = *e;
	wake(l);
}

void
le_done(struct le *l, uint32_t req, int error)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = req;
	e.error = error;
	le_queue(l, &e);
}

void
dev_event(struct le *l, enum engine_event_kind kind, const struct conn *c,
    uint8_t reason)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = kind;
	e.dev = c->d.dev;
	e.reason = reason;
	if (kind == ENGINE_SECURED) {
		e.key_size = c->d.key.size;
		e.authenticated = c->d.key.authenticated;
		e.sc = c->d.key.sc;
	}
	le_queue(l, &e);
}

/* Takes the first waiting event out, leaving no copy behind. */
static void
take(struct le *l, struct engine_event *e)
{
	*e = l->ev[0];
	memmove(l->ev, l->ev + 1, --l->nev * sizeof(*e));
	explicit_bzero(&l->ev[l->nev], sizeof(*e));
}

/* Delivers the events waiting when it began; later ones wake again. */
static void
deliver(struct le *l)
{
	struct engine_event e;
	size_t n;

	for (n = l->nev; n > 0 && l->nev > 0; n--) {
		take(l, &e);
		l->fn(l->arg, &e);
		explicit_bzero(&e, sizeof(e));
	}
	if (l->nev > 0)
		wake(l);
}

/* hci.c's next deadline, as a one-shot kqueue timer. */
void
le_rearm(struct le *l)
{
	struct kevent k;
	int t, p;

	if (l->hci == NULL)
		return;
	t = hci_timeout(l->hci);
	p = conn_timeout(l);
	if (p >= 0 && (t < 0 || p < t))
		t = p;
	if (t == 0)
		wake(l);
	else if (t > 0) {
		EV_SET(&k, KQ_TIMER, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, t,
		    NULL);
		(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
	}
}

/* --- Commands --- */

int
command(struct le *l, enum ctx_kind kind, uint32_t req, uint32_t conn,
    uint16_t opcode, const void *p, size_t len)
{
	struct ctx *x;
	int error;

	if ((x = calloc(1, sizeof(*x))) == NULL)
		return (ENOMEM);
	x->l = l;
	x->kind = kind;
	x->req = req;
	x->conn = conn;
	if ((error = hci_cmd(l->hci, opcode, p, len, cmd_done, x)) != 0)
		free(x);
	return (error);
}

static int
set_mask(struct le *l, enum ctx_kind kind, uint16_t opcode, uint64_t mask)
{
	uint8_t p[8];

	le64enc(p, mask);
	return (command(l, kind, l->start_req, 0, opcode, p, sizeof(p)));
}

static struct conn *
conn_by_id(struct le *l, uint32_t id)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && l->conns[i].id == id)
			return (&l->conns[i]);
	return (NULL);
}

struct conn *
conn_by_handle(struct le *l, uint16_t handle)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && l->conns[i].state != C_CONNECTING &&
		    l->conns[i].handle == handle)
			return (&l->conns[i]);
	return (NULL);
}

struct conn *
conn_by_dev(struct le *l, uint32_t dev)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && l->conns[i].d.dev == dev)
			return (&l->conns[i]);
	return (NULL);
}

struct conn *
conn_by_fd(struct le *l, int fd)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && (l->conns[i].smp == fd ||
		    l->conns[i].att == fd))
			return (&l->conns[i]);
	return (NULL);
}

static void
scan_end(struct le *l, int error)
{
	l->scan_busy = false;
	hci_scanning(l->hci, l->scanning);
	le_done(l, l->scan_req, error);
}

/*
 * The scan parameters, as now in either mode: active, SCAN_INTERVAL and
 * SCAN_WINDOW, the public address, no filter; extended on LE 1M only.
 */
static int
scan_params(struct le *l, enum ctx_kind kind, uint32_t req)
{
	uint8_t p[8];

	if (!l->ext && kind != X_EXT_PROBE) {
		/* LE_Scan_Type, Interval, Window, Own_Address_Type, Policy */
		p[0] = 1;
		le16enc(p + 1, SCAN_INTERVAL);
		le16enc(p + 3, SCAN_WINDOW);
		p[5] = 0;
		p[6] = 0;
		return (command(l, kind, req, 0, NG_HCI_OPCODE(NG_HCI_OGF_LE,
		    NG_HCI_OCF_LE_SET_SCAN_PARAMETERS), p, 7));
	}
	/* Own_Address_Type, Scanning_Filter_Policy, Scanning_PHYs, then
	 * Scan_Type, Scan_Interval, Scan_Window for the one PHY (7.8.64) */
	p[0] = 0;
	p[1] = 0;
	p[2] = LE_PHY_1M;
	p[3] = 1;
	le16enc(p + 4, SCAN_INTERVAL);
	le16enc(p + 6, SCAN_WINDOW);
	return (command(l, kind, req, 0, NG_HCI_OPCODE(NG_HCI_OGF_LE,
	    OCF_LE_EXT_SCAN_PARAMS), p, 8));
}

/* Scanning on, with duplicates filtered, or off. */
static int
scan_enable(struct le *l, uint32_t req, bool on)
{
	uint8_t p[6];

	if (!l->ext) {
		p[0] = on ? 1 : 0;	/* LE_Scan_Enable */
		p[1] = on ? 1 : 0;	/* Filter_Duplicates */
		return (command(l, X_SCAN, req, 0, NG_HCI_OPCODE(
		    NG_HCI_OGF_LE, NG_HCI_OCF_LE_SET_SCAN_ENABLE), p, 2));
	}
	/* Enable, Filter_Duplicates, Duration 0 and Period 0: until
	 * disabled (7.8.65) */
	memset(p, 0, sizeof(p));
	p[0] = on ? 1 : 0;
	p[1] = on ? 1 : 0;
	return (command(l, X_SCAN, req, 0, NG_HCI_OPCODE(NG_HCI_OGF_LE,
	    OCF_LE_EXT_SCAN_ENABLE), p, sizeof(p)));
}

/* The end of the start sequence, in the mode chosen; why, if legacy. */
static void
start_done(struct le *l, uint32_t req, const char *why)
{
	if (l->ext)
		log_msg(LOG_INFO, "le: extended scanning and connections");
	else if (why != NULL)
		log_msg(LOG_INFO, "le: legacy scanning and connections: %s",
		    why);
	l->starting = false;
	le_done(l, req, 0);
}

/*
 * The test of 3.1.1: LE Set Extended Scan Parameters was accepted, so no
 * legacy command has been sent since the last reset, and none may be:
 * the kernel connects with LE Extended Create Connection from now on.
 */
static void
ext_chosen(struct le *l, uint32_t req)
{
	bool on = false;
	int error;

	l->ext = true;
	if ((error = hci_le_extended_set(l->hci, true, &on)) != 0 || !on)
		log_msg(LOG_WARNING, "le: the kernel did not take extended "
		    "connections (%d): connecting fails until the adapter is "
		    "reset", error);
	start_done(l, req, NULL);
}

static void
cmd_done(void *arg, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct ctx *x = arg;
	struct le *l = x->l;
	struct conn *c;

	if (l->freeing) {
		free(x);
		return;
	}
	/* Refused, the test says legacy commands came first (3.1.1). */
	if (x->kind == X_EXT_PROBE && error == 0 && status == ERR_DISALLOWED) {
		start_done(l, x->req, "the adapter has had legacy commands "
		    "since its last reset");
		free(x);
		return;
	}
	if (error == 0 && status != 0) {
		log_msg(LOG_WARNING, "le: command for step %d failed, " \
		    "status %#x", x->kind, status);
		error = EIO;
	}
	switch (x->kind) {
	case X_MASK:
		if (error == 0)
			error = set_mask(l, X_LE_MASK, NG_HCI_OPCODE(
			    NG_HCI_OGF_LE, NG_HCI_OCF_LE_SET_EVENT_MASK),
			    LE_EVENT_MASK | (l->enh ? LE_EVENT_ENH_CONN |
			    LE_EVENT_EXT_ADV : 0));
		if (error != 0) {
			l->starting = false;
			le_done(l, x->req, error);
		}
		break;
	case X_LE_MASK:
		/*
		 * 7.8.2: the host reads the LE buffer before sending LE data;
		 * ng_hci keeps the result. Its answer is the kernel's: a
		 * failure leaves LE data in the ACL buffer, as before.
		 */
		if (error == 0)
			error = command(l, X_LE_BUFFER, x->req, 0,
			    NG_HCI_OPCODE(NG_HCI_OGF_LE,
			    NG_HCI_OCF_LE_READ_BUFFER_SIZE), NULL, 0);
		if (error != 0) {
			l->starting = false;
			le_done(l, x->req, error);
		}
		break;
	case X_LE_BUFFER:
		if (error != 0)
			log_msg(LOG_WARNING, "le: LE Read Buffer Size failed " \
			    "(%d); LE data shares the ACL buffer", error);
		/* A stock kernel connects only with the legacy command. */
		if (!l->enh)
			start_done(l, x->req, NULL);
		else if ((error = command(l, X_FEATURES, x->req, 0,
		    NG_HCI_OPCODE(NG_HCI_OGF_LE, OCF_LE_READ_FEATURES), NULL,
		    0)) != 0)
			start_done(l, x->req, "LE features not read");
		break;
	case X_FEATURES:
		/* Status, then LE_Features, bit 0 first (7.8.3) */
		if (error != 0 || len < 9)
			start_done(l, x->req, "LE features not read");
		else if ((ret[1 + LE_FEATURE_EXT_ADV / 8] &
		    (1 << (LE_FEATURE_EXT_ADV % 8))) == 0)
			start_done(l, x->req, "the adapter has no extended "
			    "advertising");
		else if ((error = scan_params(l, X_EXT_PROBE, x->req)) != 0)
			start_done(l, x->req, "the test was not sent");
		break;
	case X_EXT_PROBE:
		if (error == 0)
			ext_chosen(l, x->req);
		else
			start_done(l, x->req, "the test failed");
		break;
	case X_SCAN_PARAMS:
		if (error == 0) {
			error = scan_enable(l, x->req, true);
			if (error == 0)
				l->scanning = true;
		}
		if (error != 0)
			scan_end(l, error);
		break;
	case X_SCAN:
		if (error != 0)
			l->scanning = !l->scanning;	/* back as it was */
		scan_end(l, error);
		break;
	case X_ENC:
		/* Command Status: a failure here is at once (7.7.15). */
		if ((c = conn_by_id(l, x->conn)) != NULL &&
		    c->state == C_PAIRING && c->pair_enc) {
			if (error != 0)
				pair_encrypted(l, c, status != 0 ? status :
				    ERR_UNSPECIFIED);
		} else if (error != 0 && c != NULL &&
		    c->state == C_ENCRYPTING) {
			c->state = C_LINKED;
			conn_done(l, c, error);
		}
		break;
	case X_LIST:
	case X_DISCON:
		break;
	}
	free(x);
}

/* --- Advertising reports (7.7.65.2) --- */

/*
 * Num_Reports, then each field for all reports in turn (Event_Type[i],
 * Address_Type[i], Address[i], Data_Length[i], Data[i], RSSI[i]).  With
 * one report this is the same as each report whole (K136).
 */
static void
on_adv(void *arg, const uint8_t *p, size_t len)
{
	struct le *l = arg;
	struct engine_event e;
	size_t n, i, want, data;
	const uint8_t *et, *at, *ad, *dl, *dd, *rs;

	if (!l->scanning || len < 1)
		return;
	n = p[0];
	if (n < 1 || n > 0x19)
		return;
	want = 1 + n * 10;
	if (len < want)
		return;
	et = p + 1;
	at = et + n;
	ad = at + n;
	dl = ad + 6 * n;
	dd = dl + n;
	for (i = 0, data = 0; i < n; i++) {
		if (dl[i] > 0x1f)
			return;
		data += dl[i];
	}
	if (len != want + data)
		return;
	rs = dd + data;
	for (i = 0; i < n; i++) {
		if (et[i] > 0x04 || at[i] > 0x03) {
			dd += dl[i];
			continue;
		}
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_FOUND;
		/*
		 * 0x02 and 0x03: a private address the adapter resolved,
		 * reported as the identity address, public or random static
		 * (Vol 4 Part E 7.7.65.2; F5b, K272).
		 */
		e.found.addr_type = at[i] & 0x01;
		memcpy(e.found.addr, ad + 6 * i, ENGINE_ADDR_SIZE);
		e.found.rssi = (int8_t)rs[i];
		e.found.connectable = et[i] <= 0x01;
		ad_parse(dd, dl[i], &e.found);
		dd += dl[i];
		le_queue(l, &e);
	}
}

/*
 * One report of LE Extended Advertising Report (7.7.65.13), legacy PDUs
 * included, as hci.c gives it: complete, with an address.
 */
static void
on_ext_adv(void *arg, const struct hci_ext_adv *r)
{
	struct le *l = arg;
	struct engine_event e;

	if (!l->scanning)
		return;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.addr_type = r->addr_type;
	memcpy(e.found.addr, r->addr, ENGINE_ADDR_SIZE);
	e.found.rssi = r->rssi;
	e.found.connectable = (r->event_type & 0x0001) != 0;
	if (r->data_len > 0)
		ad_parse(r->data, r->data_len, &e.found);
	le_queue(l, &e);
}

/* --- Calls --- */

struct le *
le_new(const char *adapter, uint32_t req, engine_event_fn *fn, void *arg)
{
	char host[MAXHOSTNAMELEN];
	struct kevent k;
	struct le *l;
	bool created;
	int fd = -1, error;
	size_t i;

	if (fn == NULL || adapter == NULL) {
		errno = EINVAL;
		return (NULL);
	}
	if ((l = calloc(1, sizeof(*l))) == NULL)
		return (NULL);
	l->fn = fn;
	l->arg = arg;
	/* As /etc/rc.d/bluetooth names an adapter: "`uname -n` (ubt0)". */
	if (gethostname(host, sizeof(host)) != 0)
		host[0] = '\0';
	host[sizeof(host) - 1] = '\0';
	(void)snprintf(l->name, sizeof(l->name), "%s (%s)", host, adapter);
	for (i = 0; i < LE_CONNS_MAX; i++)
		l->conns[i].smp = l->conns[i].att = -1;
	if ((l->kq = kqueue()) < 0)
		goto fail;
	EV_SET(&k, KQ_WAKE, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	if (kevent(l->kq, &k, 1, NULL, 0, NULL) != 0)
		goto fail;
	if ((error = ATTACH(adapter, &fd, &created, &l->node_id)) != 0) {
		errno = error;
		goto fail;
	}
	if ((l->hci = hci_new(fd, &hci_ops, l)) == NULL) {
		close(fd);
		goto fail;
	}
	EV_SET(&k, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(l->kq, &k, 1, NULL, 0, NULL) != 0 ||
	    (error = hci_bdaddr(l->hci, l->addr)) != 0 ||
	    (error = hci_le_extended(l->hci, &l->enh)) != 0) {
		if (error != 0)
			errno = error;
		goto fail;
	}
	log_msg(LOG_INFO, "le: %s", l->enh ? "the kernel reads LE " \
	    "Enhanced Connection Complete" : "a kernel without extended " \
	    "connections: LE Connection Complete only");
	l->starting = true;
	l->start_req = req;
	if ((error = set_mask(l, X_MASK, NG_HCI_OPCODE(NG_HCI_OGF_HC_BASEBAND,
	    NG_HCI_OCF_SET_EVENT_MASK), EVENT_MASK)) != 0) {
		errno = error;
		goto fail;
	}
	le_rearm(l);
	return (l);
fail:
	error = errno;
	l->freeing = true;
	hci_free(l->hci);
	if (l->kq >= 0)
		close(l->kq);
	free(l);
	errno = error;
	return (NULL);
}

int
le_fd(const struct le *l)
{
	return (l->kq);
}

void
le_addr(const struct le *l, uint8_t addr[ENGINE_ADDR_SIZE])
{
	memcpy(addr, l->addr, ENGINE_ADDR_SIZE);
}

uint32_t
le_node_id(const struct le *l)
{
	return (l->node_id);
}

int
le_adapter_id(const char *adapter, uint32_t *id)
{
	return (ADAPTER_ID(adapter, id));
}

void
le_run(struct le *l)
{
	struct kevent evs[16];
	struct timespec zero = { 0, 0 };
	struct conn *c;
	int n, i, fd;

	while ((n = kevent(l->kq, NULL, 0, evs, nitems(evs), &zero)) > 0)
		for (i = 0; i < n; i++) {
			fd = (int)evs[i].ident;
			if (evs[i].filter == EVFILT_READ &&
			    fd == hci_fd(l->hci))
				hci_input(l->hci);
			else if (evs[i].filter == EVFILT_READ &&
			    (c = conn_by_fd(l, fd)) != NULL && fd == c->smp)
				smp_input(l, c);
			else if (evs[i].filter == EVFILT_READ &&
			    (c = conn_by_fd(l, fd)) != NULL && fd == c->att)
				att_read(l, c);
			else if (evs[i].filter == EVFILT_WRITE)
				channel_ready(l, fd);
		}
	hci_timer(l->hci);
	conn_timers(l);
	deliver(l);
	le_rearm(l);
}

int
le_scan(struct le *l, uint32_t req, bool on)
{
	int error;

	if (l->scan_busy) {
		le_done(l, req, EBUSY);
		return (0);
	}
	if (on == l->scanning) {
		le_done(l, req, 0);
		return (0);
	}
	l->scan_busy = true;
	l->scan_req = req;
	if (on) {
		hci_scanning(l->hci, true);
		error = scan_params(l, X_SCAN_PARAMS, req);
	} else {
		l->scanning = false;
		error = scan_enable(l, req, false);
	}
	if (error != 0)
		scan_end(l, error);
	le_rearm(l);
	return (0);
}

int
le_set_name(struct le *l, const char *name)
{
	if (name == NULL || strlen(name) > ENGINE_NAME_MAX)
		return (EINVAL);
	(void)strlcpy(l->name, name, sizeof(l->name));
	return (0);
}

const char *
le_name(const struct le *l)
{
	return (l->name);
}

void
le_free(struct le *l)
{
	struct engine_event e;
	size_t i;

	if (l == NULL)
		return;
	/* What is already decided is told first. */
	deliver(l);
	l->freeing = true;
	if (l->starting)
		le_done(l, l->start_req, ECANCELED);
	if (l->scan_busy)
		le_done(l, l->scan_req, ECANCELED);
	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used) {
			conn_fail(l, &l->conns[i], ECANCELED);
			conn_free(&l->conns[i]);
		}
	while (l->nev > 0) {
		take(l, &e);
		l->fn(l->arg, &e);
		explicit_bzero(&e, sizeof(e));
	}
	hci_free(l->hci);
	explicit_bzero(l->list, sizeof(l->list));
	for (i = 0; i < HCI_RECONNECT_MAX; i++)
		cache_drop(&l->caches[i]);
	close(l->kq);
	if (l->ev != NULL)
		explicit_bzero(l->ev, l->evcap * sizeof(l->ev[0]));
	free(l->ev);
	free(l);
}
