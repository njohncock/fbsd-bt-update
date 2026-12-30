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
 * An SDP client (Core v7.0, Vol 3, Part B; K457): one
 * SDP_SERVICE_SEARCH_ATTR_REQ, its continuations, and the reading of the
 * answer.  It does no I/O: the caller sends what send() is given on an
 * L2CAP channel to PSM 1 and feeds back every packet received, so one
 * slow device delays nobody (ROADMAP 3.6, rule 2).  Everything it is
 * given comes from the radio and is checked before use.
 */

#ifndef _SDP_H_
#define	_SDP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* PDU IDs, Part B 4.2 */
#define	SDP_ERROR_RSP			0x01
#define	SDP_SERVICE_SEARCH_ATTR_REQ	0x06
#define	SDP_SERVICE_SEARCH_ATTR_RSP	0x07

/* Data element types, Part B 3.2 */
#define	SDP_DE_NIL	0
#define	SDP_DE_UINT	1
#define	SDP_DE_INT	2
#define	SDP_DE_UUID	3
#define	SDP_DE_TEXT	4
#define	SDP_DE_BOOL	5
#define	SDP_DE_SEQ	6
#define	SDP_DE_ALT	7
#define	SDP_DE_URL	8

/* Attribute IDs: universal (Assigned Numbers), HIDP 5.3.3, DI 5 */
#define	SDP_ATTR_PROTOCOLS		0x0004
#define	SDP_ATTR_MORE_PROTOCOLS		0x000d
#define	SDP_ATTR_HID_PARSER_VERSION	0x0201
#define	SDP_ATTR_HID_SUBCLASS		0x0202
#define	SDP_ATTR_HID_COUNTRY		0x0203
#define	SDP_ATTR_HID_VIRTUAL_CABLE	0x0204
#define	SDP_ATTR_HID_RECONNECT		0x0205
#define	SDP_ATTR_HID_DESCRIPTORS	0x0206
#define	SDP_ATTR_HID_BATTERY		0x0209
#define	SDP_ATTR_HID_SUPERVISION	0x020c
#define	SDP_ATTR_HID_CONNECTABLE	0x020d
#define	SDP_ATTR_HID_BOOT		0x020e
#define	SDP_ATTR_PNP_VENDOR		0x0201
#define	SDP_ATTR_PNP_PRODUCT		0x0202
#define	SDP_ATTR_PNP_VERSION		0x0203
#define	SDP_ATTR_PNP_PRIMARY		0x0204
#define	SDP_ATTR_PNP_SOURCE		0x0205

/* UUIDs (Assigned Numbers) */
#define	SDP_UUID_L2CAP		0x0100
#define	SDP_UUID_HIDP		0x0011
#define	SDP_UUID_HID		0x1124	/* service class */
#define	SDP_UUID_PNP		0x1200	/* service class */

/*
 * Our own limits, not the specification's.  The whole answer is held,
 * so it is capped: a HID descriptor is at most BTHID_MAX_DESCRIPTOR
 * (4096) and the rest of a record is small.  A server that sends a
 * little at a time forever is stopped by the count of requests.  SDP
 * gives no timeout; a device that has not answered in 10 s will not.
 */
#define	SDP_MAX_ANSWER		8192
#define	SDP_MAX_REQUESTS	64
#define	SDP_TIMEOUT		10	/* seconds per response */
#define	SDP_MAX_RANGES		8

/*
 * Errors given to done(), besides 0:
 * ETIMEDOUT	no response in SDP_TIMEOUT
 * EPROTO	a malformed or inconsistent response
 * EMSGSIZE	the answer is over SDP_MAX_ANSWER or SDP_MAX_REQUESTS
 * EIO		the server answered SDP_ERROR_RSP (sdp_query_server_error())
 * ENOTCONN	send() failed
 */

struct sdp_query;

struct sdp_ops {
	/* Send one PDU.  Return 0, or -1 if the channel is unusable. */
	int	(*send)(void *arg, const uint8_t *pdu, size_t len);
	/*
	 * Called once, last: the whole AttributeLists when error is 0.
	 * The buffer lasts until sdp_query_free().  The query may be freed
	 * from here.
	 */
	void	(*done)(void *arg, int error, const uint8_t *lists,
		    size_t len);
};

/*
 * A query for the records of service class uuid16, with the attributes
 * in ranges (first << 16 | last, ascending).  imtu: the largest packet
 * the channel takes in, which bounds what each response may hold.
 */
struct sdp_query *sdp_query_new(const struct sdp_ops *ops, void *arg,
		    uint16_t imtu, uint16_t uuid16, const uint32_t *ranges,
		    size_t nranges);
int		 sdp_query_start(struct sdp_query *q);
void		 sdp_query_input(struct sdp_query *q, const uint8_t *pdu,
		    size_t len);
time_t		 sdp_query_deadline(const struct sdp_query *q);
void		 sdp_query_timeout(struct sdp_query *q);
uint16_t	 sdp_query_server_error(const struct sdp_query *q);
void		 sdp_query_free(struct sdp_query *q);

/* One data element (Part B 3); data points into the caller's buffer. */
struct sdp_elem {
	uint8_t		 type;
	const uint8_t	*data;
	size_t		 len;
};

/*
 * Takes the element at *p, before end, and moves *p past it.  Returns
 * 0, or EPROTO for a header or length that does not fit, or a size the
 * type does not allow (Table 3.1).
 */
int	sdp_elem_next(const uint8_t **p, const uint8_t *end,
	    struct sdp_elem *e);
/* An unsigned integer of 1, 2 or 4 octets. */
int	sdp_elem_uint(const struct sdp_elem *e, uint32_t *v);
/* A UUID that is a 16-bit alias, in any of its three sizes (2.5.1). */
int	sdp_elem_uuid16(const struct sdp_elem *e, uint16_t *v);
int	sdp_elem_bool(const struct sdp_elem *e, bool *v);

/* What a HID record says (HIDP 5.3); -1 for a boolean that is absent. */
struct sdp_hid {
	uint16_t	 control_psm;
	uint16_t	 interrupt_psm;
	uint16_t	 parser_version;
	uint8_t		 subclass;
	uint8_t		 country;
	int8_t		 virtual_cable;
	int8_t		 reconnect_initiate;
	int8_t		 battery_power;
	int8_t		 normally_connectable;
	int8_t		 boot_device;
	uint16_t	 supervision_timeout;	/* 0: absent */
	const uint8_t	*descriptor;		/* the Report descriptor */
	size_t		 descriptor_len;
};

/* What a PnP Information record says (DI 5). */
struct sdp_pnp {
	uint16_t	 vendor;
	uint16_t	 product;
	uint16_t	 version;
	uint16_t	 source;	/* 1 Bluetooth SIG, 2 USB-IF */
	bool		 primary;
};

/*
 * Read the first usable record from a whole AttributeLists.  0, ENOENT
 * if there is none, or EPROTO.  A HID record is usable when it has the
 * Control and Interrupt PSMs, 0x11 and 0x13 (the only ones the service
 * opens), and a Report descriptor of 1 to 4096 octets.  For PnP, the
 * record marked primary is taken, else the first with the four values.
 */
int	sdp_read_hid(const uint8_t *lists, size_t len, struct sdp_hid *h);
int	sdp_read_pnp(const uint8_t *lists, size_t len, struct sdp_pnp *p);

/*
 * A HID record as the Classic engine saves it, "<id>.sdp" (store.md
 * section 5, D456): magic "BTSD", version 1; the two PSMs, parser
 * version, subclass, country; the five booleans as 0, 1 or 0xff
 * (absent); the supervision timeout; the descriptor's length and bytes;
 * FNV-1 of all before it.  Multi-octet values little-endian.  save: the
 * length, or 0 if the record is not usable (sdp_read_hid()) or does not
 * fit.  restore: 0, or -1 unless every part holds; h->descriptor then
 * points into buf.
 */
#define	SDP_SAVED_FIXED		22
#define	SDP_SAVED_MAX		(SDP_SAVED_FIXED + 4096 + 4)

size_t	sdp_hid_save(const struct sdp_hid *h, uint8_t *buf, size_t size);
int	sdp_hid_restore(const uint8_t *buf, size_t len, struct sdp_hid *h);

#endif /* !_SDP_H_ */
