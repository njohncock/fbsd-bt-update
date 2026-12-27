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

#include <sys/endian.h>

#include <stdbool.h>
#include <string.h>

#include "ad.h"

/*
 * The AD structures of one report (Vol 3 Part C, section 11), or of an
 * extended inquiry response (section 8, the same form): a length
 * octet, not 0, then the AD type and its data.  A 0 length begins the
 * padding.  Names: AD types 0x09 and 0x08; Appearance: 0x19 (Assigned
 * Numbers).
 */
void
ad_parse(const uint8_t *d, size_t len, struct engine_found *f)
{
	size_t i, n;
	bool complete = false;

	for (i = 0; i < len && d[i] != 0; i += 1 + d[i]) {
		if (i + 1 + d[i] > len)
			break;		/* the rest is malformed */
		n = d[i] - 1u;
		switch (d[i + 1]) {
		case 0x09:
		case 0x08:
			if (complete || n > ENGINE_NAME_MAX)
				break;
			complete = d[i + 1] == 0x09;
			memcpy(f->name, d + i + 2, n);
			f->name_len = (uint8_t)n;
			break;
		case 0x19:
			if (n == 2) {
				f->has_appearance = true;
				f->appearance = le16dec(d + i + 2);
			}
			break;
		}
	}
}
