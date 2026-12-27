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
 * The queue of evq.c: order, growth, drops only of droppable items past
 * the limit, every slot it leaves wiped, and no memory (evq.h).
 */

#include <sys/types.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "evq.h"

struct item {
	uint32_t	n;
	uint8_t		fill[60];	/* a key's worth, and more */
};

static struct item
mk(uint32_t n)
{
	struct item it;

	memset(&it, (int)(n & 0xff) | 0x80, sizeof(it));
	it.n = n;
	return (it);
}

static bool
is_zero(const void *p, size_t len)
{
	const uint8_t *b = p;

	while (len-- > 0)
		if (*b++ != 0)
			return (false);
	return (true);
}

/* No memory, from the call given on. */
static int fail_from, ncalls;

static void *
fake_calloc(size_t n, size_t size)
{
	if (++ncalls >= fail_from && fail_from != 0)
		return (NULL);
	return (calloc(n, size));
}

/* First in, first out, through several growths. */
ATF_TC_WITHOUT_HEAD(order);
ATF_TC_BODY(order, tc)
{
	struct evq q;
	struct item it, got;
	uint32_t i, next = 0;

	evq_init(&q, sizeof(struct item), 0);
	ATF_CHECK_EQ(0, evq_len(&q));
	ATF_CHECK(!evq_pop(&q, &got));
	for (i = 1; i <= 100; i++) {
		it = mk(i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, false));
	}
	ATF_CHECK_EQ(100, evq_len(&q));
	ATF_CHECK(q.cap >= 100);
	for (i = 1; i <= 100; i++) {
		ATF_REQUIRE(evq_pop(&q, &got));
		it = mk(i);
		ATF_CHECK_MSG(memcmp(&it, &got, sizeof(it)) == 0, "item %u", i);
	}
	ATF_CHECK(!evq_pop(&q, &got));
	ATF_CHECK_EQ(0, evq_len(&q));
	/* Two in, one out, then the rest: the order is kept. */
	for (i = 0; i < 50; i++) {
		it = mk(2 * i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, false));
		it = mk(2 * i + 1);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, false));
		ATF_REQUIRE(evq_pop(&q, &got));
		ATF_CHECK_EQ(next++, got.n);
	}
	while (evq_pop(&q, &got))
		ATF_CHECK_EQ(next++, got.n);
	ATF_CHECK_EQ(100, next);
	evq_free(&q);
	ATF_CHECK(q.v == NULL);
	ATF_CHECK_EQ(0, evq_len(&q));
	ATF_CHECK_EQ(sizeof(struct item), q.size);	/* usable again */
}

/* Every slot an item leaves is zero; clear wipes what was waiting. */
ATF_TC_WITHOUT_HEAD(wiped);
ATF_TC_BODY(wiped, tc)
{
	struct evq q;
	struct item it, got;
	uint8_t *v;
	uint32_t i;

	evq_init(&q, sizeof(struct item), 0);
	for (i = 1; i <= 20; i++) {
		it = mk(i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, false));
	}
	v = q.v;
	for (i = 1; i <= 20; i++) {
		ATF_REQUIRE(evq_pop(&q, &got));
		ATF_CHECK_MSG(is_zero(v + q.n * q.size,
		    (q.cap - q.n) * q.size), "after pop %u", i);
	}
	for (i = 1; i <= 5; i++) {
		it = mk(i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, false));
	}
	evq_clear(&q);
	ATF_CHECK_EQ(0, evq_len(&q));
	ATF_CHECK(is_zero(q.v, q.cap * q.size));
	evq_free(&q);
}

/* Past the limit only droppable items are dropped; others still grow. */
ATF_TC_WITHOUT_HEAD(limit);
ATF_TC_BODY(limit, tc)
{
	struct evq q;
	struct item it, got;
	uint32_t i;

	evq_init(&q, sizeof(struct item), 32);
	for (i = 1; i <= 32; i++) {
		it = mk(i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, true));
	}
	it = mk(33);
	ATF_CHECK_EQ(ENOBUFS, evq_push(&q, &it, true));
	ATF_CHECK_EQ(32, evq_len(&q));
	it = mk(34);
	ATF_CHECK_EQ(0, evq_push(&q, &it, false));	/* never dropped */
	ATF_CHECK_EQ(33, evq_len(&q));
	it = mk(35);
	ATF_CHECK_EQ(0, evq_push(&q, &it, true));	/* room again */
	for (i = 1; i <= 32; i++)
		ATF_REQUIRE(evq_pop(&q, &got));
	ATF_REQUIRE(evq_pop(&q, &got));
	ATF_CHECK_EQ(34, got.n);
	ATF_REQUIRE(evq_pop(&q, &got));
	ATF_CHECK_EQ(35, got.n);
	evq_free(&q);
	/* No limit: droppable items are kept too. */
	evq_init(&q, sizeof(struct item), 0);
	for (i = 1; i <= 300; i++) {
		it = mk(i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, true));
	}
	evq_free(&q);
}

/* No memory: the item is not queued, and those waiting are kept. */
ATF_TC_WITHOUT_HEAD(no_memory);
ATF_TC_BODY(no_memory, tc)
{
	struct evq q;
	struct item it, got;
	uint32_t i;

	evq_calloc = fake_calloc;
	ncalls = 0;
	fail_from = 1;
	evq_init(&q, sizeof(struct item), 0);
	it = mk(1);
	ATF_CHECK_EQ(ENOMEM, evq_push(&q, &it, false));
	ATF_CHECK_EQ(0, evq_len(&q));
	ncalls = 0;
	fail_from = 2;		/* the first array, not the second */
	for (i = 1; i <= 16; i++) {
		it = mk(i);
		ATF_REQUIRE_EQ(0, evq_push(&q, &it, false));
	}
	it = mk(17);
	ATF_CHECK_EQ(ENOMEM, evq_push(&q, &it, true));
	ATF_CHECK_EQ(16, evq_len(&q));
	for (i = 1; i <= 16; i++) {
		ATF_REQUIRE(evq_pop(&q, &got));
		ATF_CHECK_EQ(i, got.n);
	}
	evq_free(&q);
	evq_calloc = calloc;
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, order);
	ATF_TP_ADD_TC(tp, wiped);
	ATF_TP_ADD_TC(tp, limit);
	ATF_TP_ADD_TC(tp, no_memory);
	return (atf_no_error());
}
