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
 * Entering the sandbox, in the order of docs/casper.md, section 7: what
 * must be loaded first, dropping to the daemon's user, limiting each
 * descriptor to what it is used for, then capability mode.  Everything
 * that needs a path or root is done before; after, bluetoothd works only
 * through the descriptors it holds and its Casper services.
 */

#ifndef _SANDBOX_H_
#define	_SANDBOX_H_

#include <sys/types.h>

#define	SANDBOX_USER	"_bluetooth"	/* uid and gid 27 (D100) */
#define	SANDBOX_CONF_MAX	2

/* What bluetoothd keeps open into the sandbox; -1 where there is none. */
struct sandbox {
	int	store;			/* /var/db/bluetooth */
	int	listen;			/* the client socket, listening */
	int	conf[SANDBOX_CONF_MAX];	/* settings files, read after */
};

/*
 * Loads what would otherwise be loaded later from a path: OpenSSL, on
 * first use (docs/reuse.md), the time zone data that syslog's time stamps
 * need, and the message catalogs of strerror(3).  0 or an errno.
 */
int	sandbox_prepare(void);

/*
 * Becomes uid and gid, with no other groups.  The groups go first:
 * setgroups(2) is refused in capability mode (K38).  0 or an errno; on
 * success, becoming root again fails.  EINVAL for uid or gid 0.
 */
int	sandbox_drop(uid_t uid, gid_t gid);

/* Limits each descriptor, and standard input, output and error. */
int	sandbox_limit(const struct sandbox *sb);

/*
 * Capability mode.  0 or an errno, ENOSYS where the kernel has none: never
 * 0 unless the process is in it.
 */
int	sandbox_enter(void);

#endif /* !_SANDBOX_H_ */
