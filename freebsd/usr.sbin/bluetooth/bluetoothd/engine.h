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
 * What the daemon and an engine say to each other (docs/engine.md,
 * sections 3 and 4).  Calls and events carry plain data and a device
 * number, never pointers into the other side (rule 4).  Every request has
 * a number chosen by the daemon and ends with exactly one ENGINE_DONE
 * (rule 3), on a later turn than the call (rule 2).
 *
 * Not yet one set of calls for both engines: the daemon calls le.h and
 * classic.h separately (docs/engine.md, status).
 */

#ifndef _ENGINE_H_
#define	_ENGINE_H_

#include <stdbool.h>
#include <stdint.h>

#define	ENGINE_ADDR_SIZE	6
#define	ENGINE_KEY_SIZE		16
#define	ENGINE_NAME_MAX		248	/* Device Name, Vol 3 Part C, 12.1 */
#define	ENGINE_CACHE_MAX	8192	/* one device's GATT cache (F4b) */
#define	ENGINE_HID_MAX		512	/* a Report Map or report: an ATT
					   value (Vol 3 Part F, 3.2.9) */

#define	ENGINE_ADDR_PUBLIC	0
#define	ENGINE_ADDR_RANDOM	1

/* An LE Long Term Key, as the store keeps it (docs/store.md). */
struct engine_key {
	bool		present;
	uint8_t		ltk[ENGINE_KEY_SIZE];
	uint16_t	ediv;		/* 0 for Secure Connections */
	uint8_t		rand[8];	/* 0 for Secure Connections */
	uint8_t		size;		/* 7 to 16 octets */
	bool		authenticated;
	bool		sc;		/* made with Secure Connections */
};

/* A known device, for connect and reconnect_set. */
struct engine_device {
	uint32_t		dev;	/* the daemon's number, not 0 */
	uint8_t			addr_type;
	uint8_t			addr[ENGINE_ADDR_SIZE];	/* LSB first */
	struct engine_key	key;
	bool			has_irk;	/* its IRK, for resolving (F5b) */
	uint8_t			irk[ENGINE_KEY_SIZE];
};

/* What pairing produced, for the store only (rule 6). */
struct engine_keys {
	struct engine_key	key;	/* present: the device gave an LTK */
	bool			has_irk;
	uint8_t			irk[ENGINE_KEY_SIZE];
	bool			has_id;	/* identity address */
	uint8_t			id_type;	/* 0 public, 1 static random */
	uint8_t			id_addr[ENGINE_ADDR_SIZE];
	/* Classic (G2b2a): Link Key Notification, Vol 4 Part E 7.7.24 */
	bool			has_link;
	uint8_t			link[ENGINE_KEY_SIZE];
	uint8_t			link_type;	/* Key_Type */
};

enum engine_event_kind {
	ENGINE_DONE,		/* req, error; a pairing: reason, remote */
	ENGINE_FOUND,		/* found */
	ENGINE_CONNECTED,	/* dev */
	ENGINE_SECURED,		/* dev, key_size, authenticated, sc */
	ENGINE_KEY_REFUSED,	/* dev */
	ENGINE_DISCONNECTED,	/* dev, reason */
	ENGINE_NEEDS_AGREEMENT,	/* req, dev, seconds: answer yes or no */
	ENGINE_QUESTION,	/* req, dev, question, code, seconds */
	ENGINE_KEYS,		/* req, dev, keys: wiped after delivery */
	ENGINE_HID_SERVICE,	/* dev, hid */
	ENGINE_HID_REPORT,	/* dev, report */
	ENGINE_HID_READY,	/* dev, error, reason: services announced */
	ENGINE_CACHE,		/* dev: its cache changed; le_cache_get() */
	ENGINE_BATTERY,		/* dev, code: battery level, 0 to 100 (F6a) */
	ENGINE_GATT_VALUE,	/* req, dev, report.data/len: a value read */
	ENGINE_GATT_NOTIFY,	/* dev, code: handle, report.data/len (F6b2b) */
	ENGINE_GATT_CHANGED,	/* dev: its layout and watches dropped (F6b2c) */
	ENGINE_SDP,		/* dev, error: its SDP records read (G7b);
				   classic_sdp_get() */
	ENGINE_HID_ANSWER,	/* req, dev, report: GET_REPORT's data, before
				   ENGINE_DONE for req (G7b) */
	ENGINE_UNPLUGGED,	/* dev: it sent VIRTUAL_CABLE_UNPLUG, after
				   ENGINE_DISCONNECTED; its bond to be
				   deleted (G7d, HIDP 3.1.2.2.3) */
	ENGINE_PAIR_FROM,	/* req, found: the device that started a
				   pairing in the window (G14); the
				   pairing's later events carry dev 0 */
};

/* A PnP Information record (DI 5), from the Classic engine (G7b). */
struct engine_pnp {
	bool		present;
	uint16_t	source;		/* 1 Bluetooth SIG, 2 USB-IF */
	uint16_t	vendor;
	uint16_t	product;
	uint16_t	version;
};

/* One attribute of a device's layout, for clients (task F6b1, D169). */
#define	ENGINE_ATTR_SERVICE		1
#define	ENGINE_ATTR_CHARACTERISTIC	2
#define	ENGINE_ATTR_DESCRIPTOR		3
#define	ENGINE_ATTRS_MAX		512

struct engine_attr {
	uint16_t	handle;		/* a characteristic's value handle */
	uint16_t	end;		/* a service's last handle */
	uint8_t		type;		/* ENGINE_ATTR_* */
	uint8_t		props;		/* a characteristic's, Part G 3.3.1.1 */
	uint8_t		uuid[16];	/* least significant octet first */
	uint16_t	uuid16;		/* its 16-bit form, or 0 */
	bool		hid;		/* inside a HID Service: closed */
};

/* docs/client.md, section 6; enter-code is not built. */
enum engine_question {
	ENGINE_Q_SHOW_CODE,	/* the user types code on the device */
	ENGINE_Q_ENTER_PIN,	/* the user gives a PIN, Classic (G2b2b) */
	ENGINE_Q_COMPARE,	/* the user compares code with the device's,
				   Classic (G2b2c) */
	ENGINE_Q_INCOMING,	/* the user lets in a device that pairs
				   without a code, Classic (G14) */
};

struct engine_found {
	bool		classic;	/* by inquiry: BR/EDR, addr_type 0 */
	bool		has_class;	/* Class of Device (Assigned Numbers) */
	uint32_t	class_of_device;
	uint8_t		addr_type;	/* as in the advertising report */
	uint8_t		addr[ENGINE_ADDR_SIZE];
	int8_t		rssi;		/* dBm; 127 if not known */
	bool		connectable;
	bool		has_appearance;
	uint16_t	appearance;	/* the claimed kind */
	uint8_t		name_len;	/* bytes as received, not checked */
	char		name[ENGINE_NAME_MAX];
};

/* One usable HID Service of a device (docs/bthid.md, section 2). */
struct engine_hid_service {
	int		index;		/* stable: as hogp.h counts */
	bool		has_pnp;	/* PnP ID, as the device gave it */
	uint8_t		vendor_source;
	uint16_t	vendor;
	uint16_t	product;
	uint16_t	version;
	uint16_t	bcd_hid;	/* HID Information */
	uint8_t		country;
	uint8_t		flags;
	int		ninput, noutput;
	uint16_t	map_len;	/* the Report Map, unchanged */
	uint8_t		map[ENGINE_HID_MAX];
};

/* One input report, as /dev/bthid takes it: [Report ID,] data. */
struct engine_hid_report {
	int		index;
	uint16_t	len;
	uint8_t		data[ENGINE_HID_MAX];
};

struct engine_event {
	enum engine_event_kind	kind;
	uint32_t		req;
	int			error;
	uint32_t		dev;
	/*
	 * disconnected: the HCI reason.  A pairing that failed: the Pairing
	 * Failed reason (Vol 3 Part H, Table 3.7), and whether the device
	 * sent it; for a failed encryption, the controller's status.
	 * hid_ready: the ATT error the device answered with, if any.
	 */
	uint8_t			reason;
	bool			remote;
	uint8_t			key_size;	/* secured */
	bool			authenticated;
	bool			sc;
	enum engine_question	question;
	uint32_t		code;		/* 0 to 999999; battery 0 to 100 */
	int			seconds;	/* left to answer */
	/*
	 * One kind's payload at most: write and read only the one the kind
	 * names, since the others share its bytes.
	 */
	union {
		struct engine_found	found;	/* FOUND */
		struct engine_keys	keys;	/* KEYS */
		struct engine_hid_service hid;	/* HID_SERVICE */
		struct engine_hid_report report; /* HID_REPORT, HID_ANSWER,
						    GATT_VALUE, GATT_NOTIFY */
	};
};

/* Queued and copied whole: kept small (code review, B4; docs/log.md, D187). */
_Static_assert(sizeof(struct engine_event) < 1024, "engine_event size");

typedef void	engine_event_cb(void *arg, const struct engine_event *ev);

#endif /* !_ENGINE_H_ */
