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
 * on the other.  Commands are answered at once, by Command Complete or
 * Command Status with the status the target's answer function gives
 * (Core v7.0, Vol 4, Part E, 7.7.14 and 7.7.15), or not at all; events
 * are laid out as 5.4.4 says.
 */
#ifndef _FUZZ_ADAPTER_H_
#define	_FUZZ_ADAPTER_H_

#include <sys/types.h>
#include <sys/socket.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define	FA_RET_MAX	64

/* How a command is answered. */
struct fa_reply {
	enum { FA_COMPLETE, FA_STATUS, FA_NONE } kind;
	uint8_t		status;
	size_t		len;		/* Complete: return parameters */
	uint8_t		ret[FA_RET_MAX];	/* after Status */
};
/*
 * The target's answer to command op with its plen octets of parameters:
 * r comes as Command Complete, status 0, no return parameters.
 */
typedef void	fa_answer_cb(uint16_t op, const uint8_t *params, size_t plen,
		    struct fa_reply *r);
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
 * no more or 64 have come.  A command whose Parameter_Total_Length is
 * not what follows it aborts: a finding.
 */
void	fa_pump(fa_run_cb *run, void *engine, fa_answer_cb *answer);

/*
 * The input, read from the front (task H2f, D551).  fa_get() gives the
 * next octet, false at the end; fa_take() up to max octets, the number.
 */
struct fa_in {
	const uint8_t	*p;
	size_t		 left;
};
bool	fa_get(struct fa_in *in, uint8_t *v);
size_t	fa_take(struct fa_in *in, uint8_t *to, size_t max);

/*
 * A clock for clock_ms_fn, from 5000 ms at fa_reset(); fa_pump() moves it
 * past HCI_CMD_TIMEOUT_MS when a command was left unanswered.
 */
extern uint64_t	fa_now_ms;
uint64_t	fa_clock(void);
void		fa_reset(void);

/*
 * How the next commands are answered, read from the input after an
 * octet h, by h modulo 7 (up to 8 waiting, applied in order over the
 * target's answer): 0 as the target says; 1 with the error status of
 * the next octet (1 for 0); 2 by the other kind of event, Command Status
 * for Complete and the other way, with the next octet's status; 3 with
 * its return parameters cut to (next octet) modulo their length; 4 with
 * (next octet) modulo 16, plus 1, octets of the input added to them; 5
 * with a length octet, modulo 65, and that many octets of the input as
 * them; 6 not at all.
 */
void	fa_plan(struct fa_in *in);
/*
 * The next waiting plan applied to r: the target's answer function calls
 * it last, so that it sees the answer given.
 */
void	fa_plan_apply(struct fa_reply *r);

/*
 * The descriptors open, of the first 512: fa_fds() before an engine and
 * after it was freed, its channels closed, should be the same.
 */
int	fa_fds(void);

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
/*
 * Off: fa_count_start() and fa_count_end() do nothing, for a first input
 * on the fuzzing thread, run to set up what libc and OpenSSL make once a
 * thread, on first use (K536).
 */
extern bool	fa_counting;

#endif
