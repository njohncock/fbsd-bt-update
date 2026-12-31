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
 * A fake adapter for the fuzz targets that run a whole engine, le.c or
 * classic.c with hci.c underneath (tasks H2e, D546, and H2f): the
 * engine's HCI socket is one end of a datagram socket pair, as in
 * ../le_test.c and ../classic_test.c, and this file plays the adapter
 * on the other.  Commands are answered at once and with success, by
 * Command Complete or Command Status as the target's answer function
 * says (Core v7.0, Vol 4, Part E, 7.7.14 and 7.7.15); events are laid
 * out as 5.4.4 says.
 */
#ifndef _FUZZ_ADAPTER_H_
#define	_FUZZ_ADAPTER_H_

#include <sys/types.h>
#include <sys/socket.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define	FA_RET_MAX	64

/*
 * The target's answer to command op: true and the return parameters
 * after Status in ret, *len octets, for Command Complete; false for
 * Command Status.
 */
typedef bool	fa_answer_cb(uint16_t op, uint8_t *ret, size_t *len);
/* One pass of the engine's loop: le_run() or classic_run(). */
typedef void	fa_run_cb(void *engine);

/* The engine's priv.h and hci.h hooks, set by the target. */
int	fa_attach(const char *adapter, int *hci, bool *created, uint32_t *id);
int	fa_setsockopt(int fd, int level, int name, const void *val,
	    socklen_t len);
/* The adapter's end closed, after the engine was freed. */
void	fa_close(void);
/*
 * An event sent, code and len octets of parameters (at most 255).  It is
 * read at the next fa_pump().
 */
void	fa_event(uint8_t code, const uint8_t *p, size_t len);
/*
 * The engine run, and every command it sends answered, until it sends
 * no more or 64 have been answered.
 */
void	fa_pump(fa_run_cb *run, void *engine, fa_answer_cb *answer);

/*
 * log.h's functions, in place of log.c: each message is formatted, so
 * that its arguments are checked, and dropped, so that a run writes
 * nothing to standard error or syslog.
 */

/*
 * Allocations counted on this thread from fa_count_start() (K530,
 * K536): fa_count_end() aborts, a finding, if any is left.
 */
void	fa_count_start(void);
void	fa_count_end(void);

#endif
