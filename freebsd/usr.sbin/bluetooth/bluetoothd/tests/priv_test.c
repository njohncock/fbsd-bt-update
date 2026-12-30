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
 *
 * Then the same through bluetoothd.casper, a separate process (task E1):
 * the service survives every bad request, descriptors keep their rights
 * on the way, either side ending ends the other (test 6), and many calls,
 * half of them failing, leave no descriptors behind (test 7).
 */

#include <sys/types.h>
#include <sys/capsicum.h>
#include <sys/nv.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/wait.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <dev/hid/bthid.h>
#include <errno.h>
#include <fcntl.h>
#include <libcasper.h>
#include <libutil.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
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
	expect("id: adapter missing", "adapter_id", nvlist_create(0), EINVAL);
	in = nvlist_create(0);
	nvlist_add_number(in, "adapter", 0);
	expect("id: adapter as number", "adapter_id", in, EINVAL);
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
	static const char *off[] = { "avctp", "avdtp", "ATT", "att ", "",
	    "rfcomm", "SDP", "hid", "hid-control ", "hid_interrupt" };
	static const char *classic[] = { "sdp", "hid-control",
	    "hid-interrupt" };
	static const char *fixed[] = { "att", "smp", "sdp" };
	static const char *cmds[] = { "adapter_list", "bthid_open",
	    "adapter_attach", "adapter_id", "l2cap_connect", "l2cap_listen" };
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
	/* The Classic channels: Classic only, never "encrypted" (K56). */
	for (i = 0; i < nitems(classic); i++) {
		in = good_connect();
		nvlist_free(in, "channel");
		nvlist_add_string(in, "channel", classic[i]);
		nvlist_free(in, "encrypted");
		nvlist_add_bool(in, "encrypted", false);
		expect(classic[i], "l2cap_connect", in, ENOTCAPABLE);
		ATF_CHECK(strstr(last_log, "Classic only") != NULL);
		in = good_connect();
		nvlist_free(in, "channel");
		nvlist_add_string(in, "channel", classic[i]);
		nvlist_free(in, "peer-type");
		nvlist_add_string(in, "peer-type", "le-public");
		nvlist_free(in, "encrypted");
		nvlist_add_bool(in, "encrypted", false);
		expect(classic[i], "l2cap_connect", in, ENOTCAPABLE);
		in = good_connect();
		nvlist_free(in, "channel");
		nvlist_add_string(in, "channel", classic[i]);
		nvlist_free(in, "peer-type");
		nvlist_add_string(in, "peer-type", "classic");
		nvlist_free(in, "encrypted");
		nvlist_add_bool(in, "encrypted", true);
		expect(classic[i], "l2cap_connect", in, ENOTCAPABLE);
		ATF_CHECK(strstr(last_log, "no effect") != NULL);
		in = good_connect();
		nvlist_free(in, "channel");
		nvlist_add_string(in, "channel", classic[i]);
		nvlist_free(in, "peer-type");
		nvlist_add_string(in, "peer-type", "classic");
		nvlist_free(in, "encrypted");
		nvlist_add_bool(in, "encrypted", false);
		nvlist_add_number(in, "mtu", 47);
		expect(classic[i], "l2cap_connect", in, EINVAL);
		in = good_connect();
		nvlist_free(in, "channel");
		nvlist_add_string(in, "channel", classic[i]);
		nvlist_free(in, "peer-type");
		nvlist_add_string(in, "peer-type", "classic");
		nvlist_free(in, "encrypted");
		nvlist_add_bool(in, "encrypted", false);
		nvlist_add_number(in, "mtu", 65536);
		expect(classic[i], "l2cap_connect", in, EINVAL);
	}
	/* Listening: only the HID channels (G7c) */
	for (i = 0; i < nitems(off); i++) {
		in = nvlist_create(0);
		nvlist_add_binary(in, "source", addr_a, 6);
		nvlist_add_string(in, "channel", off[i]);
		expect(off[i], "l2cap_listen", in, ENOTCAPABLE);
	}
	for (i = 0; i < nitems(fixed); i++) {
		in = nvlist_create(0);
		nvlist_add_binary(in, "source", addr_a, 6);
		nvlist_add_string(in, "channel", fixed[i]);
		expect(fixed[i], "l2cap_listen", in, ENOTCAPABLE);
	}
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
		in = nvlist_create(0);
		nvlist_add_string(in, "adapter", bad[i]);
		expect(bad[i], "adapter_id", in, EINVAL);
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
	    5, true, &s), EINVAL);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, PRIV_PEER_LE_PUBLIC,
	    -1, false, &s), EINVAL);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, PRIV_PEER_LE_PUBLIC,
	    PRIV_CHANNEL_HID_CONTROL, false, &s), ENOTCAPABLE);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, PRIV_PEER_CLASSIC,
	    PRIV_CHANNEL_SDP, true, &s), ENOTCAPABLE);
	ATF_CHECK_EQ(priv_l2cap_connect(addr_a, addr_b, PRIV_PEER_CLASSIC,
	    PRIV_CHANNEL_ATT, false, &s), ENOTCAPABLE);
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

/*
 * The tests below go through bluetoothd.casper.  The service is forked by
 * priv_init() and keeps what this process had then, so the path that
 * stands in for /dev/bthid is set first, as an absolute one.
 */
static char bthid_file[PATH_MAX];

static void
start_service(void)
{
	cap_channel_t *casper;
	char cwd[PATH_MAX];
	int fd;

	ATF_REQUIRE(getcwd(cwd, sizeof(cwd)) != NULL);
	snprintf(bthid_file, sizeof(bthid_file), "%s/bthid", cwd);
	fd = open(bthid_file, O_RDWR | O_CREAT, 0600);
	ATF_REQUIRE(fd >= 0);
	close(fd);
	priv_bthid_path = bthid_file;
	ATF_REQUIRE((casper = cap_init()) != NULL);
	ATF_REQUIRE_EQ(priv_init(casper), 0);
	cap_close(casper);
	ATF_REQUIRE(priv_separate());
	ATF_REQUIRE(priv_alive());
}

/* The service's process ID, from its test-only command. */
static pid_t
service_pid(void)
{
	nvlist_t *in, *out;
	pid_t pid;

	in = nvlist_create(0);
	nvlist_add_string(in, "cmd", "test_pid");
	ATF_REQUIRE_EQ(priv_test_xfer(in, &out), 0);
	ATF_REQUIRE(nvlist_exists_number(out, "pid"));
	pid = (pid_t)nvlist_get_number(out, "pid");
	nvlist_destroy(out);
	return (pid);
}

/* Sends cmd with in through the service and returns its error. */
static int
through(const char *cmd, nvlist_t *in)
{
	nvlist_t *out;
	int error;

	nvlist_add_string(in, "cmd", cmd);
	error = priv_test_xfer(in, &out);
	if (out != NULL) {
		ATF_CHECK_MSG(!nvlist_exists_descriptor(out, "socket") &&
		    !nvlist_exists_descriptor(out, "hid") &&
		    !nvlist_exists_descriptor(out, "hci"),
		    "%s: a descriptor came back", cmd);
		nvlist_destroy(out);
	}
	return (error);
}

/* Gone, or a zombie waiting for its parent: either way it has ended. */
static bool
ended(pid_t pid)
{
	struct kinfo_proc *kp;
	bool gone;

	if ((kp = kinfo_getproc(pid)) == NULL)
		return (true);
	gone = kp->ki_stat == SZOMB;
	free(kp);
	return (gone);
}

static bool
ends_within(pid_t pid, int seconds)
{
	struct timespec ts = { 0, 50 * 1000 * 1000 };
	int i;

	for (i = 0; i < seconds * 20; i++) {
		if (ended(pid))
			return (true);
		nanosleep(&ts, NULL);
	}
	return (false);
}

static int
count_fds(pid_t pid)
{
	struct kinfo_file *kf;
	int n;

	kf = kinfo_getfile(pid, &n);
	ATF_REQUIRE_MSG(kf != NULL, "kinfo_getfile(%d)", (int)pid);
	free(kf);
	return (n);
}

/* The calls go to another process, which keeps running. */
ATF_TC_WITHOUT_HEAD(service_separate);
ATF_TC_BODY(service_separate, tc)
{
	cap_channel_t *casper;
	pid_t pid;

	start_service();
	pid = service_pid();
	ATF_CHECK(pid != getpid());
	ATF_CHECK(!ended(pid));
	ATF_REQUIRE((casper = cap_init()) != NULL);
	ATF_CHECK_EQ(priv_init(casper), EALREADY);
	cap_close(casper);
	ATF_CHECK_EQ(priv_init(NULL), 0);
	ATF_CHECK_EQ(service_pid(), pid);
}

/* Tests 1 to 3 through the service: every refusal, and it survives. */
ATF_TC_WITHOUT_HEAD(service_survives);
ATF_TC_BODY(service_survives, tc)
{
	static const char *names[] = { "ubt", "ubt0:hook", "../ubt0", "" };
	nvlist_t *in;
	pid_t pid;
	size_t i;

	start_service();
	pid = service_pid();

	in = good_connect();
	nvlist_free(in, "source");
	ATF_CHECK_EQ(through("l2cap_connect", in), EINVAL);
	in = good_connect();
	nvlist_free(in, "peer");
	nvlist_add_binary(in, "peer", zero, 6);
	ATF_CHECK_EQ(through("l2cap_connect", in), EINVAL);
	in = good_connect();
	nvlist_free(in, "encrypted");
	nvlist_add_number(in, "encrypted", 1);
	ATF_CHECK_EQ(through("l2cap_connect", in), EINVAL);
	in = good_connect();
	nvlist_move_nvlist(in, "nested", nvlist_create(0));
	ATF_CHECK_EQ(through("l2cap_connect", in), EINVAL);
	in = good_connect();
	nvlist_free(in, "channel");
	nvlist_add_string(in, "channel", "avctp");
	ATF_CHECK_EQ(through("l2cap_connect", in), ENOTCAPABLE);
	in = good_connect();
	nvlist_free(in, "channel");
	nvlist_add_string(in, "channel", "hid-interrupt");
	ATF_CHECK_EQ(through("l2cap_connect", in), ENOTCAPABLE);
	in = good_connect();
	nvlist_free(in, "channel");
	nvlist_add_string(in, "channel", "smp");
	ATF_CHECK_EQ(through("l2cap_connect", in), ENOTCAPABLE);
	in = nvlist_create(0);
	nvlist_add_binary(in, "source", addr_a, 6);
	nvlist_add_string(in, "channel", "sdp");
	ATF_CHECK_EQ(through("l2cap_listen", in), ENOTCAPABLE);
	ATF_CHECK_EQ(through("adapter_detach", nvlist_create(0)), EINVAL);
	ATF_CHECK_EQ(through("", nvlist_create(0)), EINVAL);
	in = nvlist_create(0);
	nvlist_add_string(in, "unknown", "x");
	ATF_CHECK_EQ(through("bthid_open", in), EINVAL);
	for (i = 0; i < nitems(names); i++) {
		in = nvlist_create(0);
		nvlist_add_string(in, "adapter", names[i]);
		ATF_CHECK_EQ(through("adapter_attach", in), EINVAL);
		in = nvlist_create(0);
		nvlist_add_string(in, "adapter", names[i]);
		ATF_CHECK_EQ(through("adapter_id", in), EINVAL);
	}
	/* libcasper's own commands: no limit function, so no limits. */
	in = nvlist_create(0);
	nvlist_move_nvlist(in, "limits", nvlist_create(0));
	ATF_CHECK_EQ(through("limit_set", in), EOPNOTSUPP);

	ATF_CHECK(priv_alive());
	ATF_CHECK_EQ(service_pid(), pid);
}

/* bthid_open through the service: the rights survive the passing. */
ATF_TC_WITHOUT_HEAD(service_bthid_rights);
ATF_TC_BODY(service_bthid_rights, tc)
{
	cap_rights_t r, allowed;
	int fd;

	start_service();
	ATF_REQUIRE_EQ(priv_bthid_open(&fd), 0);
	ATF_REQUIRE(fd >= 0);
	ATF_REQUIRE(cap_rights_get(fd, &r) == 0);
	cap_rights_init(&allowed, CAP_READ, CAP_WRITE, CAP_EVENT, CAP_IOCTL);
	ATF_CHECK(cap_rights_contains(&allowed, &r));
	ATF_CHECK(cap_rights_contains(&r, &allowed));
	ATF_CHECK_EQ(cap_ioctls_get(fd, NULL, 0), 4);
	ATF_CHECK_EQ(lseek(fd, 0, SEEK_SET), -1);
	ATF_CHECK_EQ(errno, ENOTCAPABLE);
	close(fd);
}

/* Test 6, one way: the service is killed; every call then fails. */
ATF_TC_WITHOUT_HEAD(service_killed);
ATF_TC_BODY(service_killed, tc)
{
	pid_t pid;
	int fd, before;

	start_service();
	priv_set_log(test_log);
	pid = service_pid();
	ATF_REQUIRE_EQ(kill(pid, SIGKILL), 0);
	ATF_REQUIRE(ends_within(pid, 5));
	before = logged;
	ATF_CHECK_EQ(priv_bthid_open(&fd), ENOTCONN);
	ATF_CHECK_EQ(fd, -1);
	ATF_CHECK(!priv_alive());
	ATF_CHECK_EQ(logged, before + 1);
	ATF_CHECK(strstr(last_log, "has gone") != NULL);
	/* Later calls fail at once, without trying again. */
	ATF_CHECK_EQ(priv_bthid_open(&fd), ENOTCONN);
	ATF_CHECK_EQ(logged, before + 1);
}

/* Test 6, the other way: bluetoothd ends, and the service ends too. */
ATF_TC_WITHOUT_HEAD(client_gone);
ATF_TC_BODY(client_gone, tc)
{
	pid_t child, pid;
	int p[2], status;

	ATF_REQUIRE(pipe(p) == 0);
	child = fork();
	ATF_REQUIRE(child >= 0);
	if (child == 0) {
		close(p[0]);
		start_service();
		pid = service_pid();
		(void)write(p[1], &pid, sizeof(pid));
		_exit(0);
	}
	close(p[1]);
	ATF_REQUIRE_EQ(read(p[0], &pid, sizeof(pid)), (ssize_t)sizeof(pid));
	ATF_REQUIRE(waitpid(child, &status, 0) == child);
	ATF_REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	ATF_CHECK_MSG(ends_within(pid, 5), "service %d still running",
	    (int)pid);
}

/* Test 7: many calls, half failing, leave no descriptors in either. */
ATF_TC_WITHOUT_HEAD(no_buildup);
ATF_TC_BODY(no_buildup, tc)
{
	nvlist_t *in;
	pid_t pid;
	int i, fd, mine, theirs;

	start_service();
	pid = service_pid();
	/*
	 * One call of each kind first, so that what is opened once is
	 * counted: the first refusal opens syslog's socket in the service.
	 */
	ATF_REQUIRE_EQ(priv_bthid_open(&fd), 0);
	close(fd);
	in = good_connect();
	nvlist_free(in, "channel");
	nvlist_add_string(in, "channel", "avdtp");
	ATF_REQUIRE_EQ(through("l2cap_connect", in), ENOTCAPABLE);
	mine = count_fds(getpid());
	theirs = count_fds(pid);
	for (i = 0; i < 200; i++) {
		if (i % 2 == 0) {
			ATF_REQUIRE_EQ(priv_bthid_open(&fd), 0);
			close(fd);
		} else {
			in = good_connect();
			nvlist_free(in, "channel");
			nvlist_add_string(in, "channel", "avdtp");
			ATF_REQUIRE_EQ(through("l2cap_connect", in),
			    ENOTCAPABLE);
		}
	}
	ATF_CHECK_EQ(count_fds(getpid()), mine);
	ATF_CHECK_EQ_MSG(count_fds(pid), theirs, "service: %d, was %d", count_fds(pid), theirs);
}

/* Test 5: bthid_open works from inside the sandbox; a direct open does not. */
ATF_TC_WITHOUT_HEAD(service_in_sandbox);
ATF_TC_BODY(service_in_sandbox, tc)
{
	pid_t pid;
	int status;

	start_service();
	ATF_REQUIRE((pid = fork()) >= 0);
	if (pid == 0) {
		cap_rights_t r;
		int fd;

		if (cap_enter() != 0)
			_exit(1);
		if (open(bthid_file, O_RDWR) >= 0 || errno != ECAPMODE)
			_exit(2);
		if (priv_bthid_open(&fd) != 0 || fd < 0)
			_exit(3);
		if (cap_rights_get(fd, &r) != 0 ||
		    !cap_rights_is_set(&r, CAP_READ, CAP_WRITE, CAP_IOCTL))
			_exit(4);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "step %d", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

/*
 * l2cap_listen (G7c): a listening socket bound to the source and PSM,
 * with SO_L2CAP_ENCRYPTED set, non-blocking, with exactly the rights of
 * docs/casper.md. Needs Bluetooth sockets (ng_btsocket); the source is
 * an address no adapter has, so nothing can connect to it.
 */
static const uint8_t addr_l[6] = { 0x4c, 0x49, 0x53, 0x54, 0x45, 0x4e };

static bool
have_l2cap(void)
{
	int s;

	s = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BLUETOOTH_PROTO_L2CAP);
	if (s < 0)
		return (false);
	close(s);
	return (true);
}

static void
check_listener(int s, uint16_t psm, const uint8_t source[6])
{
	struct sockaddr_l2cap sa;
	cap_rights_t r, allowed;
	socklen_t len;
	uint16_t enc = 0;

	ATF_REQUIRE(s >= 0);
	len = sizeof(enc);
	ATF_CHECK(getsockopt(s, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &enc,
	    &len) == 0);
	ATF_CHECK_EQ(enc, 1);
	len = sizeof(sa);
	memset(&sa, 0, sizeof(sa));
	ATF_CHECK(getsockname(s, (struct sockaddr *)&sa, &len) == 0);
	ATF_CHECK_EQ(le16toh(sa.l2cap_psm), psm);
	ATF_CHECK(memcmp(&sa.l2cap_bdaddr, source, 6) == 0);
	/* Non-blocking: nothing waits (F_GETFL needs a right it lacks) */
	ATF_CHECK(accept(s, NULL, NULL) == -1 && errno == EAGAIN);
	ATF_REQUIRE(cap_rights_get(s, &r) == 0);
	cap_rights_init(&allowed, CAP_ACCEPT, CAP_READ, CAP_WRITE, CAP_EVENT,
	    CAP_GETSOCKOPT, CAP_GETSOCKNAME, CAP_GETPEERNAME);
	ATF_CHECK(cap_rights_contains(&allowed, &r));
	ATF_CHECK(cap_rights_contains(&r, &allowed));
	enc = 0;
	ATF_CHECK(setsockopt(s, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &enc,
	    sizeof(enc)) == -1 && errno == ENOTCAPABLE);
	ATF_CHECK(connect(s, (struct sockaddr *)&sa, sizeof(sa)) == -1 &&
	    errno == ENOTCAPABLE);
}

static int
listen_direct(const uint8_t source[6], const char *channel, int *s)
{
	nvlist_t *in, *out;
	int error;

	in = nvlist_create(0);
	nvlist_add_binary(in, "source", source, 6);
	nvlist_add_string(in, "channel", channel);
	nvlist_add_string(in, "cmd", "l2cap_listen");
	out = nvlist_create(0);
	error = priv_command("l2cap_listen", NULL, in, out);
	*s = -1;
	if (error == 0) {
		ATF_CHECK(nvlist_exists_descriptor(out, "socket"));
		if (nvlist_exists_descriptor(out, "socket"))
			*s = nvlist_take_descriptor(out, "socket");
	} else
		ATF_CHECK(nvlist_empty(out));
	nvlist_destroy(out);
	nvlist_destroy(in);
	return (error);
}

ATF_TC_WITHOUT_HEAD(listen_socket);
ATF_TC_BODY(listen_socket, tc)
{
	uint8_t other[6];
	int c, i, i2, c2;

	if (!have_l2cap())
		atf_tc_skip("no Bluetooth sockets (ng_btsocket not loaded)");
	priv_set_log(test_log);
	ATF_REQUIRE_EQ(listen_direct(addr_l, "hid-control", &c), 0);
	check_listener(c, 0x0011, addr_l);
	ATF_REQUIRE_EQ(listen_direct(addr_l, "hid-interrupt", &i), 0);
	check_listener(i, 0x0013, addr_l);
	/* The same channel on the same address: taken (K42) */
	ATF_CHECK_EQ(listen_direct(addr_l, "hid-control", &c2), EADDRINUSE);
	ATF_CHECK_EQ(c2, -1);
	/* Another address: free */
	memcpy(other, addr_l, 6);
	other[0] ^= 1;
	ATF_REQUIRE_EQ(listen_direct(other, "hid-interrupt", &i2), 0);
	check_listener(i2, 0x0013, other);
	close(i2);
	/* Closed, free again */
	close(c);
	ATF_REQUIRE_EQ(listen_direct(addr_l, "hid-control", &c), 0);
	close(c);
	close(i);
}

/* Through the service: the rights and the option survive the passing. */
ATF_TC_WITHOUT_HEAD(service_listen);
ATF_TC_BODY(service_listen, tc)
{
	uint8_t source[6];
	int s, s2;

	if (!have_l2cap())
		atf_tc_skip("no Bluetooth sockets (ng_btsocket not loaded)");
	memcpy(source, addr_l, 6);
	source[1] ^= 1;
	start_service();
	ATF_REQUIRE_EQ(priv_l2cap_listen(source, PRIV_CHANNEL_HID_CONTROL,
	    &s), 0);
	check_listener(s, 0x0011, source);
	ATF_CHECK_EQ(priv_l2cap_listen(source, PRIV_CHANNEL_HID_CONTROL,
	    &s2), EADDRINUSE);
	ATF_CHECK_EQ(s2, -1);
	ATF_CHECK_EQ(priv_l2cap_listen(source, PRIV_CHANNEL_SDP, &s2),
	    ENOTCAPABLE);
	ATF_CHECK_EQ(priv_l2cap_listen(source, PRIV_CHANNEL_ATT, &s2),
	    ENOTCAPABLE);
	ATF_CHECK_EQ(priv_l2cap_listen(source, 99, &s2), EINVAL);
	close(s);
	ATF_CHECK(priv_alive());
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, bad_arguments);
	ATF_TP_ADD_TC(tp, not_allowed);
	ATF_TP_ADD_TC(tp, adapter_names);
	ATF_TP_ADD_TC(tp, calls_refuse);
	ATF_TP_ADD_TC(tp, bthid_rights);
	ATF_TP_ADD_TC(tp, service_separate);
	ATF_TP_ADD_TC(tp, service_survives);
	ATF_TP_ADD_TC(tp, service_bthid_rights);
	ATF_TP_ADD_TC(tp, service_killed);
	ATF_TP_ADD_TC(tp, client_gone);
	ATF_TP_ADD_TC(tp, no_buildup);
	ATF_TP_ADD_TC(tp, service_in_sandbox);
	ATF_TP_ADD_TC(tp, listen_socket);
	ATF_TP_ADD_TC(tp, service_listen);
	return (atf_no_error());
}
