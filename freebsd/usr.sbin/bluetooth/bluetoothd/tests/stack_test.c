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
#include <stdio.h>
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

/* What the fake sysctl answers: an errno, or the marker's value. */
static int fake_error, fake_value;
static size_t fake_len;

static int
fake_sysctl(const char *name, void *old, size_t *oldlen, const void *new,
    size_t newlen)
{
	(void)new;
	(void)newlen;
	if (strcmp(name, STACK_MARKER) != 0) {
		errno = EINVAL;
		return (-1);
	}
	if (fake_error != 0) {
		errno = fake_error;
		return (-1);
	}
	if (*oldlen < fake_len) {
		errno = ENOMEM;
		return (-1);
	}
	memcpy(old, &fake_value, fake_len);
	*oldlen = fake_len;
	return (0);
}

/*
 * Task F10: this project's ng_hci has the marker; the base system's has
 * no such sysctl.  Any other failure is passed on as it is.
 */
ATF_TC_WITHOUT_HEAD(marker);
ATF_TC_BODY(marker, tc)
{
	char path[64];

	stack_sysctl = fake_sysctl;
	fake_len = sizeof(int);
	fake_error = 0;
	fake_value = 1;
	ATF_CHECK_EQ(0, stack_ours(path, sizeof(path)));
	fake_value = 2;
	ATF_CHECK_EQ(0, stack_ours(path, sizeof(path)));
	fake_value = 0;
	ATF_CHECK_EQ(ENOENT, stack_ours(path, sizeof(path)));
	fake_value = 1;
	fake_len = 2;		/* not an int: not ours */
	ATF_CHECK_EQ(ENOENT, stack_ours(path, sizeof(path)));
	fake_len = sizeof(int);
	fake_error = ENOENT;	/* the base system's ng_hci */
	ATF_CHECK_EQ(ENOENT, stack_ours(path, sizeof(path)));
	fake_error = EPERM;
	ATF_CHECK_EQ(EPERM, stack_ours(path, sizeof(path)));
	/* The path is always a string, if only an empty one. */
	ATF_CHECK(memchr(path, '\0', sizeof(path)) != NULL);
}

/*
 * The real sysctl, read as an ordinary user: whichever ng_hci is loaded,
 * if any, the answer is 0 or ENOENT, reported rather than required.
 */
ATF_TC_WITHOUT_HEAD(marker_real);
ATF_TC_BODY(marker_real, tc)
{
	char path[1024];
	int e;

	stack_sysctl = sysctlbyname;
	e = stack_ours(path, sizeof(path));
	printf("ng_hci: %s, %s\n", path[0] != '\0' ? path : "(not loaded)",
	    e == 0 ? "this project's" : strerror(e));
	ATF_CHECK(e == 0 || e == ENOENT);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, names);
	ATF_TP_ADD_TC(tp, real_list);
	ATF_TP_ADD_TC(tp, marker);
	ATF_TP_ADD_TC(tp, marker_real);
	return (atf_no_error());
}
