/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2020 Vladimir Kondratyev <wulf@FreeBSD.org>
 * Copyright (c) 2020 Val Packett <val@packett.cool>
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

#include <sys/cdefs.h>
/*
 * Xbox Wireless Controller over Bluetooth LE (HID over GATT), as made by
 * bthid(4).  Adapted from xb360gp(4): the same evdev layout, so that the
 * controller looks to programs like a wired Xbox 360 gamepad.  hgame(4)
 * would attach otherwise, but it maps no Simulation Controls usages, so
 * the triggers would be lost, and it reads a hat switch as starting at 0.
 *
 * Which button number is which control was found by pressing each one
 * (fbsd-bt-update docs/log.md, K438 and K440).  Buttons 3, 6, 9 and 10
 * belong to no control and are not mapped.
 *
 * Tested on: Xbox Wireless Controller, Bluetooth vendor 0x045e product 0x0b13
 */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/sysctl.h>

#include <dev/evdev/input.h>
#include <dev/evdev/evdev.h>

#include <dev/hid/hgame.h>
#include <dev/hid/hid.h>
#include <dev/hid/hidbus.h>
#include <dev/hid/hidmap.h>

/* Usages not in hid.h, from share/misc/usb_hid_usages */
#define	XBOX_BTGP_HUS_ACCELERATOR	0x00c4	/* Simulation Controls */
#define	XBOX_BTGP_HUS_BRAKE		0x00c5	/* Simulation Controls */
#define	XBOX_BTGP_HUC_RECORD		0x00b2	/* Consumer */

#define	XBOX_BTGP_VENDOR		0x045e
#define	XBOX_BTGP_PRODUCT		0x0b13

#define XBOX_BTGP_MAP_BUT(number, code)	\
	{ HIDMAP_KEY(HUP_BUTTON, number, code) }
#define XBOX_BTGP_MAP_ABS_FLT(usage, code)	\
	{ HIDMAP_ABS(HUP_GENERIC_DESKTOP, HUG_##usage, code),	\
	    .fuzz = 16, .flat = 2048 }
#define XBOX_BTGP_MAP_SIM(usage, code)	\
	{ HIDMAP_ABS(HUP_SIMULATION, usage, code) }
#define XBOX_BTGP_MAP_GCB(usage, callback)	\
	{ HIDMAP_ANY_CB(HUP_GENERIC_DESKTOP, HUG_##usage, callback) }
#define XBOX_BTGP_FINALCB(cb)		\
	{ HIDMAP_FINAL_CB(&cb) }

static hidmap_cb_t	xbox_btgp_hat_switch_cb;

static const struct hidmap_item xbox_btgp_map[] = {
	XBOX_BTGP_MAP_BUT(1,		BTN_SOUTH),	/* A */
	XBOX_BTGP_MAP_BUT(2,		BTN_EAST),	/* B */
	XBOX_BTGP_MAP_BUT(4,		BTN_WEST),	/* X */
	XBOX_BTGP_MAP_BUT(5,		BTN_NORTH),	/* Y */
	XBOX_BTGP_MAP_BUT(7,		BTN_TL),	/* left bumper */
	XBOX_BTGP_MAP_BUT(8,		BTN_TR),	/* right bumper */
	XBOX_BTGP_MAP_BUT(11,		BTN_SELECT),	/* View */
	XBOX_BTGP_MAP_BUT(12,		BTN_START),	/* Menu */
	XBOX_BTGP_MAP_BUT(13,		BTN_MODE),	/* Xbox */
	XBOX_BTGP_MAP_BUT(14,		BTN_THUMBL),	/* left stick */
	XBOX_BTGP_MAP_BUT(15,		BTN_THUMBR),	/* right stick */
	{ HIDMAP_KEY(HUP_CONSUMER, XBOX_BTGP_HUC_RECORD, KEY_RECORD) }, /* Share */
	/* Up is already the low end on both sticks: nothing is inverted */
	XBOX_BTGP_MAP_ABS_FLT(X,	ABS_X),
	XBOX_BTGP_MAP_ABS_FLT(Y,	ABS_Y),
	XBOX_BTGP_MAP_ABS_FLT(Z,	ABS_RX),	/* right stick */
	XBOX_BTGP_MAP_ABS_FLT(RZ,	ABS_RY),
	XBOX_BTGP_MAP_SIM(XBOX_BTGP_HUS_BRAKE,		ABS_Z),	 /* left */
	XBOX_BTGP_MAP_SIM(XBOX_BTGP_HUS_ACCELERATOR,	ABS_RZ), /* right */
	XBOX_BTGP_MAP_GCB(HAT_SWITCH,	xbox_btgp_hat_switch_cb),
	XBOX_BTGP_FINALCB(		hgame_final_cb),
};

static const struct hid_device_id xbox_btgp_devs[] = {
	{ HID_BVP(BUS_BLUETOOTH, XBOX_BTGP_VENDOR, XBOX_BTGP_PRODUCT),
	  HID_TLC(HUP_GENERIC_DESKTOP, HUG_GAME_PAD) },
};

/*
 * hgame_hat_switch_cb() indexes its table with the raw value.  This
 * controller's hat runs from 1 (up) to 8 (up-left) and sends 0, outside
 * that range, when released, so the logical minimum is taken off first
 * and anything out of range is the centre.
 */
static int
xbox_btgp_hat_switch_cb(HIDMAP_CB_ARGS)
{
	static const struct { int32_t x; int32_t y; } hat_switch_map[] = {
	    {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0},
	    {-1, -1}
	};
	struct evdev_dev *evdev = HIDMAP_CB_GET_EVDEV();
	int32_t data, x, y;

	switch (HIDMAP_CB_GET_STATE()) {
	case HIDMAP_CB_IS_ATTACHING:
		evdev_support_event(evdev, EV_ABS);
		evdev_support_abs(evdev, ABS_HAT0X, -1, 1, 0, 0, 0);
		evdev_support_abs(evdev, ABS_HAT0Y, -1, 1, 0, 0, 0);
		break;

	case HIDMAP_CB_IS_RUNNING:
		data = ctx.data;
		x = y = 0;
		if (data >= hi->lmin && data <= hi->lmax &&
		    data - hi->lmin < (int32_t)nitems(hat_switch_map)) {
			x = hat_switch_map[data - hi->lmin].x;
			y = hat_switch_map[data - hi->lmin].y;
		}
		evdev_push_abs(evdev, ABS_HAT0X, x);
		evdev_push_abs(evdev, ABS_HAT0Y, y);
		break;

	default:
		break;
	}

	return (0);
}

static int
xbox_btgp_probe(device_t dev)
{
	struct hidmap *hm = device_get_softc(dev);

	return (HIDMAP_PROBE(hm, dev, xbox_btgp_devs, xbox_btgp_map,
	    "Gamepad"));
}

static int
xbox_btgp_attach(device_t dev)
{
	struct hidmap *hm = device_get_softc(dev);

	return (hidmap_attach(hm));
}

static int
xbox_btgp_detach(device_t dev)
{
	struct hidmap *hm = device_get_softc(dev);

	return (hidmap_detach(hm));
}

static device_method_t xbox_btgp_methods[] = {
	DEVMETHOD(device_probe,		xbox_btgp_probe),
	DEVMETHOD(device_attach,	xbox_btgp_attach),
	DEVMETHOD(device_detach,	xbox_btgp_detach),
	DEVMETHOD_END
};

DEFINE_CLASS_0(xbox_btgp, xbox_btgp_driver, xbox_btgp_methods,
    sizeof(struct hidmap));
DRIVER_MODULE(xbox_btgp, hidbus, xbox_btgp_driver, NULL, NULL);
MODULE_DEPEND(xbox_btgp, hid, 1, 1, 1);
MODULE_DEPEND(xbox_btgp, hidbus, 1, 1, 1);
MODULE_DEPEND(xbox_btgp, hidmap, 1, 1, 1);
MODULE_DEPEND(xbox_btgp, hgame, 1, 1, 1);
MODULE_DEPEND(xbox_btgp, evdev, 1, 1, 1);
MODULE_VERSION(xbox_btgp, 1);
HID_PNP_INFO(xbox_btgp_devs);
