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
 * The client socket (docs/client.md): hello, devices, watch, scan, pair,
 * answer, forget, cancel, connect, disconnect, device-set, adapters,
 * adapter-set, refresh, gatt-list, gatt-read and gatt-write.
 *
 * A message is one packed nvlist ended with MSG_EOR, collected in pieces
 * and sent in pieces without waiting (section 2; K46, K11).  Each key of
 * a request is checked before it is read, and unknown keys are refused.
 * Root and members of the group bluetooth have Control, anyone else
 * View (section 3), so the socket is open to all, 0666 (section 2).
 *
 * The descriptors are in the clients' own kqueue: the main loop watches
 * clients_fd() and calls clients_run() when it is readable.
 */
#ifndef _CLIENT_H_
#define	_CLIENT_H_

#include <sys/types.h>

#include <stddef.h>
#include <stdint.h>

#include "client_proto.h"
#include "daemon.h"

#define	CLIENTS_MAX		64	/* section 9 */
#define	CLIENTS_CONTROL_KEPT	16	/* of them, for Control only */
#define	CLIENT_NO_GROUP		((gid_t)-1)	/* no group bluetooth */
#define	CLIENT_GROUP		"bluetooth"
#define	CLIENT_REQUESTS_MAX	16
#define	CLIENT_EVENTS_MAX	256
#define	CLIENT_REPLIES_BYTES_MAX (256 * 1024)	/* replies not yet read */
#define	CLIENT_ITEMS_MAX	16	/* devices in one reply */
#define	CLIENT_WATCHES_MAX	16	/* gatt-watch, each client (F6b2b) */
#define	CLIENT_NAME_MAX		248	/* bytes of a name, cleaned */

struct clients;

/*
 * lfd: a listening SOCK_SEQPACKET socket, non-blocking.  control_gid:
 * the group whose members have Control, or CLIENT_NO_GROUP for root only.
 */
struct clients	*clients_new(int lfd, gid_t control_gid);
/* The daemon whose events come to clients_event(). */
void		 clients_attach(struct clients *c, struct daemon *d);
void		 clients_free(struct clients *c);
int		 clients_fd(const struct clients *c);
void		 clients_run(struct clients *c);
/* A daemon_event_fn: arg is the struct clients. */
void		 clients_event(void *arg, const struct daemon_event *ev);

/*
 * A name from a device, as clients get it: invalid UTF-8 and control
 * characters each become U+FFFD, and it is cut whole at CLIENT_NAME_MAX
 * bytes.  out has room for CLIENT_NAME_MAX + 1 bytes.
 */
void		 client_clean_name(const uint8_t *name, size_t len,
		    char out[CLIENT_NAME_MAX + 1]);

#ifdef CLIENT_TESTING
/* The peer's credentials, from LOCAL_PEERCRED unless a test says so. */
struct xucred;
extern int	(*client_peer_cred)(int fd, struct xucred *xu);
#endif

#endif /* !_CLIENT_H_ */
