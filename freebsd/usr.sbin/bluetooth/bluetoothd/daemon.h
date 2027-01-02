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
 * The daemon's decisions for one adapter (docs/engine.md, section 5):
 * known devices from the store, the reconnect list, pairing, forgetting,
 * and input devices through hid.c.  The client socket (task C7) calls the
 * requests below and is told of their ends, of found devices, questions
 * and changed devices through one callback.
 *
 * As in the engine, nothing waits, and nothing is told from inside a
 * call: replies and events are queued and given from daemon_run(), on a
 * later turn.  Every request ends with exactly one DAEMON_REPLY.
 *
 * Devices are named by a 128-bit ID (docs/client.md, section 4): the one
 * in a known device's record, or a random one for a device found by a
 * scan, kept if it is paired.
 */
#ifndef _DAEMON_H_
#define	_DAEMON_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "device_store.h"
#include "engine.h"

#define	DAEMON_ID_SIZE		DEVICE_STORE_ID_SIZE
#define	DAEMON_FOUND_MAX	64	/* found devices kept at once */
#define	DAEMON_WATCHES_MAX	16	/* watched handles, each device */
#define	DAEMON_FOUND_KEEP	60	/* seconds they outlive their scan (D129) */

struct daemon_device {
	uint8_t		id[DAEMON_ID_SIZE];
	uint8_t		addr_type;		/* ENGINE_ADDR_* */
	uint8_t		addr[ENGINE_ADDR_SIZE];	/* LSB first */
	uint8_t		name[DEVICE_STORE_NAME_MAX];	/* not checked */
	size_t		name_len;
	uint8_t		alias[DEVICE_STORE_NAME_MAX];	/* the user's name */
	size_t		alias_len;			/* 0: none */
	bool		paired;			/* has a record */
	bool		connected;
	bool		reconnect;
	bool		key_refused;
	bool		has_appearance;
	uint16_t	appearance;
	bool		classic;		/* BR/EDR: found or saved */
	bool		le;			/* LE: found or saved */
	bool		has_class;		/* Class of Device, found */
	uint32_t	class_of_device;
	int8_t		rssi;			/* found only */
	char		kind[DEVICE_STORE_KIND_MAX + 1];	/* saved, or "" */
	char		abilities[DEVICE_STORE_ABILITIES_MAX + 1];  /* or "" */
	int		battery;	/* 0 to 100 while connected, or -1 */
};

/* The adapter, as clients are given it (client.md, section 7). */
struct daemon_adapter {
	uint8_t		addr[ENGINE_ADDR_SIZE];	/* LSB first */
	char		unit[16];		/* such as "ubt0" */
	char		name[ENGINE_NAME_MAX + 1];	/* not checked */
	bool		on;		/* in use; off is not a power state */
	bool		ssp_off;	/* Secure Simple Pairing set off */
};

enum daemon_event_kind {
	DAEMON_REPLY,		/* req, error */
	DAEMON_FOUND,		/* device */
	DAEMON_QUESTION,	/* req, question, code, seconds */
	DAEMON_DEVICE,		/* device, removed, warning */
	DAEMON_ADAPTER,		/* adapter, removed (task E6b) */
	DAEMON_VALUE,		/* device.id, handle, value (task F6b2b) */
	DAEMON_GATT_ENDED,	/* device.id: its watches ended with the link */
	DAEMON_GATT_CHANGED,	/* device.id: its layout changed, and watches
				   ended with it (task F6b2c) */
};

enum daemon_warning {
	DAEMON_W_NONE,
	DAEMON_W_KEY_REFUSED,	/* client.md, section 6 */
	DAEMON_W_ABILITIES_CHANGED,	/* in a device event (F3b) */
	DAEMON_W_KEYBOARD_WITHOUT_CODE,	/* in a pair reply (F3b) */
};

struct daemon_event {
	enum daemon_event_kind	kind;
	uint32_t		req;
	/*
	 * A reply's error: 0, or an errno.  For pair, ENEEDAUTH is
	 * client.md's needs-confirmation; EBUSY is busy, ETIMEDOUT
	 * timed-out, ECANCELED cancelled, ENOENT an ID not known.  For
	 * connect, ENOTCONN is unreachable and EAUTH rejected (task E6a).
	 * For all, ENXIO is no-adapter and ENETDOWN adapter-off (E6b).
	 */
	int			error;
	struct daemon_device	device;
	struct daemon_adapter	adapter;
	bool			removed;
	enum daemon_warning	warning;
	enum engine_question	question;
	uint32_t		code;	/* gatt: the device's ATT error */
	int			seconds;
	uint8_t			value[ENGINE_HID_MAX];	/* a gatt read's */
	size_t			value_len;
	uint16_t		handle;		/* a value's (F6b2b) */
};

typedef void	daemon_event_cb(void *arg, const struct daemon_event *ev);

struct daemon;

/*
 * Starts on adapter, such as "ubt0", with its devices in the directory
 * named by its address under storefd (/var/db/bluetooth), made if it is
 * missing; storefd is copied, and the caller may close its own.  name:
 * the name the GATT server gives, or NULL for the engine's own.  If the
 * adapter's graph is not there yet, it waits for it.  NULL, with errno,
 * if it could not start.
 */
struct daemon	*daemon_new(const char *adapter, int storefd,
		    const char *name, daemon_event_cb *fn, void *arg);
void		 daemon_free(struct daemon *d);
/* Readable when daemon_run() has work. */
int		 daemon_fd(const struct daemon *d);
void		 daemon_run(struct daemon *d);
/*
 * Is the adapter still there, and is it the same graph?  If it has gone
 * or was built again, everything on it is let go and it is attached
 * again once it is back (task E4b, D107, D108).  daemon_run() calls it
 * every 5 seconds; tests call it themselves.
 */
void		 daemon_check(struct daemon *d);

int		 daemon_scan(struct daemon *d, uint32_t req, bool on);
/*
 * Pairs a device for request req.  can_show: the client can show a
 * code; can_enter: it can give a PIN (G2b2b).  Without can_enter a
 * device that asks for a PIN fails the pairing with EPERM, logged.
 * transport: DAEMON_T_ANY, or DAEMON_T_CLASSIC or DAEMON_T_LE to use that
 * engine alone; a device not found or saved that way is EPROTOTYPE.
 * Without one, a device found by inquiry pairs over Classic unless it
 * is saved as LE.
 */
#define	DAEMON_T_ANY		0
#define	DAEMON_T_CLASSIC	1
#define	DAEMON_T_LE		2
int		 daemon_pair_entering(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE], bool can_show,
		    bool can_enter, bool agreed, int transport);
/*
 * A window of seconds (31 to 60, else EINVAL) in which one unknown
 * Classic device may start a pairing itself (G14, D625): its questions
 * and the reply as for daemon_pair_entering(), the device added as if
 * found once it starts.  ETIMEDOUT if none did.  One pairing at a time.
 */
#define	DAEMON_INCOMING_MIN	31	/* as classic.h's INCOMING_MIN */
#define	DAEMON_INCOMING_MAX	60
int		 daemon_pair_incoming(struct daemon *d, uint32_t req,
		    int seconds, bool can_show);
/*
 * The answer to an enter-pin question of pairing req: 1 to 16 octets,
 * none to refuse.  ENOENT if no such question waits, EINVAL if too long.
 */
int		 daemon_pin(struct daemon *d, uint32_t req, const char *pin,
		    size_t len);
/*
 * The answer to a compare question of pairing req (G2b2c): whether the
 * device shows the same number.  ENOENT if no such question waits.
 */
int		 daemon_compare(struct daemon *d, uint32_t req, bool same);
/*
 * GATT for clients (task F6b1, D169).  daemon_gatt_list() replies once
 * the connected device's whole layout is known; daemon_gatt_attrs() then
 * gives it, with its generation.  daemon_gatt_read()'s reply carries the
 * value.  daemon_gatt_write() writes one, with a Write Request or, without
 * response, a Write Command (task F6b2a, D177).  Errors: ENOENT (no such
 * device), ENOTCONN (not connected), ESTALE (another generation), EINVAL
 * (no such handle, or a value too long to write), EPERM (inside a HID
 * Service, or a write the attribute does not allow), ETIMEDOUT, EIO (the
 * device's ATT error in code), and ENXIO and ENETDOWN as for all.
 */
int		 daemon_gatt_list(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE]);
const struct engine_attr *daemon_gatt_attrs(struct daemon *d,
		    const uint8_t id[DAEMON_ID_SIZE], size_t *n, uint32_t *gen);
int		 daemon_gatt_read(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE], uint32_t gen,
		    uint16_t handle);
int		 daemon_gatt_write(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE], uint32_t gen,
		    uint16_t handle, const uint8_t *value, size_t len,
		    bool response);
/*
 * daemon_gatt_watch() turns a watch on or off (task F6b2b, D201).  The
 * watchers of each device and handle are counted, from their request:
 * the engine is asked to subscribe for each on, and to stop only when the
 * count is back at 0.  On: replied to once the device takes it, with the
 * errors of daemon_gatt_read(), EPERM also for a handle that cannot be
 * watched; returns EBUSY when DAEMON_WATCHES_MAX handles of the device
 * are watched.  A failed on is taken back.  Off: replied to at once, and
 * takes back one watch, if there is one; req 0 sends no reply.  Values
 * then come as DAEMON_VALUE; when the link ends, every watch on the
 * device ends, with one DAEMON_GATT_ENDED; when its layout changes, with
 * one DAEMON_GATT_CHANGED, and the generation is no longer valid.
 */
int		 daemon_gatt_watch(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE], uint32_t gen,
		    uint16_t handle, bool on);
/*
 * Ends a pairing or a connect not yet replied to; ENOENT if none.  A
 * gatt-watch on not yet replied to is not replied to, and its watch is
 * taken back once the engine answers (F6b2b).
 */
int		 daemon_cancel(struct daemon *d, uint32_t req);
/*
 * bluetoothd.casper's copy of hcsecd's files, read once for each adapter's
 * folder to import its pairings (task G12); tests replace it.
 */
extern int	(*daemon_hcsecd_read_fn)(void **conf, size_t *clen,
		    void **keys, size_t *klen);
int		 daemon_forget(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE]);
/*
 * Task E6a (client.md, section 5).  connect: a known device, with its
 * key; the reply comes once the link is encrypted.  It also ends what
 * disconnect began.  disconnect: the device is kept off the reconnect
 * list until connect, or until the daemon starts again, and its link is
 * ended once the list without it is set; the reply comes at once.
 * device_set: alias, if not NULL, replaces the alias (alias_len 0
 * removes it); reconnect, if not -1, sets the saved setting to 0 or 1.
 * Both are saved; an open link is left as it is.
 */
int		 daemon_connect(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE]);
int		 daemon_disconnect(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE]);
int		 daemon_device_set(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE], const uint8_t *alias,
		    size_t alias_len, int reconnect);
/*
 * Task E6b (client.md, section 5; D123).  adapter_set: name, if not
 * NULL, is saved in the adapter file and used for links made from now
 * on (name_len 0 removes it: local_name, else the engine's own, again);
 * on, if not -1, turns the adapter on or off until the daemon starts
 * again.  Off is not a power state, which HCI has no command for: the
 * adapter keeps its power and is left unused.  Off: scans, connects and
 * pairs are refused with
 * ENETDOWN, waiting connects and pairs end with it, the reconnect list
 * is emptied and every link ended.  refresh: the check of
 * daemon_check() at once, at most once a second; reason is only logged.
 * Both tell DAEMON_ADAPTER when something changed, as daemon_check()
 * does when the adapter goes or comes.  daemon_adapter: false while
 * there is none.
 */
int		 daemon_adapter_set(struct daemon *d, uint32_t req,
		    const uint8_t *name, size_t name_len, int on);
/*
 * Saves whether Secure Simple Pairing is to be turned on (G2b2b, D165);
 * used at the next start of the Classic engine.  Replies to req.
 */
int		 daemon_adapter_ssp(struct daemon *d, uint32_t req, bool on);
int		 daemon_refresh(struct daemon *d, uint32_t req,
		    const char *reason);
bool		 daemon_adapter(const struct daemon *d,
		    struct daemon_adapter *out);
/*
 * The word for what a device advertises itself as, from its Appearance
 * (Assigned Numbers, 2.6.2 and 2.6.3: the HID category, 0x00F), or
 * "unknown".
 */
const char	*daemon_kind_word(bool has_appearance, uint16_t appearance);
/* The kind a Class of Device claims, or "unknown" (task G2a). */
const char	*daemon_class_word(uint32_t class_of_device);
/* The adapter's address, LSB first. */
void		 daemon_addr(const struct daemon *d,
		    uint8_t addr[ENGINE_ADDR_SIZE]);
/* The known devices, at most max; how many there are. */
size_t		 daemon_devices(const struct daemon *d,
		    struct daemon_device *out, size_t max);

/*
 * local_name from one of FreeBSD's adapter configuration files
 * (bluetooth.device.conf(5)), as /etc/rc.d/bluetooth reads them: the last
 * one wins.  1 if set, 0 if not, -1 if a local_name line could not be
 * understood without a shell; name is changed only on 1.
 */
int		 daemon_conf_name(FILE *f, char *name, size_t size);

#ifdef DAEMON_TESTING
/* daemon_pair_entering() with can_enter as can_show, any transport. */
int		 daemon_pair(struct daemon *d, uint32_t req,
		    const uint8_t id[DAEMON_ID_SIZE], bool can_show,
		    bool agreed);
/* A known device's input devices, or -1 if the ID is not known. */
int		 daemon_inputs(struct daemon *d,
		    const uint8_t id[DAEMON_ID_SIZE]);
#endif

#endif /* !_DAEMON_H_ */
