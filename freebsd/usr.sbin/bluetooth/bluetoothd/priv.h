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
 * The privileged actions of bluetoothd, behind the one internal interface
 * of the roadmap (3.6) and docs/casper.md.  Everything that needs root
 * goes through here: listing and attaching adapters, opening an L2CAP
 * channel to a device, opening /dev/bthid.
 *
 * Two sides.  priv_command() is the service: it takes a request nvlist
 * and fills a reply, with the signature of libcasper's
 * service_command_func_t, and is registered as bluetoothd.casper.  The
 * priv_*() calls below are what the rest of bluetoothd uses.  After
 * priv_init(), they send each request to the service, a separate process
 * that keeps root; built without Casper support, or before priv_init(),
 * they call priv_command() in the same process (docs/casper.md,
 * section 7, "Without Casper support").
 *
 * The service trusts nothing in a request (docs/casper.md, section 2): it
 * checks every key's presence and type before reading it, refuses unknown
 * keys, and limits every descriptor before giving it back.
 *
 * adapter_attach uses only the graph that /etc/rc.d/bluetooth built, and
 * there is no adapter_detach: the script builds and takes down the graph
 * (D79, D103).
 */

#ifndef _PRIV_H_
#define	_PRIV_H_

#include <sys/types.h>
#include <stdbool.h>
#include <stdint.h>

struct cap_channel;
struct nvlist;

#define	PRIV_ADAPTER_NAME_SIZE	9	/* "ubt" and 5 digits, and NUL */
#define	PRIV_ADAPTERS_MAX	16
#define	PRIV_ADDR_SIZE		6

/* l2cap_connect's peer-type */
#define	PRIV_PEER_CLASSIC	0
#define	PRIV_PEER_LE_PUBLIC	1
#define	PRIV_PEER_LE_RANDOM	2

/* l2cap_connect's channel */
#define	PRIV_CHANNEL_ATT	0
#define	PRIV_CHANNEL_SMP	1
#define	PRIV_CHANNEL_SDP	2
#define	PRIV_CHANNEL_HID_CONTROL	3
#define	PRIV_CHANNEL_HID_INTERRUPT	4

/*
 * The service.  Returns 0 or an errno, which libcasper would put in the
 * reply's "error".  A refusal for EINVAL or ENOTCAPABLE is logged: it
 * means a bug or an attack.
 */
int	priv_command(const char *cmd, const struct nvlist *limits,
	    struct nvlist *in, struct nvlist *out);

/*
 * Where the service logs; syslog(3) if never set.  The service process
 * is forked by priv_init(), so set this first.
 */
void	priv_set_log(void (*log)(int prio, const char *msg));

/*
 * Opens bluetoothd.casper through casper, the channel from cap_init(),
 * which is called before anything else is opened (docs/casper.md,
 * section 7), since every service inherits the process as it was then.
 * Returns 0 or an errno; with casper NULL, or without Casper support, it
 * does nothing and returns 0.
 */
int	priv_init(struct cap_channel *casper);

/* True when calls go to a separate process. */
bool	priv_separate(void);

/*
 * False once the service has gone: every call then fails with ENOTCONN,
 * and bluetoothd is to exit (docs/casper.md, section 7).
 */
bool	priv_alive(void);

/*
 * The calls.  Each returns 0, with its results filled in, or an errno.
 * Addresses are in socket order (bdaddr_t), PRIV_ADDR_SIZE bytes.
 */
/* id: the adapter's HCI node; a new graph has a new one (D108). */
int	priv_adapter_attach(const char *adapter, int *hci, bool *created,
	    uint32_t *id);
/* The node's ID now; ENXIO if the graph is not there. */
int	priv_adapter_id(const char *adapter, uint32_t *id);
int	priv_l2cap_connect(const uint8_t source[PRIV_ADDR_SIZE],
	    const uint8_t peer[PRIV_ADDR_SIZE], int peer_type, int channel,
	    bool encrypted, int *sock);
/*
 * channel: PRIV_CHANNEL_HID_CONTROL or _INTERRUPT. A listening socket,
 * non-blocking, bound to source; the kernel holds each channel until the
 * link is encrypted. EADDRINUSE if another socket has that channel there.
 */
int	priv_l2cap_listen(const uint8_t source[PRIV_ADDR_SIZE], int channel,
	    int *sock);
int	priv_bthid_open(int *fd);
/*
 * hcsecd's configuration and keys, for task G12: malloc()ed copies, to be
 * freed; NULL and 0 for one that is absent.
 */
#define	PRIV_HCSECD_CONF	"/etc/bluetooth/hcsecd.conf"
#define	PRIV_HCSECD_KEYS	"/var/db/hcsecd.keys"
#define	PRIV_HCSECD_FILE_MAX	65536
int	priv_hcsecd_read(void **conf, size_t *clen, void **keys,
	    size_t *klen);

#ifdef PRIV_TESTING
/* Tests open this instead of /dev/bthid; set it before priv_init(). */
extern const char *priv_bthid_path;
/*
 * Sends a request as it is, for tests of the service itself; in is
 * consumed.  Returns the service's error, or ENOTCONN, with *out the
 * whole reply when it is not NULL.
 */
int	priv_test_xfer(struct nvlist *in, struct nvlist **out);
#endif

#endif /* !_PRIV_H_ */
