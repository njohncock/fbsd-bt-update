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
#include "hci.h"
#include "log.h"

#define	PUMP_MAX	64

/* As fuzz_gatt.c (K530). */
int	__sanitizer_install_malloc_and_free_hooks(
	    void (*)(const volatile void *, size_t),
	    void (*)(const volatile void *));

static int adapter = -1;
uint64_t fa_now_ms = 5000;
static bool unanswered;

#define	PLANS_MAX	8
static struct plan {
	uint8_t	how, a;
	size_t	len;
	uint8_t	b[FA_RET_MAX];
} plans[PLANS_MAX];
static int nplans;
/* This thread's only: libFuzzer's own threads allocate meanwhile. */
static _Thread_local long live;
static _Thread_local bool counting;
bool fa_counting = true;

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

/* The command's answer, Num_HCI_Command_Packets 1, as answer says. */
static void
answer_one(uint16_t op, const uint8_t *params, size_t plen,
    fa_answer_cb *answer)
{
	struct fa_reply r;
	uint8_t p[4 + FA_RET_MAX];

	memset(&r, 0, sizeof(r));
	r.kind = FA_COMPLETE;
	answer(op, params, plen, &r);
	switch (r.kind) {
	case FA_COMPLETE:
		if (r.len > FA_RET_MAX)
			abort();
		/* 7.7.14: Num_HCI_Command_Packets, Command_Opcode, ... */
		p[0] = 1;
		le16enc(p + 1, op);
		p[3] = r.status;
		memcpy(p + 4, r.ret, r.len);
		fa_event(NG_HCI_EVENT_COMMAND_COMPL, p, 4 + r.len);
		break;
	case FA_STATUS:
		/* 7.7.15: Status, Num_HCI_Command_Packets, Command_Opcode */
		p[0] = r.status;
		p[1] = 1;
		le16enc(p + 2, op);
		fa_event(NG_HCI_EVENT_COMMAND_STATUS, p, 4);
		break;
	case FA_NONE:
		unanswered = true;
		break;
	}
}

void
fa_pump(fa_run_cb *run, void *engine, fa_answer_cb *answer)
{
	uint8_t b[300];
	ssize_t r;
	int n, rounds = 0;

	run(engine);
again:
	for (n = 0; n < PUMP_MAX; n++) {
		r = recv(adapter, b, sizeof(b), 0);
		if (r < 0) {
			if (errno != EAGAIN)
				abort();
			break;
		}
		/* 5.4.1: the packet type, Opcode, Parameter_Total_Length */
		if (r < 4 || b[0] != NG_HCI_CMD_PKT || r != 4 + b[3])
			abort();
		answer_one(le16dec(b + 1), b + 4, b[3], answer);
		run(engine);
	}
	run(engine);
	/* Left unanswered: the command's time runs out (hci.c). */
	if (unanswered && ++rounds < 8) {
		unanswered = false;
		fa_now_ms += HCI_CMD_TIMEOUT_MS + 1;
		run(engine);
		goto again;
	}
	unanswered = false;
}

bool
fa_get(struct fa_in *in, uint8_t *v)
{
	if (in->left == 0)
		return (false);
	*v = *in->p++;
	in->left--;
	return (true);
}

size_t
fa_take(struct fa_in *in, uint8_t *to, size_t max)
{
	size_t n = max < in->left ? max : in->left;

	memcpy(to, in->p, n);
	in->p += n;
	in->left -= n;
	return (n);
}

uint64_t
fa_clock(void)
{
	return (fa_now_ms);
}

void
fa_reset(void)
{
	fa_now_ms = 5000;
	unanswered = false;
	nplans = 0;
}

void
fa_plan(struct fa_in *in)
{
	struct plan *p;
	uint8_t h, v;

	if (!fa_get(in, &h))
		return;
	if (nplans == PLANS_MAX)
		return;
	p = &plans[nplans];
	memset(p, 0, sizeof(*p));
	p->how = h % 7;
	switch (p->how) {
	case 1:
	case 2:
	case 3:
		if (!fa_get(in, &p->a))
			return;
		break;
	case 4:
		if (!fa_get(in, &v))
			return;
		p->len = fa_take(in, p->b, (size_t)(v % 16) + 1);
		break;
	case 5:
		if (!fa_get(in, &v))
			return;
		p->len = fa_take(in, p->b, v % (FA_RET_MAX + 1));
		break;
	}
	nplans++;
}

void
fa_plan_apply(struct fa_reply *r)
{
	struct plan p;

	if (nplans == 0)
		return;
	p = plans[0];
	memmove(&plans[0], &plans[1], --nplans * sizeof(plans[0]));
	switch (p.how) {
	case 1:
		r->status = p.a != 0 ? p.a : 1;
		break;
	case 2:
		r->kind = r->kind == FA_STATUS ? FA_COMPLETE : FA_STATUS;
		r->status = p.a;
		break;
	case 3:
		if (r->len > 0)
			r->len = p.a % r->len;
		break;
	case 4:
		if (r->len + p.len > FA_RET_MAX)
			p.len = FA_RET_MAX - r->len;
		memcpy(r->ret + r->len, p.b, p.len);
		r->len += p.len;
		break;
	case 5:
		memcpy(r->ret, p.b, p.len);
		r->len = p.len;
		break;
	case 6:
		r->kind = FA_NONE;
		break;
	}
}

int
fa_fds(void)
{
	int fd, n = 0;

	for (fd = 0; fd < 512; fd++)
		if (fcntl(fd, F_GETFD) != -1)
			n++;
	return (n);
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
	counting = fa_counting;
}

void
fa_count_end(void)
{
	if (counting && live != 0)
		abort();
	counting = false;
}
