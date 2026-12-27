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

static int
sys_sockerror(int fd)
{
	socklen_t len;
	int error;

	len = sizeof(error);
	if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) != 0)
		return (errno);
	return (error);
}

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

/*
 * The adapter's one event mask (7.3.1), for both engines: the default
 * (bits 0 to 44), Extended Inquiry Result (46), the Secure Simple Pairing
 * events IO Capability Request to Simple Pairing Complete (48 to 53),
 * and LE Meta (61).  Task G2a, K276.
 */
#define	EVENT_MASK		(0x00001fffffffffffULL | (1ULL << 46) | \
				    (0x3fULL << 48) | (1ULL << 61))
/*
 * The LE default (7.8.1, bits 0 to 4).  Bit 9, LE Enhanced Connection
 * Complete, sent in place of LE Connection Complete (7.7.65.10), only if
 * the kernel reads it: a stock kernel reads only 7.7.65.1 (task F6c1).
 */
#define	LE_EVENT_MASK		0x1fULL
#define	LE_EVENT_ENH_CONN	(1ULL << 9)
/* Bit 12, LE Extended Advertising Report (7.8.1), with bit 9 (F6c2) */
#define	LE_EVENT_EXT_ADV	(1ULL << 12)

/*
 * Extended scanning (task F6c2, K312): LE Set Extended Scan Parameters
 * (7.8.64) and Enable (7.8.65), chosen at start when the adapter has LE
 * feature bit 12, LE Extended Advertising (Vol 6 Part B 4.6), read with
 * LE Read Local Supported Features Page 0 (7.8.3).
 */
#define	OCF_LE_READ_FEATURES	0x0003
#define	OCF_LE_EXT_SCAN_PARAMS	0x0041
#define	OCF_LE_EXT_SCAN_ENABLE	0x0042
#define	LE_FEATURE_EXT_ADV	12
#define	LE_PHY_1M		0x01

/* Scan: active, 30 ms in every 60 ms (7.8.10; Judgement, K136) */
#define	SCAN_INTERVAL		0x0060	/* 0.625 ms: 60 ms */
#define	SCAN_WINDOW		0x0030	/* 30 ms */

/* Controller error codes (Vol 1, Part F) */
#define	ERR_KEY_MISSING		0x06	/* PIN or Key Missing */
#define	ERR_MIC_FAILURE		0x3d	/* Connection Terminated: MIC */
#define	ERR_UNSPECIFIED		0x1f	/* Unspecified Error */
#define	ERR_DISALLOWED		0x0c	/* Command Disallowed, 2.12 */
#define	ERR_USER_ENDED		0x13	/* Remote User Terminated Connection,
					   Vol 1 Part F, 2.19 */

#define	KQ_WAKE			1	/* EVFILT_USER */
#define	KQ_TIMER		2	/* EVFILT_TIMER */

enum conn_state {
	C_CONNECTING,		/* channels opened, no link yet */
	C_LINKED,
	C_ENCRYPTING,		/* with the saved key */
	C_PAIRING,
	C_SECURED,
};

struct le;

struct conn {
	bool			used;
	uint32_t		id;	/* for callbacks that outlive it */
	struct le		*l;
	struct engine_device	d;
	enum conn_state		state;
	uint16_t		handle;
	int			smp, att;
	uint32_t		req;	/* a connect waiting, or 0 */
	time_t			enc_due;	/* C_ENCRYPTING: give up then */

	/* Pairing: pc exists from the link on, for Security Requests. */
	struct le_pairing_conn	*pc;
	uint32_t		pair_req;	/* a pairing waiting, or 0 */
	bool			can_show;
	bool			pair_enc;	/* its encryption runs */
	bool			waiting;	/* for le_answer() */
	bool			refused;	/* the user said no */
	uint8_t			abort_reason;	/* to abort after input */
	int			abort_error;

	/* GATT from the link on; HID over GATT once it is secured. */
	struct gatt_client	*gc;
	struct hogp		*hp;
	bool			hid_ready;
	/*
	 * The ATT channel has connected (channel_ready()).  HID over GATT
	 * waits for it: on a link taken over after a crash it may still be
	 * connecting when the link is already secured (K180).
	 */
	bool			att_up;

	/* The whole layout, for clients (task F6b1, D169) */
	struct engine_attr	*attrs;		/* ENGINE_ATTRS_MAX of them */
	size_t			nattrs;
	uint32_t		gen;		/* 0: not discovered */
	bool			disc;		/* a discovery runs */
	int			disc_pending, disc_error, disc_phase;
	uint32_t		list_req[4];	/* waiting for it */
	int			nlist;
	struct gread {			/* a read or a write */
		struct conn	*c;
		uint32_t	 req;	/* 0: free */
	}			reads[8];
};

/* What an hci_cmd() or hci_reconnect_set() callback needs to find. */
enum ctx_kind { X_MASK, X_LE_MASK, X_LE_BUFFER, X_FEATURES, X_EXT_PROBE,
    X_SCAN_PARAMS, X_SCAN, X_ENC, X_LIST, X_DISCON };

struct ctx {
	struct le	*l;
	enum ctx_kind	 kind;
	uint32_t	 req;
	uint32_t	 conn;
	bool		 on;
};

struct le {
	engine_event_fn		*fn;
	void			*arg;
	struct hci		*hci;
	int			 kq;
	uint8_t			 addr[ENGINE_ADDR_SIZE];
	uint32_t		 node_id;	/* the graph's (D108) */
	uint32_t		 next_gen;	/* layouts, for clients (F6b1) */
	bool			 enh;	/* the kernel reads 7.7.65.10 (F6c1) */
	bool			 ext;	/* extended scanning and connections */
	char			 name[ENGINE_NAME_MAX + 1];	/* GAP */
	bool			 freeing;
	uint32_t		 next_id;

	bool			 starting;
	uint32_t		 start_req;

	bool			 scanning;	/* reports are wanted */
	bool			 scan_busy;
	uint32_t		 scan_req;

	struct conn		 conns[LE_CONNS_MAX];
	struct engine_device	 list[HCI_RECONNECT_MAX];
	size_t			 nlist;

	struct engine_event	*ev;
	size_t			 nev, evcap;

	/* GATT caches, one for each paired device (F4b) */
	struct lcache {
		uint32_t	 dev;		/* 0: free */
		bool		 checked;	/* this run, or made in it */
		size_t		 len;
		uint8_t		*buf;
	}			 caches[HCI_RECONNECT_MAX];
};

_Static_assert(ENGINE_CACHE_MAX == HOGP_CACHE_MAX, "cache sizes");
_Static_assert(HCI_IRK_SIZE == ENGINE_KEY_SIZE, "IRK sizes");

static void	on_le_connected(void *, const struct hci_le_conn *);
static void	on_disconnected(void *, uint16_t, uint8_t, uint8_t);
static void	on_encryption(void *, uint16_t, uint8_t, bool);
static void	on_adv(void *, const uint8_t *, size_t);
static void	on_ext_adv(void *, const struct hci_ext_adv *);
static void	pair_link(struct le *, struct conn *);
static void	pair_encrypted(struct le *, struct conn *, uint8_t);
static int	conn_timeout(struct le *);

static const struct hci_ops hci_ops = {
	on_le_connected, on_disconnected, on_encryption, on_adv, NULL,
	on_ext_adv,
};

/* --- Events, delivered from le_run() --- */

static void
wake(struct le *l)
{
	struct kevent k;

	EV_SET(&k, KQ_WAKE, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	(void)kevent(l->kq, &k, 1, NULL, 0, NULL);
}

static void
queue(struct le *l, const struct engine_event *e)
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

static void
done(struct le *l, uint32_t req, int error)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = req;
	e.error = error;
	queue(l, &e);
}

static void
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
	queue(l, &e);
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
static void
rearm(struct le *l)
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

static void	cmd_done(void *, int, uint8_t, const uint8_t *, size_t);

static int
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

static struct conn *
conn_by_handle(struct le *l, uint16_t handle)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && l->conns[i].state != C_CONNECTING &&
		    l->conns[i].handle == handle)
			return (&l->conns[i]);
	return (NULL);
}

static struct conn *
conn_by_dev(struct le *l, uint32_t dev)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && l->conns[i].d.dev == dev)
			return (&l->conns[i]);
	return (NULL);
}

static struct conn *
conn_by_fd(struct le *l, int fd)
{
	size_t i;

	for (i = 0; i < LE_CONNS_MAX; i++)
		if (l->conns[i].used && (l->conns[i].smp == fd ||
		    l->conns[i].att == fd))
			return (&l->conns[i]);
	return (NULL);
}

static void	gatt_end(struct conn *);

/*
 * The channels are closed first, so that hogp.c and gatt.c find the
 * bearer dead and send nothing more; hogp.c is freed before gatt.c, as
 * hogp.h asks.  Neither calls back while being freed.
 */
static void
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
static void
conn_done(struct le *l, struct conn *c, int error)
{
	if (c->req != 0) {
		done(l, c->req, error);
		c->req = 0;
	}
}

/* The pairing request ends; reason and remote for a Pairing Failed. */
static void
pair_done(struct le *l, struct conn *c, int error, uint8_t reason,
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
	queue(l, &e);
	c->pair_req = 0;
	c->waiting = c->refused = false;
}

/* Everything waiting on c ends with error. */
static void
conn_fail(struct le *l, struct conn *c, int error)
{
	conn_done(l, c, error);
	pair_done(l, c, error, 0, false);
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

static void
scan_end(struct le *l, int error)
{
	l->scan_busy = false;
	hci_scanning(l->hci, l->scanning);
	done(l, l->scan_req, error);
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
	done(l, req, 0);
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
			done(l, x->req, error);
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
			done(l, x->req, error);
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

/* --- Connections --- */

static int
peer_type(uint8_t addr_type)
{
	return (addr_type == ENGINE_ADDR_RANDOM ? PRIV_PEER_LE_RANDOM :
	    PRIV_PEER_LE_PUBLIC);
}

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
static int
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

static struct conn *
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

static void	hid_start(struct le *, struct conn *);

/* The link is encrypted: tell, then set HID up. */
static void
secured(struct le *l, struct conn *c)
{
	c->state = C_SECURED;
	dev_event(l, ENGINE_SECURED, c, 0);
	if (c->att_up)
		hid_start(l, c);	/* otherwise channel_ready() does */
}

static void	gatt_link(struct le *, struct conn *);
static void	disc_start(struct le *, struct conn *);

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

static void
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

static void
on_encryption(void *arg, uint16_t handle, uint8_t status, bool on)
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

static void
on_disconnected(void *arg, uint16_t handle, uint8_t status, uint8_t reason)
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

/* A channel's connect has finished, one way or the other. */
static void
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

/* --- Pairing (task C4), through le_pairing.c --- */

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
	time_t d = le_pairing_deadline(c->pc), now = le_pairing_now();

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
	queue(c->l, &e);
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
	queue(c->l, &e);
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
	queue(c->l, &e);
	explicit_bzero(&e, sizeof(e));
	secured(c->l, c);
	pair_done(c->l, c, 0, 0, false);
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
	log_msg(LOG_INFO, "le: pairing with device %u failed: %s, reason %#x",
	    c->d.dev, strerror(error), reason);
	pair_done(c->l, c, error, reason, how == LE_PAIRING_FAIL_REMOTE);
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

/*
 * Ends a running pairing at once: Pairing Failed (Vol 3 Part H, 3.5.5),
 * then a fresh pairing state, since le_pairing_reject() can stop one only
 * while it waits for agreement.  The request has ended already.
 */
static void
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
	pair_done(l, c, error, reason, false);
	pair_abort(l, c, reason);
}

static void
pair_start(struct le *l, struct conn *c)
{
	if (c->pc == NULL || le_pairing_start(c->pc) != 0) {
		pair_done(l, c, c->pc == NULL ? ENOMEM : EIO, 0, false);
		return;
	}
	c->state = C_PAIRING;
	pair_after(l, c);
}

/* c has just been linked: it can be paired, or asked to pair. */
static void
pair_link(struct le *l, struct conn *c)
{
	if ((c->pc = pc_new(l, c)) == NULL)
		log_msg(LOG_WARNING, "le: no pairing state for device %u",
		    c->d.dev);
	if (c->pair_req != 0)
		pair_start(l, c);
}

/* The result of pairing's encryption; status as the event's (7.7.8). */
static void
pair_encrypted(struct le *l, struct conn *c, uint8_t status)
{
	c->pair_enc = false;
	le_pairing_encrypted(c->pc, status);
	pair_after(l, c);
}

/* The SMP channel is readable: each read is one PDU. */
static void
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

/*
 * Each link's 30 s timers: pairing's (Vol 3 Part H, 3.4) and ATT's (Vol 3
 * Part F, 3.3.3).  Both clocks are CLOCK_MONOTONIC in seconds.
 */
static void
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
static int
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

/* --- HID over GATT (task C5), through gatt.c and hogp.c --- */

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

/* hogp.c's result as an errno, for ENGINE_HID_READY. */
static int
hid_error(int error, uint8_t *reason)
{
	*reason = 0;
	switch (error) {
	case 0:
		return (0);
	case HOGP_ERR_NO_HID_SERVICE:
	case HOGP_ERR_NO_REPORTS:
		return (ENOENT);
	case GATT_ERR_TIMEOUT:
		return (ETIMEDOUT);
	default:
		if (error > 0 && error <= 0xff)
			*reason = (uint8_t)error;	/* the device's */
		return (EIO);
	}
}

/* --- The whole layout, for clients (task F6b1, D169) --- */

static void
disc_end(struct le *l, struct conn *c, int error)
{
	int i;

	c->disc = false;
	if (error == 0) {
		if (++l->next_gen == 0)
			l->next_gen = 1;
		c->gen = l->next_gen;
	} else
		c->nattrs = 0;
	for (i = 0; i < c->nlist; i++)
		done(l, c->list_req[i], error);
	c->nlist = 0;
}

static int
attr_cmp(const void *a, const void *b)
{
	const struct engine_attr *x = a, *y = b;

	return ((int)x->handle - (int)y->handle);
}

static struct engine_attr *
attr_add(struct conn *c, uint8_t type, uint16_t handle,
    const struct gatt_uuid *uuid)
{
	struct engine_attr *a;

	if (c->nattrs == ENGINE_ATTRS_MAX)
		return (NULL);
	a = &c->attrs[c->nattrs++];
	memset(a, 0, sizeof(*a));
	a->type = type;
	a->handle = handle;
	memcpy(a->uuid, uuid->b, sizeof(a->uuid));
	if (!gatt_uuid_get16(uuid, &a->uuid16))
		a->uuid16 = 0;
	return (a);
}

static void	disc_next(struct le *l, struct conn *c);

static void
disc_step_done(void *arg, int error)
{
	struct conn *c = arg;

	if (error != 0 && c->disc_error == 0)
		c->disc_error = error;
	if (--c->disc_pending > 0)
		return;
	if (c->disc_error != 0) {
		disc_end(c->l, c, c->disc_error == GATT_ERR_TIMEOUT ?
		    ETIMEDOUT : c->disc_error < 0 ? ENOTCONN : EIO);
		return;
	}
	disc_next(c->l, c);
}

static void
disc_service(void *arg, uint16_t start, uint16_t end,
    const struct gatt_uuid *uuid)
{
	struct conn *c = arg;
	struct engine_attr *a;

	if ((a = attr_add(c, ENGINE_ATTR_SERVICE, start, uuid)) != NULL) {
		a->end = end;
		a->hid = gatt_uuid_is16(uuid, 0x1812);	/* HID Service */
	}
}

static void
disc_char(void *arg, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *uuid)
{
	struct conn *c = arg;
	struct engine_attr *a;

	(void)decl;
	if ((a = attr_add(c, ENGINE_ATTR_CHARACTERISTIC, vh, uuid)) != NULL)
		a->props = props;
}

static void
disc_desc(void *arg, uint16_t handle, const struct gatt_uuid *uuid)
{
	struct conn *c = arg;

	(void)attr_add(c, ENGINE_ATTR_DESCRIPTOR, handle, uuid);
}

/*
 * Part G 4.4.1, 4.6.1, 4.7.1: the primary services, then each one's
 * characteristics, then each characteristic's descriptors, between its
 * value handle and the next declaration or its service's end.
 */
static void
disc_next(struct le *l, struct conn *c)
{
	struct engine_attr *a;
	size_t i, j, n;
	uint16_t end;

	qsort(c->attrs, c->nattrs, sizeof(c->attrs[0]), attr_cmp);
	n = c->nattrs;
	c->disc_pending = 1;		/* held while starting */
	switch (c->disc_phase++) {
	case 0:				/* the services are in */
		for (i = 0; i < n; i++) {
			a = &c->attrs[i];
			c->disc_pending++;
			if (gatt_discover_characteristics(c->gc, a->handle,
			    a->end, disc_char, disc_step_done, c) != 0) {
				c->disc_pending--;
				c->disc_error = GATT_ERR_CLOSED;
			}
		}
		break;
	case 1:				/* and their characteristics */
		for (i = 0; i < n; i++) {
			a = &c->attrs[i];
			if (a->type != ENGINE_ATTR_CHARACTERISTIC)
				continue;
			end = 0;
			for (j = i; j-- > 0; )
				if (c->attrs[j].type == ENGINE_ATTR_SERVICE) {
					end = c->attrs[j].end;
					break;
				}
			/* The next characteristic's declaration, before it */
			if (i + 1 < n && c->attrs[i + 1].type ==
			    ENGINE_ATTR_CHARACTERISTIC &&
			    c->attrs[i + 1].handle - 2 < end)
				end = c->attrs[i + 1].handle - 2;
			if (end <= a->handle)
				continue;
			c->disc_pending++;
			if (gatt_discover_descriptors(c->gc, a->handle + 1,
			    end, disc_desc, disc_step_done, c) != 0) {
				c->disc_pending--;
				c->disc_error = GATT_ERR_CLOSED;
			}
		}
		break;
	default:			/* all in: mark the HID Services' */
		for (i = 0; i < n; i++) {
			a = &c->attrs[i];
			if (a->type != ENGINE_ATTR_SERVICE || !a->hid)
				continue;
			for (j = 0; j < n; j++)
				if (c->attrs[j].handle >= a->handle &&
				    c->attrs[j].handle <= a->end)
					c->attrs[j].hid = true;
		}
		c->disc_pending = 0;
		disc_end(l, c, 0);
		return;
	}
	disc_step_done(c, 0);
}

static void
disc_start(struct le *l, struct conn *c)
{

	if (c->attrs == NULL && (c->attrs = calloc(ENGINE_ATTRS_MAX,
	    sizeof(*c->attrs))) == NULL) {
		disc_end(l, c, ENOMEM);
		return;
	}
	c->disc = true;
	c->nattrs = 0;
	c->gen = 0;
	c->disc_error = 0;
	c->disc_phase = 0;
	c->disc_pending = 2;		/* held while starting */
	if (gatt_discover_services(c->gc, disc_service, disc_step_done,
	    c) != 0) {
		c->disc_pending--;
		c->disc_error = GATT_ERR_CLOSED;
	}
	disc_step_done(c, 0);
}

int
le_gatt_list(struct le *l, uint32_t req, uint32_t dev)
{
	struct conn *c;

	if ((c = conn_by_dev(l, dev)) == NULL || c->gc == NULL ||
	    c->state == C_CONNECTING) {
		done(l, req, ENOTCONN);
		return (0);
	}
	if (c->gen != 0 && !c->disc) {
		done(l, req, 0);
		return (0);
	}
	if (c->nlist == (int)nitems(c->list_req))
		return (EBUSY);
	c->list_req[c->nlist++] = req;
	if (!c->disc && c->att_up)
		disc_start(l, c);
	return (0);
}

const struct engine_attr *
le_gatt_attrs(const struct le *l, uint32_t dev, size_t *n, uint32_t *gen)
{
	const struct conn *c;

	if ((c = conn_by_dev((struct le *)(uintptr_t)l, dev)) == NULL ||
	    c->gen == 0 || c->disc)
		return (NULL);
	*n = c->nattrs;
	*gen = c->gen;
	return (c->attrs);
}

static void
gatt_read_done(void *arg, int error, const uint8_t *v, size_t len)
{
	struct gread *x = arg;
	struct conn *c = x->c;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.req = x->req;
	e.dev = c->d.dev;
	x->req = 0;
	if (error == 0) {
		e.kind = ENGINE_GATT_VALUE;
		e.report.len = (uint16_t)MIN(len, sizeof(e.report.data));
		memcpy(e.report.data, v, e.report.len);
		queue(c->l, &e);
		done(c->l, e.req, 0);
		return;
	}
	e.kind = ENGINE_DONE;
	if (error > 0 && error <= 0xff) {
		e.error = EIO;
		e.reason = (uint8_t)error;	/* the device's */
	} else
		e.error = error == GATT_ERR_TIMEOUT ? ETIMEDOUT : ENOTCONN;
	queue(c->l, &e);
}

/* A write with a response ends (task F6b2a, D177). */
static void
gatt_write_done(void *arg, int error)
{
	struct gread *x = arg;
	struct conn *c = x->c;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = x->req;
	e.dev = c->d.dev;
	x->req = 0;
	if (error > 0 && error <= 0xff) {
		e.error = EIO;
		e.reason = (uint8_t)error;	/* the device's */
	} else if (error != 0)
		e.error = error == GATT_ERR_TIMEOUT ? ETIMEDOUT : ENOTCONN;
	queue(c->l, &e);
}

/* The link goes: what waits on its GATT client ends with ENOTCONN. */
static void
gatt_end(struct conn *c)
{
	size_t i;

	if (c->l == NULL)
		return;
	if (c->disc || c->nlist > 0)
		disc_end(c->l, c, ENOTCONN);
	for (i = 0; i < nitems(c->reads); i++)
		if (c->reads[i].req != 0) {
			done(c->l, c->reads[i].req, ENOTCONN);
			c->reads[i].req = 0;
		}
}

int
le_gatt_read(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle)
{
	struct conn *c;
	struct gread *x;
	size_t i;

	if ((c = conn_by_dev(l, dev)) == NULL || c->gc == NULL) {
		done(l, req, ENOTCONN);
		return (0);
	}
	if (c->gen == 0 || c->disc || gen != c->gen) {
		done(l, req, ESTALE);
		return (0);
	}
	for (i = 0; i < c->nattrs && c->attrs[i].handle != handle; i++)
		;
	if (i == c->nattrs) {
		done(l, req, ENOENT);
		return (0);
	}
	if (c->attrs[i].hid) {
		done(l, req, EPERM);	/* closed to clients (client.md) */
		return (0);
	}
	for (i = 0; i < nitems(c->reads) && c->reads[i].req != 0; i++)
		;
	if (i == nitems(c->reads))
		return (EBUSY);
	x = &c->reads[i];
	x->c = c;
	x->req = req;
	if (gatt_read(c->gc, handle, gatt_read_done, x) != 0) {
		x->req = 0;
		done(l, req, ENOTCONN);
	}
	return (0);
}

/*
 * A client's write (task F6b2a, D177): the checks of le_gatt_read(), then
 * what the attribute allows.  A characteristic needs Write for a Write
 * Request and Write Without Response for a Write Command (Vol 3 Part G
 * 3.3.1.1); a descriptor is written only with a request (Part G 4.12.3),
 * and never the Client Characteristic Configuration, which is ours.
 */
int
le_gatt_write(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle, const uint8_t *value, size_t len, bool response)
{
	static const uint8_t none[1];
	const struct engine_attr *a;
	struct conn *c;
	struct gread *x;
	size_t i;

	if ((c = conn_by_dev(l, dev)) == NULL || c->gc == NULL) {
		done(l, req, ENOTCONN);
		return (0);
	}
	if (c->gen == 0 || c->disc || gen != c->gen) {
		done(l, req, ESTALE);
		return (0);
	}
	for (i = 0; i < c->nattrs && c->attrs[i].handle != handle; i++)
		;
	if (i == c->nattrs || c->attrs[i].type == ENGINE_ATTR_SERVICE) {
		done(l, req, ENOENT);
		return (0);
	}
	a = &c->attrs[i];
	if (a->hid || (a->type == ENGINE_ATTR_CHARACTERISTIC &&
	    (a->props & (response ? GATT_PROP_WRITE :
	    GATT_PROP_WRITE_NO_RSP)) == 0) ||
	    (a->type == ENGINE_ATTR_DESCRIPTOR &&
	    (!response || a->uuid16 == GATT_UUID_CCC))) {
		done(l, req, EPERM);
		return (0);
	}
	/* Part F 3.4.5.1 and 3.4.5.3: at most ATT_MTU-3 octets */
	if (len > (size_t)gatt_mtu(c->gc) - 3) {
		done(l, req, EMSGSIZE);
		return (0);
	}
	if (len == 0)
		value = none;
	if (!response) {
		done(l, req, gatt_write_cmd(c->gc, handle, value, len) == 0 ?
		    0 : ENOTCONN);
		return (0);
	}
	for (i = 0; i < nitems(c->reads) && c->reads[i].req != 0; i++)
		;
	if (i == nitems(c->reads))
		return (EBUSY);
	x = &c->reads[i];
	x->c = c;
	x->req = req;
	if (gatt_write(c->gc, handle, value, len, gatt_write_done, x) != 0) {
		x->req = 0;
		done(l, req, ENOTCONN);
	}
	return (0);
}

/* --- The GATT cache (task F4b, D147) --- */

static struct lcache *
cache_of(struct le *l, uint32_t dev)
{
	int i;

	for (i = 0; i < HCI_RECONNECT_MAX; i++)
		if (l->caches[i].dev == dev && dev != 0)
			return (&l->caches[i]);
	return (NULL);
}

static void
cache_drop(struct lcache *k)
{

	free(k->buf);
	memset(k, 0, sizeof(*k));
}

static int
cache_put(struct le *l, uint32_t dev, const uint8_t *buf, size_t len,
    bool checked)
{
	struct lcache *k;
	uint8_t *copy;
	int i;

	if (dev == 0 || len > ENGINE_CACHE_MAX) {
		errno = EINVAL;
		return (-1);
	}
	k = cache_of(l, dev);
	if (len == 0) {
		if (k != NULL)
			cache_drop(k);
		return (0);
	}
	for (i = 0; i < HCI_RECONNECT_MAX && k == NULL; i++)
		if (l->caches[i].dev == 0)
			k = &l->caches[i];
	if (k == NULL) {
		errno = ENOSPC;
		return (-1);
	}
	if ((copy = malloc(len)) == NULL)
		return (-1);
	memcpy(copy, buf, len);
	free(k->buf);
	k->dev = dev;
	k->buf = copy;
	k->len = len;
	k->checked = checked;
	return (0);
}

int
le_cache_set(struct le *l, uint32_t dev, const uint8_t *cache, size_t len)
{

	return (cache_put(l, dev, cache, len, false));
}

size_t
le_cache_get(struct le *l, uint32_t dev, uint8_t *buf)
{
	struct lcache *k;

	if ((k = cache_of(l, dev)) == NULL)
		return (0);
	memcpy(buf, k->buf, k->len);
	return (k->len);
}

static void
cache_told(struct le *l, uint32_t dev)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_CACHE;
	e.dev = dev;
	queue(l, &e);
}

/* The check of a cache given by the daemon: unchanged, or found again. */
static void
h_verified(void *arg, int changed)
{
	struct conn *c = arg;
	struct lcache *k;

	if (!changed && (k = cache_of(c->l, c->d.dev)) != NULL)
		k->checked = true;
}

/* After a setup that worked: a new cache kept, or one to check. */
static void
cache_after(struct conn *c)
{
	uint8_t buf[ENGINE_CACHE_MAX];
	struct lcache *k;
	size_t len;

	if (!c->d.key.present)
		return;		/* paired devices only (D146) */
	if (hogp_discovered(c->hp)) {
		if ((len = hogp_cache(c->hp, buf, sizeof(buf))) > 0 &&
		    cache_put(c->l, c->d.dev, buf, len, true) == 0)
			cache_told(c->l, c->d.dev);
		return;
	}
	if ((k = cache_of(c->l, c->d.dev)) != NULL && !k->checked)
		(void)hogp_verify(c->hp, h_verified, c);
}

/* Setup is over: each usable service, then ready. */
static void
h_ready(void *arg, int error)
{
	struct conn *c = arg;
	const struct hogp_info *info;
	const struct hogp_service *s;
	struct engine_event e;
	int i;

	/* The device's own code, which the errno below loses. */
	if (error != 0)
		log_msg(LOG_WARNING, "le: device %u: HID setup ended in %s: "
		    "%s %d (0x%02x)", c->d.dev, hogp_phase(c->hp),
		    error > 0 ? "ATT error" : "error", error,
		    (unsigned)(error & 0xff));
	if (error == 0) {
		info = hogp_info(c->hp);
		for (i = 0; i < info->nservices; i++) {
			if ((s = hogp_service(c->hp, i)) == NULL || !s->usable)
				continue;
			memset(&e, 0, sizeof(e));
			e.kind = ENGINE_HID_SERVICE;
			e.dev = c->d.dev;
			e.hid.index = i;
			e.hid.has_pnp = info->have_pnp != 0;
			e.hid.vendor_source = info->vendor_id_source;
			e.hid.vendor = info->vendor_id;
			e.hid.product = info->product_id;
			e.hid.version = info->version;
			e.hid.bcd_hid = s->bcd_hid;
			e.hid.country = s->country_code;
			e.hid.flags = s->flags;
			e.hid.ninput = s->ninput;
			e.hid.noutput = s->noutput;
			e.hid.map_len = (uint16_t)MIN(s->report_map_len,
			    sizeof(e.hid.map));
			memcpy(e.hid.map, s->report_map, e.hid.map_len);
			queue(c->l, &e);
		}
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_HID_READY;
	e.dev = c->d.dev;
	e.error = hid_error(error, &e.reason);
	queue(c->l, &e);
	c->hid_ready = error == 0;
	if (error == 0)
		cache_after(c);
}

static void
h_input(void *arg, int index, const uint8_t *report, size_t len)
{
	struct conn *c = arg;
	struct engine_event e;

	if (!c->hid_ready || len > sizeof(e.report.data))
		return;
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_HID_REPORT;
	e.dev = c->d.dev;
	e.report.index = index;
	e.report.len = (uint16_t)len;
	memcpy(e.report.data, report, len);
	queue(c->l, &e);
}

/* BAS 3.1: the level, as hogp.c checked it (task F6a, D167). */
static void
h_battery(void *arg, int level)
{
	struct conn *c = arg;
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_BATTERY;
	e.dev = c->d.dev;
	e.code = (uint32_t)level;
	queue(c->l, &e);
}

static const struct hogp_ops hogp_ops = { h_ready, h_input, h_battery };

/* From the cache if there is one that holds together (D147). */
static int
hogp_begin(struct conn *c)
{
	struct lcache *k;

	if (c->d.key.present && (k = cache_of(c->l, c->d.dev)) != NULL) {
		if (hogp_start_cached(c->hp, k->buf, k->len) == 0)
			return (0);
		cache_drop(k);		/* not one: the daemon deletes it */
		cache_told(c->l, c->d.dev);
	}
	return (hogp_start(c->hp));
}

/* The link is secured: HID over GATT, once per link (engine.md, 5). */
static void
hid_start(struct le *l, struct conn *c)
{
	struct engine_event e;

	if (c->hp != NULL)
		return;
	if (c->gc == NULL || (c->hp = hogp_new(c->gc, &hogp_ops, c)) == NULL) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_HID_READY;
		e.dev = c->d.dev;
		e.error = ENOMEM;
		queue(l, &e);
	} else if (hogp_begin(c) != 0)
		h_ready(c, GATT_ERR_CLOSED);
}

/* The ATT channel is readable: each read is one PDU. */
static void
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
		queue(l, &e);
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
	queue(l, &e);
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
	rearm(l);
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
	rearm(l);
}

int
le_scan(struct le *l, uint32_t req, bool on)
{
	int error;

	if (l->scan_busy) {
		done(l, req, EBUSY);
		return (0);
	}
	if (on == l->scanning) {
		done(l, req, 0);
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
	rearm(l);
	return (0);
}

static bool
device_ok(const struct engine_device *d)
{
	return (d->dev != 0 && d->addr_type <= ENGINE_ADDR_RANDOM &&
	    (!d->key.present || (d->key.size >= 7 && d->key.size <= 16)));
}

int
le_connect(struct le *l, uint32_t req, const struct engine_device *d)
{
	struct conn *c;
	int error;

	if (d == NULL || !device_ok(d))
		return (EINVAL);
	if (conn_by_dev(l, d->dev) != NULL)
		done(l, req, EALREADY);
	else if ((c = conn_new(l, d, req)) == NULL)
		done(l, req, ENOBUFS);
	else if ((error = open_channels(l, c, c->d.key.present)) != 0) {
		conn_done(l, c, error);
		conn_free(c);
	} else
		c->state = C_CONNECTING;
	rearm(l);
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
		done(x->l, x->req, error);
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
		done(l, req, error);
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
	rearm(l);
	return (0);
}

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
			done(l, req, EBUSY);	/* one at a time */
			return (0);
		}
	if ((c = conn_by_dev(l, d->dev)) != NULL) {
		if (c->state == C_SECURED)
			done(l, req, EALREADY);
		else if (c->state != C_LINKED || c->pc == NULL)
			done(l, req, EBUSY);
		else {
			c->pair_req = req;
			c->can_show = can_show;
			pair_start(l, c);
		}
	} else if ((c = conn_new(l, d, 0)) == NULL)
		done(l, req, ENOBUFS);
	else {
		c->pair_req = req;
		c->can_show = can_show;
		/* ATT waits for the encryption that pairing brings. */
		if ((error = open_channels(l, c, true)) != 0) {
			pair_done(l, c, error, 0, false);
			conn_free(c);
		} else
			c->state = C_CONNECTING;
	}
	rearm(l);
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
		rearm(l);
		return (0);
	}
	return (ENOENT);
}

int
le_hid_send(struct le *l, uint32_t req, uint32_t dev, int index,
    const uint8_t *report, size_t len)
{
	struct conn *c;

	if (report == NULL || len == 0 || len > ENGINE_HID_MAX || index < 0)
		return (EINVAL);
	if ((c = conn_by_dev(l, dev)) == NULL || !c->hid_ready)
		done(l, req, ENOTCONN);
	else
		done(l, req, hogp_output(c->hp, index, report, len) == 0 ?
		    0 : EIO);
	rearm(l);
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
			pair_done(l, c, ECANCELED, 0, false);
			pair_abort(l, c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		}
		if (c->state == C_CONNECTING)
			conn_free(c);	/* closing the channels ends it */
		rearm(l);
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
		done(l, req, ENOTCONN);
	else {
		/*
		 * A link with a handle is ended here (hang_up()); its
		 * Disconnection Complete finds no connection.
		 */
		if (c->state != C_CONNECTING)
			hang_up(l, c);
		conn_fail(l, c, ECANCELED);
		conn_free(c);	/* closing the channels */
		done(l, req, 0);
	}
	rearm(l);
	return (0);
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
		done(l, l->start_req, ECANCELED);
	if (l->scan_busy)
		done(l, l->scan_req, ECANCELED);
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
