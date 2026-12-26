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
 * Naming a device on btctl's command line (task E6a, docs/settings.md):
 * by its ID, or by its name or alias, which must be one device's only.
 */
#ifndef _MATCH_H_
#define	_MATCH_H_

#include <stdbool.h>
#include <stddef.h>

#define	MATCH_ID_LEN	32	/* hexadecimal digits of a device ID */
#define	MATCH_NONE	(-1)
#define	MATCH_SEVERAL	(-2)

struct match_dev {
	const char	*id;
	const char	*name;
	const char	*alias;		/* or NULL */
};

/* Is arg written as a device ID? */
bool	match_is_id(const char *arg);
/*
 * The one device among n whose name or alias is arg, exactly: its index,
 * MATCH_NONE if there is none, MATCH_SEVERAL if more than one.
 */
int	match_device(const char *arg, const struct match_dev *devs, size_t n);

#endif /* !_MATCH_H_ */
