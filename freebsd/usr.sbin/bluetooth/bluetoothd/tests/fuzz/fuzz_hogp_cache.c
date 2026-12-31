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
 * A libFuzzer target for HOGP's saved discovery cache (task H2c, D527),
 * the .cache file of store.md, given to hogp_start_cached().
 *
 * Input: one octet of mode, then the cache.  Mode bit 0 set: the FNV-1
 * at its end is made right first, so the input gets past that check to
 * the fields, as fuzz_sdp_saved does (K511).  A cached start is not a
 * discovery, so hogp_cache() writes nothing after it (hogp.h) and no
 * round trip is checked; instead, when the cache is taken, what HOGP
 * then says must be within its limits: abort() (a finding) if
 * nservices, which counts every HID Service, kept or not (hogp.c), is
 * not 0 to 255, the one octet the cache has for it, or is fewer than
 * the services kept; if more than HOGP_MAX_SERVICES are kept; if a
 * Report Map is over an ATT value, or missing with a length; if the
 * reports are more than HOGP_MAX_REPORTS; and if a PDU sent does not
 * fit ATT_MTU.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/fnv_hash.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "clock.h"
#include "gatt.h"
#include "hogp.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

/*
 * LeakSanitizer does not run on FreeBSD, so ASan's allocation hooks
 * count what one input leaves allocated, which must be nothing
 * (K530).  Declared here as clang's sanitizer/allocator_interface.h
 * gives it, since that header does not pass -Wstrict-prototypes.
 */
int	__sanitizer_install_malloc_and_free_hooks(
	    void (*)(const volatile void *, size_t),
	    void (*)(const volatile void *));

/*
 * Only this thread's: libFuzzer's own threads allocate meanwhile, and
 * the hooks see every thread.
 */
static _Thread_local long live;
static _Thread_local bool counting;

static void
count_malloc(const volatile void *p __unused, size_t n __unused)
{

	if (counting)
		live++;
}

static void
count_free(const volatile void *p __unused)
{

	if (counting)
		live--;
}

static void
count_start(void)
{
	static bool installed;

	if (!installed) {
		if (__sanitizer_install_malloc_and_free_hooks(count_malloc,
		    count_free) == 0)
			abort();
		installed = true;
	}
	live = 0;
	counting = true;
}

static void
count_end(void)
{

	counting = false;
	if (live != 0)
		abort();
}

static time_t now = 1000;
static struct gatt_client *gc;

static time_t
f_clock(void)
{

	return (now);
}

static int
f_send(void *arg __unused, const uint8_t *pdu __unused, size_t len)
{

	if (len == 0 || len > gatt_mtu(gc))
		abort();
	return (0);
}

static void
f_ready(void *arg __unused, int error __unused)
{
}

static void
f_input(void *arg __unused, int index __unused,
    const uint8_t *report __unused, size_t len __unused)
{
}

static const struct gatt_ops gops = { f_send, NULL };
static const struct hogp_ops hops = { f_ready, f_input, NULL };

static void
check(const struct hogp *h)
{
	const struct hogp_info *info;
	const struct hogp_service *s;
	int i, kept, reports;

	info = hogp_info(h);
	if (info->nservices < 0 || info->nservices > 255)
		abort();
	kept = reports = 0;
	for (i = 0; i < 256; i++) {
		if ((s = hogp_service(h, i)) == NULL)
			continue;
		kept++;
		if (s->report_map_len > ATT_MAX_VALUE ||
		    (s->report_map == NULL && s->report_map_len != 0) ||
		    s->ninput < 0 || s->noutput < 0)
			abort();
		reports += s->ninput + s->noutput;
	}
	if (kept > HOGP_MAX_SERVICES || kept > info->nservices ||
	    reports > HOGP_MAX_REPORTS)
		abort();
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static uint8_t cache[HOGP_CACHE_MAX];
	struct hogp *h;
	size_t n;

	if (size < 1 || size - 1 > sizeof(cache))
		return (0);
	n = size - 1;
	memcpy(cache, data + 1, n);
	if ((data[0] & 1) != 0 && n >= 4)
		le32enc(cache + n - 4, fnv_32_buf(cache, n - 4, FNV1_32_INIT));
	clock_s_fn = f_clock;
	count_start();
	if ((gc = gatt_new(&gops, NULL, GATT_DEFAULT_MTU, "fuzz",
	    0x0000)) == NULL)
		return (0);
	if ((h = hogp_new(gc, &hops, NULL)) == NULL) {
		gatt_free(gc);
		return (0);
	}
	if (hogp_start_cached(h, cache, n) == 0)
		check(h);
	hogp_free(h);
	gatt_free(gc);
	count_end();
	return (0);
}
