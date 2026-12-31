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
 * Releasing what is held when a device drops out (docs/bthid.md,
 * section 6): from the last input report of each report ID, the report
 * that lets go of buttons, keys and movement and leaves positions where
 * they were.  Fields on a vendor's usage page are left alone.
 *
 * The Report Map is parsed with base's libusbhid (D140), which does not
 * check what it reads (K252, K253): every field is checked here before
 * it is touched, and the bits are set here, not by hid_set_data().  A
 * Report Map that libusbhid cannot lay out is refused, and nothing is
 * released for it (D141).
 */
#ifndef _HID_RELEASE_H_
#define	_HID_RELEASE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define	HID_RELEASE_IDS_MAX	63	/* report IDs libusbhid can place */
#define	HID_RELEASE_COUNT_MAX	255	/* variable fields it returns */

/* What a Report Map's input reports look like, as far as needed here. */
struct hid_release_info {
	bool		ids;		/* reports start with a report ID */
	int		ninput;		/* input report IDs, 1 without IDs */
	uint8_t		input[HID_RELEASE_IDS_MAX];	/* those IDs */
};

/*
 * Whether libusbhid may be given the map: no Report Count over 255 and
 * no Report Size over 8192 bits, read unsigned (K252, K518).
 */
bool	hid_map_items_ok(const uint8_t *map, size_t map_len);

/*
 * Checks a Report Map.  0, with info filled in; EINVAL if libusbhid
 * cannot lay it out or a field is impossible; ENOMEM.
 */
int	hid_release_check(const uint8_t *map, size_t map_len,
	    struct hid_release_info *info);

/*
 * From the last input report, [Report ID,] data, as /dev/bthid takes
 * it, makes the release report in out, of the same length.  True if it
 * differs from the last one and so is to be written: a report that held
 * nothing is not.  The map must have passed hid_release_check(), which
 * gave info.
 */
bool	hid_release_report(const uint8_t *map, size_t map_len,
	    const struct hid_release_info *info, const uint8_t *last,
	    size_t len, uint8_t *out);

#endif /* !_HID_RELEASE_H_ */
