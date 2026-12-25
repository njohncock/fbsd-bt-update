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
 * Where bluetoothd logs.  In the sandbox syslog(3) cannot reconnect, so
 * with Casper support messages go through the system.syslog service, as
 * rtsold and dhclient do it; otherwise straight to syslog(3); before
 * log_init(), as in tests, to standard error.  Functions are named after this file (roadmap, 3.13).
 */

#ifndef _LOG_H_
#define	_LOG_H_

#include <sys/cdefs.h>
#include <stdarg.h>

struct cap_channel;

/*
 * Opens system.syslog through casper, the channel from cap_init(), and
 * calls openlog() there with ident, opts and facility.  casper NULL, or
 * no Casper support: openlog() in this process.  Returns 0 or an errno.
 */
int	log_init(struct cap_channel *casper, const char *ident, int opts,
	    int facility);

void	log_msg(int prio, const char *fmt, ...) __printflike(2, 3);
void	log_vmsg(int prio, const char *fmt, va_list ap) __printflike(2, 0);

#endif /* !_LOG_H_ */
