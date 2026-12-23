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
 * Checks the empty bthid module (task A2): /dev/bthid exists with the
 * right owner and mode, BTHID_GET_INFO answers, and everything that
 * needs a device fails as docs/bthid.md says.  Run as root with bthid
 * loaded.  Prints one line per check; exits 1 if any check fails.
 *
 *	bthid_info [-p path]
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/stat.h>

#include <dev/hid/bthid.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* A number in our group that bthid does not use. */
#define	BTHID_UNUSED	_IOR('B', 63, uint32_t)

static int failures;

static void
check(int ok, const char *what)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		failures++;
}

static void
check_errno(int ret, int want, const char *what)
{
	char line[160];
	int got = ret == -1 ? errno : 0;

	snprintf(line, sizeof(line), "%s: %s (wanted %s)", what,
	    got == 0 ? "success" : strerror(got),
	    want == 0 ? "success" : strerror(want));
	check(got == want, line);
}

static void
check_value(uint32_t got, uint32_t want, const char *what)
{
	char line[160];

	snprintf(line, sizeof(line), "%s = %u (wanted %u)", what, got, want);
	check(got == want, line);
}

int
main(int argc, char **argv)
{
	struct bthid_info info;
	struct stat st;
	const char *path = "/dev/bthid";
	char buf[BTHID_MAX_RECORD];
	uint32_t word;
	int ch, fd, fd2, flags, on;

	while ((ch = getopt(argc, argv, "p:")) != -1) {
		switch (ch) {
		case 'p':
			path = optarg;
			break;
		default:
			fprintf(stderr, "usage: bthid_info [-p path]\n");
			return (2);
		}
	}

	if (stat(path, &st) == -1) {
		fprintf(stderr, "bthid_info: %s: %s\n", path, strerror(errno));
		return (1);
	}
	check(S_ISCHR(st.st_mode), "it is a character device");
	check(st.st_uid == 0 && st.st_gid == 0, "owned by root:wheel");
	check((st.st_mode & 07777) == 0600, "mode 0600");

	fd = open(path, O_RDWR);
	if (fd == -1) {
		fprintf(stderr, "bthid_info: open %s: %s\n", path,
		    strerror(errno));
		return (1);
	}

	/* GET_INFO works in every state; the reserved field is 0. */
	memset(&info, 0xff, sizeof(info));
	check_errno(ioctl(fd, BTHID_GET_INFO, &info), 0, "BTHID_GET_INFO");
	check_value(info.version, BTHID_VERSION, "version");
	check_value(info.max_nvlist, 8192, "max_nvlist");
	check_value(info.max_descriptor, 4096, "max_descriptor");
	check_value(info.max_report, 1024, "max_report");
	check_value(info.max_record, 16 + 1024, "max_record");
	check_value(info.queue_length, 64, "queue_length");
	{
		u_int ms = 0;
		size_t len = sizeof(ms);

		/* hw.bthid.timeout_ms, 5000 unless changed. */
		if (sysctlbyname("hw.bthid.timeout_ms", &ms, &len, NULL, 0) != 0)
			ms = 5000;
		check_value(info.timeout_ms, ms, "timeout_ms");
	}
	check_value(info.reserved, 0, "reserved");

	/* In the state "New", read and write give EINVAL. */
	check_errno(read(fd, buf, sizeof(buf)) == -1 ? -1 : 0, EINVAL,
	    "read before BTHID_CREATE");
	memset(buf, 0, sizeof(buf));
	check_errno(write(fd, buf, 4) == -1 ? -1 : 0, EINVAL,
	    "write before BTHID_CREATE");

	/* An ioctl that bthid does not know. */
	check_errno(ioctl(fd, BTHID_UNUSED, &word), ENOTTY, "unknown ioctl");

	/* Non-blocking mode, as bluetoothd will use (FIONBIO). */
	flags = fcntl(fd, F_GETFL);
	check_errno(fcntl(fd, F_SETFL, flags | O_NONBLOCK), 0,
	    "switch to non-blocking");
	check_errno(read(fd, buf, sizeof(buf)) == -1 ? -1 : 0, EINVAL,
	    "read before BTHID_CREATE, non-blocking");
	check_errno(fcntl(fd, F_SETFL, flags), 0, "switch back to blocking");

	/* No SIGIO (FIOASYNC): "off" is accepted, "on" refused. */
	on = 1;
	check_errno(ioctl(fd, FIOASYNC, &on), EINVAL, "FIOASYNC on");
	on = 0;
	check_errno(ioctl(fd, FIOASYNC, &on), 0, "FIOASYNC off");

	/* A second open is a separate instance and works the same. */
	fd2 = open(path, O_RDWR);
	check_errno(fd2 == -1 ? -1 : 0, 0, "second open");
	if (fd2 != -1) {
		memset(&info, 0, sizeof(info));
		check_errno(ioctl(fd2, BTHID_GET_INFO, &info), 0,
		    "BTHID_GET_INFO on the second instance");
		check_value(info.version, BTHID_VERSION,
		    "version on the second instance");
		close(fd2);
	}

	close(fd);

	printf("%s: %d check%s failed\n", failures == 0 ? "PASS" : "FAIL",
	    failures, failures == 1 ? "" : "s");
	return (failures == 0 ? 0 : 1);
}
