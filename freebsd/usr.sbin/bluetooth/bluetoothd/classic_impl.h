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
 * What the parts of the Classic engine share: classic.c (set-up, inquiry,
 * pairing, securing links) and classic_conn.c (connections to devices,
 * task G7b).  Not for use outside the engine; classic.h is its interface.
 */

#ifndef _CLASSIC_IMPL_H_
#define	_CLASSIC_IMPL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "classic.h"
#include "clock.h"
#include "engine.h"
#include "evq.h"
#include "hci.h"
#include "sdp.h"

#ifdef CLASSIC_TESTING
#define	L2CAP		classic_l2cap
#define	SOCKERROR	classic_sockerror
#define	LISTEN		classic_listen
#define	ACCEPT		classic_accept
#else
#define	L2CAP		priv_l2cap_connect
#define	SOCKERROR	classic_sys_sockerror
#define	LISTEN		priv_l2cap_listen
#define	ACCEPT		classic_sys_accept
#endif

#define	NOW()			clock_ms()
#define	NAMES_MAX		16
#define	SECURE_MAX	4	/* links being secured at once */
#define	KEYS_MAX		64
#define	CONNS_MAX		8	/* connections, made or being made */
#define	LINKS_MAX		16	/* ACL links the engine has seen */
#define	RECORDS_MAX		8	/* SDP records held for the daemon */
#define	KQ_WAKE			1
#define	KQ_TIMER		2

/*
 * A connection to a HID device (G7b parts 4a and 4b): the sdp channel
 * opening, which makes the kernel make the link (K_OPENING); unless a
 * record is held, the HID record asked (K_HID), then the PnP Information
 * record (K_PNP); the link awaited until encrypted (K_SECURE); the HID
 * Control channel opening (K_CONTROL), then Interrupt (K_INTERRUPT);
 * then up (K_UP), the sdp channel closed.
 */
/* K_CTL_IN: the device opened Control, its Interrupt awaited (G7c) */
/* K_UNPLUG: VIRTUAL_CABLE_UNPLUG sent, the device's close awaited (G7d) */
/* K_WAIT: the inquiry and names stopping before we page (G7e) */
/* Listed in classic_conn.c's step_limited() and the others like it */
enum kstate { K_FREE, K_WAIT, K_OPENING, K_HID, K_PNP, K_SECURE, K_CONTROL,
    K_INTERRUPT, K_CTL_IN, K_UP, K_UNPLUG };

struct cconn {
	enum kstate		 state;
	uint32_t		 req, dev;
	uint8_t			 addr[6];
	int			 sdp;		/* the channel, or -1 */
	int			 ctl, intr;	/* HID Control, Interrupt, or -1 */
	uint64_t		 deadline;	/* until K_UP, but K_HID, K_PNP */
	bool			 reading;	/* the SDP records wanted */
	bool			 reread;	/* read again once up (4c) */
	int			 sstep;		/* once up: 1 HID, 2 PnP asked */
	bool			 incoming;	/* the device connected (G7c) */
	bool			 cabled;	/* HIDVirtualCable TRUE, once up */
	bool			 holding;	/* the inquiry held off (G7e) */
	bool			 sdp_opening;	/* once up, for reading again */
	/* One GET_REPORT or SET_REPORT at a time (HIDP 3.2.1) */
	bool			 asking;
	uint32_t		 ask_req;
	uint8_t			 ask_type;	/* GET_REPORT's report type */
	bool			 ask_get;
	uint64_t		 ask_deadline;
	struct sdp_query	*q;
	bool			 qdone;		/* q has called done() */
	int			 qerror;
	int			 herror;	/* the HID record's reading */
	uint8_t			 saved[SDP_SAVED_MAX];
	size_t			 saved_len;
	bool			 has_pnp;
	struct sdp_pnp		 pnp;
};

/*
 * An ACL link, from Connection Complete to Disconnection Complete.
 * encrypted: encrypted, and its key size read and at least KEY_SIZE_MIN
 * (task H1, D501); checking: that read under way, as kgen.
 */
struct clink {
	bool			 used;
	uint16_t		 handle;
	uint8_t			 addr[6];
	bool			 encrypted;
	bool			 checking;
	uint32_t		 kgen;
};

/* A device's HID record and PnP values, until replaced or forgotten. */
struct crecord {
	uint32_t		 dev;		/* 0: free */
	uint8_t			 addr[6];	/* LSB first; 0 if not given */
	bool			 reconnects;	/* HIDReconnectInitiate TRUE */
	bool			 cabled;	/* HIDVirtualCable TRUE */
	uint64_t		 used;		/* for replacing the oldest */
	bool			 verified;	/* read over SDP in this run */
	uint8_t			 saved[SDP_SAVED_MAX];
	size_t			 saved_len;
	bool			 has_pnp;
	struct sdp_pnp		 pnp;
};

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

/*
 * A pairing: the inquiry paused (P_WAIT), Create Connection (P_CONNECT),
 * authentication and its questions (P_AUTH), the link closed (P_CLOSE).
 */
enum pstate { P_NONE, P_WAIT, P_CONNECT, P_AUTH, P_CLOSE };

struct classic {
	engine_event_cb		*fn;
	void			*arg;
	struct hci		*hci;
	int			 kq;
	bool			 freeing;

	enum step		 step;
	uint32_t		 start_req;
	bool			 ready;
	bool			 ssp_off;	/* read as off: to be written */
	bool			 ssp_unwanted;	/* set off (G2b2b, D165) */
	bool			 scan_known;	/* scan read, to be put back */
	uint8_t			 scan;		/* Scan_Enable as it was */

	bool			 want;		/* scanning asked for */
	bool			 inquiring;	/* Inquiry under way */
	bool			 inq_pending;	/* Inquiry sent, its status not
						   back yet (K485) */
	bool			 scan_busy;
	uint32_t		 scan_req;

	/* Devices to ask their name, after the inquiry */
	struct named		 names[NAMES_MAX];
	size_t			 nnames;
	bool			 naming;
	struct named		 asked[NAMES_MAX];	/* this scan */
	size_t			 nasked;

	/* Clock data of the devices last found, for Create Connection */
	struct named		 seen[NAMES_MAX];
	size_t			 nseen, seen_next;

	/* The pairing (G2b2a) */
	enum pstate		 ps;
	uint32_t		 preq, pdev;
	uint8_t			 paddr[6];
	uint16_t		 handle;	/* in P_AUTH and P_CLOSE */
	bool			 can_show;	/* the client shows a code */
	bool			 peer_known;	/* its IO Capability Response */
	uint8_t			 peer_io, peer_auth;
	bool			 asking;	/* a question unanswered */
	uint16_t		 ask_neg;	/* its Negative Reply */
	bool			 keyed;		/* the key was given */
	int			 perror;	/* the first failure seen */
	uint64_t		 deadline;	/* in P_AUTH, P_CLOSE */
	uint64_t		 ask_until;	/* while asking */
	bool			 stray;		/* cancelled while connecting */
	uint8_t			 stray_addr[6];

	/* Links to paired devices being secured (K293) */
	struct secure {
		struct classic	*c;
		uint16_t	 handle;
		enum { SEC_FREE, SEC_AUTH, SEC_ENCRYPT } step;
	}			 sec[SECURE_MAX];

	/* Link keys to answer Link Key Request with */
	struct classic_key	 keys[KEYS_MAX];
	size_t			 nkeys;

	struct evq		 ev;		/* events to deliver */

	/* Connections to devices, and their SDP records (G7b, D455) */
	int			 hci_fd;
	bool			 have_local;
	uint8_t			 local[6];	/* the adapter, LSB first */
	struct cconn		 conns[CONNS_MAX];
	struct clink		 links[LINKS_MAX];
	/*
	 * Read_Encryption_Key_Size commands sent, oldest first: hci.c ends
	 * its commands in the order sent, so each answer is the oldest's.
	 */
	struct {
		uint16_t	 handle;
		uint32_t	 gen;
	}			 ksq[2 * LINKS_MAX];
	size_t			 ksn;
	uint32_t		 kgen;
	struct crecord		 recs[RECORDS_MAX];

	/* Devices connecting to us (G7c) */
	bool			 listen_tried;
	int			 lctl, lintr;	/* listening, or -1 */
	bool			 page_checked, page_busy;

	/* Connections about to page or paging: no inquiry meanwhile (G7e) */
	int			 conn_hold;
};

/* classic.c */
void	classic_queue(struct classic *c, const struct engine_event *e);
void	classic_done(struct classic *c, uint32_t req, int error);
int	classic_sys_sockerror(int fd);
int	classic_sys_accept(int lfd, int *fd, uint8_t addr[6]);
bool	classic_page_wanted(const struct classic *c);
void	classic_page_check(struct classic *c);
/*
 * A connection about to page holds the inquiry off, as a pairing does
 * (G7e): a running inquiry is cancelled, and names are not asked.  hold:
 * true if neither runs now; else cconn_go() is called once they stop.
 * unhold: the scan goes on once no one holds it.
 */
bool	classic_hold(struct classic *c);
void	classic_unhold(struct classic *c);

/* classic_conn.c */
void	cconn_ready(struct classic *c, int fd);
void	cconn_input(struct classic *c, int fd);
void	cconn_timer(struct classic *c);
int	cconn_timeout(const struct classic *c);	/* ms, or -1: none */
void	cconn_cancel_all(struct classic *c);
void	cconn_link_secured(struct classic *c, const uint8_t addr[6], bool ok);
void	cconn_key_refused(struct classic *c, const uint8_t addr[6]);
void	cconn_link_down(struct classic *c, const uint8_t addr[6]);
void	cconn_listen(struct classic *c);
void	cconn_accept(struct classic *c, int lfd);
void	cconn_unlisten(struct classic *c);
void	cconn_go(struct classic *c);
bool	classic_known(const struct classic *c, const uint8_t addr[6]);
const struct clink *classic_link(const struct classic *c,
	    const uint8_t addr[6]);

#endif /* !_CLASSIC_IMPL_H_ */
