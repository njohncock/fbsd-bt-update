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
 * A libFuzzer target for the Report Map readers (task H2b, D521):
 * hid_abilities.c and hid_release.c, with libusbhid's parser built in
 * under the same sanitizers (tools/fuzz.sh).
 *
 * Input: a 2-octet big-endian map length, the map (at most
 * BTHID_MAX_DESCRIPTOR, Classic's limit), then input reports, each a
 * 2-octet length and its bytes (at most RELEASE_MAX, the size hid.c
 * keeps).  The map goes through hid_abilities() and its text, then
 * hid_release_check(); when that takes it, each report hid.c would keep
 * (release_keep()) is turned into its release report.  abort() (a
 * finding) when: the text holds a word not on the list; info.ninput is
 * not 0 to HID_RELEASE_IDS_MAX, or over 1 without report IDs, or an
 * input ID is 0 with them; releasing
 * a release report changes it again, since every bit a release sets
 * depends on the map alone.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hid_abilities.h"
#include "hid_release.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

#define	MAP_MAX		4096	/* BTHID_MAX_DESCRIPTOR */
#define	RELEASE_MAX	512	/* ENGINE_HID_MAX, hid.c's last[].data */

static const char *const words[] = {
	"pointer", "keyboard", "gamepad", "system-keys", "consumer-keys",
	"touch", "pen",
};

static void
check_text(unsigned int ab)
{
	char text[128], *p, *w;
	size_t i;

	if ((ab & ~0x7fU) != 0)
		abort();
	hid_abilities_text(ab, text, sizeof(text));
	for (p = text; (w = strsep(&p, ",")) != NULL;) {
		if (*w == '\0' && ab == 0)
			continue;
		for (i = 0; i < sizeof(words) / sizeof(words[0]); i++)
			if (strcmp(w, words[i]) == 0)
				break;
		if (i == sizeof(words) / sizeof(words[0]))
			abort();
	}
}

/* As hid.c's release_keep(): kept only if its ID is an input ID. */
static bool
kept(const struct hid_release_info *info, const uint8_t *r, size_t len)
{
	uint8_t id;
	int j;

	if (len == 0 || len > RELEASE_MAX)
		return (false);
	id = info->ids ? r[0] : 0;
	for (j = 0; j < info->ninput; j++)
		if (info->input[j] == id)
			return (true);
	return (false);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static uint8_t map[MAP_MAX], last[RELEASE_MAX], out[RELEASE_MAX],
	    again[RELEASE_MAX];
	struct hid_release_info info;
	size_t map_len, len;
	int j;

	if (size < 2)
		return (0);
	map_len = (size_t)data[0] << 8 | data[1];
	data += 2;
	size -= 2;
	if (map_len > size)
		map_len = size;
	if (map_len > MAP_MAX)
		return (0);
	/* Copies, so a read past the end is seen by ASan at its bound. */
	memcpy(map, data, map_len);
	data += map_len;
	size -= map_len;

	check_text(hid_abilities(map, map_len));
	memset(&info, 0, sizeof(info));
	if (hid_release_check(map, map_len, &info) != 0)
		return (0);
	if (info.ninput < 0 || info.ninput > HID_RELEASE_IDS_MAX ||
	    (!info.ids && info.ninput > 1))
		abort();
	for (j = 0; info.ids && j < info.ninput; j++)
		if (info.input[j] == 0)
			abort();

	while (size >= 2) {
		len = (size_t)data[0] << 8 | data[1];
		data += 2;
		size -= 2;
		if (len > size)
			len = size;
		if (kept(&info, data, len)) {
			memcpy(last, data, len);
			if (hid_release_report(map, map_len, &info, last, len,
			    out) &&
			    (hid_release_report(map, map_len, &info, out, len,
			    again) || memcmp(again, out, len) != 0))
				abort();
		}
		data += len;
		size -= len;
	}
	return (0);
}
