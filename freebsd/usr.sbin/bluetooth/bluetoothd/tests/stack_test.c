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


/* Tests of stack.c (task E4a): finding the base stack's daemons. */

#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "stack.h"

static void
proc(struct kinfo_proc *p, const char *comm)
{
	memset(p, 0, sizeof(*p));
	strlcpy(p->ki_comm, comm, sizeof(p->ki_comm));
}

/* A fake process list: found by exact name only. */
ATF_TC_WITHOUT_HEAD(names);
ATF_TC_BODY(names, tc)
{
	struct kinfo_proc p[4];

	proc(&p[0], "init");
	proc(&p[1], "sshd");
	ATF_CHECK(stack_other_in(p, 2) == NULL);
	ATF_CHECK(stack_other_in(p, 0) == NULL);
	proc(&p[2], "bthidd");
	ATF_CHECK_STREQ(stack_other_in(p, 3), "bthidd");
	proc(&p[2], "hcsecd");
	ATF_CHECK_STREQ(stack_other_in(p, 3), "hcsecd");
	/* Near names are not it. */
	proc(&p[2], "hcsecd2");
	proc(&p[3], "bthid");
	ATF_CHECK(stack_other_in(p, 4) == NULL);
	proc(&p[3], "bluetoothd");
	ATF_CHECK(stack_other_in(p, 4) == NULL);
}

/*
 * The real list, read as an ordinary user: this test program is in it
 * and is not taken for the other stack.  Whether hcsecd or bthidd runs
 * on this machine is reported, not required.
 */
ATF_TC_WITHOUT_HEAD(real_list);
ATF_TC_BODY(real_list, tc)
{
	const char *who = NULL;
	int error;

	error = stack_other(&who);
	ATF_REQUIRE_MSG(error == 0 || error == EEXIST, "%s", strerror(error));
	if (error == EEXIST)
		ATF_CHECK(who != NULL);
	else
		ATF_CHECK(who == NULL);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, names);
	ATF_TP_ADD_TC(tp, real_list);
	return (atf_no_error());
}
