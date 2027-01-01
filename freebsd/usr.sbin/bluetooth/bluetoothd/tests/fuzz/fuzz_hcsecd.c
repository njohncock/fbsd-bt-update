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
 * A libFuzzer target for hcsecd's configuration and key file, as
 * hcsecd_import.c reads them for the import of task G12.  Input: the
 * configuration, an octet 0, then the key file (no 0: configuration
 * only).
 *
 * abort() (a finding) if the result breaks its own rules: more entries
 * than HCSECD_MAX; an entry with address 00:00:00:00:00:00, two with one
 * address, or a name longer than HCSECD_NAME_MAX; a refused configuration
 * that still gives entries or counts; or a second parse of the same
 * input giving a different result.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hcsecd_import.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

static struct hcsecd_result r1, r2;

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static const uint8_t none[6];
	const uint8_t *z;
	const char *conf = (const char *)data, *keys = NULL;
	size_t clen = size, klen = 0, i, j;

	if ((z = memchr(data, 0, size)) != NULL) {
		clen = (size_t)(z - data);
		keys = (const char *)z + 1;
		klen = size - clen - 1;
	}
	hcsecd_parse(conf, clen, keys, klen, &r1);
	if (r1.n > HCSECD_MAX)
		abort();
	if (r1.conf_bad && (r1.n != 0 || r1.no_addr != 0 || r1.dup != 0 ||
	    r1.bad_key != 0 || r1.too_many != 0 || r1.example != 0 ||
	    r1.keys_bad != 0 ||
	    r1.keys_unknown != 0))
		abort();
	for (i = 0; i < r1.n; i++) {
		if (memcmp(r1.e[i].addr, none, 6) == 0 ||
		    r1.e[i].name_len > HCSECD_NAME_MAX)
			abort();
		for (j = i + 1; j < r1.n; j++)
			if (memcmp(r1.e[i].addr, r1.e[j].addr, 6) == 0)
				abort();
	}
	hcsecd_parse(conf, clen, keys, klen, &r2);
	if (r1.n != r2.n || r1.conf_bad != r2.conf_bad ||
	    r1.keys_bad != r2.keys_bad || r1.keys_unknown != r2.keys_unknown)
		abort();
	for (i = 0; i < r1.n; i++)
		if (memcmp(r1.e[i].addr, r2.e[i].addr, 6) != 0 ||
		    r1.e[i].name_len != r2.e[i].name_len ||
		    memcmp(r1.e[i].name, r2.e[i].name, r1.e[i].name_len) != 0 ||
		    r1.e[i].has_key != r2.e[i].has_key ||
		    r1.e[i].has_pin != r2.e[i].has_pin ||
		    (r1.e[i].has_key && memcmp(r1.e[i].key, r2.e[i].key,
		    HCSECD_KEY_SIZE) != 0))
			abort();
	return (0);
}
