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
 * A libFuzzer target for the LE side's ATT input (task H2c, D527):
 * a GATT client with HOGP's setup on it, as le_conn.c and le_hid.c make
 * them, fed the fuzzer's input as the device's PDUs.
 *
 * Input: one octet of mode, then PDUs, each a 2-octet big-endian length
 * and its bytes, to gatt_input().  Mode bit 0 set: a PDU whose first
 * octet is 0xFF, no ATT opcode, gets the opcode of the response to the
 * request outstanding, so the input reaches each procedure's parsing.
 * At the input's end the 30 s transaction timer runs out, under the test
 * clock.  abort() (a finding) when: a PDU bluetoothd sends is empty or
 * longer than ATT_MTU; a request is sent while one is outstanding (Vol 3
 * Part F 3.3.2); an Input Report is longer than an ATT value and its
 * Report ID, or for a service index out of range; a Battery Level is
 * over 100.
 */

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

static time_t
f_clock(void)
{

	return (now);
}

static struct {
	struct gatt_client	*gc;
	bool			 outstanding;
	uint8_t			 req;	/* the outstanding request's opcode */
} t;

/* The requests of Part F 3.4.8 that are answered by a response. */
static bool
is_request(uint8_t op)
{

	switch (op) {
	case ATT_EXCHANGE_MTU_REQ:
	case ATT_FIND_INFORMATION_REQ:
	case ATT_FIND_BY_TYPE_VALUE_REQ:
	case ATT_READ_BY_TYPE_REQ:
	case ATT_READ_REQ:
	case ATT_READ_BLOB_REQ:
	case 0x0e:	/* ATT_READ_MULTIPLE_REQ */
	case ATT_READ_BY_GROUP_TYPE_REQ:
	case ATT_WRITE_REQ:
	case 0x16:	/* ATT_PREPARE_WRITE_REQ */
	case 0x18:	/* ATT_EXECUTE_WRITE_REQ */
	case 0x20:	/* ATT_READ_MULTIPLE_VARIABLE_REQ */
		return (true);
	default:
		return (false);
	}
}

/*
 * The responses of Part F 3.4.8, as att.c lists them: any one ends the
 * outstanding request there, a mismatched one as a protocol error.
 */
static bool
is_response(uint8_t op)
{

	switch (op) {
	case ATT_ERROR_RSP:
	case ATT_EXCHANGE_MTU_RSP:
	case ATT_FIND_INFORMATION_RSP:
	case ATT_FIND_BY_TYPE_VALUE_RSP:
	case ATT_READ_BY_TYPE_RSP:
	case ATT_READ_RSP:
	case ATT_READ_BLOB_RSP:
	case ATT_READ_MULTIPLE_RSP:
	case ATT_READ_BY_GROUP_TYPE_RSP:
	case ATT_WRITE_RSP:
	case ATT_PREPARE_WRITE_RSP:
	case ATT_EXECUTE_WRITE_RSP:
	case ATT_READ_MULTIPLE_VARIABLE_RSP:
		return (true);
	default:
		return (false);
	}
}

static int
f_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (len == 0 || len > gatt_mtu(t.gc))
		abort();
	if (is_request(pdu[0])) {
		if (t.outstanding)
			abort();
		t.outstanding = true;
		t.req = pdu[0];
	}
	return (0);
}

static void
f_ready(void *arg __unused, int error __unused)
{
}

static void
f_input(void *arg __unused, int index, const uint8_t *report, size_t len)
{

	if (index < 0 || index >= HOGP_MAX_SERVICES || report == NULL ||
	    len > ATT_MAX_VALUE + 1)
		abort();
}

static void
f_battery(void *arg __unused, int level)
{

	if (level < 0 || level > 100)
		abort();
}

static const struct gatt_ops gops = { f_send, NULL };
static const struct hogp_ops hops = { f_ready, f_input, f_battery };

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static uint8_t pdu[65536];
	struct hogp *h;
	size_t len;
	bool fix;

	if (size < 1)
		return (0);
	fix = (data[0] & 1) != 0;
	data++;
	size--;
	memset(&t, 0, sizeof(t));
	clock_s_fn = f_clock;
	count_start();
	/* As le_conn.c's gatt_link() and le_hid.c's hogp_begin(). */
	if ((t.gc = gatt_new(&gops, NULL, GATT_DEFAULT_MTU, "fuzz",
	    0x0000)) == NULL)
		return (0);
	if ((h = hogp_new(t.gc, &hops, NULL)) == NULL) {
		gatt_free(t.gc);
		return (0);
	}
	(void)hogp_start(h);
	while (size >= 2) {
		len = (size_t)data[0] << 8 | data[1];
		data += 2;
		size -= 2;
		if (len > size)
			len = size;
		memcpy(pdu, data, len);
		data += len;
		size -= len;
		if (fix && len >= 1 && pdu[0] == 0xff && t.outstanding)
			pdu[0] = t.req + 1;
		/* Any response ends the request, as in att.c (3.3.2). */
		if (len >= 1 && len <= ATT_MAX_PDU && t.outstanding &&
		    is_response(pdu[0]))
			t.outstanding = false;
		gatt_input(t.gc, pdu, len);
	}
	now += GATT_TIMEOUT;
	gatt_timeout(t.gc);
	now -= GATT_TIMEOUT;
	hogp_free(h);
	gatt_free(t.gc);
	count_end();
	return (0);
}
