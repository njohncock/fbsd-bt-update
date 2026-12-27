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
 * What a HID device declares it can do (client.md section 6, store.md
 * section 2, D144): one word for each kind of top-level Application
 * collection in its Report Maps.  Plain information, not a check: an
 * ordinary mouse often declares a keyboard too (K17).
 */
#ifndef _HID_ABILITIES_H_
#define	_HID_ABILITIES_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* In the order they are written. */
#define	HID_AB_POINTER		0x01	/* Mouse, Pointer */
#define	HID_AB_KEYBOARD		0x02	/* Keyboard, Keypad */
#define	HID_AB_GAMEPAD		0x04	/* Joystick, Game Pad */
#define	HID_AB_SYSTEM_KEYS	0x08	/* System Control */
#define	HID_AB_CONSUMER_KEYS	0x10	/* Consumer Control */
#define	HID_AB_TOUCH		0x20	/* Touch Screen, Touch Pad */
#define	HID_AB_PEN		0x40	/* Pen */

/* The abilities a Report Map declares; 0 for none or one not read. */
unsigned int	hid_abilities(const uint8_t *map, size_t map_len);
/* As text, "pointer,keyboard", into out of size bytes; "" for none. */
void		hid_abilities_text(unsigned int ab, char *out, size_t size);
/* From such text; words not known are left out. */
unsigned int	hid_abilities_parse(const char *text);

#endif /* !_HID_ABILITIES_H_ */
