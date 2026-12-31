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
 * The fake adapter of fuzz_adapter.h (task H2e, D546).
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fuzz_adapter.h"
#include "log.h"

#define	PUMP_MAX	64

/* As fuzz_gatt.c (K530). */
int	__sanitizer_install_malloc_and_free_hooks(
	    void (*)(const volatile void *, size_t),
	    void (*)(const volatile void *));

static int adapter = -1;
/* This thread's only: libFuzzer's own threads allocate meanwhile. */
static _Thread_local long live;
static _Thread_local bool counting;

int
fa_attach(const char *name __unused, int *hci, bool *created, uint32_t *id)
{
	int sv[2];

	/* Datagrams: one send, one packet, as le_test.c says. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) != 0)
		abort();
	if (fcntl(sv[1], F_SETFL, O_NONBLOCK) != 0)
		abort();
	adapter = sv[1];
	*hci = sv[0];
	*created = false;
	*id = 7;
	return (0);
}

int
fa_setsockopt(int fd __unused, int level __unused, int name __unused,
    const void *val __unused, socklen_t len __unused)
{
	return (0);
}

void
fa_close(void)
{
	if (adapter >= 0)
		(void)close(adapter);
	adapter = -1;
}

void
fa_event(uint8_t code, const uint8_t *p, size_t len)
{
	uint8_t b[3 + 255];

	if (len > 255 || adapter < 0)
		abort();
	b[0] = NG_HCI_EVENT_PKT;
	b[1] = code;
	b[2] = (uint8_t)len;
	if (len > 0)
		memcpy(b + 3, p, len);
	if (send(adapter, b, 3 + len, 0) != (ssize_t)(3 + len))
		abort();
}

/* The command's answer: Num_HCI_Command_Packets 1, status 0. */
static void
answer_one(uint16_t op, fa_answer_cb *answer)
{
	uint8_t p[4 + FA_RET_MAX];
	size_t len = 0;

	if (answer(op, p + 4, &len)) {
		if (len > FA_RET_MAX)
			abort();
		/* 7.7.14: Num_HCI_Command_Packets, Command_Opcode, ... */
		p[0] = 1;
		le16enc(p + 1, op);
		p[3] = 0;
		fa_event(NG_HCI_EVENT_COMMAND_COMPL, p, 4 + len);
	} else {
		/* 7.7.15: Status, Num_HCI_Command_Packets, Command_Opcode */
		p[0] = 0;
		p[1] = 1;
		le16enc(p + 2, op);
		fa_event(NG_HCI_EVENT_COMMAND_STATUS, p, 4);
	}
}

void
fa_pump(fa_run_cb *run, void *engine, fa_answer_cb *answer)
{
	uint8_t b[300];
	ssize_t r;
	int n;

	run(engine);
	for (n = 0; n < PUMP_MAX; n++) {
		r = recv(adapter, b, sizeof(b), 0);
		if (r < 0) {
			if (errno != EAGAIN)
				abort();
			break;
		}
		/* 5.4.1: the packet type, Opcode, Parameter_Total_Length */
		if (r < 4 || b[0] != NG_HCI_CMD_PKT)
			abort();
		answer_one(le16dec(b + 1), answer);
		run(engine);
	}
	run(engine);
}

void
log_vmsg(int prio __unused, const char *fmt, va_list ap)
{
	char b[1024];

	(void)vsnprintf(b, sizeof(b), fmt, ap);
}

void
log_msg(int prio, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	log_vmsg(prio, fmt, ap);
	va_end(ap);
}

static void
count_malloc(const volatile void *p __unused, size_t n __unused)
{
	if (counting)
		live++;
}

static void
count_free(const volatile void *p __unused)
{
	if (counting)
		live--;
}

void
fa_count_start(void)
{
	static bool installed;

	if (!installed) {
		if (__sanitizer_install_malloc_and_free_hooks(count_malloc,
		    count_free) == 0)
			abort();
		installed = true;
	}
	live = 0;
	counting = true;
}

void
fa_count_end(void)
{
	counting = false;
	if (live != 0)
		abort();
}
