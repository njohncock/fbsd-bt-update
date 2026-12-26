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
 * btctl's naming of devices (task E6a, docs/settings.md): an ID as it
 * is; otherwise a name or alias that must be one device's only.
 */

#include <atf-c.h>

#include "match.h"

ATF_TC_WITHOUT_HEAD(ids);
ATF_TC_BODY(ids, tc)
{
	ATF_CHECK(match_is_id("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1"));
	ATF_CHECK(match_is_id("A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1"));
	ATF_CHECK(!match_is_id("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a"));
	ATF_CHECK(!match_is_id("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a"));
	ATF_CHECK(!match_is_id("g1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1"));
	ATF_CHECK(!match_is_id(""));
	ATF_CHECK(!match_is_id("Mouse"));
}

ATF_TC_WITHOUT_HEAD(names);
ATF_TC_BODY(names, tc)
{
	static const struct match_dev d[] = {
		{ "01", "Mouse", NULL },
		{ "02", "Keyboard", "Desk" },
		{ "03", "Thermometer", NULL },
		{ "04", "Thermometer", "Garden" },
	};

	ATF_CHECK_EQ(0, match_device("Mouse", d, 4));
	ATF_CHECK_EQ(1, match_device("Keyboard", d, 4));
	ATF_CHECK_EQ(1, match_device("Desk", d, 4));	/* by alias */
	ATF_CHECK_EQ(3, match_device("Garden", d, 4));
	/* Exactly: no other case, no part. */
	ATF_CHECK_EQ(MATCH_NONE, match_device("mouse", d, 4));
	ATF_CHECK_EQ(MATCH_NONE, match_device("Mous", d, 4));
	ATF_CHECK_EQ(MATCH_NONE, match_device("", d, 4));
	ATF_CHECK_EQ(MATCH_NONE, match_device("Mouse", d, 0));
	/* Two devices of the same name: refused, though one has an alias. */
	ATF_CHECK_EQ(MATCH_SEVERAL, match_device("Thermometer", d, 4));
}

/* One device's alias that is another's name: both match, refused. */
ATF_TC_WITHOUT_HEAD(alias_and_name);
ATF_TC_BODY(alias_and_name, tc)
{
	static const struct match_dev d[] = {
		{ "01", "Mouse", NULL },
		{ "02", "Trackball", "Mouse" },
	};

	ATF_CHECK_EQ(MATCH_SEVERAL, match_device("Mouse", d, 2));
	ATF_CHECK_EQ(1, match_device("Trackball", d, 2));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, ids);
	ATF_TP_ADD_TC(tp, names);
	ATF_TP_ADD_TC(tp, alias_and_name);
	return (atf_no_error());
}
