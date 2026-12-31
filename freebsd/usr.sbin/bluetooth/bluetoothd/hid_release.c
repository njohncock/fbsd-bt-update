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
 * Release reports, as hid_release.h describes.  Line numbers are those
 * of base's lib/libusbhid, read in K252 and K253.
 */

#include <sys/types.h>

#include <dev/usb/usbhid.h>	/* HIO_* (sys/dev/hid/hid.h:185) */

#include <errno.h>
#include <limits.h>
#include <string.h>
#include <usbhid.h>

#include "hid_release.h"

/* Bits an input item may span: a whole /dev/bthid report (bthid.h). */
#define	ITEM_BITS_MAX	(8 * 1024)
/* Usage pages from here on are the vendor's: left alone (D142). */
#define	VENDOR_PAGE	0xff00

/*
 * libusbhid returns at most 255 fields of a variable item and then
 * places every later field too early (parse.c:321 to 327, K252 (3)).
 * It cannot say so, so the items are walked here first, as parse.c
 * reads them (268 to 309): a prefix byte 0xfe starts a long item, read
 * as two bytes of data size, low first, then a tag, then the data;
 * otherwise the tag is the top four bits, the type the next two and the
 * size the last two, 3 meaning 4 bytes.  A
 * Report Count, Global (type 1) tag 9 (399 to 401), above 255 refuses
 * the map, whatever kind of item it is for.
 *
 * libusbhid keeps Report Size, Global tag 7, and Report Count masked to
 * the item's width (393 to 401), so only a four-byte one can be negative
 * in its int32_t, and multiplies the two in an int32_t for each field's
 * position (251), which overflows, undefined in C, for a four-byte size
 * no device has (K518).  So a Report Size over ITEM_BITS_MAX, read
 * unsigned as here, refuses the map too, before libusbhid sees it;
 * hid_release_check() would refuse it later anyway.  hid_abilities()
 * calls this first as well.
 */
bool
hid_map_items_ok(const uint8_t *p, size_t len)
{
	size_t i, size;
	uint32_t v;
	unsigned int tag, type, j;

	i = 0;
	while (i < len) {
		if (p[i] == 0xfe) {
			if (len - i < 4)
				return (true);	/* the parser stops there */
			size = p[i + 1] | (size_t)p[i + 2] << 8;
			if (len - i - 4 < size)
				return (true);
			i += 4 + size;
			continue;
		}
		tag = p[i] >> 4;
		type = (p[i] >> 2) & 3;
		size = p[i] & 3;
		if (size == 3)
			size = 4;
		i++;
		if (len - i < size)
			return (true);
		v = 0;
		for (j = 0; j < size; j++)
			v |= (uint32_t)p[i + j] << (8 * j);
		if (type == 1 && tag == 9 && v > HID_RELEASE_COUNT_MAX)
			return (false);
		if (type == 1 && tag == 7 && v > ITEM_BITS_MAX)
			return (false);
		i += size;
	}
	return (true);
}

static bool
has_id(const uint8_t *ids, int n, uint8_t id)
{
	int i;

	for (i = 0; i < n; i++)
		if (ids[i] == id)
			return (true);
	return (false);
}

int
hid_release_check(const uint8_t *map, size_t map_len,
    struct hid_release_info *info)
{
	uint8_t all[HID_RELEASE_IDS_MAX];
	report_desc_t d;
	hid_data_t s;
	hid_item_t h;
	bool zero_input, any_input;
	int nall, error;
	int64_t bits;

	memset(info, 0, sizeof(*info));
	if (map_len == 0 || map_len > UINT_MAX || !hid_map_items_ok(map, map_len))
		return (EINVAL);
	if ((d = hid_use_report_desc(__DECONST(unsigned char *, map),
	    (unsigned int)map_len)) == NULL)
		return (ENOMEM);
	nall = 0;
	zero_input = any_input = false;
	error = 0;
	s = hid_start_parse(d, 1 << hid_input | 1 << hid_output |
	    1 << hid_feature, -1);
	while (error == 0 && hid_get_item(s, &h) > 0) {
		if (h.kind != hid_input && h.kind != hid_output &&
		    h.kind != hid_feature)
			continue;
		/* An ID is one byte in a report (data.c:97). */
		if (h.report_ID < 0 || h.report_ID > UINT8_MAX) {
			error = EINVAL;
			break;
		}
		/* Past 63 IDs libusbhid loses the positions (parse.c:139). */
		if (h.report_ID != 0 &&
		    !has_id(all, nall, (uint8_t)h.report_ID)) {
			if (nall == HID_RELEASE_IDS_MAX) {
				error = EINVAL;
				break;
			}
			all[nall++] = (uint8_t)h.report_ID;
		}
		if (h.kind != hid_input)
			continue;
		any_input = true;
		if (h.report_ID == 0)
			zero_input = true;
		else if (!has_id(info->input, info->ninput,
		    (uint8_t)h.report_ID))
			info->input[info->ninput++] = (uint8_t)h.report_ID;
		/* Sizes and counts are not checked by libusbhid (K252 (2)). */
		bits = (int64_t)h.report_size * h.report_count;
		if (h.report_size < 0 || h.report_count < 0 ||
		    bits > ITEM_BITS_MAX ||
		    ((h.flags & HIO_CONST) == 0 && h.report_size > 32))
			error = EINVAL;
	}
	hid_end_parse(s);
	hid_dispose_report_desc(d);
	if (error != 0)
		return (error);
	/* With IDs, every input report starts with one (bthid.md, 4). */
	if (nall > 0 && zero_input)
		return (EINVAL);
	info->ids = nall > 0;
	if (!info->ids && any_input) {
		info->ninput = 1;
		info->input[0] = 0;
	}
	return (0);
}

/*
 * Sets n bits from bit start to the low bits of v, least significant
 * first, the order hid_get_data() reads them in (data.c:63 to 70).
 */
static void
set_bits(uint8_t *p, size_t start, size_t n, uint32_t v)
{
	size_t i, bit;

	for (i = 0; i < n; i++) {
		bit = start + i;
		if (i < 32 && ((v >> i) & 1) != 0)
			p[bit / 8] |= (uint8_t)(1u << (bit % 8));
		else
			p[bit / 8] &= (uint8_t)~(1u << (bit % 8));
	}
}

/*
 * A value of size bits outside the logical range, for a field with a
 * "no position" state, such as a hat switch: the maximum plus one, or
 * else the minimum minus one.  Signed if either limit is negative, as
 * hid_get_data() takes it (data.c:74).  False if there is none.
 */
static bool
null_value(const hid_item_t *h, uint32_t *v)
{
	int64_t lo, hi, fmin, fmax, c[2];
	int i;

	lo = h->logical_minimum < h->logical_maximum ?
	    h->logical_minimum : h->logical_maximum;
	hi = h->logical_minimum < h->logical_maximum ?
	    h->logical_maximum : h->logical_minimum;
	if (h->logical_minimum < 0 || h->logical_maximum < 0) {
		fmin = -((int64_t)1 << (h->report_size - 1));
		fmax = ((int64_t)1 << (h->report_size - 1)) - 1;
	} else {
		fmin = 0;
		fmax = ((int64_t)1 << h->report_size) - 1;
	}
	c[0] = hi + 1;
	c[1] = lo - 1;
	for (i = 0; i < 2; i++)
		if (c[i] >= fmin && c[i] <= fmax) {
			*v = (uint32_t)c[i];
			return (true);
		}
	return (false);
}

bool
hid_release_report(const uint8_t *map, size_t map_len,
    const struct hid_release_info *info, const uint8_t *last, size_t len,
    uint8_t *out)
{
	report_desc_t d;
	hid_data_t s;
	hid_item_t h;
	size_t base, start, n;
	uint32_t v;
	int id;

	if (len == 0 || (info->ids && len < 2))
		return (false);
	memcpy(out, last, len);
	id = info->ids ? last[0] : 0;
	base = info->ids ? 8 : 0;
	if (map_len > UINT_MAX || (d = hid_use_report_desc(
	    __DECONST(unsigned char *, map), (unsigned int)map_len)) == NULL)
		return (false);
	s = hid_start_parse(d, 1 << hid_input, id);
	while (hid_get_item(s, &h) > 0) {
		if (h.kind != hid_input || (h.flags & HIO_CONST) != 0 ||
		    h.report_size < 1 || h.report_size > 32 ||
		    h.report_count < 1)
			continue;
		/*
		 * The field's usage carries its page in the top 16 bits
		 * (parse.c:435); without a usage, the current page.
		 */
		if ((h.usage != 0 ? HID_PAGE(h.usage) :
		    HID_PAGE(h._usage_page)) >= VENDOR_PAGE)
			continue;
		start = base + h.pos;
		n = (size_t)h.report_size * (size_t)h.report_count;
		/* A field the report does not reach is left alone. */
		if (start > 8 * len || n > 8 * len - start)
			continue;
		if ((h.flags & HIO_VARIABLE) == 0)	/* a list of keys */
			set_bits(out, start, n, 0);
		else if ((h.flags & HIO_RELATIVE) != 0)	/* movement */
			set_bits(out, start, n, 0);
		else if ((h.flags & HIO_NULLSTATE) != 0) {
			if (null_value(&h, &v))
				set_bits(out, start, n, v);
		} else if (h.report_size == 1)		/* a button, a key */
			set_bits(out, start, n, 0);
		/* Any other absolute value stays where it was. */
	}
	hid_end_parse(s);
	hid_dispose_report_desc(d);
	return (memcmp(out, last, len) != 0);
}
