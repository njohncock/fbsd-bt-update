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
 * What the parts of the LE engine share: le.c, le_conn.c, le_pair.c,
 * le_hid.c and le_browse.c.  Not for use outside the engine; le.h is its
 * interface.
 */

#ifndef _LE_IMPL_H_
#define _LE_IMPL_H_

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "clock.h"
#include "evq.h"
#include "gatt.h"
#include "hci.h"
#include "hci_codes.h"
#include "hogp.h"
#include "le.h"
#include "le_pairing.h"

#ifdef LE_TESTING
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
 * User Passkey Notification (58; G2b2c, D210), and LE Meta (61).  Task
 * G2a, K276.
 */
#define	EVENT_MASK		(0x00001fffffffffffULL | (1ULL << 46) | \
				    (0x3fULL << 48) | (1ULL << 58) | (1ULL << 61))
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
	bool			disc_again;	/* Service Changed during it */
	int			disc_pending, disc_error, disc_phase;
	uint32_t		list_req[4];	/* waiting for it */
	int			nlist;
	struct gread {			/* a read or a write */
		struct conn	*c;
		uint32_t	 req;	/* 0: free */
		uint16_t	 handle;
		bool		 stale;	/* its handle changed: ESTALE */
	}			reads[8];
	/*
	 * Service Changed, watched once a layout was found (task F6b2c,
	 * D217): a change drops the layout and every watch.
	 */
	struct gatt_sub		*sc_sub;
	uint16_t		sc_handle;
	/*
	 * Watched handles (task F6b2b, D201).  A slot whose CCC write still
	 * waits stays taken (pending) after off, since its answer will come.
	 */
	struct gwatch {
		struct conn	*c;
		uint16_t	 handle;	/* 0: not watched */
		struct gatt_sub	*sub;
		bool		 pending;	/* its CCC write waits */
		bool		 failed;	/* it failed inside subscribe */
		uint32_t	 wait[4];	/* requests for its answer */
		int		 nwait;
	}			watches[LE_WATCHES_MAX];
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
	engine_event_cb		*fn;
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

	struct evq		 ev;		/* events to deliver */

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

/* Shared between the engine's files */
/* le.c */
int	sys_sockerror(int fd);
void	le_queue(struct le *l, const struct engine_event *e);
void	le_done(struct le *l, uint32_t req, int error);
void	dev_event(struct le *l, enum engine_event_kind kind,
	    const struct conn *c, uint8_t reason);
void	le_rearm(struct le *l);
int	command(struct le *l, enum ctx_kind kind, uint32_t req, uint32_t conn,
	    uint16_t opcode, const void *p, size_t len);
struct conn *conn_by_handle(struct le *l, uint16_t handle);
struct conn *conn_by_dev(struct le *l, uint32_t dev);
struct conn *conn_by_fd(struct le *l, int fd);

/* le_conn.c */
void	conn_free(struct conn *c);
void	conn_done(struct le *l, struct conn *c, int error);
void	conn_fail(struct le *l, struct conn *c, int error);
int	open_channels(struct le *l, struct conn *c, bool encrypted);
struct conn *conn_new(struct le *l, const struct engine_device *d,
	    uint32_t req);
void	secured(struct le *l, struct conn *c);
void	on_le_connected(void *arg, const struct hci_le_conn *lc);
void	le_on_encryption(void *arg, uint16_t handle, uint8_t status, bool on);
void	le_on_disconnected(void *arg, uint16_t handle, uint8_t status,
	    uint8_t reason);
void	channel_ready(struct le *l, int fd);
void	conn_timers(struct le *l);
int	conn_timeout(struct le *l);
void	le_att_read(struct le *l, struct conn *c);
bool	device_ok(const struct engine_device *d);

/* le_pair.c */
void	le_pair_done(struct le *l, struct conn *c, int error, uint8_t reason,
	    bool remote);
void	pair_abort(struct le *l, struct conn *c, uint8_t reason);
void	pair_link(struct le *l, struct conn *c);
void	pair_encrypted(struct le *l, struct conn *c, uint8_t status);
void	smp_input(struct le *l, struct conn *c);

/* le_hid.c */
void	cache_drop(struct lcache *k);
void	le_hid_start(struct le *l, struct conn *c);

/* le_browse.c */
void	disc_start(struct le *l, struct conn *c);
void	le_gatt_end(struct conn *c);

#endif /* !_LE_IMPL_H_ */
