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
 * Only one Bluetooth stack runs (roadmap 3.7, D105): bluetoothd does not
 * start while the base stack's daemons, hcsecd and bthidd, are running.
 * They are found in the process list, not by pidfile: hcsecd writes none
 * (K173).
 */

#ifndef _STACK_H_
#define	_STACK_H_

struct kinfo_proc;

/* The first of the base stack's daemons among n processes, or NULL. */
const char	*stack_other_in(const struct kinfo_proc *procs, int n);

/*
 * Reads the process list.  0 if neither runs; EEXIST with *who naming
 * the one found; otherwise errno, the list could not be read.
 */
int		 stack_other(const char **who);

/* The sysctl that only this project's ng_hci has (task F10). */
#define	STACK_MARKER	"net.bluetooth.hci.btupdate"

/*
 * Whether the loaded ng_hci is this project's: 0 if so, ENOENT if it
 * lacks the marker (the base system's), otherwise errno.  *path is set to
 * the file it was loaded from, or "" if that cannot be read.  ng_hci must
 * be loaded already.
 */
int		 stack_ours(char *path, size_t size);

#ifdef STACK_TESTING
extern int	(*stack_sysctl)(const char *, void *, size_t *, const void *,
		    size_t);
#endif

#endif /* !_STACK_H_ */
