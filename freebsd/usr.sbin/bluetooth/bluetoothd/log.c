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


/* Logging, through system.syslog or syslog(3): see log.h. */

#include <sys/types.h>
#include <sys/socket.h>

#include <errno.h>
#ifdef WITH_CASPER
#include <libcasper.h>
#include <casper/cap_syslog.h>
#endif
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <syslog.h>
#include <unistd.h>

#include "log.h"

#ifdef WITH_CASPER
static cap_channel_t *log_chan;		/* to system.syslog, or NULL */
#endif
static bool log_opened;			/* by log_init(); until then, stderr */

int
log_init(struct cap_channel *casper, const char *ident, int opts,
    int facility)
{
#ifdef WITH_CASPER
	char tag[64];
	int on, error;

	if (casper != NULL) {
		if ((log_chan = cap_service_open(casper, "system.syslog")) ==
		    NULL)
			return (errno);
		/*
		 * cap_syslog() sends with cap_xfer_nvlist(), and libnv with no
		 * flags (K164): a service that has gone is to cost messages,
		 * not raise SIGPIPE.
		 */
		on = 1;
		if (setsockopt(cap_sock(log_chan), SOL_SOCKET, SO_NOSIGPIPE,
		    &on, sizeof(on)) != 0) {
			error = errno;
			cap_close(log_chan);
			log_chan = NULL;
			return (error);
		}
		/*
		 * LOG_PID would give the service's own pid.  A name that ends
		 * in "[digits]", without LOG_PID, gives those digits instead
		 * (parse_tag(), lib/libc/gen/syslog.c): this process's pid.
		 */
		if (opts & LOG_PID) {
			(void)snprintf(tag, sizeof(tag), "%s[%d]", ident,
			    (int)getpid());
			ident = tag;
			opts &= ~LOG_PID;
		}
		cap_openlog(log_chan, ident, opts, facility);
		log_opened = true;
		return (0);
	}
#else
	(void)casper;
#endif
	openlog(ident, opts, facility);
	log_opened = true;
	return (0);
}

void
log_vmsg(int prio, const char *fmt, va_list ap)
{
	int saved;

	/* Callers may still read errno after logging. */
	saved = errno;
	/* Tests, which never call log_init(): not the system's log. */
	if (!log_opened) {
		fprintf(stderr, "%s: ", getprogname());
		vfprintf(stderr, fmt, ap);
		fputc('\n', stderr);
		errno = saved;
		return;
	}
#ifdef WITH_CASPER
	if (log_chan != NULL) {
		cap_vsyslog(log_chan, prio, fmt, ap);
		errno = saved;
		return;
	}
#endif
	vsyslog(prio, fmt, ap);
	errno = saved;
}

void
log_msg(int prio, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	log_vmsg(prio, fmt, ap);
	va_end(ap);
}
