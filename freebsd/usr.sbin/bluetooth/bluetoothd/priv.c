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
 * The privileged actions of priv.h: the service, priv_command(), and the
 * calls that the rest of bluetoothd makes.  Commands, arguments, rights
 * and errors are those of docs/casper.md, sections 3, 4 and 6.
 */

#include <sys/types.h>
#include <sys/capsicum.h>
#include <sys/ioctl.h>
#include <sys/nv.h>
#include <sys/socket.h>
#include <sys/stat.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <dev/hid/bthid.h>
#include <errno.h>
#include <fcntl.h>
#ifdef WITH_CASPER
#include <libcasper.h>
#include <libcasper_service.h>
#endif
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "priv.h"

#ifdef PRIV_TESTING
const char *priv_bthid_path = "/dev/bthid";
#define	BTHID_PATH	priv_bthid_path
#else
#define	BTHID_PATH	"/dev/bthid"
#endif

static void (*priv_log)(int, const char *);

#ifdef WITH_CASPER
static cap_channel_t *priv_chan;	/* to bluetoothd.casper, or NULL */
#endif
static bool priv_lost;			/* the service has gone */

void
priv_set_log(void (*log)(int, const char *))
{
	priv_log = log;
}

static void
say(int prio, const char *msg)
{
	/* bluetoothd always sets one; tests that do not get stderr. */
	if (priv_log != NULL)
		priv_log(prio, msg);
	else
		fprintf(stderr, "%s: %s\n", getprogname(), msg);
}

/* Logs a refusal that means a bug or an attack, and returns error. */
static int
refuse(int error, const char *cmd, const char *fmt, ...)
{
	char msg[160], why[120];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(why, sizeof(why), fmt, ap);
	va_end(ap);
	snprintf(msg, sizeof(msg), "privileged command %s refused: %s",
	    cmd, why);
	say(LOG_WARNING, msg);
	return (error);
}

struct key {
	const char	*name;
	int		 type;		/* NV_TYPE_* */
	bool		 required;
};

/*
 * Every key of the request must be one of keys, with its type, and every
 * required one must be there; "cmd" is the one libcasper leaves in.
 * Checked before anything is read (K36).
 */
static int
check_keys(const char *cmd, const nvlist_t *in, const struct key *keys,
    size_t n)
{
	const char *name;
	void *cookie;
	size_t i;
	int type;

	cookie = NULL;
	while ((name = nvlist_next(in, &type, &cookie)) != NULL) {
		if (strcmp(name, "cmd") == 0 && type == NV_TYPE_STRING)
			continue;
		for (i = 0; i < n; i++)
			if (strcmp(name, keys[i].name) == 0)
				break;
		if (i == n)
			return (refuse(EINVAL, cmd, "unknown key"));
		if (type != keys[i].type)
			return (refuse(EINVAL, cmd, "key %s: wrong type",
			    keys[i].name));
	}
	for (i = 0; i < n; i++)
		if (keys[i].required &&
		    !nvlist_exists_type(in, keys[i].name, keys[i].type))
			return (refuse(EINVAL, cmd, "key %s missing",
			    keys[i].name));
	return (0);
}

/* "ubt" and a unit number of 1 to 5 digits, nothing else. */
static bool
adapter_name_ok(const char *s, size_t len)
{
	size_t i;

	if (len < 4 || len > 8 || strncmp(s, "ubt", 3) != 0)
		return (false);
	for (i = 3; i < len; i++)
		if (s[i] < '0' || s[i] > '9')
			return (false);
	return (true);
}

/* Exactly PRIV_ADDR_SIZE bytes, not all zero. */
static int
get_addr(const char *cmd, const nvlist_t *in, const char *key,
    bdaddr_t *addr)
{
	const uint8_t *p;
	size_t len, i;

	p = nvlist_get_binary(in, key, &len);
	if (len != PRIV_ADDR_SIZE)
		return (refuse(EINVAL, cmd, "key %s: wrong length", key));
	for (i = 0; i < len && p[i] == 0; i++)
		;
	if (i == len)
		return (refuse(EINVAL, cmd, "key %s: all zero", key));
	memcpy(addr, p, sizeof(*addr));
	return (0);
}

/*
 * Limits fd to rights, and to ioctls if n is not 0, then moves it into out
 * as key.  On an error fd is closed and the first error returned.
 */
static int
give(int fd, const cap_rights_t *rights, const cap_ioctl_t *ioctls,
    size_t n, nvlist_t *out, const char *key)
{
	int error;

	if (cap_rights_limit(fd, rights) != 0 ||
	    (n > 0 && cap_ioctls_limit(fd, ioctls, n) != 0)) {
		error = errno;
		close(fd);
		return (error);
	}
	nvlist_move_descriptor(out, key, fd);
	return (0);
}

/*
 * The HCI nodes there are: their names and IDs; how many, or -errno.
 * The kernel answers no ioctl on a socket without a node name, this one
 * included (EHOSTUNREACH, ng_btsocket_hci_raw.c), and binding does not
 * look for the node: so it is bound to node, as hccontrol(8) binds to
 * "ubt0hci" to list the nodes (find_hci_nodes(), K185).
 */
static int
hci_nodes(const char *node, struct nodeinfo ni[PRIV_ADAPTERS_MAX])
{
	struct ng_btsocket_hci_raw_node_list_names rp;
	struct sockaddr_hci sa;
	int s, error;

	s = socket(PF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BLUETOOTH_PROTO_HCI);
	if (s < 0)
		return (-errno);
	memset(&sa, 0, sizeof(sa));
	sa.hci_len = sizeof(sa);
	sa.hci_family = AF_BLUETOOTH;
	(void)strlcpy(sa.hci_node, node, sizeof(sa.hci_node));
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
		error = errno;
		close(s);
		return (-error);
	}
	memset(ni, 0, PRIV_ADAPTERS_MAX * sizeof(ni[0]));
	rp.num_names = PRIV_ADAPTERS_MAX;
	rp.names = ni;
	if (ioctl(s, SIOC_HCI_RAW_NODE_LIST_NAMES, &rp, sizeof(rp)) != 0) {
		error = errno;
		close(s);
		return (-error);
	}
	close(s);
	return ((int)(rp.num_names < PRIV_ADAPTERS_MAX ? rp.num_names :
	    PRIV_ADAPTERS_MAX));
}

/*
 * The Netgraph ID of adapter's HCI node, which is new each time the graph
 * is built (D108); ENXIO if there is none.
 */
static int
node_id(const char *adapter, uint32_t *id)
{
	struct nodeinfo ni[PRIV_ADAPTERS_MAX];
	char name[PRIV_ADAPTER_NAME_SIZE + 3];
	int i, n;

	(void)snprintf(name, sizeof(name), "%shci", adapter);
	if ((n = hci_nodes(name, ni)) < 0)
		return (-n);
	for (i = 0; i < n; i++) {
		ni[i].name[sizeof(ni[i].name) - 1] = '\0';
		if (strcmp(ni[i].name, name) == 0) {
			*id = ni[i].id;
			return (0);
		}
	}
	return (ENXIO);
}

static int
cmd_adapter_list(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	struct nodeinfo ni[PRIV_ADAPTERS_MAX];
	const char *names[PRIV_ADAPTERS_MAX];
	size_t i, n, len;
	int m, error;

	if ((error = check_keys(cmd, in, NULL, 0)) != 0)
		return (error);
	if ((m = hci_nodes("ubt0hci", ni)) < 0)
		return (-m);
	/* HCI nodes are named "ubtNhci" by /etc/rc.d/bluetooth (K40). */
	for (i = n = 0; i < (size_t)m; i++) {
		ni[i].name[sizeof(ni[i].name) - 1] = '\0';
		len = strlen(ni[i].name);
		if (len < 3 || strcmp(ni[i].name + len - 3, "hci") != 0 ||
		    !adapter_name_ok(ni[i].name, len - 3))
			continue;
		ni[i].name[len - 3] = '\0';
		names[n++] = ni[i].name;
	}
	if (n > 0)
		nvlist_add_string_array(out, "adapters", names, n);
	return (0);
}

static const struct key attach_keys[] = {
	{ "adapter", NV_TYPE_STRING, true },
};

static const cap_ioctl_t hci_ioctls[] = {
	SIOC_HCI_RAW_NODE_INIT, SIOC_HCI_RAW_NODE_GET_STATE,
	SIOC_HCI_RAW_NODE_GET_BDADDR, SIOC_HCI_RAW_NODE_GET_FEATURES,
	SIOC_HCI_RAW_NODE_GET_BUFFER, SIOC_HCI_RAW_NODE_GET_CON_LIST,
	SIOC_HCI_RAW_NODE_GET_ROLE_SWITCH, SIOC_HCI_RAW_NODE_SET_ROLE_SWITCH,
	SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT,
	SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT,
	SIOC_HCI_RAW_NODE_GET_LE_EXTENDED, SIOC_HCI_RAW_NODE_SET_LE_EXTENDED,
};

static int
cmd_adapter_attach(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	struct ng_btsocket_hci_raw_node_state st;
	struct sockaddr_hci sa;
	cap_rights_t rights;
	const char *adapter;
	uint32_t id;
	int s, error;

	if ((error = check_keys(cmd, in, attach_keys, nitems(attach_keys))))
		return (error);
	adapter = nvlist_get_string(in, "adapter");
	if (!adapter_name_ok(adapter, strlen(adapter)))
		return (refuse(EINVAL, cmd, "bad adapter name"));
	/*
	 * The ID first: if the graph is rebuilt between this and the bind,
	 * the next adapter_id differs and bluetoothd attaches again, where
	 * an ID read afterwards could hide that the socket has the old one.
	 */
	if ((error = node_id(adapter, &id)) != 0)
		return (error);

	memset(&sa, 0, sizeof(sa));
	sa.hci_len = sizeof(sa);
	sa.hci_family = AF_BLUETOOTH;
	snprintf(sa.hci_node, sizeof(sa.hci_node), "%shci", adapter);
	s = socket(PF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK,
	    BLUETOOTH_PROTO_HCI);
	if (s < 0)
		return (errno);
	/* Always bound: unbound, it hears every adapter (K41). */
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) != 0 ||
	    connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0)
		goto fail;
	/*
	 * Binding does not look for the node; asking its state does.  The
	 * graph is the one /etc/rc.d/bluetooth built (D79): if it is not
	 * there, there is no such adapter.
	 */
	memset(&st, 0, sizeof(st));
	if (ioctl(s, SIOC_HCI_RAW_NODE_GET_STATE, &st, sizeof(st)) != 0) {
		if (errno == ENOENT)
			errno = ENXIO;
		goto fail;
	}
	/*
	 * Not until rc.d/bluetooth has finished: its last step, "hccontrol
	 * initialize", sets INITED (ng_hci_main.c); before that it may still
	 * reset the controller, undoing what bluetoothd sets up (K186).
	 */
	if ((st.state & NG_HCI_UNIT_READY) != NG_HCI_UNIT_READY) {
		errno = ENXIO;
		goto fail;
	}
	cap_rights_init(&rights, CAP_READ, CAP_WRITE, CAP_EVENT,
	    CAP_GETSOCKOPT, CAP_SETSOCKOPT, CAP_IOCTL);
	if ((error = give(s, &rights, hci_ioctls, nitems(hci_ioctls), out,
	    "hci")) != 0)
		return (error);
	nvlist_add_bool(out, "created", false);
	nvlist_add_number(out, "id", id);
	return (0);
fail:
	error = errno;
	close(s);
	return (error);
}

static int
cmd_adapter_id(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	const char *adapter;
	uint32_t id;
	int error;

	if ((error = check_keys(cmd, in, attach_keys, nitems(attach_keys))))
		return (error);
	adapter = nvlist_get_string(in, "adapter");
	if (!adapter_name_ok(adapter, strlen(adapter)))
		return (refuse(EINVAL, cmd, "bad adapter name"));
	if ((error = node_id(adapter, &id)) != 0)
		return (error);
	nvlist_add_number(out, "id", id);
	return (0);
}

static const struct key connect_keys[] = {
	{ "source",	NV_TYPE_BINARY, true },
	{ "peer",	NV_TYPE_BINARY, true },
	{ "peer-type",	NV_TYPE_STRING, true },
	{ "channel",	NV_TYPE_STRING, true },
	{ "encrypted",	NV_TYPE_BOOL,	true },
	{ "mtu",	NV_TYPE_NUMBER, false },
};

/* The channels switched on (docs/casper.md, section 4). */
static const struct {
	const char	*name;
	uint16_t	 cid;		/* An LE fixed channel, or 0 */
	uint16_t	 psm;		/* A Classic PSM, or 0 */
	bool		 listen;	/* l2cap_listen allowed */
} channels[] = {
	{ "att", NG_L2CAP_ATT_CID, 0, false },
	{ "smp", NG_L2CAP_SMP_CID, 0, false },
	{ "sdp", 0, NG_L2CAP_PSM_SDP, false },	/* sdpd listens */
	{ "hid-control", 0, 0x0011, true },	/* HID_Control, K450 */
	{ "hid-interrupt", 0, 0x0013, true },	/* HID_Interrupt, K450 */
};

static int
cmd_l2cap_connect(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	struct sockaddr_l2cap sa;
	bdaddr_t source, peer;
	cap_rights_t rights;
	const char *type, *channel;
	uint64_t mtu = 0;
	uint16_t enc, imtu;
	uint8_t peer_type;
	size_t c;
	int s, error;

	if ((error = check_keys(cmd, in, connect_keys,
	    nitems(connect_keys))) != 0 ||
	    (error = get_addr(cmd, in, "source", &source)) != 0 ||
	    (error = get_addr(cmd, in, "peer", &peer)) != 0)
		return (error);
	type = nvlist_get_string(in, "peer-type");
	if (strcmp(type, "classic") == 0)
		peer_type = BDADDR_BREDR;
	else if (strcmp(type, "le-public") == 0)
		peer_type = BDADDR_LE_PUBLIC;
	else if (strcmp(type, "le-random") == 0)
		peer_type = BDADDR_LE_RANDOM;
	else
		return (refuse(EINVAL, cmd, "bad peer-type"));
	if (nvlist_exists_number(in, "mtu")) {
		mtu = nvlist_get_number(in, "mtu");
		if (mtu < 48 || mtu > 65535)
			return (refuse(EINVAL, cmd, "mtu out of range"));
	}

	/* Well formed from here on; what follows is what is allowed. */
	channel = nvlist_get_string(in, "channel");
	for (c = 0; c < nitems(channels); c++)
		if (strcmp(channel, channels[c].name) == 0)
			break;
	if (c == nitems(channels))
		return (refuse(ENOTCAPABLE, cmd, "channel not switched on"));
	enc = nvlist_get_bool(in, "encrypted") ? 1 : 0;
	if (channels[c].cid != 0) {
		/* att and smp are LE fixed channels: no Classic, no MTU. */
		if (peer_type == BDADDR_BREDR)
			return (refuse(ENOTCAPABLE, cmd, "%s is LE only",
			    channel));
		if (nvlist_exists_number(in, "mtu"))
			return (refuse(ENOTCAPABLE, cmd, "no mtu for %s",
			    channel));
		/* Pairing makes the key, so smp cannot wait for it. */
		if (enc && channels[c].cid == NG_L2CAP_SMP_CID)
			return (refuse(ENOTCAPABLE, cmd,
			    "smp cannot be encrypted"));
	} else {
		if (peer_type != BDADDR_BREDR)
			return (refuse(ENOTCAPABLE, cmd, "%s is Classic only",
			    channel));
		/*
		 * The kernel ignores the option on a Classic PSM (K56), so
		 * asking for it is refused: the Classic engine checks
		 * encryption itself.
		 */
		if (enc)
			return (refuse(ENOTCAPABLE, cmd,
			    "encrypted has no effect on %s", channel));
	}

	s = socket(PF_BLUETOOTH, SOCK_SEQPACKET | SOCK_CLOEXEC |
	    SOCK_NONBLOCK, BLUETOOTH_PROTO_L2CAP);
	if (s < 0)
		return (errno);
	/* Options only before the connect starts (K42). */
	if (setsockopt(s, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &enc,
	    sizeof(enc)) != 0)
		goto fail;
	if (nvlist_exists_number(in, "mtu")) {
		imtu = (uint16_t)mtu;
		if (setsockopt(s, SOL_L2CAP, SO_L2CAP_IMTU, &imtu,
		    sizeof(imtu)) != 0)
			goto fail;
	}
	/* Bound to source: unbound, the kernel picks an adapter (K39). */
	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	bdaddr_copy(&sa.l2cap_bdaddr, &source);
	sa.l2cap_bdaddr_type = channels[c].cid != 0 ? BDADDR_LE_PUBLIC :
	    BDADDR_BREDR;
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) != 0)
		goto fail;
	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	bdaddr_copy(&sa.l2cap_bdaddr, &peer);
	sa.l2cap_cid = channels[c].cid;
	sa.l2cap_psm = htole16(channels[c].psm);
	sa.l2cap_bdaddr_type = peer_type;
	/* Handed over unfinished: the service never waits for a radio. */
	if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0 &&
	    errno != EINPROGRESS)
		goto fail;
	cap_rights_init(&rights, CAP_READ, CAP_WRITE, CAP_EVENT,
	    CAP_GETSOCKOPT, CAP_GETSOCKNAME, CAP_GETPEERNAME);
	return (give(s, &rights, NULL, 0, out, "socket"));
fail:
	error = errno;
	close(s);
	return (error);
}

static const struct key listen_keys[] = {
	{ "source",	NV_TYPE_BINARY, true },
	{ "channel",	NV_TYPE_STRING, true },
};

/*
 * A Classic channel's listening socket, on one adapter (docs/casper.md,
 * section 3). Always with SO_L2CAP_ENCRYPTED: the kernel then holds each
 * channel until the link is encrypted (G7c, K472), as HIDP 5.4.3.4.3
 * asks, whatever bluetoothd does.
 */
static int
cmd_l2cap_listen(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	struct sockaddr_l2cap sa;
	bdaddr_t source;
	cap_rights_t rights;
	const char *channel;
	uint16_t enc = 1;
	size_t c;
	int s, error;

	if ((error = check_keys(cmd, in, listen_keys,
	    nitems(listen_keys))) != 0 ||
	    (error = get_addr(cmd, in, "source", &source)) != 0)
		return (error);
	channel = nvlist_get_string(in, "channel");
	for (c = 0; c < nitems(channels); c++)
		if (strcmp(channel, channels[c].name) == 0)
			break;
	if (c == nitems(channels) || !channels[c].listen)
		return (refuse(ENOTCAPABLE, cmd, "channel not switched on"));

	s = socket(PF_BLUETOOTH, SOCK_SEQPACKET | SOCK_CLOEXEC |
	    SOCK_NONBLOCK, BLUETOOTH_PROTO_L2CAP);
	if (s < 0)
		return (errno);
	if (setsockopt(s, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &enc,
	    sizeof(enc)) != 0)
		goto fail;
	/*
	 * Bound to the adapter's address, not to any: the kernel prefers
	 * an exact match to a socket bound to any, so a listener of base's
	 * bthidd bound to any would not get these channels. One bound to
	 * this address already gives EADDRINUSE (K42).
	 */
	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	bdaddr_copy(&sa.l2cap_bdaddr, &source);
	sa.l2cap_psm = htole16(channels[c].psm);
	sa.l2cap_bdaddr_type = BDADDR_BREDR;
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) != 0 ||
	    listen(s, 4) != 0)
		goto fail;
	/* An accepted socket inherits these (K44). */
	cap_rights_init(&rights, CAP_ACCEPT, CAP_READ, CAP_WRITE, CAP_EVENT,
	    CAP_GETSOCKOPT, CAP_GETSOCKNAME, CAP_GETPEERNAME);
	return (give(s, &rights, NULL, 0, out, "socket"));
fail:
	error = errno;
	close(s);
	return (error);
}

static const cap_ioctl_t bthid_ioctls[] = {
	BTHID_GET_INFO, BTHID_CREATE, BTHID_SET_LINK, BTHID_ANSWER,
};

static int
cmd_bthid_open(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	cap_rights_t rights;
	int fd, error;

	if ((error = check_keys(cmd, in, NULL, 0)) != 0)
		return (error);
	fd = open(BTHID_PATH, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
		return (errno);
	cap_rights_init(&rights, CAP_READ, CAP_WRITE, CAP_EVENT, CAP_IOCTL);
	return (give(fd, &rights, bthid_ioctls, nitems(bthid_ioctls), out,
	    "hid"));
}

/*
 * The base stack's pairings, for the import of task G12: two fixed files,
 * root's and closed to others (PROVENANCE K595), read whole and handed
 * over as text; bluetoothd parses them in its sandbox.  A missing file is
 * left out; a file that is not a plain file, or is larger than
 * PRIV_HCSECD_FILE_MAX, is refused.
 */
static int
read_small(const char *cmd, const char *path, const char *key,
    nvlist_t *out)
{
	static char buf[PRIV_HCSECD_FILE_MAX + 1];
	struct stat st;
	ssize_t n = 0;
	size_t len = 0;
	int fd, error;

	if ((fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0)
		return (errno == ENOENT ? 0 : refuse(errno, cmd, "%s: %s",
		    path, strerror(errno)));
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
		close(fd);
		return (refuse(EFTYPE, cmd, "%s: not a plain file", path));
	}
	while (len < sizeof(buf) &&
	    (n = read(fd, buf + len, sizeof(buf) - len)) > 0)
		len += (size_t)n;
	error = n < 0 ? errno : 0;
	close(fd);
	if (error == 0 && len > PRIV_HCSECD_FILE_MAX)
		error = refuse(EFBIG, cmd, "%s: too large", path);
	else if (error != 0)
		error = refuse(error, cmd, "%s: %s", path, strerror(error));
	else if (len > 0)
		nvlist_add_binary(out, key, buf, len);
	explicit_bzero(buf, sizeof(buf));
	return (error);
}

static int
cmd_hcsecd_read(const char *cmd, const nvlist_t *in, nvlist_t *out)
{
	int error;

	if ((error = check_keys(cmd, in, NULL, 0)) != 0)
		return (error);
	if ((error = read_small(cmd, PRIV_HCSECD_CONF, "conf", out)) != 0)
		return (error);
	return (read_small(cmd, PRIV_HCSECD_KEYS, "keys", out));
}

int
priv_command(const char *cmd, const nvlist_t *limits __unused, nvlist_t *in,
    nvlist_t *out)
{
	if (strcmp(cmd, "adapter_list") == 0)
		return (cmd_adapter_list(cmd, in, out));
	if (strcmp(cmd, "adapter_attach") == 0)
		return (cmd_adapter_attach(cmd, in, out));
	if (strcmp(cmd, "adapter_id") == 0)
		return (cmd_adapter_id(cmd, in, out));
	if (strcmp(cmd, "l2cap_connect") == 0)
		return (cmd_l2cap_connect(cmd, in, out));
	if (strcmp(cmd, "l2cap_listen") == 0)
		return (cmd_l2cap_listen(cmd, in, out));
	if (strcmp(cmd, "bthid_open") == 0)
		return (cmd_bthid_open(cmd, in, out));
	if (strcmp(cmd, "hcsecd_read") == 0)
		return (cmd_hcsecd_read(cmd, in, out));
#ifdef PRIV_TESTING
	/* Tests find the service's process with this; never built in. */
	if (strcmp(cmd, "test_pid") == 0) {
		nvlist_add_number(out, "pid", (uint64_t)getpid());
		return (0);
	}
#endif
	return (refuse(EINVAL, "?", "unknown command"));
}

#ifdef WITH_CASPER
/* No limit function: the narrow set is fixed (docs/casper.md, section 2). */
CREATE_SERVICE("bluetoothd.casper", NULL, priv_command, 0);
#endif

int
priv_init(struct cap_channel *casper)
{
#ifdef WITH_CASPER
	int on, error;

	if (casper == NULL)
		return (0);
	if (priv_chan != NULL)
		return (EALREADY);
	/*
	 * The service is forked from the process cap_init() left; libcasper
	 * then closes everything but its channel and puts /dev/null on stdio
	 * (lib/libcasper/libcasper/service.c).
	 */
	if ((priv_chan = cap_service_open(casper, "bluetoothd.casper")) ==
	    NULL)
		return (errno);
	/*
	 * libnv sends with no flags (lib/libnv/msgio.c), so a send to a
	 * service that has gone would raise SIGPIPE; it is to fail instead.
	 */
	on = 1;
	if (setsockopt(cap_sock(priv_chan), SOL_SOCKET, SO_NOSIGPIPE, &on,
	    sizeof(on)) != 0) {
		error = errno;
		cap_close(priv_chan);
		priv_chan = NULL;
		return (error);
	}
#else
	(void)casper;
#endif
	return (0);
}

bool
priv_separate(void)
{
#ifdef WITH_CASPER
	return (priv_chan != NULL);
#else
	return (false);
#endif
}

bool
priv_alive(void)
{
	return (!priv_lost);
}

/*
 * Sends in, which already holds "cmd", and consumes it.  Through the
 * service, its reply carries the error as libcasper's "error"; in the
 * same process, priv_command() returns it.  On success *outp is the reply.
 */
static int
xfer(nvlist_t *in, nvlist_t **outp)
{
	nvlist_t *out;
	int error;

	*outp = NULL;
	if (priv_lost) {
		nvlist_destroy(in);
		return (ENOTCONN);
	}
#ifdef WITH_CASPER
	if (priv_chan != NULL) {
		/* cap_xfer_nvlist() consumes in (nvlist_xfer()). */
		if ((out = cap_xfer_nvlist(priv_chan, in)) == NULL) {
			priv_lost = true;
			say(LOG_ERR, "bluetoothd.casper has gone");
			return (ENOTCONN);
		}
		if (!nvlist_exists_number(out, "error"))
			error = EPROTO;
		else
			error = (int)nvlist_get_number(out, "error");
		if (error == 0)
			error = nvlist_error(out);
		if (error != 0) {
			nvlist_destroy(out);
			return (error);
		}
		*outp = out;
		return (0);
	}
#endif
	if ((out = nvlist_create(0)) == NULL) {
		nvlist_destroy(in);
		return (ENOMEM);
	}
	error = priv_command(nvlist_get_string(in, "cmd"), NULL, in, out);
	nvlist_destroy(in);
	if (error == 0)
		error = nvlist_error(out);
	if (error != 0) {
		nvlist_destroy(out);
		return (error);
	}
	*outp = out;
	return (0);
}

/* The calling side: one command, its error as the result. */
static int
call(const char *cmd, nvlist_t *in, nvlist_t **outp)
{
	int error;

	*outp = NULL;
	if (in == NULL)
		return (ENOMEM);
	nvlist_add_string(in, "cmd", cmd);
	if ((error = nvlist_error(in)) != 0) {
		nvlist_destroy(in);
		return (error);
	}
	return (xfer(in, outp));
}

#ifdef PRIV_TESTING
int
priv_test_xfer(nvlist_t *in, nvlist_t **outp)
{
	nvlist_t *out;
	int error;

	if (outp != NULL)
		*outp = NULL;
	if (in == NULL)
		return (ENOMEM);
	if (!nvlist_exists_string(in, "cmd")) {
		/* As libcasper, which reads "cmd" unchecked, is never sent. */
		nvlist_destroy(in);
		return (EINVAL);
	}
	error = xfer(in, &out);
	if (outp != NULL)
		*outp = out;
	else
		nvlist_destroy(out);
	return (error);
}
#endif

int
priv_adapter_attach(const char *adapter, int *hci, bool *created,
    uint32_t *id)
{
	nvlist_t *in, *out;
	int error;

	*hci = -1;
	if ((in = nvlist_create(0)) != NULL)
		nvlist_add_string(in, "adapter", adapter);
	if ((error = call("adapter_attach", in, &out)) != 0)
		return (error);
	if (!nvlist_exists_bool(out, "created") ||
	    !nvlist_exists_number(out, "id") ||
	    nvlist_get_number(out, "id") > UINT32_MAX ||
	    !nvlist_exists_descriptor(out, "hci")) {
		nvlist_destroy(out);
		return (EPROTO);
	}
	*created = nvlist_get_bool(out, "created");
	*id = (uint32_t)nvlist_get_number(out, "id");
	*hci = nvlist_take_descriptor(out, "hci");
	nvlist_destroy(out);
	return (0);
}

int
priv_adapter_id(const char *adapter, uint32_t *id)
{
	nvlist_t *in, *out;
	int error;

	if ((in = nvlist_create(0)) != NULL)
		nvlist_add_string(in, "adapter", adapter);
	if ((error = call("adapter_id", in, &out)) != 0)
		return (error);
	if (!nvlist_exists_number(out, "id") ||
	    nvlist_get_number(out, "id") > UINT32_MAX) {
		nvlist_destroy(out);
		return (EPROTO);
	}
	*id = (uint32_t)nvlist_get_number(out, "id");
	nvlist_destroy(out);
	return (0);
}

int
priv_l2cap_connect(const uint8_t source[PRIV_ADDR_SIZE],
    const uint8_t peer[PRIV_ADDR_SIZE], int peer_type, int channel,
    bool encrypted, int *sock)
{
	static const char *types[] = { "classic", "le-public", "le-random" };
	static const char *names[] = { "att", "smp", "sdp", "hid-control",
	    "hid-interrupt" };
	nvlist_t *in, *out;
	int error;

	*sock = -1;
	if (peer_type < 0 || peer_type >= (int)nitems(types) ||
	    channel < 0 || channel >= (int)nitems(names))
		return (EINVAL);
	if ((in = nvlist_create(0)) != NULL) {
		nvlist_add_binary(in, "source", source, PRIV_ADDR_SIZE);
		nvlist_add_binary(in, "peer", peer, PRIV_ADDR_SIZE);
		nvlist_add_string(in, "peer-type", types[peer_type]);
		nvlist_add_string(in, "channel", names[channel]);
		nvlist_add_bool(in, "encrypted", encrypted);
	}
	if ((error = call("l2cap_connect", in, &out)) != 0)
		return (error);
	if (!nvlist_exists_descriptor(out, "socket")) {
		nvlist_destroy(out);
		return (EPROTO);
	}
	*sock = nvlist_take_descriptor(out, "socket");
	nvlist_destroy(out);
	return (0);
}

int
priv_l2cap_listen(const uint8_t source[PRIV_ADDR_SIZE], int channel,
    int *sock)
{
	static const char *names[] = { "att", "smp", "sdp", "hid-control",
	    "hid-interrupt" };
	nvlist_t *in, *out;
	int error;

	*sock = -1;
	if (channel < 0 || channel >= (int)nitems(names))
		return (EINVAL);
	if ((in = nvlist_create(0)) != NULL) {
		nvlist_add_binary(in, "source", source, PRIV_ADDR_SIZE);
		nvlist_add_string(in, "channel", names[channel]);
	}
	if ((error = call("l2cap_listen", in, &out)) != 0)
		return (error);
	if (!nvlist_exists_descriptor(out, "socket")) {
		nvlist_destroy(out);
		return (EPROTO);
	}
	*sock = nvlist_take_descriptor(out, "socket");
	nvlist_destroy(out);
	return (0);
}

/* Either may be left NULL: that file is absent or empty. */
int
priv_hcsecd_read(void **conf, size_t *clen, void **keys, size_t *klen)
{
	nvlist_t *out;
	int error;

	*conf = *keys = NULL;
	*clen = *klen = 0;
	if ((error = call("hcsecd_read", nvlist_create(0), &out)) != 0)
		return (error);
	if (nvlist_exists_binary(out, "conf"))
		*conf = nvlist_take_binary(out, "conf", clen);
	if (nvlist_exists_binary(out, "keys"))
		*keys = nvlist_take_binary(out, "keys", klen);
	nvlist_destroy(out);
	return (0);
}

int
priv_bthid_open(int *fd)
{
	nvlist_t *out;
	int error;

	*fd = -1;
	if ((error = call("bthid_open", nvlist_create(0), &out)) != 0)
		return (error);
	if (!nvlist_exists_descriptor(out, "hid")) {
		nvlist_destroy(out);
		return (EPROTO);
	}
	*fd = nvlist_take_descriptor(out, "hid");
	nvlist_destroy(out);
	return (0);
}
