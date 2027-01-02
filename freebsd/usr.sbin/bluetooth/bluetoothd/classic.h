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
 * The Classic (BR/EDR) engine, task G2a (D153): its own raw HCI socket on
 * the adapter, beside le.c's, and the same kind of events.  It sets the
 * adapter up, finds devices by inquiry and pairs them (G2b2a).
 * Requests end with ENGINE_DONE, as le.c's do.
 */

#ifndef _CLASSIC_H_
#define	_CLASSIC_H_

#include <sys/types.h>

#include <stdbool.h>
#include <stdint.h>

#include "engine.h"

struct classic;

/*
 * Attaches to adapter and sets it up: Read Simple Pairing Mode, written on
 * when off with scanning off around it, a refusal only logged (G2b1,
 * D155, K284), then Write Inquiry Mode extended (Vol 4 Part E 7.3.58,
 * 7.3.17, 7.3.18, 7.3.59, 7.3.50).
 * req ends when that is done, with an error if the adapter refused the
 * inquiry mode, scanning then refused with ENOTSUP.  NULL with errno if
 * the adapter cannot be attached.
 */
struct classic	*classic_new(const char *adapter, uint32_t req,
		    engine_event_cb *fn, void *arg);
/* Ends what is waiting with ECANCELED, its events delivered first. */
void		 classic_free(struct classic *c);
/*
 * Pairs with the device at addr, dev in its events (G2b2a, D157): Secure Simple Pairing
 * with IO capability DisplayYesNo if can_show, else NoInputNoOutput, no
 * MITM protection, dedicated bonding (Vol 4 Part E 7.1.29); the inquiry
 * pauses meanwhile.  On the way ENGINE_NEEDS_AGREEMENT, or for a device
 * with a display that asks for MITM protection ENGINE_QUESTION
 * ENGINE_Q_COMPARE with the number (G2b2c), either waiting for
 * classic_answer(); for a keyboard ENGINE_QUESTION ENGINE_Q_SHOW_CODE,
 * not answered (D210); or for a device without Secure Simple Pairing
 * ENGINE_QUESTION ENGINE_Q_ENTER_PIN, which waits for classic_pin()
 * (G2b2b); then
 * ENGINE_KEYS with the link key, and the done once the link is closed.
 * A failure ends it with EAUTH (the device or the pairing failed, or a
 * debug key was made), EPERM (the user said no, or gave no PIN), ENOTSUP
 * (a passkey or out-of-band data asked for, or no set-up), ETIMEDOUT,
 * ENOTCONN (not
 * reached, or the link dropped), EALREADY (a link is up already), EIO,
 * ECANCELED or EBUSY.
 */
int		 classic_pair(struct classic *c, uint32_t req, uint32_t dev,
		    const uint8_t addr[6], bool can_show);
/*
 * The user's answer to the ENGINE_NEEDS_AGREEMENT or ENGINE_Q_COMPARE of
 * pairing req.
 */
int		 classic_answer(struct classic *c, uint32_t req, bool yes);
/*
 * The answer to ENGINE_QUESTION ENGINE_Q_ENTER_PIN (G2b2b, D165): a PIN of
 * 1 to 16 octets, or NULL or empty to refuse.  ENOENT if none is asked,
 * EINVAL if too long.
 */
int		 classic_pin(struct classic *c, uint32_t req, const char *pin,
		    size_t len);
/*
 * Whether Secure Simple Pairing is to be turned on at the set-up (G2b2b,
 * D165); on unless said.  Called straight after classic_new(), before its
 * set-up reads the mode.  Off: the mode is not written, and a mode already
 * on stays on until the adapter is reset (Vol 4 Part E 7.3.59).
 */
void		 classic_ssp(struct classic *c, bool on);
/*
 * A window in which the other device may start the pairing (G14, D625;
 * GAP 4.1.2, 4.3), for seconds, INCOMING_MIN to INCOMING_MAX (EINVAL
 * otherwise).  The adapter is made discoverable, in limited discoverable
 * mode (Class of Device bit 13, the LIAC beside the GIAC) or in general
 * mode if it listens for one IAC only, for at least TGAP(103) from then,
 * and put back as it was afterwards.  One unknown device may pair:
 * ENGINE_PAIR_FROM with its address, ENGINE_FOUND with its name if it
 * gives one, then as classic_pair()'s events, with dev 0, except that a
 * device that pairs without a code is asked as ENGINE_QUESTION
 * ENGINE_Q_INCOMING; ENGINE_DONE once it ends.  A paired device, a PIN
 * (legacy pairing) and pairing without bonding are declined.  Errors as
 * classic_pair()'s, and ETIMEDOUT if no device paired in the window.
 */
#define	INCOMING_MIN	31	/* seconds: at least TGAP(103), 30.72 s */
#define	INCOMING_MAX	60	/* TGAP(104), GAP Table A.1 */
int		 classic_pair_incoming(struct classic *c, uint32_t req,
		    int seconds, bool can_show);
/* Ends pairing req with ECANCELED.  ENOENT if it is not one. */
int		 classic_cancel(struct classic *c, uint32_t req);

/* A saved link key, for Link Key Request (7.7.23). */
struct classic_key {
	uint32_t	dev;			/* the daemon's device, for logs */
	uint8_t		addr[6];		/* BD_ADDR, LSB first */
	uint8_t		key[ENGINE_KEY_SIZE];
	bool		sc;			/* made by Secure Connections */
};
/*
 * The keys to answer Link Key Request with, replacing those given before;
 * a request for any other device, or for the one being paired, is
 * declined.
 */
void		 classic_keys(struct classic *c, const struct classic_key *k,
		    size_t n);

/* A kqueue: readable when classic_run() has work. */
/*
 * Connections (task G7b).  The adapter's own address, which channels are
 * opened from, LSB first: without it classic_connect() gives ENXIO.
 */
void		 classic_local(struct classic *c, const uint8_t addr[6]);
/*
 * Connects a paired HID device (parts 4a and 4b): the sdp channel opened,
 * which makes the kernel make the link, secured as any other (K293);
 * unless a record for dev is held, its HID and PnP Information records
 * read, then ENGINE_SDP for dev (0, ENOENT if it has no usable HID
 * record, or why it failed); once the link is encrypted, HID Control and
 * Interrupt opened, then ENGINE_CONNECTED for dev.  ENGINE_DONE for req
 * ends it.  0, or EINVAL for dev 0; every other failure comes as
 * ENGINE_DONE: ENOTSUP before set-up, ENXIO without classic_local(),
 * EACCES if not paired or not encrypted, EBUSY if being connected,
 * EISCONN if connected, ENOSPC past CONNS_MAX, ETIMEDOUT after 30 s at
 * a step.  Once connected: ENGINE_HID_REPORT for each input report, and
 * ENGINE_DISCONNECTED when either channel or the link ends, or the
 * device sends VIRTUAL_CABLE_UNPLUG.
 */
int		 classic_connect(struct classic *c, uint32_t req,
		    uint32_t dev, const uint8_t addr[6]);
/*
 * dev's record after ENGINE_SDP, or one given back with classic_sdp_set():
 * its saved form (sdp.h, "<id>.sdp") into buf, the length, and its PnP
 * values into *pnp.  -1 with errno ENOENT (none) or ENOSPC (too small).
 */
ssize_t		 classic_sdp_get(const struct classic *c, uint32_t dev,
		    uint8_t *buf, size_t size, struct engine_pnp *pnp);
/*
 * A saved record for dev, a paired device at addr (LSB first): 0, or
 * EINVAL if sdp_hid_restore() refuses it. len 0 drops dev's record. With
 * a record, the device may also connect to us (G7c): HID Control, then
 * Interrupt, each accepted once the kernel has seen the link encrypted;
 * then ENGINE_CONNECTED for dev, as for classic_connect(), with no
 * request. Page scan is turned on if a record's device reconnects by
 * itself (HIDReconnectInitiate) and it is off.
 */
int		 classic_sdp_set(struct classic *c, uint32_t dev,
		    const uint8_t addr[6], const uint8_t *buf, size_t len,
		    const struct engine_pnp *pnp);
/*
 * A connected device's reports (part 4b), data as bthid gives it, the
 * report ID first if the descriptor has IDs.  Each ends with ENGINE_DONE
 * for req (ENOTCONN if not connected); EINVAL at once if malformed.  An
 * output report goes on Interrupt; GET_REPORT and SET_REPORT on Control,
 * one at a time (EBUSY), answered in 5 s (ETIMEDOUT): GET's data comes
 * as ENGINE_HID_ANSWER first; a HANDSHAKE error as EBUSY, EINVAL,
 * EOPNOTSUPP or EIO.  type: 1 input, 2 output, 3 feature; id 0 if the
 * descriptor has no IDs.
 */
int		 classic_hid_send(struct classic *c, uint32_t req,
		    uint32_t dev, const uint8_t *report, size_t len);
int		 classic_hid_get(struct classic *c, uint32_t req,
		    uint32_t dev, uint8_t type, uint8_t id);
int		 classic_hid_set(struct classic *c, uint32_t req,
		    uint32_t dev, uint8_t type, const uint8_t *data,
		    size_t len);
/* Interrupt, then Control closed (ENGINE_DISCONNECTED), or the connecting
   given up (ECANCELED); ENGINE_DONE for req, ENOTCONN if neither. */
int		 classic_disconnect(struct classic *c, uint32_t req,
		    uint32_t dev);
/*
 * For a device being forgotten (G7d): if connected and its record says
 * HIDVirtualCable TRUE, VIRTUAL_CABLE_UNPLUG is sent on Control and the
 * channels are closed once the device closes Interrupt, or after 2 s
 * (ENGINE_DISCONNECTED then); ENGINE_DONE for req at once.  Otherwise as
 * classic_disconnect().
 */
int		 classic_unplug(struct classic *c, uint32_t req,
		    uint32_t dev);
int		 classic_fd(const struct classic *c);
void		 classic_run(struct classic *c);
/*
 * Inquiry, on or off: found devices come as ENGINE_FOUND with classic set,
 * and again with their name once asked for it if the inquiry data had
 * none.  Inquiries follow one another until turned off.  EBUSY while a
 * change is under way; ENOTSUP if the set-up failed.
 */
int		 classic_scan(struct classic *c, uint32_t req, bool on);

#ifdef CLASSIC_TESTING
extern int (*classic_attach)(const char *, int *, bool *, uint32_t *);
extern int (*classic_l2cap)(const uint8_t *, const uint8_t *, int, int,
    bool, int *);
extern int (*classic_sockerror)(int);
/* priv_l2cap_listen(); and accept4() with the peer's address, LSB first */
extern int (*classic_listen)(const uint8_t *, int, int *);
extern int (*classic_accept)(int, int *, uint8_t *);
#endif

#endif
