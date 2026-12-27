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
 * The one clock (clock.c): its real readings, and its test hooks.
 */

#include <atf-c.h>
#include <stdint.h>
#include <time.h>

#include "clock.h"

static uint64_t fake_ms(void) { return (1234567); }
static time_t fake_s(void) { return (4321); }

ATF_TC_WITHOUT_HEAD(real);
ATF_TC_BODY(real, tc)
{
	struct timespec ts;
	uint64_t ms1, ms2;
	time_t s;

	ms1 = clock_ms();
	s = clock_s();
	ms2 = clock_ms();
	ATF_REQUIRE(ms2 >= ms1);
	/* The same clock: its seconds lie between the two readings. */
	ATF_CHECK((uint64_t)s >= ms1 / 1000 && (uint64_t)s <= ms2 / 1000);
	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
	ATF_CHECK(ts.tv_sec >= s);
	ATF_CHECK((uint64_t)ts.tv_sec * 1000 + 1000 > ms2);
}

ATF_TC_WITHOUT_HEAD(hooks);
ATF_TC_BODY(hooks, tc)
{

	clock_ms_fn = fake_ms;
	ATF_CHECK_EQ(1234567, clock_ms());
	clock_s_fn = fake_s;
	ATF_CHECK_EQ(4321, clock_s());
	ATF_CHECK_EQ(1234567, clock_ms());	/* each its own */
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, real);
	ATF_TP_ADD_TC(tp, hooks);
	return (atf_no_error());
}
