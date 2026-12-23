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
 * The fake-device program for bthid (tasks A3 to A7).  It plays a
 * mouse and a keyboard with FreeBSD's own boot-protocol descriptors, a
 * touchpad and a gamepad, so no Bluetooth is needed.  Each must appear as bthid, hidbus and hms or
 * hkbd, with an input device of bus type Bluetooth, carry input reports
 * through write(2), and go away on close.  The keyboard's LEDs must come
 * back as OUTPUT records, seen by read(2), poll(2) and kqueue(2).  It
 * also checks the errors of BTHID_CREATE and write(2), and the queue
 * limit.  The touchpad's driver, hmt, asks questions while attaching;
 * they are answered correctly, with an error, late and not at all, and
 * the touchpad is closed with a question open.  It sets
 * hw.bthid.timeout_ms for that, and puts it back.  The link is taken
 * down with a question open and with an LED change; held buttons, keys
 * and a stick are released as docs/bthid.md, section 6, says; and
 * devices are suspended and resumed with devctl(8)'s library.  The
 * gamepad needs the hgame driver loaded.  Run as root with bthid loaded.  Prints one line per check;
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
#include <devctl.h>
#include <dev/hid/bthid.h>
#include <dev/hid/hidrdesc.h>

#include <errno.h>
#include <stdint.h>
#include <time.h>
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

/*
 * A touchpad that hmt and hconf accept (hmt_hid_parse() in hmt.c, and
 * hconf.c), written from FreeBSD's own sources: the item bytes as
 * hid_get_item() in hid.c reads them (prefix = tag << 4 | type << 2 |
 * size; Main 0, Global 1, Local 2), the usages from hid.h, and the
 * collection types from hidrdesc.h.  Input report 1 is one finger, the
 * contact count and the touchpad's own button.  Feature reports: 2 is
 * Contact Count Maximum and 3 Button Type, which hmt asks for while
 * attaching; 4 is Input Mode, which hconf sets for hmt.
 */
static const uint8_t touchpad_desc[] = {
	0x05, 0x0d,		/* Usage Page (Digitizers)		*/
	0x09, 0x05,		/* Usage (Touch Pad)			*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x85, 0x01,		/*   Report ID (1)			*/
	0x09, 0x22,		/*   Usage (Finger)			*/
	0xa1, 0x00,		/*   Collection (Physical)		*/
	0x09, 0x42,		/*     Usage (Tip Switch)		*/
	0x15, 0x00,		/*     Logical Minimum (0)		*/
	0x25, 0x01,		/*     Logical Maximum (1)		*/
	0x75, 0x01,		/*     Report Size (1)			*/
	0x95, 0x01,		/*     Report Count (1)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x75, 0x07,		/*     Report Size (7)			*/
	0x81, 0x01,		/*     Input (Const)			*/
	0x09, 0x51,		/*     Usage (Contact Identifier)	*/
	0x25, 0x0f,		/*     Logical Maximum (15)		*/
	0x75, 0x08,		/*     Report Size (8)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x05, 0x01,		/*     Usage Page (Generic Desktop)	*/
	0x09, 0x30,		/*     Usage (X)			*/
	0x26, 0xff, 0x0f,	/*     Logical Maximum (4095)		*/
	0x75, 0x10,		/*     Report Size (16)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x09, 0x31,		/*     Usage (Y)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0xc0,			/*   End Collection			*/
	0x05, 0x0d,		/*   Usage Page (Digitizers)		*/
	0x09, 0x54,		/*   Usage (Contact Count)		*/
	0x25, 0x05,		/*   Logical Maximum (5)		*/
	0x75, 0x08,		/*   Report Size (8)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x05, 0x09,		/*   Usage Page (Button)		*/
	0x09, 0x01,		/*   Usage (Button 1)			*/
	0x25, 0x01,		/*   Logical Maximum (1)		*/
	0x75, 0x01,		/*   Report Size (1)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x75, 0x07,		/*   Report Size (7)			*/
	0x81, 0x01,		/*   Input (Const)			*/
	0x05, 0x0d,		/*   Usage Page (Digitizers)		*/
	0x85, 0x02,		/*   Report ID (2)			*/
	0x09, 0x55,		/*   Usage (Contact Count Maximum)	*/
	0x25, 0x05,		/*   Logical Maximum (5)		*/
	0x75, 0x08,		/*   Report Size (8)			*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0x85, 0x03,		/*   Report ID (3)			*/
	0x09, 0x59,		/*   Usage (Button Type)		*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0xc0,			/* End Collection			*/
	0x09, 0x0e,		/* Usage (Device Configuration)		*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x85, 0x04,		/*   Report ID (4)			*/
	0x09, 0x52,		/*   Usage (Input Mode)			*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0xc0,			/* End Collection			*/
};

#define	TP_NAME			"bthid fake touchpad"
#define	TP_FEATURE		3	/* report_type of a feature report */
#define	TP_RID_CONT_MAX		2
#define	TP_RID_BTN_TYPE		3
#define	TP_RID_INPUT_MODE	4
#define	TP_INPUT_MODE_MT	3	/* HCONF_INPUT_MODE_MT_TOUCHPAD, hconf.h */
/*
 * Contacts when the Contact Count Maximum question fails: hmt keeps the
 * descriptor's Logical Maximum for it (hmt_hid_parse() in hmt.c).
 */
#define	TP_DEFAULT_CONTACTS	5

/*
 * A gamepad that hgame accepts (hgame.c), written like the touchpad:
 * two buttons, a stick (X, Y) and a hat switch with a null state, so
 * that a value of 8 means "not pressed" (hgame_hat_switch_cb()).
 * Report: buttons, X, Y, hat; no ID.
 */
static const uint8_t gamepad_desc[] = {
	0x05, 0x01,		/* Usage Page (Generic Desktop)		*/
	0x09, 0x05,		/* Usage (Game Pad)			*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x05, 0x09,		/*   Usage Page (Button)		*/
	0x19, 0x01,		/*   Usage Minimum (1)			*/
	0x29, 0x02,		/*   Usage Maximum (2)			*/
	0x15, 0x00,		/*   Logical Minimum (0)		*/
	0x25, 0x01,		/*   Logical Maximum (1)		*/
	0x75, 0x01,		/*   Report Size (1)			*/
	0x95, 0x02,		/*   Report Count (2)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x75, 0x06,		/*   Report Size (6)			*/
	0x95, 0x01,		/*   Report Count (1)			*/
	0x81, 0x01,		/*   Input (Const)			*/
	0x05, 0x01,		/*   Usage Page (Generic Desktop)	*/
	0x09, 0x30,		/*   Usage (X)				*/
	0x09, 0x31,		/*   Usage (Y)				*/
	0x26, 0xff, 0x00,	/*   Logical Maximum (255)		*/
	0x75, 0x08,		/*   Report Size (8)			*/
	0x95, 0x02,		/*   Report Count (2)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x09, 0x39,		/*   Usage (Hat Switch)			*/
	0x25, 0x07,		/*   Logical Maximum (7)		*/
	0x75, 0x04,		/*   Report Size (4)			*/
	0x95, 0x01,		/*   Report Count (1)			*/
	0x81, 0x42,		/*   Input (Data,Var,Abs,Null State)	*/
	0x81, 0x01,		/*   Input (Const)			*/
	0xc0,			/* End Collection			*/
};

#define	GP_NAME			"bthid fake gamepad"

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

static int
set_link(int fd, uint32_t up)
{
	return (ioctl(fd, BTHID_SET_LINK, &up));
}

/*
 * Writes a report and returns the frame of events it made, or -1.
 * Events already waiting are thrown away first: hkbd echoes every LED
 * change into its input device (evdev_push_leds() in hkbd.c), and
 * nothing else reads them.
 */
static int
write_frame(int fd, int evfd, const void *r, size_t len,
    struct input_event *ev, int max)
{
	struct input_event old;

	while (read(evfd, &old, sizeof(old)) == (ssize_t)sizeof(old))
		;
	if (write(fd, r, len) != (ssize_t)len)
		return (-1);
	return (read_frame(evfd, ev, max));
}

/* Whether the frame holds any event of this type and code. */
static int
has_code(const struct input_event *ev, int n, int type, int code)
{
	int i;

	for (i = 0; i < n; i++)
		if (ev[i].type == type && ev[i].code == code)
			return (1);
	return (0);
}

/*
 * Suspends and resumes bthidN through devctl(8)'s library; returns the
 * seconds the resume took, or -1.
 */
static double now_s(void);

static double
suspend_resume(const char *name, const char *what)
{
	char dev[32], line[96];
	double t;
	int unit;

	unit = find_bthid(name);
	snprintf(dev, sizeof(dev), "bthid%d", unit);
	snprintf(line, sizeof(line), "%s: devctl suspend %s", what, dev);
	check_errno(unit == -1 ? -1 : devctl_suspend(dev), 0, line);
	t = now_s();
	snprintf(line, sizeof(line), "%s: devctl resume %s", what, dev);
	check_errno(unit == -1 ? -1 : devctl_resume(dev), 0, line);
	return (now_s() - t);
}

/*
 * The keyboard, task A7: input and OUTPUT go on while the link is
 * down; a held key in the key array is released by a report of zeros
 * (docs/bthid.md, 6); Shift still works after suspend and resume.
 */
static void
check_keyboard_a7(int fd, int evfd)
{
	struct input_event ev[16];
	struct bthid_record rec;
	uint8_t r[KBD_REPORT_LEN], data[BTHID_MAX_REPORT];
	int n, len;

	check_errno(set_link(fd, 0), 0, "link down");
	check_errno(set_led(evfd, LED_CAPSL, 1), 0,
	    "link down: Caps Lock LED on");
	len = read_record(fd, &rec, data, sizeof(data), 1000);
	check(len != -1 && is_led_output(&rec, len) &&
	    (data[0] & KBD_LED_CAPS) != 0, "link down: OUTPUT still queued");
	set_led(evfd, LED_CAPSL, 0);
	drain(fd);
	memset(r, 0, sizeof(r));
	r[0] = KBD_MOD_LEFT_SHIFT;
	n = write_frame(fd, evfd, r, sizeof(r), ev, 16);
	check(n > 0 && has_event(ev, n, EV_KEY, KEY_LEFTSHIFT, 1),
	    "link down: input still delivered");
	memset(r, 0, sizeof(r));
	n = write_frame(fd, evfd, r, sizeof(r), ev, 16);
	check(n > 0 && has_event(ev, n, EV_KEY, KEY_LEFTSHIFT, 0),
	    "link down: and released");
	check_errno(set_link(fd, 1), 0, "link up");
	check_errno(set_link(fd, 1), 0, "link up again, not an error");
	check_errno(set_link(fd, 2), EINVAL, "link set to 2");

	/*
	 * F13 (usage 0x68; KEY_F13 in evdev_utils.c) held in the key
	 * array, then the release report: the same, with the array 0.
	 */
	memset(r, 0, sizeof(r));
	r[2] = 0x68;
	n = write_frame(fd, evfd, r, sizeof(r), ev, 16);
	check(n > 0 && has_event(ev, n, EV_KEY, KEY_F13, 1),
	    "release: F13 held");
	r[2] = 0;
	n = write_frame(fd, evfd, r, sizeof(r), ev, 16);
	check(n > 0 && has_event(ev, n, EV_KEY, KEY_F13, 0),
	    "release: a key array of 0 releases F13");

	(void)suspend_resume(KBD_NAME, "keyboard");
	drain(fd);	/* LEDs set again on resume, if any */
	memset(r, 0, sizeof(r));
	r[0] = KBD_MOD_LEFT_SHIFT;
	n = write_frame(fd, evfd, r, sizeof(r), ev, 16);
	check(n > 0 && has_event(ev, n, EV_KEY, KEY_LEFTSHIFT, 1),
	    "after resume: Shift works");
	memset(r, 0, sizeof(r));
	(void)write_frame(fd, evfd, r, sizeof(r), ev, 16);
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

		/* Left button held, then the release report (section 6). */
		{
			uint8_t r1[MOUSE_REPORT_LEN] = { 0x01, 0, 0 };
			uint8_t r0[MOUSE_REPORT_LEN] = { 0, 0, 0 };

			n = write_frame(fd, evfd, r1, sizeof(r1), ev, 16);
			check(n > 0 && has_event(ev, n, EV_KEY, BTN_LEFT, 1),
			    "release: left button held (grabbed)");
			n = write_frame(fd, evfd, r0, sizeof(r0), ev, 16);
			check(n > 0 && has_event(ev, n, EV_KEY, BTN_LEFT, 0),
			    "release: buttons 0 release it");
		}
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
		check_keyboard_a7(fd, evfd);
		close(evfd);
	}

	close(fd);
	check(find_bthid(KBD_NAME) == -1, "keyboard: bthid device gone");
	check(find_evdev(KBD_NAME) == -1, "keyboard: input device gone");
}

/* BTHID_ANSWER. */
static int
answer_raw(int fd, uint32_t seq, uint32_t error, const void *data,
    uint32_t len, uint32_t reserved)
{
	struct bthid_answer ba;

	ba.sequence = seq;
	ba.error = error;
	ba.length = len;
	ba.reserved = reserved;
	ba.data = (uint64_t)(uintptr_t)data;
	return (ioctl(fd, BTHID_ANSWER, &ba));
}

static int
answer(int fd, uint32_t seq, uint32_t error, const void *data, uint32_t len)
{
	return (answer_raw(fd, seq, error, data, len, 0));
}

static u_int saved_timeout;

static void
set_timeout(u_int ms)
{
	if (sysctlbyname("hw.bthid.timeout_ms", NULL, NULL, &ms,
	    sizeof(ms)) != 0) {
		fprintf(stderr, "bthid_fake: hw.bthid.timeout_ms: %s\n",
		    strerror(errno));
		exit(1);
	}
}

static void
restore_timeout(void)
{
	if (saved_timeout != 0)
		set_timeout(saved_timeout);
}

static double
now_s(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec + ts.tv_nsec / 1e9);
}

/* Whether rec is the question expected: op, feature report rid. */
static int
is_question(const struct bthid_record *rec, int len, int op, int rid)
{
	return (len != -1 && rec->operation == op &&
	    rec->report_type == TP_FEATURE && rec->report_id == rid &&
	    rec->reserved == 0 && rec->sequence != 0);
}

/*
 * The unit of the touchpad's input device: the name hmt gives it starts
 * with ours.  -1 if there is none.
 */
static int
find_tp_evdev(void)
{
	char oid[64], buf[128];
	struct input_id id;
	size_t len;
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(oid, sizeof(oid), "kern.evdev.input.%d.name", unit);
		if (sysctl_string(oid, buf, sizeof(buf)) != 0 ||
		    strncmp(buf, TP_NAME, strlen(TP_NAME)) != 0)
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
 * After READY: hmt and hconf attached, and the touchpad has the number
 * of contacts wanted, seen as the slots of its input device.
 */
static void
check_touchpad(const char *round, int contacts)
{
	struct input_absinfo ai;
	char parent[32], line[160];
	int unit, hidbus, ev, fd;

	unit = find_bthid(TP_NAME);
	snprintf(line, sizeof(line), "%s: bthid device found: bthid%d", round,
	    unit);
	check(unit != -1, line);
	if (unit == -1)
		return;
	snprintf(parent, sizeof(parent), "bthid%d", unit);
	hidbus = find_child("hidbus", parent);
	if (hidbus == -1) {
		check(0, "hidbus under the touchpad");
		return;
	}
	snprintf(parent, sizeof(parent), "hidbus%d", hidbus);
	snprintf(line, sizeof(line), "%s: hmt and hconf under %s", round,
	    parent);
	check(find_child("hmt", parent) != -1 &&
	    find_child("hconf", parent) != -1, line);

	ev = find_tp_evdev();
	snprintf(line, sizeof(line), "/dev/input/event%d", ev);
	fd = ev == -1 ? -1 : open(line, O_RDONLY | O_NONBLOCK);
	memset(&ai, 0, sizeof(ai));
	if (fd == -1 || ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &ai) != 0)
		ai.maximum = -1;
	if (fd != -1)
		close(fd);
	snprintf(line, sizeof(line), "%s: touchpad with %d contacts "
	    "(wanted %d)", round, ai.maximum + 1, contacts);
	check(ai.maximum + 1 == contacts, line);
}

/* Reads up to READY, throwing away anything else; returns its value. */
static int
read_to_ready(int fd, int ms)
{
	struct bthid_record rec;
	uint8_t data[BTHID_MAX_REPORT];

	for (;;) {
		if (read_record(fd, &rec, data, sizeof(data), ms) == -1)
			return (-1);
		if (rec.operation == BTHID_OP_READY)
			return ((int)rec.value);
	}
}

static int
create_touchpad(const char *id)
{
	int fd;

	fd = open_bthid();
	check_errno(create(fd, device_nvlist(TP_NAME, id, touchpad_desc,
	    sizeof(touchpad_desc))), 0, "CREATE, the touchpad");
	return (fd);
}

/* Round 1: every question answered, after every wrong answer is refused. */
static void
touchpad_answered(const char *id)
{
	static const uint8_t cont_max[] = { TP_RID_CONT_MAX, 3 };
	static const uint8_t btn_type[] = { TP_RID_BTN_TYPE, 0 };
	uint8_t data[BTHID_MAX_REPORT], buf[4];
	struct bthid_record rec;
	struct pollfd pfd;
	char line[160];
	int fd, len, n;

	set_timeout(5000);
	fd = create_touchpad(id);

	/* Test 5: an answer before the question was read is refused. */
	pfd.fd = fd;
	pfd.events = POLLIN;
	check(poll(&pfd, 1, 5000) == 1, "answered: a question waits");
	check_errno(answer(fd, 1, 0, cont_max, sizeof(cont_max)), ESRCH,
	    "answer before the question was read");

	/* Contact Count Maximum, before READY. */
	len = read_record(fd, &rec, data, sizeof(data), 5000);
	snprintf(line, sizeof(line), "GET Contact Count Maximum: operation %u, "
	    "type %u, ID %u, sequence %u, value %u, length %d", rec.operation,
	    rec.report_type, rec.report_id, rec.sequence, rec.value, len);
	check(is_question(&rec, len, BTHID_OP_GET, TP_RID_CONT_MAX) &&
	    rec.sequence == 1 && rec.value == sizeof(cont_max) &&
	    rec.length == 0 && len == 0, line);

	/* Every wrong answer is refused, and the question still waits. */
	check_errno(answer(fd, 99, 0, cont_max, sizeof(cont_max)), ESRCH,
	    "answer under a wrong number");
	check_errno(answer_raw(fd, 1, 0, cont_max, sizeof(cont_max), 1),
	    EINVAL, "answer with reserved not 0");
	check_errno(answer(fd, 1, ELAST + 1, NULL, 0), EINVAL,
	    "answer with an error above ELAST");
	memcpy(buf, cont_max, sizeof(cont_max));
	buf[2] = 0;
	check_errno(answer(fd, 1, 0, buf, 3), EMSGSIZE,
	    "answer longer than asked for");
	buf[0] = 9;
	check_errno(answer(fd, 1, 0, buf, 2), EINVAL,
	    "answer with the wrong report ID");
	check_errno(answer(fd, 1, 0, NULL, 0), EINVAL,
	    "GET answered with no data");
	check_errno(answer(fd, 1, EIO, cont_max, sizeof(cont_max)), EINVAL,
	    "answer with an error and data");
	check_errno(answer(fd, 1, 0, (void *)8, 2), EFAULT,
	    "answer from a bad address");
	check_errno(answer(fd, 1, 0, cont_max, sizeof(cont_max)), 0,
	    "answer: 3 contacts");
	check_errno(answer(fd, 1, 0, cont_max, sizeof(cont_max)), ESRCH,
	    "the same answer again");

	/* Button Type: 0 means a click-pad. */
	len = read_record(fd, &rec, data, sizeof(data), 5000);
	check(is_question(&rec, len, BTHID_OP_GET, TP_RID_BTN_TYPE) &&
	    rec.sequence == 2, "GET Button Type, sequence 2");
	check_errno(answer(fd, rec.sequence, 0, btn_type, sizeof(btn_type)),
	    0, "answer: button type 0");

	/* Input Mode, set by hconf for hmt. */
	len = read_record(fd, &rec, data, sizeof(data), 5000);
	snprintf(line, sizeof(line), "SET Input Mode: length %d, data %02x %02x "
	    "(wanted 2, 04 03)", len, len > 0 ? data[0] : 0,
	    len > 1 ? data[1] : 0);
	check(is_question(&rec, len, BTHID_OP_SET, TP_RID_INPUT_MODE) &&
	    rec.value == 0 && len == 2 && data[0] == TP_RID_INPUT_MODE &&
	    data[1] == TP_INPUT_MODE_MT, line);
	check_errno(answer(fd, rec.sequence, 0, data, 1), EINVAL,
	    "SET answered with data");
	check_errno(answer(fd, rec.sequence, 0, NULL, 0), 0, "answer: done");

	n = read_to_ready(fd, 5000);
	snprintf(line, sizeof(line), "answered: READY with %d", n);
	check(n == 0, line);
	check_touchpad("answered", 3);
	close(fd);
	check(find_bthid(TP_NAME) == -1, "answered: touchpad gone");
}

/* Round 2: every question answered with an error; hmt still attaches. */
static void
touchpad_errors(const char *id)
{
	uint8_t data[BTHID_MAX_REPORT];
	struct bthid_record rec;
	char line[96];
	int fd, len, n, asked;

	set_timeout(5000);
	fd = create_touchpad(id);
	asked = 0;
	for (;;) {
		len = read_record(fd, &rec, data, sizeof(data), 5000);
		if (len == -1 || rec.operation == BTHID_OP_READY)
			break;
		if (rec.sequence != 0 &&
		    answer(fd, rec.sequence, EIO, NULL, 0) == 0)
			asked++;
	}
	snprintf(line, sizeof(line),
	    "errors: %d questions answered with EIO (wanted 3)", asked);
	check(asked == 3, line);
	n = len == -1 ? -1 : (int)rec.value;
	snprintf(line, sizeof(line), "errors: READY with %d", n);
	check(n == 0, line);
	check_touchpad("errors", TP_DEFAULT_CONTACTS);
	close(fd);
	check(find_bthid(TP_NAME) == -1, "errors: touchpad gone");
}

/* Round 3, test 4: a question left to time out; its late answer. */
static void
touchpad_late(const char *id)
{
	static const uint8_t btn_type[] = { TP_RID_BTN_TYPE, 0 };
	uint8_t data[BTHID_MAX_REPORT];
	struct bthid_record rec;
	uint32_t first;
	char line[96];
	int fd, len, n;

	set_timeout(1000);
	fd = create_touchpad(id);
	len = read_record(fd, &rec, data, sizeof(data), 5000);
	check(is_question(&rec, len, BTHID_OP_GET, TP_RID_CONT_MAX),
	    "late: GET Contact Count Maximum, not answered");
	first = rec.sequence;

	/* After a second, it times out and the next question comes. */
	len = read_record(fd, &rec, data, sizeof(data), 3000);
	check(is_question(&rec, len, BTHID_OP_GET, TP_RID_BTN_TYPE) &&
	    rec.sequence == first + 1, "late: then GET Button Type");
	check_errno(answer(fd, first, EIO, NULL, 0), ESRCH,
	    "late: the answer to the first question");
	check_errno(answer(fd, rec.sequence, 0, btn_type, sizeof(btn_type)),
	    0, "late: the second question takes its own answer");

	/* The third is not answered either. */
	len = read_record(fd, &rec, data, sizeof(data), 3000);
	check(is_question(&rec, len, BTHID_OP_SET, TP_RID_INPUT_MODE),
	    "late: SET Input Mode, not answered");
	n = read_to_ready(fd, 3000);
	snprintf(line, sizeof(line), "late: READY with %d", n);
	check(n == 0, line);
	check_touchpad("late", TP_DEFAULT_CONTACTS);
	close(fd);
	check(find_bthid(TP_NAME) == -1, "late: touchpad gone");
}

/* Round 4: questions never read are removed when they time out. */
static void
touchpad_unread(const char *id)
{
	uint8_t data[BTHID_MAX_REPORT];
	struct bthid_record rec;
	int fd, len, flags;

	set_timeout(1000);
	fd = create_touchpad(id);
	sleep(4);	/* Three questions of a second each */
	len = read_record(fd, &rec, data, sizeof(data), 3000);
	check(len != -1 && rec.operation == BTHID_OP_READY && rec.value == 0,
	    "unread: the questions are gone; READY is first");
	flags = fcntl(fd, F_GETFL);
	fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	check_errno(read(fd, data, sizeof(data)) == -1 ? -1 : 0, EAGAIN,
	    "unread: nothing else waits");
	check_touchpad("unread", TP_DEFAULT_CONTACTS);
	close(fd);
	check(find_bthid(TP_NAME) == -1, "unread: touchpad gone");
}

/* Round 5: closing with a question open ends it at once. */
static void
touchpad_close(const char *id)
{
	uint8_t data[BTHID_MAX_REPORT];
	struct bthid_record rec;
	char line[96];
	double t;
	int fd, len;

	set_timeout(5000);
	fd = create_touchpad(id);
	len = read_record(fd, &rec, data, sizeof(data), 5000);
	check(is_question(&rec, len, BTHID_OP_GET, TP_RID_CONT_MAX),
	    "close: a question is open");
	t = now_s();
	close(fd);
	t = now_s() - t;
	snprintf(line, sizeof(line), "close: took %.2f seconds (wanted under "
	    "1, the timeout being 5)", t);
	check(t < 1.0, line);
	check(find_bthid(TP_NAME) == -1 && find_tp_evdev() == -1,
	    "close: nothing left");
}

/* Answers the touchpad's three questions correctly; returns READY's value. */
static int
answer_all(int fd)
{
	static const uint8_t cont_max[] = { TP_RID_CONT_MAX, 3 };
	static const uint8_t btn_type[] = { TP_RID_BTN_TYPE, 0 };
	uint8_t data[BTHID_MAX_REPORT];
	struct bthid_record rec;
	int len;

	for (;;) {
		len = read_record(fd, &rec, data, sizeof(data), 5000);
		if (len == -1)
			return (-1);
		if (rec.operation == BTHID_OP_READY)
			return ((int)rec.value);
		if (rec.sequence == 0)
			continue;
		if (rec.operation == BTHID_OP_GET &&
		    rec.report_id == TP_RID_CONT_MAX)
			answer(fd, rec.sequence, 0, cont_max, sizeof(cont_max));
		else if (rec.operation == BTHID_OP_GET &&
		    rec.report_id == TP_RID_BTN_TYPE)
			answer(fd, rec.sequence, 0, btn_type, sizeof(btn_type));
		else
			answer(fd, rec.sequence, 0, NULL, 0);
	}
}

/* Test 7: the link goes down with a question open (docs/bthid.md, 6). */
static void
touchpad_link(const char *id)
{
	static const uint8_t cont_max[] = { TP_RID_CONT_MAX, 3 };
	uint8_t data[BTHID_MAX_REPORT];
	struct bthid_record rec;
	char line[128];
	uint32_t first;
	double t;
	int fd, len, asked, n;

	set_timeout(5000);
	fd = open_bthid();
	check_errno(set_link(fd, 0), EINVAL, "link set before CREATE");
	close(fd);

	fd = create_touchpad(id);
	len = read_record(fd, &rec, data, sizeof(data), 5000);
	check(is_question(&rec, len, BTHID_OP_GET, TP_RID_CONT_MAX),
	    "link: a question is open");
	first = rec.sequence;
	t = now_s();
	check_errno(set_link(fd, 0), 0, "link: down");

	/* The others fail without being asked; READY comes at once. */
	asked = 0;
	for (;;) {
		len = read_record(fd, &rec, data, sizeof(data), 3000);
		if (len == -1 || rec.operation == BTHID_OP_READY)
			break;
		if (rec.sequence != 0)
			asked++;
	}
	t = now_s() - t;
	n = len == -1 ? -1 : (int)rec.value;
	snprintf(line, sizeof(line), "link: READY with %d after %.2f seconds, "
	    "%d more questions (wanted 0, under 1, 0)", n, t, asked);
	check(n == 0 && t < 1.0 && asked == 0, line);
	check_errno(answer(fd, first, 0, cont_max, sizeof(cont_max)), ESRCH,
	    "link: the open question was ended");
	check_touchpad("link", TP_DEFAULT_CONTACTS);
	check_errno(set_link(fd, 1), 0, "link: up");
	close(fd);
	check(find_bthid(TP_NAME) == -1, "link: touchpad gone");
}

/*
 * Test 11: suspend and resume.  hconf sets the input mode again on
 * resume, which fails at once, since the program would be stopped.
 */
static void
touchpad_suspend(const char *id)
{
	struct pollfd pfd;
	char dev[32], line[128];
	double t;
	int fd, n, unit;

	set_timeout(5000);
	fd = create_touchpad(id);
	n = answer_all(fd);
	check(n == 0, "suspend: touchpad ready, questions answered");
	t = suspend_resume(TP_NAME, "suspend");
	pfd.fd = fd;
	pfd.events = POLLIN;
	n = poll(&pfd, 1, 200);
	snprintf(line, sizeof(line), "suspend: resume took %.2f seconds, "
	    "nothing asked (wanted under 1)", t);
	check(t >= 0 && t < 1.0 && n == 0, line);
	check_touchpad("suspend", 3);

	/* Closing while suspended removes it all. */
	unit = find_bthid(TP_NAME);
	snprintf(dev, sizeof(dev), "bthid%d", unit);
	check_errno(unit == -1 ? -1 : devctl_suspend(dev), 0,
	    "suspend: suspended again");
	close(fd);
	check(find_bthid(TP_NAME) == -1 && find_tp_evdev() == -1,
	    "suspend: closed while suspended, nothing left");
}

/* The unit of an input device whose name starts with prefix, or -1. */
static int
find_evdev_prefix(const char *prefix)
{
	char oid[64], buf[128];
	struct input_id id;
	size_t len;
	int unit;

	for (unit = 0; unit < 256; unit++) {
		snprintf(oid, sizeof(oid), "kern.evdev.input.%d.name", unit);
		if (sysctl_string(oid, buf, sizeof(buf)) != 0 ||
		    strncmp(buf, prefix, strlen(prefix)) != 0)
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
 * Test 8, the gamepad: a button held, the stick pushed right and the hat
 * pointing right; the release report keeps the stick, sets the buttons
 * to 0 and the hat to 8, outside its range (docs/bthid.md, 6).
 */
static void
test_gamepad(void)
{
	uint8_t held[4] = { 0x01, 255, 128, 2 };
	uint8_t rel[4] = { 0x00, 255, 128, 8 };
	struct input_event ev[16];
	struct bthid_record rec;
	char id[64], parent[32], line[128];
	int fd, unit, hidbus, evunit, evfd, n;

	snprintf(id, sizeof(id), "bthid-fake-%d-gamepad", (int)getpid());
	fd = open_bthid();
	check_errno(create(fd, device_nvlist(GP_NAME, id, gamepad_desc,
	    sizeof(gamepad_desc))), 0, "CREATE, the gamepad");
	check(read(fd, &rec, sizeof(rec)) == (ssize_t)sizeof(rec) &&
	    rec.operation == BTHID_OP_READY && rec.value == 0,
	    "gamepad: READY with 0");
	unit = find_bthid(GP_NAME);
	snprintf(parent, sizeof(parent), "bthid%d", unit);
	hidbus = unit == -1 ? -1 : find_child("hidbus", parent);
	snprintf(parent, sizeof(parent), "hidbus%d", hidbus);
	n = hidbus == -1 ? -1 : find_child("hgame", parent);
	snprintf(line, sizeof(line), "gamepad: hgame under %s (needs hgame.ko)",
	    parent);
	check(n != -1, line);
	evunit = find_evdev_prefix(GP_NAME);
	evfd = evunit == -1 ? -1 : open_evdev(evunit, 1);
	if (evfd != -1) {
		n = write_frame(fd, evfd, held, sizeof(held), ev, 16);
		check(n > 0 && has_event(ev, n, EV_KEY, BTN_TRIGGER, 1) &&
		    has_event(ev, n, EV_ABS, ABS_X, 255) &&
		    has_event(ev, n, EV_ABS, ABS_HAT0X, 1),
		    "release: button, stick right, hat right");
		n = write_frame(fd, evfd, rel, sizeof(rel), ev, 16);
		check(n > 0 && has_event(ev, n, EV_KEY, BTN_TRIGGER, 0),
		    "release: the button comes up");
		check(n > 0 && has_event(ev, n, EV_ABS, ABS_HAT0X, 0),
		    "release: hat 8 centres the hat");
		check(n > 0 && !has_code(ev, n, EV_ABS, ABS_X),
		    "release: the stick stays where it was");
		close(evfd);
	}
	close(fd);
	check(find_bthid(GP_NAME) == -1, "gamepad: gone");
}

static void
test_touchpad(void)
{
	char id[64];
	size_t len = sizeof(saved_timeout);

	if (sysctlbyname("hw.bthid.timeout_ms", &saved_timeout, &len, NULL,
	    0) != 0) {
		check(0, "hw.bthid.timeout_ms exists");
		return;
	}
	atexit(restore_timeout);

	snprintf(id, sizeof(id), "bthid-fake-%d-touchpad", (int)getpid());
	touchpad_answered(id);
	touchpad_errors(id);
	touchpad_late(id);
	touchpad_unread(id);
	touchpad_close(id);
	touchpad_link(id);
	touchpad_suspend(id);
	restore_timeout();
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

	test_touchpad();

	test_gamepad();

	printf("%s: %d check%s failed\n", failures == 0 ? "PASS" : "FAIL",
	    failures, failures == 1 ? "" : "s");
	return (failures == 0 ? 0 : 1);
}
