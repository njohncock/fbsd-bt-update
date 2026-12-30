/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2020 Vladimir Kondratyev <wulf@FreeBSD.org>
 * Copyright (c) 2026 Christos Longros <chris.longros@gmail.com>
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
 * Sony PS5 DualSense over Classic Bluetooth, as made by bthid(4) from the
 * controller's own HID record: its basic input report only (report 1;
 * no lights, rumble, touchpad or motion).  Adapted from ps5dsense(4),
 * which does this for USB by replacing the report descriptor; here the
 * device's own descriptor is kept and mapped instead, since the Bluetooth
 * report is laid out differently.  The result is ps5dsense's evdev
 * layout, the one FreeBSD's gamepad drivers share: right stick on
 * ABS_RX and ABS_RY, triggers on ABS_Z and ABS_RZ.  hgame(4) would attach
 * otherwise and keep the descriptor's names: the right stick on Z and Rz,
 * the triggers on Rx and Ry, the buttons as BTN_TRIGGER onwards.
 *
 * Which button number is which control was found by pressing each one
 * (fbsd-bt-update docs/log.md, K464), and matches ps5dsense's numbers.
 * Button 14, the touchpad press, is left unmapped, as ps5dsense leaves
 * it to its touchpad driver.
 *
 * Tested on: DualSense Wireless Controller, vendor 0x054c product 0x0ce6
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

#define	PS5DSENSE_BT_VENDOR		0x054c	/* USB_VENDOR_SONY */
#define	PS5DSENSE_BT_PRODUCT		0x0ce6

#define	PS5DSENSE_BT_MAP_BTN(number, code)	\
	{ HIDMAP_KEY(HUP_BUTTON, number, code) }
#define	PS5DSENSE_BT_MAP_ABS(usage, code)	\
	{ HIDMAP_ABS(HUP_GENERIC_DESKTOP, HUG_##usage, code) }
#define	PS5DSENSE_BT_MAP_FLT(usage, code)	\
	{ HIDMAP_ABS(HUP_GENERIC_DESKTOP, HUG_##usage, code), .flat = 15 }
#define	PS5DSENSE_BT_MAP_GCB(usage, callback)	\
	{ HIDMAP_ANY_CB(HUP_GENERIC_DESKTOP, HUG_##usage, callback) }
#define	PS5DSENSE_BT_FINALCB(cb)		\
	{ HIDMAP_FINAL_CB(&cb) }

static const struct hidmap_item ps5dsense_bt_map[] = {
	/* Sticks with ps5dsense's flat zone; triggers without */
	PS5DSENSE_BT_MAP_FLT(X,		ABS_X),		/* left stick */
	PS5DSENSE_BT_MAP_FLT(Y,		ABS_Y),
	PS5DSENSE_BT_MAP_FLT(Z,		ABS_RX),	/* right stick */
	PS5DSENSE_BT_MAP_FLT(RZ,	ABS_RY),
	PS5DSENSE_BT_MAP_ABS(RX,	ABS_Z),		/* L2 */
	PS5DSENSE_BT_MAP_ABS(RY,	ABS_RZ),	/* R2 */
	PS5DSENSE_BT_MAP_BTN(1,		BTN_WEST),	/* Square */
	PS5DSENSE_BT_MAP_BTN(2,		BTN_SOUTH),	/* Cross */
	PS5DSENSE_BT_MAP_BTN(3,		BTN_EAST),	/* Circle */
	PS5DSENSE_BT_MAP_BTN(4,		BTN_NORTH),	/* Triangle */
	PS5DSENSE_BT_MAP_BTN(5,		BTN_TL),	/* L1 */
	PS5DSENSE_BT_MAP_BTN(6,		BTN_TR),	/* R1 */
	PS5DSENSE_BT_MAP_BTN(7,		BTN_TL2),	/* L2 pressed */
	PS5DSENSE_BT_MAP_BTN(8,		BTN_TR2),	/* R2 pressed */
	PS5DSENSE_BT_MAP_BTN(9,		BTN_SELECT),	/* Create */
	PS5DSENSE_BT_MAP_BTN(10,	BTN_START),	/* Options */
	PS5DSENSE_BT_MAP_BTN(11,	BTN_THUMBL),	/* L3 */
	PS5DSENSE_BT_MAP_BTN(12,	BTN_THUMBR),	/* R3 */
	PS5DSENSE_BT_MAP_BTN(13,	BTN_MODE),	/* PS */
	/* The hat runs from 0 (up); its null state is the centre */
	PS5DSENSE_BT_MAP_GCB(HAT_SWITCH, hgame_hat_switch_cb),
	PS5DSENSE_BT_FINALCB(		hgame_final_cb),
};

static const struct hid_device_id ps5dsense_bt_devs[] = {
	{ HID_BVP(BUS_BLUETOOTH, PS5DSENSE_BT_VENDOR, PS5DSENSE_BT_PRODUCT),
	  HID_TLC(HUP_GENERIC_DESKTOP, HUG_GAME_PAD) },
};

static int
ps5dsense_bt_probe(device_t dev)
{
	struct hidmap *hm = device_get_softc(dev);

	return (HIDMAP_PROBE(hm, dev, ps5dsense_bt_devs, ps5dsense_bt_map,
	    "Gamepad"));
}

static int
ps5dsense_bt_attach(device_t dev)
{
	struct hidmap *hm = device_get_softc(dev);

	return (hidmap_attach(hm));
}

static int
ps5dsense_bt_detach(device_t dev)
{
	struct hidmap *hm = device_get_softc(dev);

	return (hidmap_detach(hm));
}

static device_method_t ps5dsense_bt_methods[] = {
	DEVMETHOD(device_probe,		ps5dsense_bt_probe),
	DEVMETHOD(device_attach,	ps5dsense_bt_attach),
	DEVMETHOD(device_detach,	ps5dsense_bt_detach),
	DEVMETHOD_END
};

DEFINE_CLASS_0(ps5dsense_bt, ps5dsense_bt_driver, ps5dsense_bt_methods,
    sizeof(struct hidmap));
DRIVER_MODULE(ps5dsense_bt, hidbus, ps5dsense_bt_driver, NULL, NULL);
MODULE_DEPEND(ps5dsense_bt, hid, 1, 1, 1);
MODULE_DEPEND(ps5dsense_bt, hidbus, 1, 1, 1);
MODULE_DEPEND(ps5dsense_bt, hidmap, 1, 1, 1);
MODULE_DEPEND(ps5dsense_bt, hgame, 1, 1, 1);
MODULE_DEPEND(ps5dsense_bt, evdev, 1, 1, 1);
MODULE_VERSION(ps5dsense_bt, 1);
HID_PNP_INFO(ps5dsense_bt_devs);
