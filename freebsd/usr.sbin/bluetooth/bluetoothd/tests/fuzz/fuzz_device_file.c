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
 * A libFuzzer target for the text of the saved device and adapter files
 * (task H2h, D563), device_store.c's parsers in memory.  Input: an
 * octet of mode, then the file.  Mode bit 0 clear: a device file, given
 * to device_store_parse(); set: the adapter file, to
 * device_store_adapter_parse().
 *
 * abort() (a finding) if the parser: returns anything but 0,
 * DEVICE_STORE_DAMAGED or DEVICE_STORE_NEWER; refuses without a reason;
 * changes its result's structure when it refuses; or, for a device,
 * changes its ID, or accepts one that device_store_valid() refuses.
 * And if what it accepts does not come back the same through the
 * formatter: formatted, within DEVICE_STORE_FILE_MAX, then parsed again,
 * it must be the same device or adapter, and format to the same text.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "device_store.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

static int
same_ltk(const struct device_store_ltk *a, const struct device_store_ltk *b)
{

	return (a->have == b->have && memcmp(a->key, b->key,
	    sizeof(a->key)) == 0 && a->size == b->size &&
	    a->authenticated == b->authenticated && a->sc == b->sc &&
	    a->ediv == b->ediv && memcmp(a->rand, b->rand,
	    sizeof(a->rand)) == 0);
}

/* Field by field: the structures' padding is not compared. */
static int
same_device(const struct device_store_device *a,
    const struct device_store_device *b)
{

	return (memcmp(a->id, b->id, sizeof(a->id)) == 0 &&
	    memcmp(a->addr, b->addr, sizeof(a->addr)) == 0 &&
	    a->addr_type == b->addr_type && a->transport == b->transport &&
	    a->last == b->last && a->reconnect == b->reconnect &&
	    a->name_len == b->name_len && a->name_len <= sizeof(a->name) &&
	    memcmp(a->name, b->name, a->name_len) == 0 &&
	    a->alias_len == b->alias_len && a->alias_len <= sizeof(a->alias) &&
	    memcmp(a->alias, b->alias, a->alias_len) == 0 &&
	    strcmp(a->kind, b->kind) == 0 &&
	    strcmp(a->abilities, b->abilities) == 0 &&
	    a->have_hid == b->have_hid && a->hid_vendor == b->hid_vendor &&
	    a->hid_product == b->hid_product &&
	    a->hid_version == b->hid_version &&
	    same_ltk(&a->ltk, &b->ltk) && a->irk.have == b->irk.have &&
	    memcmp(a->irk.key, b->irk.key, sizeof(a->irk.key)) == 0 &&
	    a->link.have == b->link.have &&
	    memcmp(a->link.key, b->link.key, sizeof(a->link.key)) == 0 &&
	    a->link.authenticated == b->link.authenticated &&
	    a->link.sc == b->link.sc);
}

static void
check_result(int r, const char *why)
{

	if (r != 0 && r != DEVICE_STORE_DAMAGED && r != DEVICE_STORE_NEWER)
		abort();
	if (r != 0 && why == NULL)
		abort();	/* refused without a reason for the log */
}

static void
device(const char *buf, size_t len)
{
	static char t1[DEVICE_STORE_FILE_MAX + 1], t2[DEVICE_STORE_FILE_MAX + 1];
	struct device_store_device d, before, again;
	const char *why = NULL;
	int r, n1, n2;

	memset(&d, 0xa5, sizeof(d));
	memset(d.id, 0x3c, sizeof(d.id));
	before = d;
	r = device_store_parse(buf, len, &d, &why);
	check_result(r, why);
	if (r != 0) {
		if (memcmp(&d, &before, sizeof(d)) != 0)
			abort();	/* changed although refused */
		return;
	}
	if (memcmp(d.id, before.id, sizeof(d.id)) != 0)
		abort();	/* the ID is the file's name, not its text */
	if (device_store_valid(&d, NULL) != 0)
		abort();
	n1 = device_store_format(&d, t1, sizeof(t1));
	if (n1 < 0 || n1 > DEVICE_STORE_FILE_MAX)
		abort();	/* read, but could not be saved again */
	memset(&again, 0, sizeof(again));
	memcpy(again.id, d.id, sizeof(again.id));
	why = NULL;
	if (device_store_parse(t1, (size_t)n1, &again, &why) != 0 ||
	    !same_device(&d, &again))
		abort();
	n2 = device_store_format(&again, t2, sizeof(t2));
	if (n2 != n1 || memcmp(t1, t2, (size_t)n1) != 0)
		abort();
}

static void
adapter(const char *buf, size_t len)
{
	static char t1[DEVICE_STORE_FILE_MAX + 1], t2[DEVICE_STORE_FILE_MAX + 1];
	struct device_store_adapter a, before, again;
	const char *why = NULL;
	int r, n1, n2;

	memset(&a, 0xa5, sizeof(a));
	before = a;
	r = device_store_adapter_parse(buf, len, &a, &why);
	check_result(r, why);
	if (r != 0) {
		if (memcmp(&a, &before, sizeof(a)) != 0)
			abort();
		return;
	}
	if (a.name_len > sizeof(a.name) || a.ssp_off > 1)
		abort();
	n1 = device_store_adapter_format(&a, t1, sizeof(t1));
	if (n1 < 0 || n1 > DEVICE_STORE_FILE_MAX)
		abort();
	memset(&again, 0, sizeof(again));
	if (device_store_adapter_parse(t1, (size_t)n1, &again, &why) != 0 ||
	    again.name_len != a.name_len || again.ssp_off != a.ssp_off ||
	    memcmp(again.name, a.name, a.name_len) != 0)
		abort();
	n2 = device_store_adapter_format(&again, t2, sizeof(t2));
	if (n2 != n1 || memcmp(t1, t2, (size_t)n1) != 0)
		abort();
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	char *buf;

	if (size < 1)
		return (0);
	/* A copy of just the file, so a read past its end is seen. */
	if ((buf = malloc(size - 1 == 0 ? 1 : size - 1)) == NULL)
		abort();
	memcpy(buf, data + 1, size - 1);
	if ((data[0] & 1) == 0)
		device(buf, size - 1);
	else
		adapter(buf, size - 1);
	free(buf);
	return (0);
}
