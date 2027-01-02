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
 * What the parts of the daemon share: daemon.c, daemon_attach.c,
 * daemon_pair.c, daemon_devices.c, daemon_gatt.c and daemon_adapter.c.
 * Not for use outside them; daemon.h is the daemon's interface.
 */

#ifndef _DAEMON_IMPL_H_
#define _DAEMON_IMPL_H_

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "clock.h"
#include "daemon.h"
#include "device_store.h"
#include "engine.h"
#include "evq.h"

#define	DEVS_MAX	(DEVICE_STORE_DEVICES_MAX + DAEMON_FOUND_MAX)
#define	SERVICES_MAX	8	/* hogp.c's limit */
#define	EREQS_MAX	64
#define	RECONNECT_MAX	32	/* the kernel's auto-connect list */
#define	KQ_WAKE		1	/* EVFILT_USER */
#define	KQ_CHECK	2	/* EVFILT_TIMER: is the adapter still there? */
#define	CHECK_MS	5000	/* every 5 seconds (D107) */

struct dev {
	bool			used;
	bool			known;		/* rec is a saved record */
	uint32_t		num;		/* the engine's device number */
	struct device_store_device rec;	/* found: id, address, name */
	bool			connected;
	bool			secured;
	bool			key_refused;	/* until the daemon restarts */
	bool			held;		/* disconnect: off the list */
	bool			drop;		/* its link ends once it is */
	bool			has_appearance;
	uint16_t		appearance;
	bool			has_class;	/* found by inquiry (G2a) */
	uint32_t		class_of_device;
	bool			seen_classic;	/* found by inquiry */
	bool			seen_le;	/* found advertising */
	int8_t			rssi;
	int64_t			linked_ms;	/* this link's, 0 once told */
	int64_t			secured_ms;
	time_t			found_at;
	time_t			found_until;	/* found: 0 while scanned */
	int			nsvc;
	struct engine_hid_service *svc[SERVICES_MAX];
	int			battery;	/* this link's, or -1 (F6a) */
	bool			reconnect_pending; /* paired: on at its first
						      HID set-up (F8) */
	struct dwatch {			/* clients' watches (F6b2b) */
		uint16_t	handle;
		int		count;	/* 0: free */
	}			watch[DAEMON_WATCHES_MAX];
};

enum ekind { E_START, E_SCAN, E_RECONNECT, E_PAIR, E_SEND, E_DISCONNECT,
    E_CONNECT, E_CLASSIC_START, E_CLASSIC_SCAN, E_GATT_LIST, E_GATT_READ,
    E_GATT_WRITE, E_GATT_WATCH, E_HID_ASK };

struct ereq {
	bool		used;
	uint32_t	num;
	enum ekind	kind;
	uint32_t	req;		/* the client's, for scan and connect */
	uint32_t	dev;		/* connect, disconnect: the device */
	bool		on;
	bool		answered;	/* gatt read: the value was told */
	uint16_t	handle;		/* gatt watch */
	bool		cancelled;	/* gatt watch: its client went */
	bool		ended;		/* gatt watch: its link went first */
	uint32_t	sequence;	/* hid ask: bthid's */
	int		index;		/* hid ask: the input device */
};

struct pairing {
	bool			active;
	uint32_t		req, ereq, num;
	bool			agreed;
	bool			refused;	/* we said no for want of it */
	bool			have_keys;
	bool			code_shown;	/* a show-code question came */
	bool			classic;	/* by classic.c (G2b2a) */
	bool			can_enter;	/* the client gives a PIN */
	bool			incoming;	/* the device's pairing (G14):
						   num 0 until it starts */
	struct engine_keys	keys;
};

struct daemon {
	struct le		*le;		/* NULL while there is no adapter */
	struct classic		*classic;	/* NULL: none, or not started */
	bool			 classic_ready;	/* set up for inquiry */
	bool			 classic_starting;
	bool			 reconnect_waits; /* for the Classic set-up */
	struct hid		*hid;
	int			 kq;
	int			 dirfd;		/* -1 until the first attach */
	int			 storefd;
	char			 adapter[16];
	bool			 named;		/* local_name */
	char			 name[ENGINE_NAME_MAX + 1];
	char			 default_name[ENGINE_NAME_MAX + 1];
	struct device_store_adapter saved;	/* the adapter file */
	bool			 saved_newer;	/* a newer one: kept */
	bool			 on;		/* off until restart (D123) */
	bool			 refreshed;	/* last_refresh is set */
	time_t			 last_refresh;
	bool			 have_addr;
	uint8_t			 addr[ENGINE_ADDR_SIZE];
	bool			 said_waiting;	/* logged once */
	int			 attach_error;	/* last one logged */
	daemon_event_cb		*fn;
	void			*arg;
	uint32_t		 next_num, next_ereq;
	struct dev		 devs[DEVS_MAX];
	struct ereq		 ereqs[EREQS_MAX];
	struct pairing		 p;
	struct evq		 eq;		/* from the engines */
	struct evq		 q;		/* to the client */
};

#define	NOW()	clock_s()
#define	NOW_MS()	((int64_t)clock_ms())

/* Shared between the daemon's files */
/* daemon.c */
void	tell(struct daemon *d, const struct daemon_event *ev);
void	reply_warn(struct daemon *d, uint32_t req, int error,
	    enum daemon_warning w);
void	daemon_reply(struct daemon *d, uint32_t req, int error);
void	info(const struct dev *v, struct daemon_device *o);
void	tell_device(struct daemon *d, const struct dev *v, bool removed,
	    enum daemon_warning w);
void	name_now(const struct daemon *d, char out[ENGINE_NAME_MAX + 1]);
void	adapter_info(const struct daemon *d, struct daemon_adapter *o);
void	tell_adapter(struct daemon *d, bool removed);
struct dev *by_num(struct daemon *d, uint32_t num);
bool	expired(const struct daemon *d, const struct dev *v);
void	id_hex(const uint8_t id[DAEMON_ID_SIZE],
	    char hex[2 * DAEMON_ID_SIZE + 1]);
struct dev *by_id(struct daemon *d, const uint8_t id[DAEMON_ID_SIZE]);
struct dev *by_addr(struct daemon *d, uint8_t type, const uint8_t *addr);
void	services_free(struct dev *v);
void	dev_free(struct dev *v);
struct dev *dev_new(struct daemon *d);
struct ereq *ereq_new(struct daemon *d, enum ekind kind);
struct ereq *ereq_find(struct daemon *d, uint32_t num);
void	to_engine(const struct dev *v, struct engine_device *e);
void	reconnect(struct daemon *d);
void	on_engine(void *arg, const struct engine_event *ev);
void	handle(struct daemon *d, const struct engine_event *ev);

/* daemon_attach.c */
void	cache_changed(struct daemon *d, struct dev *v);
void	give_sdp_records(struct daemon *d);
void	daemon_sdp_changed(struct daemon *d, struct dev *v,
	    const struct engine_event *ev);
void	daemon_classic_keys_now(struct daemon *d);
int	attach(struct daemon *d);

/* daemon_pair.c */
void	pair_done(struct daemon *d, int error);
void	daemon_pair_from(struct daemon *d, const struct engine_event *ev);

/* daemon_devices.c */
void	daemon_found(struct daemon *d, const struct engine_found *f);
void	scan_ended(struct daemon *d);
void	expire_found(struct daemon *d);
void	link_down(struct daemon *d, struct dev *v);
int	forget_dev(struct daemon *d, struct dev *v, bool unplugged);
void	connect_done(struct daemon *d, const struct ereq *r, int error);
void	daemon_classic_hid_up(struct daemon *d, struct dev *v);
int	daemon_classic_connect_now(struct daemon *d, uint32_t req,
	    struct dev *v);
void	daemon_hid_ready(struct daemon *d, struct dev *v,
	    const struct engine_event *ev);

/* daemon_gatt.c */
void	daemon_gatt_done(struct daemon *d, const struct ereq *r,
	    const struct engine_event *ev);
void	daemon_gatt_value(struct daemon *d, const struct engine_event *ev);
void	daemon_gatt_watch_done(struct daemon *d, const struct ereq *r,
	    const struct engine_event *ev);
void	daemon_gatt_notify(struct daemon *d, struct dev *v,
	    const struct engine_event *ev);
void	daemon_gatt_watches_end(struct daemon *d, struct dev *v, bool changed);

#endif /* !_DAEMON_IMPL_H_ */
