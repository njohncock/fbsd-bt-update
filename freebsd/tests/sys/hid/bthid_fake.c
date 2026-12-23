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
 * The fake-device program for bthid (task A3 onwards).  It plays a
 * mouse with FreeBSD's own boot-protocol descriptor, so no Bluetooth
 * is needed: the mouse must appear as bthid, hidbus and hms, with an
 * input device of bus type Bluetooth, and go away on close.  It also
 * checks the errors of BTHID_CREATE.  Run as root with bthid loaded.
 * Prints one line per check; exits 1 if any check fails.
 *
 *	bthid_fake [-p path] [-w seconds]
 *
 * -w waits that long while the mouse exists, so that it can be looked
 * at with devinfo(8) or dmesg(8).
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/nv.h>
#include <sys/sysctl.h>

#include <dev/hid/bthid.h>
#include <dev/hid/hidrdesc.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The same descriptor that hms uses for boot-protocol mice (hms.c). */
static const uint8_t mouse_desc[] = { HID_MOUSE_BOOTPROTO_DESCR() };

#define	MOUSE_NAME	"bthid fake mouse"
#define	BUS_BLUETOOTH	0x05	/* sys/dev/evdev/input.h */

static const char *path = "/dev/bthid";
static int failures;

/*
 * A string from sysctl, terminated by its length: some, such as a
 * device's %desc, come without a NUL.
 */
static int
sysctl_string(const char *name, char *buf, size_t size)
{
	size_t len = size - 1;

	if (sysctlbyname(name, buf, &len, NULL, 0) != 0)
		return (-1);
	buf[len] = '\0';
	return (0);
}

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
	char line[200];
	int got = ret == -1 ? errno : 0;

	snprintf(line, sizeof(line), "%s: %s (wanted %s)", what,
	    got == 0 ? "success" : strerror(got),
	    want == 0 ? "success" : strerror(want));
	check(got == want, line);
}

static int
open_bthid(void)
{
	int fd;

	fd = open(path, O_RDWR);
	if (fd == -1) {
		fprintf(stderr, "bthid_fake: open %s: %s\n", path,
		    strerror(errno));
		exit(1);
	}
	return (fd);
}

/* The nvlist of a valid mouse; callers change it to make bad ones. */
static nvlist_t *
mouse_nvlist(const char *device_id)
{
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	nvlist_add_string(nvl, BTHID_KEY_NAME, MOUSE_NAME);
	nvlist_add_string(nvl, BTHID_KEY_DEVICE_ID, device_id);
	nvlist_add_binary(nvl, BTHID_KEY_DESCRIPTOR, mouse_desc,
	    sizeof(mouse_desc));
	nvlist_add_number(nvl, BTHID_KEY_VENDOR, 0);
	nvlist_add_number(nvl, BTHID_KEY_PRODUCT, 0);
	nvlist_add_number(nvl, BTHID_KEY_VERSION, 0);
	if (nvlist_error(nvl) != 0) {
		fprintf(stderr, "bthid_fake: nvlist: %s\n",
		    strerror(nvlist_error(nvl)));
		exit(1);
	}
	return (nvl);
}

/* BTHID_CREATE with the nvlist packed; destroys it. */
static int
create(int fd, nvlist_t *nvl)
{
	struct bthid_create bc;
	void *packed;
	size_t len;
	int ret, saved;

	packed = nvlist_pack(nvl, &len);
	nvlist_destroy(nvl);
	if (packed == NULL) {
		fprintf(stderr, "bthid_fake: nvlist_pack failed\n");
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

static int
create_raw(int fd, uint32_t version, uint32_t length, const void *data)
{
	struct bthid_create bc;

	bc.version = version;
	bc.length = length;
	bc.data = (uint64_t)(uintptr_t)data;
	return (ioctl(fd, BTHID_CREATE, &bc));
}

static void
check_create_errors(void)
{
	static uint8_t big[BTHID_MAX_DESCRIPTOR + 1];
	static uint8_t junk[64];
	char longname[BTHID_MAX_NAME + 2];
	nvlist_t *nvl;
	int fd;

	fd = open_bthid();

	check_errno(create_raw(fd, BTHID_VERSION + 1, 16, junk),
	    EPROTONOSUPPORT, "CREATE, wrong version");
	check_errno(create_raw(fd, BTHID_VERSION, 0, junk), EINVAL,
	    "CREATE, length 0");
	check_errno(create_raw(fd, BTHID_VERSION, BTHID_MAX_NVLIST + 1, junk),
	    E2BIG, "CREATE, nvlist too large");
	check_errno(create_raw(fd, BTHID_VERSION, 16, (void *)8), EFAULT,
	    "CREATE, bad address");
	memset(junk, 0x5a, sizeof(junk));
	check_errno(create_raw(fd, BTHID_VERSION, sizeof(junk), junk), EINVAL,
	    "CREATE, not an nvlist");

	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_free_string(nvl, BTHID_KEY_NAME);
	check_errno(create(fd, nvl), EINVAL, "CREATE, no name");

	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_free_binary(nvl, BTHID_KEY_DESCRIPTOR);
	check_errno(create(fd, nvl), EINVAL, "CREATE, no descriptor");

	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_add_bool(nvl, "colour", true);
	check_errno(create(fd, nvl), EINVAL, "CREATE, unknown key");

	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_free_string(nvl, BTHID_KEY_DEVICE_ID);
	nvlist_add_number(nvl, BTHID_KEY_DEVICE_ID, 7);
	check_errno(create(fd, nvl), EINVAL, "CREATE, device-id not a string");

	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_free_number(nvl, BTHID_KEY_VENDOR);
	nvlist_add_number(nvl, BTHID_KEY_VENDOR, 65536);
	check_errno(create(fd, nvl), EINVAL, "CREATE, vendor above 65535");

	memset(longname, 'x', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_free_string(nvl, BTHID_KEY_NAME);
	nvlist_add_string(nvl, BTHID_KEY_NAME, longname);
	check_errno(create(fd, nvl), EINVAL, "CREATE, name of 80 bytes");

	nvl = mouse_nvlist("bthid-fake-bad");
	nvlist_free_binary(nvl, BTHID_KEY_DESCRIPTOR);
	nvlist_add_binary(nvl, BTHID_KEY_DESCRIPTOR, big, sizeof(big));
	check_errno(create(fd, nvl), E2BIG, "CREATE, descriptor of 4097 bytes");

	/* After all those, the instance is still New. */
	check_errno(read(fd, junk, sizeof(junk)) == -1 ? -1 : 0, EINVAL,
	    "read after failed CREATEs");
	close(fd);
}

/* The unit of the bthid device whose description is MOUSE_NAME, or -1. */
static int
find_bthid(void)
{
	char name[64], desc[128];
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(name, sizeof(name), "dev.bthid.%d.%%desc", unit);
		if (sysctl_string(name, desc, sizeof(desc)) == 0 &&
		    strcmp(desc, MOUSE_NAME) == 0)
			return (unit);
	}
	return (-1);
}

/* The unit of a device of driver drv whose parent is parent, or -1. */
static int
find_child(const char *drv, const char *parent)
{
	char name[64], buf[64];
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(name, sizeof(name), "dev.%s.%d.%%parent", drv, unit);
		if (sysctl_string(name, buf, sizeof(buf)) == 0 &&
		    strcmp(buf, parent) == 0)
			return (unit);
	}
	return (-1);
}

/* Whether an evdev input device has our name and bus type Bluetooth. */
static int
find_evdev(void)
{
	char name[64], buf[128];
	uint16_t id[4];		/* struct input_id: bustype first */
	size_t len;
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(name, sizeof(name), "kern.evdev.input.%d.name", unit);
		if (sysctl_string(name, buf, sizeof(buf)) != 0 ||
		    strcmp(buf, MOUSE_NAME) != 0)
			continue;
		snprintf(name, sizeof(name), "kern.evdev.input.%d.id", unit);
		len = sizeof(id);
		if (sysctlbyname(name, id, &len, NULL, 0) == 0 &&
		    len == sizeof(id) && id[0] == BUS_BLUETOOTH)
			return (1);
	}
	return (0);
}

int
main(int argc, char **argv)
{
	struct bthid_record rec;
	char parent[32], line[160], small[8], id[64];
	int ch, fd, fd2, unit, hidbus, hms, wait_s, flags;

	wait_s = 0;
	while ((ch = getopt(argc, argv, "p:w:")) != -1) {
		switch (ch) {
		case 'p':
			path = optarg;
			break;
		case 'w':
			wait_s = atoi(optarg);
			break;
		default:
			fprintf(stderr,
			    "usage: bthid_fake [-p path] [-w seconds]\n");
			return (2);
		}
	}

	check(find_bthid() == -1, "no fake mouse exists before the test");

	check_create_errors();

	/* Create the mouse. */
	snprintf(id, sizeof(id), "bthid-fake-%d", (int)getpid());
	fd = open_bthid();
	check_errno(create(fd, mouse_nvlist(id)), 0, "CREATE, the mouse");
	check_errno(create(fd, mouse_nvlist(id)), EBUSY, "CREATE, again");

	/* READY: a small buffer leaves it waiting, then it arrives. */
	check_errno(read(fd, small, sizeof(small)) == -1 ? -1 : 0, EMSGSIZE,
	    "read READY into 8 bytes");
	memset(&rec, 0xff, sizeof(rec));
	check(read(fd, &rec, sizeof(rec)) == (ssize_t)sizeof(rec),
	    "read READY, 16 bytes");
	snprintf(line, sizeof(line),
	    "READY: operation %u, value %u, length %u (wanted 1, 0, 0)",
	    rec.operation, rec.value, rec.length);
	check(rec.operation == BTHID_OP_READY && rec.value == 0 &&
	    rec.length == 0 && rec.reserved == 0 && rec.sequence == 0, line);

	flags = fcntl(fd, F_GETFL);
	fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	check_errno(read(fd, &rec, sizeof(rec)) == -1 ? -1 : 0, EAGAIN,
	    "read after READY, non-blocking");
	fcntl(fd, F_SETFL, flags);

	/* The same device ID on another instance. */
	fd2 = open_bthid();
	check_errno(create(fd2, mouse_nvlist(id)), EEXIST,
	    "CREATE, same device ID on another instance");
	close(fd2);

	/* The device tree: bthidN -> hidbusK -> hmsJ. */
	unit = find_bthid();
	snprintf(line, sizeof(line), "bthid device found: bthid%d", unit);
	check(unit != -1, line);
	hidbus = hms = -1;
	if (unit != -1) {
		snprintf(parent, sizeof(parent), "bthid%d", unit);
		hidbus = find_child("hidbus", parent);
		snprintf(line, sizeof(line), "hidbus under %s: hidbus%d",
		    parent, hidbus);
		check(hidbus != -1, line);
	}
	if (hidbus != -1) {
		snprintf(parent, sizeof(parent), "hidbus%d", hidbus);
		hms = find_child("hms", parent);
		snprintf(line, sizeof(line), "hms under %s: hms%d", parent,
		    hms);
		check(hms != -1, line);
	}
	check(find_evdev(), "input device with our name and bus Bluetooth");

	if (wait_s > 0) {
		printf("waiting %d seconds; look with devinfo(8)\n", wait_s);
		sleep(wait_s);
	}

	/* Closing removes it all before close(2) returns. */
	close(fd);
	check(find_bthid() == -1, "bthid device gone after close");
	if (hms != -1) {
		snprintf(parent, sizeof(parent), "hidbus%d", hidbus);
		check(find_child("hms", parent) == -1, "hms gone after close");
	}
	check(!find_evdev(), "input device gone after close");

	/* Close at once after CREATE, while attaching may be under way. */
	fd = open_bthid();
	check_errno(create(fd, mouse_nvlist(id)), 0,
	    "CREATE, then close at once");
	close(fd);
	check(find_bthid() == -1, "nothing left after the early close");

	printf("%s: %d check%s failed\n", failures == 0 ? "PASS" : "FAIL",
	    failures, failures == 1 ? "" : "s");
	return (failures == 0 ? 0 : 1);
}
