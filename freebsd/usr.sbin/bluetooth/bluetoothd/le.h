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
 * The LE engine (docs/engine.md): one adapter, its scan, connections to
 * devices, encryption with saved keys (task C3), pairing through
 * le_pairing.c (C4), and HID over GATT through hogp.c (C5).
 *
 * le.c keeps its own kqueue for its sockets and timers: the daemon
 * watches le_fd() for reading and calls le_run() when it is readable.
 * Events are delivered from le_run() only, never from inside a call, and
 * every request ends with exactly one ENGINE_DONE.  A call returns an
 * errno only when the request itself is malformed, and then no event
 * follows.
 *
 * Links are made by the kernel when the SMP and ATT channels are opened
 * (A9), and by the kernel's auto-connect for the devices of
 * le_reconnect_set().
 */

#ifndef _LE_H_
#define	_LE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "engine.h"

#define	LE_CONNS_MAX	16	/* docs/engine.md, section 7 */
#define	LE_WATCHES_MAX	16	/* watched handles, each link (F6b2b) */
#define	LE_EVENTS_MAX	1024	/* waiting events; found ones are dropped */
/*
 * Seconds to wait for Encryption Change once Command Status said yes
 * (K226): the controller ends a link whose device stops answering after
 * 40 s (Vol 6 Part B, 5.2) and tells the host, so with 5 s more for
 * that, an event still missing was lost.
 */
#define	LE_ENC_TIMEOUT	45

struct le;

/*
 * Starts the engine on adapter, such as "ubt0": attaches through priv.h,
 * reads the adapter's address and sets its event masks.  req ends when the
 * masks are set.  NULL, with errno, if it could not even begin.
 */
struct le	*le_new(const char *adapter, uint32_t req, engine_event_cb *fn,
		    void *arg);
/* Ends every open request with ECANCELED, then stops. */
void		 le_free(struct le *l);
int		 le_fd(const struct le *l);
/* The adapter's address, LSB first, read before le_new() returns. */
void		 le_addr(const struct le *l, uint8_t addr[ENGINE_ADDR_SIZE]);
/*
 * The Netgraph ID of the adapter's HCI node when le_new() attached, and
 * the ID it has now (0, or ENXIO if it is gone).  A different one means
 * the graph was built again, as after a resume (D108).
 */
uint32_t	 le_node_id(const struct le *l);
int		 le_adapter_id(const char *adapter, uint32_t *id);
/* Whether the kernel still has the adapter set up (hci_ready()). */
int		 le_ready(struct le *l, bool *ready);
void		 le_run(struct le *l);

int		 le_scan(struct le *l, uint32_t req, bool on);
/* Connects to d, and encrypts with d's key if it has one. */
int		 le_connect(struct le *l, uint32_t req,
		    const struct engine_device *d);
/* The devices to reconnect by themselves: the whole list. */
int		 le_reconnect_set(struct le *l, uint32_t req,
		    const struct engine_device *devs, size_t n);

/*
 * Pairs with d, connecting first if needed; a key d has is not used, and
 * is replaced only by the keys event of a pairing that worked.  One
 * pairing at a time: another ends with EBUSY.  can_show: the user can be
 * shown a code to type on the device; without it such a device fails.
 *
 * On the way: ENGINE_NEEDS_AGREEMENT, which waits for le_answer(), or
 * ENGINE_QUESTION; then ENGINE_KEYS, ENGINE_SECURED and the done.  A
 * failure ends it with EAUTH (a Pairing Failed, either way: reason and
 * remote say which), EPERM (the user said no), ENOTSUP (a code could not
 * be shown), ETIMEDOUT (Vol 3 Part H, 3.4), EIO (encryption failed; reason
 * is the controller's status, or 0x1F, Unspecified Error, if it had none),
 * ENOTCONN (the link dropped), EALREADY (the link is encrypted already)
 * or EBUSY.
 */
int		 le_pair(struct le *l, uint32_t req,
		    const struct engine_device *d, bool can_show);
/* The user's answer to the ENGINE_NEEDS_AGREEMENT of pairing req. */
int		 le_answer(struct le *l, uint32_t req, bool yes);
/*
 * HID: once a link is secured, hogp.c sets the device up; then one
 * ENGINE_HID_SERVICE for each usable HID Service, and ENGINE_HID_READY,
 * whose error is 0, ENOENT (no usable HID Service), ETIMEDOUT (the device
 * stopped answering, Vol 3 Part F, 3.3.3) or EIO.  A link that drops
 * first brings only ENGINE_DISCONNECTED.  Then ENGINE_HID_REPORT for each
 * input report; when too many events wait, reports are dropped.
 *
 * le_hid_send() sends an output report, [Report ID,] data, to service
 * index; its done is 0, ENOTCONN (no device ready) or EIO.
 */
int		 le_hid_send(struct le *l, uint32_t req, uint32_t dev,
		    int index, const uint8_t *report, size_t len);

/*
 * The whole layout of a connected device, for clients (task F6b1,
 * D169).  le_gatt_list() discovers it the first time on a connection,
 * once the ATT channel is up; its done is 0, ENOTCONN, ETIMEDOUT or EIO.
 * le_gatt_attrs() then gives it, in handle order, with its generation
 * (never 0, new for each discovery); NULL if there is none.  Once found,
 * the device's Service Changed is watched (task F6b2c, Vol 3 Part G
 * 2.5.2): a change drops the layout, so that the next le_gatt_list()
 * finds it again, and ends every watch, with one ENGINE_GATT_CHANGED; a
 * read or write waiting on a handle in the changed range then ends with
 * ESTALE, whatever the device answers.
 *
 * le_gatt_read() reads handle of generation gen: ENGINE_GATT_VALUE
 * with the value, up to 512 octets, then the done: 0; ESTALE (another
 * generation, or none); ENOENT (no such handle in the layout); EPERM
 * (inside a HID Service); ENOTCONN; ETIMEDOUT; or EIO with the device's
 * ATT error in reason.
 */
int		 le_gatt_list(struct le *l, uint32_t req, uint32_t dev);
const struct engine_attr *le_gatt_attrs(const struct le *l, uint32_t dev,
		    size_t *n, uint32_t *gen);
int		 le_gatt_read(struct le *l, uint32_t req, uint32_t dev,
		    uint32_t gen, uint16_t handle);
/*
 * le_gatt_write() writes value to handle of generation gen (task F6b2a,
 * D177): with response, a Write Request, done once the device answers;
 * without, a Write Command, done at once.  Done: 0; ESTALE; ENOENT (no
 * such handle, or a service); EPERM (inside a HID Service, a
 * characteristic without the property needed, a descriptor without a
 * response, or a Client Characteristic Configuration); EMSGSIZE (more than
 * ATT_MTU-3 octets); ENOTCONN; ETIMEDOUT; or EIO with the device's ATT
 * error in reason.  Returns EBUSY when too many reads and writes wait.
 */
int		 le_gatt_write(struct le *l, uint32_t req, uint32_t dev,
		    uint32_t gen, uint16_t handle, const uint8_t *value,
		    size_t len, bool response);
/*
 * le_gatt_watch() turns on or off the notifications or indications of
 * handle of generation gen (task F6b2b, D201): one subscription for each
 * handle, however often it is asked for.  On: a characteristic with
 * Notify or Indicate and a Client Characteristic Configuration (Vol 3
 * Part G 3.3.1.1, 3.3.3.3), Notify if it has both; done once the device
 * takes the CCC write, or at once if it is watched already; a request
 * while that write waits shares its answer.  Each value then comes as
 * ENGINE_GATT_NOTIFY, until off, the link ends or the layout changes
 * (then waiting requests end with ESTALE).  Done: 0; ESTALE;
 * ENOENT (no such handle); EPERM (inside a HID Service, not a
 * characteristic, or no property or CCC to watch it with); ECANCELED (off
 * came first); ENOTCONN; ETIMEDOUT; or EIO with the device's ATT error in
 * reason.  Off ends at once with 0, also for a handle not watched; req 0
 * gets no done.  Returns EBUSY when LE_WATCHES_MAX handles are watched,
 * too many requests wait for one, or the ATT queue is full; ENOMEM.
 */
int		 le_gatt_watch(struct le *l, uint32_t req, uint32_t dev,
		    uint32_t gen, uint16_t handle, bool on);

/*
 * The name the GATT server gives devices (Vol 3 Part C, 12.1), for links
 * made from now on.  At most ENGINE_NAME_MAX octets.  By default the host
 * name and the adapter, such as "host (ubt0)", as /etc/rc.d/bluetooth
 * names an adapter for Classic.
 */
int		 le_set_name(struct le *l, const char *name);
/* The name given now. */
const char	*le_name(const struct le *l);

/*
 * Ends a pair or connect request with ECANCELED.  ENOENT if req is not
 * one, or has ended already: its done event says how.
 */
int		 le_cancel(struct le *l, uint32_t req);

/*
 * Ends dev's link: what waits on it ends with ECANCELED, an HCI_Disconnect
 * is sent if the link is up, and its channels are closed (a link still
 * being made ends with them).  req ends with 0, or ENOTCONN if dev had no
 * link; a Disconnect the controller refuses is only logged.  No
 * ENGINE_DISCONNECTED follows: dev is gone already.
 */
int		 le_disconnect(struct le *l, uint32_t req, uint32_t dev);

/*
 * The GATT cache of each paired device (task F4b, D147), bytes the
 * daemon keeps without looking into them.  le_cache_set() gives the
 * engine a device's cache, or with len 0 takes it away: 0, or -1 with
 * EINVAL (too long, dev 0), ENOSPC or ENOMEM.  A cache given this way is
 * checked once against the device (store.md section 5).  ENGINE_CACHE
 * says that a device's cache changed: le_cache_get() then copies it into
 * buf, of ENGINE_CACHE_MAX bytes, and returns its length, 0 if it has
 * none any more.
 */
int		 le_cache_set(struct le *l, uint32_t dev, const uint8_t *cache,
		    size_t len);
size_t		 le_cache_get(struct le *l, uint32_t dev, uint8_t *buf);

#ifdef LE_TESTING
extern int	(*le_attach)(const char *adapter, int *hci, bool *created,
		    uint32_t *id);
extern int	(*le_adapter_id_fn)(const char *adapter, uint32_t *id);
extern int	(*le_l2cap)(const uint8_t source[6], const uint8_t peer[6],
		    int peer_type, int channel, bool encrypted, int *sock);
extern int	(*le_sockerror)(int fd);
extern ssize_t	(*le_send)(int fd, const void *buf, size_t len, int flags);
#endif

#endif /* !_LE_H_ */
