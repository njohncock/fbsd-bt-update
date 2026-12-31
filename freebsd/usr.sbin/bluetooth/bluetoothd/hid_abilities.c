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
 * Abilities, as hid_abilities.h describes.  Usage pages and usages are
 * those of sys/dev/hid/hid.h; an Application collection is type 1
 * (usr.bin/usbhidctl/usbhid.c:227, as sys/dev/hid/hid.c:929 tests it).
 */

#include <sys/param.h>

#include <dev/usb/usbhid.h>	/* sys/dev/hid/hid.h */

#include <limits.h>
#include <string.h>
#include <usbhid.h>

#include "hid_abilities.h"
#include "hid_release.h"

#define	COLLECTION_APPLICATION	1

static const struct {
	unsigned int	ab;
	const char	*word;
} words[] = {
	{ HID_AB_POINTER, "pointer" },
	{ HID_AB_KEYBOARD, "keyboard" },
	{ HID_AB_GAMEPAD, "gamepad" },
	{ HID_AB_SYSTEM_KEYS, "system-keys" },
	{ HID_AB_CONSUMER_KEYS, "consumer-keys" },
	{ HID_AB_TOUCH, "touch" },
	{ HID_AB_PEN, "pen" },
};

static unsigned int
of_usage(uint32_t usage)
{
	switch (usage) {
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_POINTER):
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_MOUSE):
		return (HID_AB_POINTER);
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_KEYBOARD):
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_KEYPAD):
		return (HID_AB_KEYBOARD);
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_JOYSTICK):
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_GAME_PAD):
		return (HID_AB_GAMEPAD);
	case HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_SYSTEM_CONTROL):
		return (HID_AB_SYSTEM_KEYS);
	case HID_USAGE2(HUP_CONSUMER, HUC_CONTROL):
		return (HID_AB_CONSUMER_KEYS);
	case HID_USAGE2(HUP_DIGITIZERS, HUD_TOUCHSCREEN):
	case HID_USAGE2(HUP_DIGITIZERS, HUD_TOUCHPAD):
		return (HID_AB_TOUCH);
	case HID_USAGE2(HUP_DIGITIZERS, HUD_PEN):
		return (HID_AB_PEN);
	default:
		return (0);
	}
}

unsigned int
hid_abilities(const uint8_t *map, size_t map_len)
{
	report_desc_t d;
	hid_data_t s;
	hid_item_t h;
	unsigned int ab;

	/* Sizes libusbhid would overflow on are not given to it (K518). */
	if (map_len == 0 || map_len > UINT_MAX ||
	    !hid_map_items_ok(map, map_len) || (d = hid_use_report_desc(
	    __DECONST(unsigned char *, map), (unsigned int)map_len)) == NULL)
		return (0);
	ab = 0;
	/*
	 * A collection is returned whatever the kinds asked for, with its
	 * level counted already and the last usage as its own
	 * (parse.c:344 to 350).
	 */
	s = hid_start_parse(d, 1 << hid_input, -1);
	while (hid_get_item(s, &h) > 0)
		if (h.kind == hid_collection && h.collevel == 1 &&
		    h.collection == COLLECTION_APPLICATION)
			ab |= of_usage(h.usage);
	hid_end_parse(s);
	hid_dispose_report_desc(d);
	return (ab);
}

void
hid_abilities_text(unsigned int ab, char *out, size_t size)
{
	size_t i;

	if (size == 0)
		return;
	out[0] = '\0';
	for (i = 0; i < nitems(words); i++) {
		if ((ab & words[i].ab) == 0)
			continue;
		if (out[0] != '\0')
			(void)strlcat(out, ",", size);
		(void)strlcat(out, words[i].word, size);
	}
}

unsigned int
hid_abilities_parse(const char *text)
{
	unsigned int ab;
	size_t i, n;
	const char *p, *e;

	ab = 0;
	for (p = text; *p != '\0'; p = *e == ',' ? e + 1 : e) {
		if ((e = strchr(p, ',')) == NULL)
			e = p + strlen(p);
		n = (size_t)(e - p);
		for (i = 0; i < nitems(words); i++)
			if (strlen(words[i].word) == n &&
			    strncmp(words[i].word, p, n) == 0)
				ab |= words[i].ab;
	}
	return (ab);
}
