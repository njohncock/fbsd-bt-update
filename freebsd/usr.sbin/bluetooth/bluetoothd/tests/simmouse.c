/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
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
 * The database of a typical LE mouse, on simdev.c: GAP, GATT, Device
 * Information, a HID Service and Battery.  Moved here from hogp_test.c so
 * that the engine's tests use it too.
 */

#include <sys/param.h>
#include <string.h>

#include "gatt.h"
#include "hogp.h"
#include "simdev.h"
#include "simmouse.h"

/* Handles in the mouse database */
uint16_t h_report[5], h_cccd[5], h_ref[5], h_boot, h_boot_cccd;
uint16_t h_map;
uint8_t map[189];

/* A Report characteristic with a CCC (if input) and a Report Reference */
int
simmouse_report(int i, uint8_t props, uint8_t id, uint8_t type)
{
	uint8_t ref[2] = { id, type };

	h_report[i] = simdev_characteristic(props, 0x2a4d, NULL,
	    "\0\0\0\0\0\0\0", 7)->handle;
	if (type == HOGP_REPORT_INPUT) {
		struct sattr *a = simdev_add(GATT_UUID_CCC, "\0\0", 2);

		a->writable = 1;
		h_cccd[i] = a->handle;
	}
	h_ref[i] = simdev_add(0x2908, ref, 2)->handle;
	return (h_report[i]);
}

void
simmouse_hid_service(int with_boot)
{
	struct sattr *svc, *a;
	size_t i;

	svc = simdev_service("\x12\x18", 2);
	a = simdev_characteristic(GATT_PROP_READ | GATT_PROP_WRITE_NO_RSP,
	    0x2a4e, NULL, "\x01", 1);
	a->writable = 1;
	/* As on the mouse: IDs 2, 1, 3, 4 in, 2 out */
	simmouse_report(0, GATT_PROP_READ | GATT_PROP_NOTIFY, 2,
	    HOGP_REPORT_INPUT);
	simmouse_report(1, GATT_PROP_READ | GATT_PROP_WRITE | GATT_PROP_NOTIFY,
	    1, HOGP_REPORT_INPUT);
	simmouse_report(2, GATT_PROP_READ | GATT_PROP_NOTIFY, 3,
	    HOGP_REPORT_INPUT);
	simmouse_report(3, GATT_PROP_READ | GATT_PROP_NOTIFY, 4,
	    HOGP_REPORT_INPUT);
	simmouse_report(4, GATT_PROP_READ | GATT_PROP_WRITE |
	    GATT_PROP_WRITE_NO_RSP, 2, HOGP_REPORT_OUTPUT);
	S.db[h_report[4] - 1].writable = 1;
	for (i = 0; i < sizeof(map); i++)
		map[i] = (uint8_t)(i * 7);
	h_map = simdev_characteristic(GATT_PROP_READ, 0x2a4b, NULL, map,
	    sizeof(map))->handle;
	if (with_boot) {
		h_boot = simdev_characteristic(GATT_PROP_READ |
		    GATT_PROP_WRITE | GATT_PROP_NOTIFY, 0x2a33, NULL,
		    "\0\0\0\0\0\0\0\0", 8)->handle;
		a = simdev_add(GATT_UUID_CCC, "\x01\x00", 2);
		a->writable = 1;
		h_boot_cccd = a->handle;
	}
	simdev_characteristic(GATT_PROP_READ, 0x2a4a, NULL, "\x01\x01\x00\x03",
	    4);
	simdev_end_service(svc);
}

void
simmouse(void)
{
	struct sattr *svc;

	simdev_reset();
	svc = simdev_service("\x00\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a00, NULL, "LE Mouse", 8);
	simdev_characteristic(GATT_PROP_READ, 0x2a01, NULL, "\xc2\x03", 2);
	simdev_end_service(svc);
	svc = simdev_service("\x01\x18", 2);
	simdev_characteristic(GATT_PROP_INDICATE, 0x2a05, NULL, "\0\0\0\0", 4);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_end_service(svc);
	svc = simdev_service("\x0a\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a29, NULL, "YiChip", 6);
	simdev_characteristic(GATT_PROP_READ, 0x2a50, NULL,
	    "\x02\x35\x12\x22\xaa\x01\x00", 7);
	simdev_end_service(svc);
	simmouse_hid_service(1);
	/* Battery, with the HID Control Point inside it, as on the mouse */
	svc = simdev_service("\x0f\x18", 2);
	simdev_characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY, 0x2a19, NULL,
	    "\x55", 1)->read_error = 0x0a;
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_characteristic(GATT_PROP_WRITE_NO_RSP, 0x2a4c, NULL, "\0", 1);
	simdev_end_service(svc);
}

