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
 * The fake-device program for bthid (tasks A3 to A5).  It plays a
 * mouse and a keyboard with FreeBSD's own boot-protocol descriptors, so
 * no Bluetooth is needed.  Each must appear as bthid, hidbus and hms or
 * hkbd, with an input device of bus type Bluetooth, carry input reports
 * through write(2), and go away on close.  The keyboard's LEDs must come
 * back as OUTPUT records, seen by read(2), poll(2) and kqueue(2).  It
 * also checks the errors of BTHID_CREATE and write(2), and the queue
 * limit.  Run as root with bthid loaded.  Prints one line per check;
 * exits 1 if any check fails.
 *
 *	bthid_fake [-cv] [-p path] [-w seconds]
 *
 * The input devices are grabbed (EVIOCGRAB), so their events reach only
 * this program and nothing is typed or moved on the desktop; hkbd then
 * also keeps the keys from the console.  The only key used is Shift.
 *
 * The LEDs are changed by writing to the fake keyboard's own input
 * device, which goes through hkbd and the console's keyboard code.
 *
 * -c also waits up to 15 seconds for Caps Lock to be pressed twice on a
 *    real keyboard, and checks that the LED changes arrive.
 * -v leaves the mouse ungrabbed and moves the pointer slowly round a
 *    small square, without clicking, so that it can be watched.
 * -w waits that long while the mouse exists, so that it can be looked
 *    at with devinfo(8) or dmesg(8).
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/nv.h>
#include <sys/sysctl.h>

#include <dev/evdev/input.h>
#include <dev/hid/bthid.h>
#include <dev/hid/hidrdesc.h>

#include <errno.h>
#include <stdint.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The descriptors hms and hkbd use for boot-protocol devices. */
static const uint8_t mouse_desc[] = { HID_MOUSE_BOOTPROTO_DESCR() };
static const uint8_t kbd_desc[] = { HID_KBD_BOOTPROTO_DESCR() };

#define	MOUSE_NAME	"bthid fake mouse"
#define	KBD_NAME	"bthid fake keyboard"

/*
 * Input reports of those descriptors.  Mouse: buttons (3 bits, padded
 * to a byte), then X and Y, each a signed byte.  Keyboard: the eight
 * modifier keys, usages 0xE0 to 0xE7, one bit each; a constant byte;
 * six key codes.  Left Shift is usage 0xE1 (hkbd.c), so bit 1.
 */
#define	MOUSE_REPORT_LEN	3
#define	KBD_REPORT_LEN		8
#define	KBD_MOD_LEFT_SHIFT	0x02

/*
 * The keyboard's output report: Num Lock, Caps Lock and Scroll Lock, one
 * bit each, usages 1 to 3 of the LED page, padded to a byte, no ID
 * (hidrdesc.h).  hkbd finds Caps Lock as usage 2 (hkbd.c), so bit 1.
 */
#define	KBD_OUT_LEN		1
#define	KBD_LED_CAPS		0x02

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

/* The nvlist of a valid device; callers change it to make bad ones. */
static nvlist_t *
device_nvlist(const char *name, const char *device_id, const void *desc,
    size_t desc_len)
{
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	nvlist_add_string(nvl, BTHID_KEY_NAME, name);
	nvlist_add_string(nvl, BTHID_KEY_DEVICE_ID, device_id);
	nvlist_add_binary(nvl, BTHID_KEY_DESCRIPTOR, desc, desc_len);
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

static nvlist_t *
mouse_nvlist(const char *device_id)
{
	return (device_nvlist(MOUSE_NAME, device_id, mouse_desc,
	    sizeof(mouse_desc)));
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
	check_errno(write(fd, junk, 3) == -1 ? -1 : 0, EINVAL,
	    "write after failed CREATEs");
	close(fd);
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

/* The unit of a device of driver drv whose parent is parent, or -1. */
static int
find_child(const char *drv, const char *parent)
{
	char oid[64], buf[64];
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(oid, sizeof(oid), "dev.%s.%d.%%parent", drv, unit);
		if (sysctl_string(oid, buf, sizeof(buf)) == 0 &&
		    strcmp(buf, parent) == 0)
			return (unit);
	}
	return (-1);
}

/* The unit of the evdev device called name, of bus type Bluetooth, or -1. */
static int
find_evdev(const char *name)
{
	char oid[64], buf[128];
	struct input_id id;
	size_t len;
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(oid, sizeof(oid), "kern.evdev.input.%d.name", unit);
		if (sysctl_string(oid, buf, sizeof(buf)) != 0 ||
		    strcmp(buf, name) != 0)
			continue;
		snprintf(oid, sizeof(oid), "kern.evdev.input.%d.id", unit);
		len = sizeof(id);
		if (sysctlbyname(oid, &id, &len, NULL, 0) == 0 &&
		    len == sizeof(id) && id.bustype == BUS_BLUETOOTH)
			return (unit);
	}
	return (-1);
}

/*
 * Checks the device tree bthidN -> hidbusK -> drv, and the input
 * device.  Returns the evdev unit, or -1.
 */
static int
check_tree(const char *name, const char *drv)
{
	char parent[32], line[160];
	int unit, hidbus, child, ev;

	unit = find_bthid(name);
	snprintf(line, sizeof(line), "%s: bthid device found: bthid%d", name,
	    unit);
	check(unit != -1, line);
	if (unit == -1)
		return (-1);
	snprintf(parent, sizeof(parent), "bthid%d", unit);
	hidbus = find_child("hidbus", parent);
	snprintf(line, sizeof(line), "hidbus under %s: hidbus%d", parent,
	    hidbus);
	check(hidbus != -1, line);
	if (hidbus == -1)
		return (-1);
	snprintf(parent, sizeof(parent), "hidbus%d", hidbus);
	child = find_child(drv, parent);
	snprintf(line, sizeof(line), "%s under %s: %s%d", drv, parent, drv,
	    child);
	check(child != -1, line);
	ev = find_evdev(name);
	snprintf(line, sizeof(line),
	    "input device with the name and bus Bluetooth: event%d", ev);
	check(ev != -1, line);
	return (ev);
}

/* Opens /dev/input/event<unit>, grabbed unless grab is false. */
static int
open_evdev(int unit, int grab)
{
	char name[64], line[96];
	int fd, on;

	snprintf(name, sizeof(name), "/dev/input/event%d", unit);
	fd = open(name, O_RDWR | O_NONBLOCK);
	snprintf(line, sizeof(line), "open %s", name);
	check_errno(fd == -1 ? -1 : 0, 0, line);
	if (fd == -1 || !grab)
		return (fd);
	on = 1;
	check_errno(ioctl(fd, EVIOCGRAB, on), 0, "grab it (EVIOCGRAB)");
	return (fd);
}

/*
 * Reads events up to and including the next SYN_REPORT, waiting up to
 * a second.  Returns the number of events stored in ev, or -1.
 */
static int
read_frame(int fd, struct input_event *ev, int max)
{
	struct pollfd pfd;
	int n;

	n = 0;
	for (;;) {
		pfd.fd = fd;
		pfd.events = POLLIN;
		if (poll(&pfd, 1, 1000) <= 0)
			return (-1);
		if (read(fd, &ev[n], sizeof(ev[n])) != (ssize_t)sizeof(ev[n]))
			continue;
		if (ev[n].type == EV_SYN && ev[n].code == SYN_REPORT)
			return (n);
		if (n < max - 1)
			n++;
	}
}

/* Whether the frame holds an event of this type, code and value. */
static int
has_event(const struct input_event *ev, int n, int type, int code, int value)
{
	int i;

	for (i = 0; i < n; i++)
		if (ev[i].type == type && ev[i].code == code &&
		    ev[i].value == value)
			return (1);
	return (0);
}

/*
 * Reads one record, waiting up to ms milliseconds.  Returns the bytes
 * of data after the header, or -1 if none came.
 */
static int
read_record(int fd, struct bthid_record *rec, uint8_t *data, size_t size,
    int ms)
{
	uint8_t buf[sizeof(*rec) + BTHID_MAX_REPORT];
	struct pollfd pfd;
	ssize_t n;
	size_t len;

	pfd.fd = fd;
	pfd.events = POLLIN;
	if (poll(&pfd, 1, ms) <= 0)
		return (-1);
	n = read(fd, buf, sizeof(buf));
	if (n < (ssize_t)sizeof(*rec))
		return (-1);
	memcpy(rec, buf, sizeof(*rec));
	len = n - sizeof(*rec);
	memcpy(data, buf + sizeof(*rec), len < size ? len : size);
	return ((int)len);
}

/* Whether rec is an OUTPUT record of a keyboard LED report. */
static int
is_led_output(const struct bthid_record *rec, int len)
{
	return (rec->operation == BTHID_OP_OUTPUT && rec->report_type == 2 &&
	    rec->report_id == 0 && rec->reserved == 0 && rec->sequence == 0 &&
	    rec->value == 0 && rec->length == KBD_OUT_LEN &&
	    len == KBD_OUT_LEN);
}

/* Reads and throws away what waits; returns how many records. */
static int
drain(int fd)
{
	struct bthid_record rec;
	uint8_t data[BTHID_MAX_REPORT];
	int n = 0;

	while (read_record(fd, &rec, data, sizeof(data), 100) != -1)
		n++;
	return (n);
}

/* Changes an LED through the keyboard's input device. */
static int
set_led(int evfd, int code, int on)
{
	struct input_event ev[2];

	memset(ev, 0, sizeof(ev));
	ev[0].type = EV_LED;
	ev[0].code = code;
	ev[0].value = on;
	ev[1].type = EV_SYN;
	ev[1].code = SYN_REPORT;
	return (write(evfd, ev, sizeof(ev)) == (ssize_t)sizeof(ev) ? 0 : -1);
}

/* The LED checks; the keyboard exists and READY has been read. */
static void
check_leds(int fd, int evfd, int wait_caps)
{
	struct bthid_record rec;
	struct kevent kev;
	struct timespec ts;
	struct pollfd pfd;
	uint8_t data[BTHID_MAX_REPORT];
	char line[160];
	int kq, len, i, n, seen;

	/* Start from Caps Lock off, whatever the console's state was. */
	set_led(evfd, LED_CAPSL, 0);
	drain(fd);

	pfd.fd = fd;
	pfd.events = POLLIN;
	check(poll(&pfd, 1, 0) == 0, "poll: nothing waits");
	kq = kqueue();
	EV_SET(&kev, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	check_errno(kevent(kq, &kev, 1, NULL, 0, NULL), 0,
	    "kqueue: EVFILT_READ added");
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	check(kevent(kq, NULL, 0, &kev, 1, &ts) == 0, "kqueue: nothing waits");

	check_errno(set_led(evfd, LED_CAPSL, 1), 0,
	    "evdev: Caps Lock LED on");
	check(poll(&pfd, 1, 1000) == 1 && (pfd.revents & POLLIN) != 0,
	    "poll: a record waits");
	ts.tv_sec = 1;
	n = kevent(kq, NULL, 0, &kev, 1, &ts);
	snprintf(line, sizeof(line), "kqueue: a record of %jd bytes waits "
	    "(wanted 17)", n == 1 ? (intmax_t)kev.data : (intmax_t)-1);
	check(n == 1 && kev.filter == EVFILT_READ && kev.data == 17 &&
	    (kev.flags & EV_EOF) == 0, line);

	len = read_record(fd, &rec, data, sizeof(data), 1000);
	snprintf(line, sizeof(line), "OUTPUT with Caps Lock on: operation %u, "
	    "type %u, length %d, data 0x%02x", rec.operation, rec.report_type,
	    len, len > 0 ? data[0] : 0);
	check(len != -1 && is_led_output(&rec, len) &&
	    (data[0] & KBD_LED_CAPS) != 0, line);

	check_errno(set_led(evfd, LED_CAPSL, 0), 0,
	    "evdev: Caps Lock LED off");
	len = read_record(fd, &rec, data, sizeof(data), 1000);
	snprintf(line, sizeof(line), "OUTPUT with Caps Lock off: data 0x%02x",
	    len > 0 ? data[0] : 0);
	check(len != -1 && is_led_output(&rec, len) &&
	    (data[0] & KBD_LED_CAPS) == 0, line);
	check(kevent(kq, NULL, 0, &kev, 1, &(struct timespec){ 0, 0 }) == 0,
	    "kqueue: nothing waits after reading");
	close(kq);

	/* The queue holds 64; later ones are refused, and the first stay. */
	for (i = 0; i < 70; i++)
		set_led(evfd, LED_CAPSL, (i & 1) == 0);
	n = 0;
	seen = 1;
	while ((len = read_record(fd, &rec, data, sizeof(data), 100)) != -1) {
		if (!is_led_output(&rec, len) ||
		    ((data[0] & KBD_LED_CAPS) != 0) != ((n & 1) == 0))
			seen = 0;
		n++;
	}
	snprintf(line, sizeof(line),
	    "queue: 70 LED changes, %d records kept (wanted 64)", n);
	check(n == BTHID_QUEUE_LENGTH, line);
	check(seen, "queue: the kept records are the first, in order");
	set_led(evfd, LED_CAPSL, 0);
	drain(fd);

	if (!wait_caps)
		return;
	printf("press Caps Lock twice on the laptop's keyboard "
	    "(15 seconds)\n");
	fflush(stdout);
	n = 0;
	seen = 0;
	for (i = 0; i < 150 && n < 2; i++) {
		len = read_record(fd, &rec, data, sizeof(data), 100);
		if (len == -1 || !is_led_output(&rec, len))
			continue;
		printf("      OUTPUT: Caps Lock %s\n",
		    (data[0] & KBD_LED_CAPS) != 0 ? "on" : "off");
		if ((data[0] & KBD_LED_CAPS) != 0)
			seen = 1;
		n++;
	}
	check(seen, "a real Caps Lock reached the fake keyboard as OUTPUT");
}

/* Errors of write(2) on a created device whose reports are len long. */
static void
check_write_errors(int fd, size_t len)
{
	static uint8_t buf[BTHID_MAX_REPORT + 1];
	char line[96];

	check_errno(write(fd, buf, 0) == -1 ? -1 : 0, EINVAL, "write 0 bytes");
	snprintf(line, sizeof(line), "write %zu bytes, one too many",
	    len + 1);
	check_errno(write(fd, buf, len + 1) == -1 ? -1 : 0, EMSGSIZE, line);
	check_errno(write(fd, buf, sizeof(buf)) == -1 ? -1 : 0, EMSGSIZE,
	    "write 1025 bytes");
}

static void
mouse_write(int fd, int8_t dx, int8_t dy, const char *what)
{
	uint8_t r[MOUSE_REPORT_LEN] = { 0, (uint8_t)dx, (uint8_t)dy };

	check_errno(write(fd, r, sizeof(r)) == (ssize_t)sizeof(r) ? 0 : -1, 0,
	    what);
}

/* Creates the mouse, checks it, moves it, and closes it. */
static void
test_mouse(const char *id, int visible, int wait_s)
{
	struct input_event ev[16];
	struct bthid_record rec;
	char line[160], small[8];
	int fd, fd2, evunit, evfd, flags, n, i, side;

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

	evunit = check_tree(MOUSE_NAME, "hms");
	evfd = evunit == -1 ? -1 : open_evdev(evunit, !visible);

	check_write_errors(fd, MOUSE_REPORT_LEN);

	if (evfd != -1 && !visible) {
		/* Right 5 and up 3, then back; both must come out of evdev. */
		mouse_write(fd, 5, -3, "write: move right 5, up 3");
		n = read_frame(evfd, ev, 16);
		check(n > 0 && has_event(ev, n, EV_REL, REL_X, 5) &&
		    has_event(ev, n, EV_REL, REL_Y, -3),
		    "evdev: REL_X 5 and REL_Y -3");
		mouse_write(fd, -5, 3, "write: move back");
		n = read_frame(evfd, ev, 16);
		check(n > 0 && has_event(ev, n, EV_REL, REL_X, -5) &&
		    has_event(ev, n, EV_REL, REL_Y, 3),
		    "evdev: REL_X -5 and REL_Y 3");
	}
	if (visible) {
		/* Round a square of 4 x 10 x 5 = 50 pixels a side, slowly. */
		printf("moving the pointer round a small square\n");
		for (side = 0; side < 4; side++) {
			for (i = 0; i < 10; i++) {
				mouse_write(fd, side == 0 ? 5 : side == 2 ? -5 : 0,
				    side == 1 ? 5 : side == 3 ? -5 : 0,
				    "write: one step");
				usleep(50000);
			}
		}
	}
	if (evfd != -1)
		close(evfd);

	if (wait_s > 0) {
		printf("waiting %d seconds; look with devinfo(8)\n", wait_s);
		sleep(wait_s);
	}

	/* Closing removes it all before close(2) returns. */
	close(fd);
	check(find_bthid(MOUSE_NAME) == -1, "mouse: bthid device gone");
	check(find_evdev(MOUSE_NAME) == -1, "mouse: input device gone");

	/* Close at once after CREATE, while attaching may be under way. */
	fd = open_bthid();
	check_errno(create(fd, mouse_nvlist(id)), 0,
	    "CREATE, then close at once");
	check_errno(write(fd, "\0\0\0", MOUSE_REPORT_LEN) ==
	    MOUSE_REPORT_LEN ? 0 : -1, 0,
	    "write while attaching (dropped or delivered)");
	close(fd);
	check(find_bthid(MOUSE_NAME) == -1, "nothing left after the early close");
}

/*
 * Creates the keyboard, presses and releases Left Shift, checks its
 * LEDs, and closes it.
 */
static void
test_keyboard(const char *id, int wait_caps)
{
	uint8_t r[KBD_REPORT_LEN], data[BTHID_MAX_REPORT];
	struct input_event ev[16];
	struct bthid_record rec;
	char line[160];
	int fd, evunit, evfd, n, len, outputs, others;

	fd = open_bthid();
	check_errno(create(fd, device_nvlist(KBD_NAME, id, kbd_desc,
	    sizeof(kbd_desc))), 0, "CREATE, the keyboard");

	/* hkbd sets its LEDs while attaching, so OUTPUT comes first. */
	outputs = others = 0;
	for (;;) {
		len = read_record(fd, &rec, data, sizeof(data), 5000);
		if (len == -1 || rec.operation == BTHID_OP_READY)
			break;
		if (is_led_output(&rec, len))
			outputs++;
		else
			others++;
	}
	check(len != -1 && rec.operation == BTHID_OP_READY &&
	    rec.value == 0 && rec.length == 0, "keyboard: READY with 0");
	snprintf(line, sizeof(line), "keyboard: %d LED OUTPUT records before "
	    "READY, %d others (wanted 1 or more, 0)", outputs, others);
	check(outputs >= 1 && others == 0, line);

	evunit = check_tree(KBD_NAME, "hkbd");
	evfd = evunit == -1 ? -1 : open_evdev(evunit, 1);

	check_write_errors(fd, KBD_REPORT_LEN);

	if (evfd != -1) {
		memset(r, 0, sizeof(r));
		r[0] = KBD_MOD_LEFT_SHIFT;
		check_errno(write(fd, r, sizeof(r)) == (ssize_t)sizeof(r) ?
		    0 : -1, 0, "write: Left Shift down");
		n = read_frame(evfd, ev, 16);
		check(n > 0 && has_event(ev, n, EV_KEY, KEY_LEFTSHIFT, 1),
		    "evdev: KEY_LEFTSHIFT pressed");

		memset(r, 0, sizeof(r));
		check_errno(write(fd, r, sizeof(r)) == (ssize_t)sizeof(r) ?
		    0 : -1, 0, "write: all keys released");
		n = read_frame(evfd, ev, 16);
		check(n > 0 && has_event(ev, n, EV_KEY, KEY_LEFTSHIFT, 0),
		    "evdev: KEY_LEFTSHIFT released");

		check_leds(fd, evfd, wait_caps);
		close(evfd);
	}

	close(fd);
	check(find_bthid(KBD_NAME) == -1, "keyboard: bthid device gone");
	check(find_evdev(KBD_NAME) == -1, "keyboard: input device gone");
}

int
main(int argc, char **argv)
{
	char id[64];
	int ch, visible, wait_caps, wait_s;

	visible = 0;
	wait_caps = 0;
	wait_s = 0;
	while ((ch = getopt(argc, argv, "cp:vw:")) != -1) {
		switch (ch) {
		case 'c':
			wait_caps = 1;
			break;
		case 'p':
			path = optarg;
			break;
		case 'v':
			visible = 1;
			break;
		case 'w':
			wait_s = atoi(optarg);
			break;
		default:
			fprintf(stderr,
			    "usage: bthid_fake [-cv] [-p path] [-w seconds]\n");
			return (2);
		}
	}

	check(find_bthid(MOUSE_NAME) == -1 && find_bthid(KBD_NAME) == -1,
	    "no fake device exists before the test");

	check_create_errors();

	snprintf(id, sizeof(id), "bthid-fake-%d-mouse", (int)getpid());
	test_mouse(id, visible, wait_s);

	snprintf(id, sizeof(id), "bthid-fake-%d-keyboard", (int)getpid());
	test_keyboard(id, wait_caps);

	printf("%s: %d check%s failed\n", failures == 0 ? "PASS" : "FAIL",
	    failures, failures == 1 ? "" : "s");
	return (failures == 0 ? 0 : 1);
}
