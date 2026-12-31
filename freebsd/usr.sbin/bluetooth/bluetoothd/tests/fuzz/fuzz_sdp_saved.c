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
 * A libFuzzer target for sdp.c's saved HID record, "<id>.sdp" (task
 * H2a, D507).  Input: one octet of mode, then the file.  Mode bit 0
 * set: the FNV-1 at the file's end is made right first, so the input gets
 * past that check to the fields (K510); clear: left as given, so the
 * check itself is tried.  When sdp_hid_restore() takes the file,
 * sdp_hid_save() of the result must give back the same bytes (abort()
 * otherwise: a finding).
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/fnv_hash.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "sdp.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static uint8_t file[SDP_SAVED_MAX + 1], again[SDP_SAVED_MAX];
	struct sdp_hid h;
	size_t n;

	if (size < 1 || size - 1 > sizeof(file))
		return (0);
	/* A copy: restore keeps pointers into it, and it may be changed. */
	n = size - 1;
	memcpy(file, data + 1, n);
	if ((data[0] & 1) != 0 && n >= 4)
		le32enc(file + n - 4, fnv_32_buf(file, n - 4, FNV1_32_INIT));
	if (sdp_hid_restore(file, n, &h) != 0)
		return (0);
	if (sdp_hid_save(&h, again, sizeof(again)) != n ||
	    memcmp(again, file, n) != 0)
		abort();
	return (0);
}
