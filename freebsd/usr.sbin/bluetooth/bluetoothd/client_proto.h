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
 * What bluetoothd's client socket and its clients must agree on
 * (docs/client.md; code review, C4): included by client.h and by btctl,
 * so that the two cannot drift apart.  Only the request names and the
 * words a client compares against are here; the keys of a message stay
 * as text where they are used.
 */

#ifndef _CLIENT_PROTO_H_
#define	_CLIENT_PROTO_H_

#define	CLIENT_PATH		"/var/run/bluetoothd.sock"	/* section 2 */
#define	CLIENT_VERSION		0
#define	CLIENT_IN_MAX		8192	/* a request, at most (section 2) */
#define	CLIENT_OUT_MAX		32768	/* a reply or event, at most */

/* Requests (section 4) */
#define	CLIENT_OP_HELLO		"hello"
#define	CLIENT_OP_DEVICES	"devices"
#define	CLIENT_OP_WATCH		"watch"
#define	CLIENT_OP_SCAN		"scan"
#define	CLIENT_OP_PAIR		"pair"
#define	CLIENT_OP_PAIR_INCOMING	"pair-incoming"		/* G14 */
#define	CLIENT_OP_ANSWER	"answer"
#define	CLIENT_OP_FORGET	"forget"
#define	CLIENT_OP_CANCEL	"cancel"
#define	CLIENT_OP_CONNECT	"connect"
#define	CLIENT_OP_DISCONNECT	"disconnect"
#define	CLIENT_OP_DEVICE_SET	"device-set"
#define	CLIENT_OP_ADAPTERS	"adapters"
#define	CLIENT_OP_ADAPTER_SET	"adapter-set"
#define	CLIENT_OP_REFRESH	"refresh"
#define	CLIENT_OP_GATT_LIST	"gatt-list"
#define	CLIENT_OP_GATT_READ	"gatt-read"
#define	CLIENT_OP_GATT_WRITE	"gatt-write"
#define	CLIENT_OP_GATT_WATCH	"gatt-watch"

/* Events */
#define	CLIENT_EV_FOUND		"found"
#define	CLIENT_EV_QUESTION	"question"
#define	CLIENT_EV_DEVICE	"device"
#define	CLIENT_EV_ADAPTER	"adapter"
#define	CLIENT_EV_LOST		"lost"
#define	CLIENT_EV_VALUE		"value"
#define	CLIENT_EV_GATT_ENDED	"gatt-ended"
#define	CLIENT_EV_GATT_CHANGED	"gatt-changed"

/* The kinds of a question */
#define	CLIENT_Q_SHOW_CODE	"show-code"
#define	CLIENT_Q_ENTER_PIN	"enter-pin"
#define	CLIENT_Q_COMPARE	"compare"
#define	CLIENT_Q_INCOMING	"incoming"		/* G14 */

/* Reply words */
#define	CLIENT_W_OK		"ok"
#define	CLIENT_W_NEEDS_CONFIRMATION "needs-confirmation"
#define	CLIENT_W_NO_DEVICE	"no-device"
#define	CLIENT_W_DEVICE_ERROR	"device-error"
#define	CLIENT_W_NEEDS_PAIRING	"needs-pairing"
#define	CLIENT_W_WRONG_TRANSPORT "wrong-transport"	/* pair --classic, --le */

/* Values */
#define	CLIENT_TRANSPORT_CLASSIC "classic"	/* a device's transport */
#define	CLIENT_TRANSPORT_LE	"le"
#define	CLIENT_GATT_SERVICE	"service"	/* an attribute's type */

#endif /* !_CLIENT_PROTO_H_ */
