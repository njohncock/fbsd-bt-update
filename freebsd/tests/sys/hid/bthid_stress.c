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
 * Limits, damage and closing at every moment for bthid (task A8;
 * docs/bthid.md, tests 6, 9 and 10).  Run as root with bthid and hidraw
 * loaded.  Prints one line per check; exits 1 if any check fails.
 *
 *	bthid_stress [-r rounds]
 *
 * 1. The program that owns a device is killed (SIGKILL), or closes it,
 *    at each moment: while attaching, with a question open, with others
 *    waiting their turn, and while input arrives.  Nothing may be left.
 *    The questions waiting their turn are asked through hidraw by two
 *    threads of this process, as another program would.
 * 2. A report one byte too long is refused while hidraw reads reports.
 * 3. As many devices as hw.bthid.max_devices allows, and not one more;
 *    also with the setting lowered, which is put back afterwards.
 * 4. Four threads create and close devices, rounds times each.
 *
 * Every device here is the touchpad, which hmt asks questions, or a
 * vendor-defined device that only hidraw takes; none moves the pointer
 * or types.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/nv.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <dev/hid/bthid.h>
#include <dev/hid/hidraw.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "bthid_descs.h"

#define	VENDOR_NAME	"bthid stress device"

static const char *path = "/dev/bthid";
static int failures;
static u_int saved_timeout, saved_max;

static void
check(int ok, const char *what)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
	if (!ok)
		failures++;
}

static void
check_errno(int ret, int want, const char *what)
{
	char line[200];
	int got = ret == -1 ? errno : 0;

	snprintf(line, sizeof(line), "%s: %s (wanted %s)", what,
	    got == 0 ? "success" : strerror(got),
	    want == 0 ? "success" : strerror(want));
	check(got == want, line);
}

static double
now_s(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec + ts.tv_nsec / 1e9);
}

/* A string from sysctl, terminated by its length (%desc has no NUL). */
static int
sysctl_string(const char *name, char *buf, size_t size)
{
	size_t len = size - 1;

	if (sysctlbyname(name, buf, &len, NULL, 0) != 0)
		return (-1);
	buf[len] = '\0';
	return (0);
}

static u_int
sysctl_uint(const char *name)
{
	u_int v = 0;
	size_t len = sizeof(v);

	if (sysctlbyname(name, &v, &len, NULL, 0) != 0)
		return ((u_int)-1);
	return (v);
}

static int
set_uint(const char *name, u_int v)
{
	return (sysctlbyname(name, NULL, NULL, &v, sizeof(v)));
}

static void
restore_settings(void)
{
	if (saved_timeout != 0)
		set_uint("hw.bthid.timeout_ms", saved_timeout);
	if (saved_max != 0)
		set_uint("hw.bthid.max_devices", saved_max);
}

static int
open_bthid(void)
{
	int fd;

	fd = open(path, O_RDWR);
	if (fd == -1) {
		fprintf(stderr, "bthid_stress: open %s: %s\n", path,
		    strerror(errno));
		exit(1);
	}
	return (fd);
}

static int
create(int fd, const char *name, const char *id, const void *desc,
    size_t desc_len)
{
	struct bthid_create bc;
	nvlist_t *nvl;
	void *packed;
	size_t len;
	int ret, saved;

	nvl = nvlist_create(0);
	nvlist_add_string(nvl, BTHID_KEY_NAME, name);
	nvlist_add_string(nvl, BTHID_KEY_DEVICE_ID, id);
	nvlist_add_binary(nvl, BTHID_KEY_DESCRIPTOR, desc, desc_len);
	packed = nvlist_pack(nvl, &len);
	nvlist_destroy(nvl);
	if (packed == NULL) {
		fprintf(stderr, "bthid_stress: nvlist_pack failed\n");
		exit(1);
	}
	memset(&bc, 0, sizeof(bc));
	bc.version = BTHID_VERSION;
	bc.length = len;
	bc.data = (uint64_t)(uintptr_t)packed;
	ret = ioctl(fd, BTHID_CREATE, &bc);
	saved = errno;
	free(packed);
	errno = saved;
	return (ret);
}

/* Reads one record within ms; returns the data length, or -1. */
static int
read_record(int fd, struct bthid_record *rec, int ms)
{
	uint8_t buf[BTHID_MAX_RECORD];
	struct pollfd pfd;
	ssize_t n;

	pfd.fd = fd;
	pfd.events = POLLIN;
	if (poll(&pfd, 1, ms) <= 0)
		return (-1);
	n = read(fd, buf, sizeof(buf));
	if (n < (ssize_t)sizeof(*rec))
		return (-1);
	memcpy(rec, buf, sizeof(*rec));
	return ((int)(n - sizeof(*rec)));
}

/* The unit of the bthid device described as name, or -1. */
static int
find_bthid(const char *name)
{
	char oid[64], desc[128];
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(oid, sizeof(oid), "dev.bthid.%d.%%desc", unit);
		if (sysctl_string(oid, desc, sizeof(desc)) == 0 &&
		    strcmp(desc, name) == 0)
			return (unit);
	}
	return (-1);
}

/* The unit of the hidbus under the bthid device called name, or -1. */
static int
find_hidbus(const char *name)
{
	char oid[64], buf[64], parent[32];
	int unit, bus;

	unit = find_bthid(name);
	if (unit == -1)
		return (-1);
	snprintf(parent, sizeof(parent), "bthid%d", unit);
	for (bus = 0; bus < 256; bus++) {
		snprintf(oid, sizeof(oid), "dev.hidbus.%d.%%parent", bus);
		if (sysctl_string(oid, buf, sizeof(buf)) == 0 &&
		    strcmp(buf, parent) == 0)
			return (bus);
	}
	return (-1);
}

/* /dev/hidrawN for the device called name: hidraw takes hidbus's unit. */
static int
open_hidraw(const char *name, int flags)
{
	char dev[32];
	int bus;

	bus = find_hidbus(name);
	if (bus == -1)
		return (-1);
	snprintf(dev, sizeof(dev), "/dev/hidraw%d", bus);
	return (open(dev, flags));
}

/*
 * Whether the device called name is gone within 2 seconds.  A close by
 * one thread while another is inside write(2) ends the instance only
 * when that write returns.
 */
static int
wait_gone(const char *name)
{
	int i;

	for (i = 0; i < 200; i++) {
		if (find_bthid(name) == -1 &&
		    sysctl_uint("hw.bthid.devices") == 0)
			return (1);
		usleep(10000);
	}
	return (0);
}

/*
 * Section 1: closing and killing at each moment.
 */

enum moment { ATTACHING, QUESTION, WAITING, INPUT, NMOMENTS };
static const char *moment_names[NMOMENTS] = {
	"while attaching", "with a question open",
	"with questions waiting their turn", "while input arrives",
};

static void
tell(int pfd, char c)
{
	(void)write(pfd, &c, 1);
}

static int
hear(int pfd, int ms)
{
	struct pollfd p;
	char c;

	p.fd = pfd;
	p.events = POLLIN;
	if (poll(&p, 1, ms) <= 0 || read(pfd, &c, 1) != 1)
		return (-1);
	return (c);
}

static void *
writer(void *arg)
{
	static const uint8_t r[VENDOR_REPORT_LEN];
	int fd = *(int *)arg;

	/* Until the descriptor goes away under it. */
	while (write(fd, r, sizeof(r)) == (ssize_t)sizeof(r))
		;
	return (NULL);
}

/*
 * The child owns the device.  It sets up the moment, says 'R' (and 'Q'
 * once a question from hidraw is open), then waits for 'C' to close it.
 */
static void
child(enum moment m, int up, int down)
{
	struct bthid_record rec;
	pthread_t t;
	char id[64];
	int fd;

	snprintf(id, sizeof(id), "bthid-stress-%d", (int)getpid());
	fd = open_bthid();
	switch (m) {
	case ATTACHING:
		create(fd, TP_NAME, id, touchpad_desc, sizeof(touchpad_desc));
		tell(up, 'R');
		break;
	case QUESTION:
		create(fd, TP_NAME, id, touchpad_desc, sizeof(touchpad_desc));
		(void)read_record(fd, &rec, 5000);
		tell(up, 'R');
		break;
	case WAITING:
		create(fd, VENDOR_NAME, id, vendor_desc, sizeof(vendor_desc));
		(void)read_record(fd, &rec, 5000);	/* READY */
		tell(up, 'R');
		(void)read_record(fd, &rec, 5000);	/* First hidraw GET */
		tell(up, rec.operation == BTHID_OP_GET ? 'Q' : 'X');
		break;
	case INPUT:
		create(fd, VENDOR_NAME, id, vendor_desc, sizeof(vendor_desc));
		(void)read_record(fd, &rec, 5000);
		pthread_create(&t, NULL, writer, &fd);
		usleep(100000);
		tell(up, 'R');
		break;
	default:
		break;
	}
	if (hear(down, 60000) == 'C') {
		close(fd);
		tell(up, 'D');
	}
	for (;;)
		pause();
}

struct asker {
	int	fd;
	int	error;
	double	took;
};

/* One question through hidraw: GET of the feature report, no ID. */
static void *
ask(void *arg)
{
	struct asker *a = arg;
	uint8_t buf[1 + VENDOR_REPORT_LEN];
	double t;

	memset(buf, 0, sizeof(buf));
	t = now_s();
	a->error = ioctl(a->fd, HIDIOCGFEATURE(sizeof(buf)), buf) == -1 ?
	    errno : 0;
	a->took = now_s() - t;
	return (NULL);
}

static void
one_moment(enum moment m, int kill_it)
{
	struct asker a[2];
	pthread_t t[2];
	char what[128], line[192];
	const char *name;
	int up[2], down[2], hfd, i, c, status;
	double t0, took;
	pid_t pid;

	name = m == ATTACHING || m == QUESTION ? TP_NAME : VENDOR_NAME;
	snprintf(what, sizeof(what), "%s %s", kill_it ? "killed" : "closed",
	    moment_names[m]);
	if (pipe(up) != 0 || pipe(down) != 0) {
		check(0, "pipe");
		return;
	}
	pid = fork();
	if (pid == 0) {
		close(up[0]);
		close(down[1]);
		child(m, up[1], down[0]);
		_exit(0);
	}
	close(up[1]);
	close(down[0]);

	c = hear(up[0], 10000);
	hfd = -1;
	if (c == 'R' && m == WAITING) {
		/* Two questions from another program: one open, one waiting. */
		hfd = open_hidraw(name, O_RDWR);
		snprintf(line, sizeof(line), "%s: hidraw open (needs hidraw.ko)",
		    what);
		check(hfd != -1, line);
		for (i = 0; i < 2 && hfd != -1; i++) {
			a[i].fd = hfd;
			a[i].error = -1;
			pthread_create(&t[i], NULL, ask, &a[i]);
		}
		c = hfd == -1 ? -1 : hear(up[0], 5000);
		usleep(200000);		/* The second is waiting its turn */
	}
	snprintf(line, sizeof(line), "%s: the moment is reached", what);
	check(c == 'R' || c == 'Q', line);

	t0 = now_s();
	if (kill_it) {
		kill(pid, SIGKILL);
		waitpid(pid, &status, 0);
		pid = -1;
	} else {
		tell(down[1], 'C');
		c = hear(up[0], 10000);
		check(c == 'D', "closed: close returned");
	}
	took = now_s() - t0;
	snprintf(line, sizeof(line), "%s: took %.2f seconds (wanted under 1, "
	    "the timeout being 5)", what, took);
	check(took < 1.0, line);

	if (hfd != -1) {
		for (i = 0; i < 2; i++)
			pthread_join(t[i], NULL);
		snprintf(line, sizeof(line), "%s: both hidraw questions ended "
		    "(%s after %.2f s, %s after %.2f s)", what,
		    strerror(a[0].error), a[0].took, strerror(a[1].error),
		    a[1].took);
		check(a[0].error != 0 && a[1].error != 0 && a[0].took < 1.5 &&
		    a[1].took < 1.5, line);
		close(hfd);
	}
	snprintf(line, sizeof(line), "%s: nothing left", what);
	check(wait_gone(name), line);

	if (pid != -1) {
		kill(pid, SIGKILL);
		waitpid(pid, &status, 0);
	}
	close(up[0]);
	close(down[1]);
}

/*
 * Section 2: with hidraw reading the device's reports, a report one
 * byte too long is refused and one of the right length arrives.
 */
static void
hidraw_overlong(void)
{
	uint8_t r[VENDOR_REPORT_LEN + 1] = { 1, 2, 3, 4, 5 };
	uint8_t got[64];
	struct bthid_record rec;
	struct pollfd pfd;
	ssize_t n;
	int fd, hfd;

	fd = open_bthid();
	check_errno(create(fd, VENDOR_NAME, "bthid-stress-raw", vendor_desc,
	    sizeof(vendor_desc)), 0, "hidraw: CREATE");
	check(read_record(fd, &rec, 5000) != -1 &&
	    rec.operation == BTHID_OP_READY && rec.value == 0,
	    "hidraw: READY with 0");
	hfd = open_hidraw(VENDOR_NAME, O_RDWR | O_NONBLOCK);
	check(hfd != -1, "hidraw: open (needs hidraw.ko)");
	if (hfd != -1) {
		check_errno(write(fd, r, VENDOR_REPORT_LEN) ==
		    VENDOR_REPORT_LEN ? 0 : -1, 0, "hidraw: write 4 bytes");
		pfd.fd = hfd;
		pfd.events = POLLIN;
		n = poll(&pfd, 1, 1000) == 1 ? read(hfd, got, sizeof(got)) : -1;
		check(n == VENDOR_REPORT_LEN && memcmp(got, r, n) == 0,
		    "hidraw: the report arrives, 4 bytes");
		check_errno(write(fd, r, sizeof(r)) == -1 ? -1 : 0, EMSGSIZE,
		    "hidraw: write 5 bytes, one too many");
		n = poll(&pfd, 1, 200) == 1 ? read(hfd, got, sizeof(got)) : 0;
		check(n == 0, "hidraw: nothing more arrives");
		close(hfd);
	}
	close(fd);
	check(find_bthid(VENDOR_NAME) == -1, "hidraw: device gone");
}

/*
 * Section 3: hw.bthid.max_devices, and not one more.
 */
static void
max_devices(u_int max, const char *what)
{
	struct bthid_record rec;
	char id[64], line[128];
	int *fds, i, ok, err;

	fds = calloc(max + 1, sizeof(int));
	ok = 0;
	for (i = 0; i < (int)max; i++) {
		fds[i] = open_bthid();
		snprintf(id, sizeof(id), "bthid-stress-max-%d", i);
		if (create(fds[i], VENDOR_NAME, id, vendor_desc,
		    sizeof(vendor_desc)) == 0 &&
		    read_record(fds[i], &rec, 5000) != -1 &&
		    rec.operation == BTHID_OP_READY && rec.value == 0)
			ok++;
	}
	snprintf(line, sizeof(line), "%s: %d of %u devices ready", what, ok,
	    max);
	check(ok == (int)max, line);
	snprintf(line, sizeof(line), "%s: hw.bthid.devices is %u", what, max);
	check(sysctl_uint("hw.bthid.devices") == max, line);
	fds[max] = open_bthid();
	err = create(fds[max], VENDOR_NAME, "bthid-stress-max-one-more",
	    vendor_desc, sizeof(vendor_desc));
	snprintf(line, sizeof(line), "%s: one more", what);
	check_errno(err, ENOSPC, line);
	for (i = 0; i <= (int)max; i++)
		close(fds[i]);
	free(fds);
	snprintf(line, sizeof(line), "%s: all gone", what);
	check(sysctl_uint("hw.bthid.devices") == 0, line);
}

/*
 * Section 4: threads that create and close devices at the same time.
 */
struct worker {
	int	n;
	int	rounds;
	int	bad;
};

static void *
work(void *arg)
{
	static const uint8_t r[VENDOR_REPORT_LEN];
	struct worker *w = arg;
	struct bthid_record rec;
	char id[64];
	int i, fd;

	for (i = 0; i < w->rounds; i++) {
		fd = open(path, O_RDWR);
		snprintf(id, sizeof(id), "bthid-stress-%d-%d-%d", (int)getpid(),
		    w->n, i);
		if (fd == -1 || create(fd, VENDOR_NAME, id, vendor_desc,
		    sizeof(vendor_desc)) != 0 ||
		    read_record(fd, &rec, 5000) == -1 ||
		    rec.operation != BTHID_OP_READY || rec.value != 0 ||
		    write(fd, r, sizeof(r)) != (ssize_t)sizeof(r))
			w->bad++;
		if (fd != -1)
			close(fd);
	}
	return (NULL);
}

static void
parallel(int rounds)
{
	struct worker w[4];
	pthread_t t[4];
	char line[128];
	int i, bad;

	for (i = 0; i < 4; i++) {
		w[i].n = i;
		w[i].rounds = rounds;
		w[i].bad = 0;
		pthread_create(&t[i], NULL, work, &w[i]);
	}
	bad = 0;
	for (i = 0; i < 4; i++) {
		pthread_join(t[i], NULL);
		bad += w[i].bad;
	}
	snprintf(line, sizeof(line), "parallel: 4 threads x %d devices, "
	    "%d failed", rounds, bad);
	check(bad == 0, line);
	check(sysctl_uint("hw.bthid.devices") == 0, "parallel: all gone");
}

int
main(int argc, char **argv)
{
	int ch, rounds, m;

	rounds = 50;
	while ((ch = getopt(argc, argv, "r:")) != -1) {
		switch (ch) {
		case 'r':
			rounds = atoi(optarg);
			break;
		default:
			fprintf(stderr, "usage: bthid_stress [-r rounds]\n");
			return (2);
		}
	}
	signal(SIGPIPE, SIG_IGN);

	saved_timeout = sysctl_uint("hw.bthid.timeout_ms");
	saved_max = sysctl_uint("hw.bthid.max_devices");
	if (saved_timeout == (u_int)-1 || saved_max == (u_int)-1) {
		fprintf(stderr, "bthid_stress: bthid is not loaded\n");
		return (1);
	}
	atexit(restore_settings);
	check(sysctl_uint("hw.bthid.devices") == 0, "no device before the test");
	set_uint("hw.bthid.timeout_ms", 5000);

	for (m = 0; m < NMOMENTS; m++) {
		one_moment(m, 1);
		one_moment(m, 0);
	}
	hidraw_overlong();
	max_devices(saved_max, "the limit");
	set_uint("hw.bthid.max_devices", 2);
	max_devices(2, "the limit lowered to 2");
	set_uint("hw.bthid.max_devices", saved_max);
	parallel(rounds);

	restore_settings();
	check(sysctl_uint("hw.bthid.timeout_ms") == saved_timeout &&
	    sysctl_uint("hw.bthid.max_devices") == saved_max,
	    "settings put back");
	printf("%s: %d check%s failed\n", failures == 0 ? "PASS" : "FAIL",
	    failures, failures == 1 ? "" : "s");
	return (failures == 0 ? 0 : 1);
}
