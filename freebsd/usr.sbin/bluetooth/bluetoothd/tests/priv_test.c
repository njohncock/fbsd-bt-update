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
 * Tests of priv.c: docs/casper.md, section 9, tests 1 to 3 (every bad
 * argument refused, unknown commands and keys refused and logged, bad
 * adapter names refused), and the rights of a descriptor from bthid_open,
 * with a file standing in for /dev/bthid.  No Bluetooth socket is opened:
 * every request here is refused before one would be.
 */

#include <sys/types.h>
#include <sys/capsicum.h>
#include <sys/nv.h>
#include <sys/stat.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <dev/hid/bthid.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "priv.h"

static int logged;
static char last_log[200];

static void
test_log(int prio __unused, const char *msg)
{
	logged++;
	strlcpy(last_log, msg, sizeof(last_log));
}

static const uint8_t addr_a[6] = { 1, 2, 3, 4, 5, 6 };
static const uint8_t addr_b[6] = { 6, 5, 4, 3, 2, 1 };
static const uint8_t zero[6];

/* A valid l2cap_connect request for att, which tests then spoil. */
static nvlist_t *
good_connect(void)
{
	nvlist_t *in;

	in = nvlist_create(0);
	nvlist_add_binary(in, "source", addr_a, 6);
	nvlist_add_binary(in, "peer", addr_b, 6);
	nvlist_add_string(in, "peer-type", "le-random");
	nvlist_add_string(in, "channel", "att");
	nvlist_add_bool(in, "encrypted", true);
	return (in);
}

/*
 * Runs cmd on in, expects want, that nothing was returned, and that the
 * refusal was logged when it means a bug or an attack.
 */
static void
expect(const char *what, const char *cmd, nvlist_t *in, int want)
{
	nvlist_t *out;
	int error, before;

	ATF_REQUIRE(in != NULL);
	nvlist_add_string(in, "cmd", cmd);
	out = nvlist_create(0);
	before = logged;
	error = priv_command(cmd, NULL, in, out);
	ATF_CHECK_EQ_MSG(error, want, "%s: got %d, want %d", what, error,
	    want);
	ATF_CHECK_MSG(nvlist_empty(out), "%s: reply not empty", what);
	if (want == EINVAL || want == ENOTCAPABLE)
		ATF_CHECK_MSG(logged == before + 1, "%s: not logged", what);
	nvlist_destroy(out);
	nvlist_destroy(in);
}

/* Test 1: every argument missing, of the wrong type, too long, too short. */
ATF_TC_WITHOUT_HEAD(bad_arguments);
ATF_TC_BODY(bad_arguments, tc)
{
	static const char *keys[] = { "source", "peer", "peer-type",
	    "channel", "encrypted" };
	static const uint8_t seven[7] = { 1, 2, 3, 4, 5, 6, 7 };
	nvlist_t *in;
	size_t i;
	char what[64];

	priv_set_log(test_log);
	for (i = 0; i < nitems(keys); i++) {
		snprintf(what, sizeof(what), "%s missing", keys[i]);
		in = good_connect();
		nvlist_free(in, keys[i]);
		expect(what, "l2cap_connect", in, EINVAL);

		snprintf(what, sizeof(what), "%s as a number", keys[i]);
		in = good_connect();
		nvlist_free(in, keys[i]);
		nvlist_add_number(in, keys[i], 1);
		expect(what, "l2cap_connect", in, EINVAL);

		snprintf(what, sizeof(what), "%s as a list", keys[i]);
		in = good_connect();
		nvlist_free(in, keys[i]);
		nvlist_move_nvlist(in, keys[i], nvlist_create(0));
		expect(what, "l2cap_connect", in, EINVAL);
	}
	for (i = 0; i < 2; i++) {
		const char *k = i == 0 ? "source" : "peer";

		in = good_connect();
		nvlist_free(in, k);
		nvlist_add_binary(in, k, addr_a, 5);
		expect("address too short", "l2cap_connect", in, EINVAL);
		in = good_connect();
		nvlist_free(in, k);
		nvlist_add_binary(in, k, seven, 7);
		expect("address too long", "l2cap_connect", in, EINVAL);
		in = good_connect();
		nvlist_free(in, k);
		nvlist_add_binary(in, k, zero, 6);
		expect("address all zero", "l2cap_connect", in, EINVAL);
	}
	in = good_connect();
	nvlist_free(in, "peer-type");
	nvlist_add_string(in, "peer-type", "le");
	expect("unknown peer-type", "l2cap_connect", in, EINVAL);
	in = good_connect();
	nvlist_free(in, "peer-type");
	nvlist_add_string(in, "peer-type", "");
	expect("empty peer-type", "l2cap_connect", in, EINVAL);
	in = good_connect();
	nvlist_add_number(in, "mtu", 47);
	expect("mtu too small", "l2cap_connect", in, EINVAL);
	in = good_connect();
	nvlist_add_number(in, "mtu", 65536);
	expect("mtu too large", "l2cap_connect", in, EINVAL);
	in = good_connect();
	nvlist_add_string(in, "mtu", "672");
	expect("mtu as a string", "l2cap_connect", in, EINVAL);

	/* adapter_attach and l2cap_listen. */
	expect("adapter missing", "adapter_attach", nvlist_create(0), EINVAL);
	in = nvlist_create(0);
	nvlist_add_binary(in, "adapter", "ubt0", 4);
	expect("adapter as binary", "adapter_attach", in, EINVAL);
	in = nvlist_create(0);
	nvlist_add_string(in, "channel", "att");
	expect("listen without source", "l2cap_listen", in, EINVAL);
	in = nvlist_create(0);
	nvlist_add_binary(in, "source", addr_a, 6);
	expect("listen without channel", "l2cap_listen", in, EINVAL);
	in = nvlist_create(0);
	nvlist_add_binary(in, "source", zero, 6);
	nvlist_add_string(in, "channel", "att");
	expect("listen from zero", "l2cap_listen", in, EINVAL);
}

/* Test 2: unknown command, unknown key, every channel not switched on. */
ATF_TC_WITHOUT_HEAD(not_allowed);
ATF_TC_BODY(not_allowed, tc)
{
	static const char *off[] = { "sdp", "hid-control", "hid-interrupt",
	    "avctp", "avdtp", "ATT", "att ", "", "rfcomm" };
	static const char *cmds[] = { "adapter_list", "bthid_open",
	    "adapter_attach", "l2cap_connect", "l2cap_listen" };
	nvlist_t *in;
	size_t i;

	priv_set_log(test_log);
	expect("unknown command", "adapter_detach", nvlist_create(0),
	    EINVAL);
	expect("empty command", "", nvlist_create(0), EINVAL);
	for (i = 0; i < nitems(cmds); i++) {
		in = nvlist_create(0);
		nvlist_add_string(in, "unknown", "x");
		expect(cmds[i], cmds[i], in, EINVAL);
	}
	ATF_CHECK(strstr(last_log, "unknown key") != NULL);
	in = good_connect();
	nvlist_add_bool(in, "Encrypted", false);
	expect("key in another case", "l2cap_connect", in, EINVAL);

	for (i = 0; i < nitems(off); i++) {
		in = good_connect();
		nvlist_free(in, "channel");
		nvlist_add_string(in, "channel", off[i]);
		expect(off[i], "l2cap_connect", in, ENOTCAPABLE);
	}
	ATF_CHECK(strstr(last_log, "not switched on") != NULL);
	in = good_connect();
	nvlist_free(in, "peer-type");
	nvlist_add_string(in, "peer-type", "classic");
	expect("att over Classic", "l2cap_connect", in, ENOTCAPABLE);
	in = good_connect();
	nvlist_add_number(in, "mtu", 672);
	expect("mtu for att", "l2cap_connect", in, ENOTCAPABLE);
	in = good_connect();
	nvlist_free(in, "channel");
	nvlist_add_string(in, "channel", "smp");
	expect("smp encrypted", "l2cap_connect", in, ENOTCAPABLE);
	in = nvlist_create(0);
	nvlist_add_binary(in, "source", addr_a, 6);
	nvlist_add_string(in, "channel", "hid-control");
	expect("listen", "l2cap_listen", in, ENOTCAPABLE);
}

/* Test 3: adapter names. */
ATF_TC_WITHOUT_HEAD(adapter_names);
ATF_TC_BODY(adapter_names, tc)
{
	static const char *bad[] = { "ubt", "ubt0x", "ubt0:hook", "../ubt0",
	    "ubt123456", "UBT0", "ubt-1", " ubt0", "ubt0 ", "ubt0hci",
	    "ubt0\n", "ub0", "" };
	nvlist_t *in;
	size_t i;

	priv_set_log(test_log);
	for (i = 0; i < nitems(bad); i++) {
		in = nvlist_create(0);
		nvlist_add_string(in, "adapter", bad[i]);
		expect(bad[i], "adapter_attach", in, EINVAL);
	}
	ATF_CHECK(strstr(last_log, "bad adapter name") != NULL);
}

/* The calling side refuses what it cannot express. */
ATF_TC_WITHOUT_HEAD(calls_refuse);
ATF_TC_BODY(calls_refuse, tc)
{
	int s;

	priv_set_log(test_log);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, 3, PRIV_CHANNEL_ATT,
	    true, &s), EINVAL);
	ATF_CHECK_EQ(s, -1);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, PRIV_PEER_LE_PUBLIC,
	    2, true, &s), EINVAL);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, zero, PRIV_PEER_LE_PUBLIC,
	    PRIV_CHANNEL_ATT, true, &s), EINVAL);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, PRIV_PEER_LE_PUBLIC,
	    PRIV_CHANNEL_SMP, true, &s), ENOTCAPABLE);
	ATF_CHECK_EQ(s, -1);
}

/*
 * bthid_open, with a file for /dev/bthid: the descriptor allows read,
 * write, event and the four ioctls, and nothing else.
 */
ATF_TC_WITHOUT_HEAD(bthid_rights);
ATF_TC_BODY(bthid_rights, tc)
{
	static const cap_ioctl_t want[] = { BTHID_GET_INFO, BTHID_CREATE,
	    BTHID_SET_LINK, BTHID_ANSWER };
	cap_ioctl_t got[8];
	cap_rights_t r, allowed;
	ssize_t n;
	size_t i, j;
	int fd, flags;

	priv_set_log(test_log);
	fd = open("bthid", O_RDWR | O_CREAT, 0600);
	ATF_REQUIRE(fd >= 0);
	close(fd);
	priv_bthid_path = "bthid";
	ATF_REQUIRE_EQ(priv_bthid_open(&fd), 0);
	ATF_REQUIRE(fd >= 0);
	ATF_REQUIRE(cap_rights_get(fd, &r) == 0);
	cap_rights_init(&allowed, CAP_READ, CAP_WRITE, CAP_EVENT, CAP_IOCTL);
	ATF_CHECK(cap_rights_contains(&allowed, &r));
	ATF_CHECK(cap_rights_contains(&r, &allowed));
	n = cap_ioctls_get(fd, got, nitems(got));
	ATF_REQUIRE_EQ(n, (ssize_t)nitems(want));
	for (i = 0; i < nitems(want); i++) {
		for (j = 0; j < (size_t)n; j++)
			if (got[j] == want[i])
				break;
		ATF_CHECK_MSG(j < (size_t)n, "ioctl %zu missing", i);
	}
	flags = fcntl(fd, F_GETFD);
	ATF_CHECK(flags != -1 && (flags & FD_CLOEXEC));
	ATF_CHECK_EQ(lseek(fd, 0, SEEK_SET), -1);
	ATF_CHECK_EQ(errno, ENOTCAPABLE);
	close(fd);

	priv_bthid_path = "absent";
	ATF_CHECK_EQ(priv_bthid_open(&fd), ENOENT);
	ATF_CHECK_EQ(fd, -1);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, bad_arguments);
	ATF_TP_ADD_TC(tp, not_allowed);
	ATF_TP_ADD_TC(tp, adapter_names);
	ATF_TP_ADD_TC(tp, calls_refuse);
	ATF_TP_ADD_TC(tp, bthid_rights);
	return (atf_no_error());
}
