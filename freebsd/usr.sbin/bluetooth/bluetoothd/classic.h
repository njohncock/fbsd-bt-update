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
 * the adapter, beside le.c's, and the same kind of events.  So far it sets
 * the adapter up for extended inquiry and finds devices by inquiry.
 * Requests end with ENGINE_DONE, as le.c's do.
 */

#ifndef _CLASSIC_H_
#define	_CLASSIC_H_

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
		    engine_event_fn *fn, void *arg);
/* Ends what is waiting with ECANCELED, its events delivered first. */
void		 classic_free(struct classic *c);
/* A kqueue: readable when classic_run() has work. */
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
#endif

#endif
