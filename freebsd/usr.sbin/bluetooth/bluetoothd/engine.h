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
 * This is the part needed for the first working mouse; the rest of
 * sections 3 and 4 comes with the tasks that need it.
 */

#ifndef _ENGINE_H_
#define	_ENGINE_H_

#include <stdbool.h>
#include <stdint.h>

#define	ENGINE_ADDR_SIZE	6
#define	ENGINE_KEY_SIZE		16
#define	ENGINE_NAME_MAX		248	/* Device Name, Vol 3 Part C, 12.1 */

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
};

enum engine_event_kind {
	ENGINE_DONE,		/* req, error */
	ENGINE_FOUND,		/* found */
	ENGINE_CONNECTED,	/* dev */
	ENGINE_SECURED,		/* dev, key_size, authenticated, sc */
	ENGINE_KEY_REFUSED,	/* dev */
	ENGINE_DISCONNECTED,	/* dev, reason */
};

struct engine_found {
	uint8_t		addr_type;	/* as in the advertising report */
	uint8_t		addr[ENGINE_ADDR_SIZE];
	int8_t		rssi;		/* dBm; 127 if not known */
	bool		connectable;
	bool		has_appearance;
	uint16_t	appearance;	/* the claimed kind */
	uint8_t		name_len;	/* bytes as received, not checked */
	char		name[ENGINE_NAME_MAX];
};

struct engine_event {
	enum engine_event_kind	kind;
	uint32_t		req;
	int			error;
	uint32_t		dev;
	uint8_t			reason;		/* disconnected */
	uint8_t			key_size;	/* secured */
	bool			authenticated;
	bool			sc;
	struct engine_found	found;
};

typedef void	engine_event_fn(void *arg, const struct engine_event *ev);

#endif /* !_ENGINE_H_ */
