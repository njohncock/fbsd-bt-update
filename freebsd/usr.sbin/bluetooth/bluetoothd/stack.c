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


/* The other stack: see stack.h. */

#include <sys/param.h>
#include <sys/linker.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include <errno.h>
#include <libutil.h>
#include <stdlib.h>
#include <string.h>

#include "stack.h"

#ifdef STACK_TESTING
int (*stack_sysctl)(const char *, void *, size_t *, const void *, size_t) =
    sysctlbyname;
#define	SYSCTL	stack_sysctl
#else
#define	SYSCTL	sysctlbyname
#endif

static const char *const others[] = { "hcsecd", "bthidd" };

const char *
stack_other_in(const struct kinfo_proc *procs, int n)
{
	size_t j;
	int i;

	for (i = 0; i < n; i++)
		for (j = 0; j < sizeof(others) / sizeof(others[0]); j++)
			if (strcmp(procs[i].ki_comm, others[j]) == 0)
				return (others[j]);
	return (NULL);
}

int
stack_other(const char **who)
{
	struct kinfo_proc *procs;
	int n;

	if ((procs = kinfo_getallproc(&n)) == NULL)
		return (errno != 0 ? errno : ENOMEM);
	*who = stack_other_in(procs, n);
	free(procs);
	return (*who != NULL ? EEXIST : 0);
}

int
stack_ours(char *path, size_t size)
{
	struct kld_file_stat st;
	size_t len;
	int fid, v;

	if (size > 0)
		path[0] = '\0';
	if ((fid = kldfind("ng_hci.ko")) != -1) {
		st.version = sizeof(st);
		if (kldstat(fid, &st) == 0)
			strlcpy(path, st.pathname, size);
	}
	len = sizeof(v);
	if (SYSCTL(STACK_MARKER, &v, &len, NULL, 0) == -1)
		return (errno == ENOENT ? ENOENT : errno);
	return (len == sizeof(v) && v >= 1 ? 0 : ENOENT);
}
