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
 * securing links), classic_pair.c (pairing, task Q10) and classic_hid.c
 * (connections to devices, task G7b).  Not for use outside the engine;
 * classic.h is its interface.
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
#define	IACS_SAVED_MAX		4	/* IACs put back after a window (G14) */
#define	KQ_WAKE			1
#define	KQ_TIMER		2

/* Commands and events, by ng_hci.h's names or hci_codes.h's (review C1) */
#define	LINK(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_LINK_CONTROL, ocf)
#define	BASEBAND(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_HC_BASEBAND, ocf)
#define	STATUS(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_STATUS, ocf)
#define	INFO(ocf)		NG_HCI_OPCODE(NG_HCI_OGF_INFO, ocf)

/* Assigned Numbers 2.2, Special LAPs (page 11) */
#define	GIAC			0x9e8b33
#define	LIAC			0x9e8b00
/* Remote Name Request Complete (7.7.7): Status, BD_ADDR, Remote_Name */
#define	LEN_NAME		(1 + 6 + 248)
#define	NAME_SIZE		248
#define	PAIR_MS			60000	/* a pairing, from the link to its end */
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
#define	OP_SC_READ		BASEBAND(HCI_OCF_READ_SC_HOST)	/* 7.3.91 */
#define	OP_SC_WRITE		\
    BASEBAND(NG_HCI_OCF_WRITE_SECURE_CONNECTIONS_HOST_SUPPORT)	/* 7.3.92 */
#define	OP_FEATURES		\
    INFO(HCI_OCF_READ_LOCAL_EXT_FEATURES)			/* 7.4.4 */
#define	OP_KEY_SIZE		STATUS(HCI_OCF_READ_ENC_KEY_SIZE) /* 7.5.7 */
#define	OP_COD_READ		BASEBAND(NG_HCI_OCF_READ_UNIT_CLASS) /* 7.3.25 */
#define	OP_COD_WRITE		BASEBAND(NG_HCI_OCF_WRITE_UNIT_CLASS) /* 7.3.26 */
#define	OP_NIAC_READ		\
	BASEBAND(NG_HCI_OCF_READ_SUPPORTED_IAC_NUM)		/* 7.3.43 */
#define	OP_IAC_READ		BASEBAND(NG_HCI_OCF_READ_IAC_LAP) /* 7.3.44 */
#define	OP_IAC_WRITE		BASEBAND(NG_HCI_OCF_WRITE_IAC_LAP) /* 7.3.45 */
#define	OP_SCAN_WRITE		BASEBAND(NG_HCI_OCF_WRITE_SCAN_ENABLE)
					/* 7.3.18 */

#define	EV_INQUIRY_DONE		NG_HCI_EVENT_INQUIRY_COMPL	/* 7.7.1 */
#define	EV_CONN_DONE		NG_HCI_EVENT_CON_COMPL		/* 7.7.3 */
#define	EV_CONN_REQ		NG_HCI_EVENT_CON_REQ		/* 7.7.4 */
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
/* Listed in classic_hid.c's step_limited() and the others like it */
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
	uint8_t			 cipher;	/* its HCI_ENC_* (G13) */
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
 * Secure Connections (G13, K613), unless Secure Simple Pairing is set off:
 * feature page 2 read (7.4.4) and, if the adapter has bit 136, the host
 * setting read (7.3.91); if off, written after Simple Pairing Mode, in the
 * same pause of Scan_Enable, which 7.3.92 also needs.
 */
enum step { S_NONE, S_SSP, S_FEAT, S_SC_READ, S_SCAN_READ, S_SCAN_OFF,
    S_SSP_WRITE, S_SC_WRITE, S_SCAN_BACK, S_MODE };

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
/*
 * P_BOND: a pairing started by the other device is accepted (G14); it
 * goes on to P_AUTH, with incoming set, once one starts.
 */
enum pstate { P_NONE, P_WAIT, P_CONNECT, P_AUTH, P_CLOSE, P_BOND };

/*
 * Discoverability for a window (G14, GAP 4.1): D_OPENING and D_CLOSING
 * while their commands run, one step at a time.
 */
enum disc { D_OFF, D_OPENING, D_ON, D_CLOSING };
enum dstep { DS_NONE, DS_SCAN_READ, DS_COD_READ, DS_NIAC_READ, DS_IAC_READ,
    DS_IAC_WRITE, DS_COD_WRITE, DS_IAC_UNDO, DS_SCAN_WRITE, DS_SCAN_BACK,
    DS_COD_BACK, DS_IAC_BACK };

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
	bool			 sc_able;	/* feature bit 136 (G13) */
	bool			 sc_off;	/* read as off: to be written */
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

	/* A pairing started by the other device (G14) */
	bool			 incoming;	/* the pairing is the device's */
	uint64_t		 bond_until;	/* in P_BOND */
	bool			 ssp_ok;	/* Simple Pairing Complete, 0 */
	bool			 bond_naming;	/* its name asked */
	/* The last Connection Request in a window: its Class of Device. */
	bool			 req_have;
	uint8_t			 req_addr[6];
	uint32_t		 req_cod;
	bool			 io_pending;	/* IO reply waits for the name */
	uint64_t		 io_until;	/* but no longer than this */

	/* Discoverable for the window (G14) */
	enum disc		 disc;
	enum dstep		 dstep;
	uint64_t		 disc_min;	/* TGAP(103) after D_ON */
	uint8_t			 disc_scan;	/* Scan_Enable as it was */
	uint32_t		 disc_cod;	/* Class of Device as it was */
	uint8_t			 disc_niac;	/* IACs as they were */
	uint8_t			 disc_iac[3 * IACS_SAVED_MAX];
	bool			 scan_set, cod_set, iac_set;
	bool			 limited;	/* limited discoverable mode */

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

/* classic.c, for classic_pair.c */
void	done(struct classic *c, uint32_t req, int error);
void	queue(struct classic *c, const struct engine_event *e);
void	rearm(struct classic *c);
bool	radio_busy(const struct classic *c);
void	inquire(struct classic *c);
void	cancelled(void *arg, int error, uint8_t status,
	    const uint8_t *ret, size_t len);
bool	known(const struct classic *c, const uint8_t *addr);
void	ignored(void *arg, int error, uint8_t status, const uint8_t *ret,
	    size_t len);
void	send_addr(struct classic *c, uint16_t op, const uint8_t *addr);

/* classic_pair.c */
bool	pairing_with(const struct classic *c, const uint8_t *addr);
void	fail_once(struct classic *c, int error);
void	pair_end(struct classic *c, int error);
void	pair_close(struct classic *c, int result);
void	auth_started(void *arg, int error, uint8_t status,
	    const uint8_t *ret, size_t len);
void	pair_go(struct classic *c);
void	on_io_req(struct classic *c, const uint8_t *p, size_t len);
void	on_io_resp(struct classic *c, const uint8_t *p, size_t len);
void	on_confirm_req(struct classic *c, const uint8_t *p, size_t len);
void	on_passkey_note(struct classic *c, const uint8_t *p, size_t len);
void	on_pin_req(struct classic *c, const uint8_t *p, size_t len);
void	on_refused(struct classic *c, uint16_t op, const uint8_t *p,
	    size_t len, const char *what);
void	on_key(struct classic *c, const uint8_t *p, size_t len);
void	on_ssp_done(struct classic *c, const uint8_t *p, size_t len);
void	pair_timer(struct classic *c);
void	on_auth_incoming(struct classic *c, uint8_t status);
bool	incoming_name(struct classic *c, const uint8_t *p, size_t len);
int	pair_timeout(const struct classic *c);	/* ms, or -1: none */
void	disc_free(struct classic *c);

/* classic_hid.c */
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
