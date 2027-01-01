# `bluetoothd.casper`: privileged commands

**Status:** experimental, version 0. Built: `priv.c` holds the commands of
the first working mouse (task C1) and, since task E1, runs them as
`bluetoothd.casper`, a separate process (K165). Since E2b it runs as
`_bluetooth` in capability mode (K172). `/etc/rc.d/bluetooth` builds the
adapter's graph, and the service only opens it (D103). Facts marked K are in
[PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md); unmarked choices are this project's own.

## 1. The idea

`bluetoothd` reads data from any radio in range, so it runs in a sandbox
(capability mode) as the unprivileged user `_bluetooth`. The sandbox forbids opening new
connections (K6). A second, very small process keeps root and does only that:
it opens something, hands over the descriptor, and forgets it.

```text
  radio data, clients                    root
 +---------------------+   command    +-------------------+
 | bluetoothd          | -----------> | bluetoothd.casper |
 | sandboxed, all      |              | six commands,     |
 | parsing and policy  | <----------- | no parsing        |
 +---------------------+  descriptor  +-------------------+
```

**The service assumes that `bluetoothd` has been taken over.** Every rule
below follows from that. What a command cannot express, an attacker cannot
ask for.

## 2. Rules

1. **It never reads from anything it opens.** The only things it parses are
   the command and, for `adapter_list`, a reply from the kernel.
2. **It never waits for a radio.** Connects are started and handed over
   unfinished. *Why: libcasper runs one command at a time and the caller
   waits for the answer (K36), so waiting here would freeze every device.*
3. **It checks before it reads.** A missing key makes libnv abort the program
   (K36), so presence and type are checked first. An unknown key is refused.
4. **Names, not numbers, for channels.** The caller says `att`, never a
   channel number, so a channel that is not in the table cannot be asked for.
5. **Every descriptor is limited** to the rights listed with its command,
   before it is sent.
6. **It keeps nothing open** between commands and has no settings to change.

It is registered with `CREATE_SERVICE("bluetoothd.casper", NULL, ..., 0)`.
There is no limit function, as in `syslogd` and `rtsold` (K36): limits let a
program narrow itself later, and here the narrow set is fixed from the start.

## 3. Commands

Requests and replies are nvlists. libcasper adds `cmd` and `error`.

| Command | Gives back | Used for |
| --- | --- | --- |
| `adapter_list` | Names | Finding adapters at startup |
| `adapter_attach` | Raw HCI socket | Using an adapter |
| `adapter_id` | The graph's node ID | Noticing the graph gone or rebuilt (E4b) |
| `l2cap_connect` | Connecting socket | Reaching a device |
| `l2cap_listen` | Listening socket | Classic devices that call us |
| `bthid_open` | `/dev/bthid` | One per HID Service |
| `hcsecd_read` | The text of `hcsecd`'s two files | Importing the base stack's pairings once (G12) |

An eighth, `sdpd_open`, is not built (section 5).

### Shared argument types

| Type | Accepted |
| --- | --- |
| Adapter name | `ubt` and a unit number of 1 to 5 digits, nothing else |
| Bluetooth address | Binary, exactly 6 bytes, in socket order; not all zero |

### `adapter_list`

No arguments. Returns `adapters`, an array of names of the `ubt` nodes that
exist, left out when there are none. The kernel's reply is awaited for as
long as the kernel allows, 5 seconds by default (K133); the service cannot
shorten it.

*Why it exists: after a crash, nobody tells the new `bluetoothd` which
adapters are present. Later arrivals are announced by `devd`.*

### `adapter_attach`

| Key | Type | Meaning |
| --- | --- | --- |
| `adapter` | string | Such as `ubt0` |

1. Open a raw HCI socket, bind and connect it to `ubt0hci`. If that node
   is missing, the answer is `ENXIO`.
2. Limit it and return it.

The graph is built by `/etc/rc.d/bluetooth` (K40), as for `hcsecd` and
`bthidd`, and is not built or taken down here (D103). An earlier version
of this section had the service build it, remove a partial one, and a
command `adapter_detach` take it down; that was dropped.

| Returned | Type | Meaning |
| --- | --- | --- |
| `hci` | descriptor | Rights: read, write, event, get and set socket options, and the ioctls below |
| `created` | bool | Always false: the service builds no graph (D103) |
| `id` | number | Netgraph's ID of `ubt0hci`, new for each graph (K176) |

Allowed ioctls: `SIOC_HCI_RAW_NODE_` `INIT`, `GET_STATE`, `GET_BDADDR`,
`GET_FEATURES`, `GET_BUFFER`, `GET_CON_LIST`, `GET_ROLE_SWITCH`,
`SET_ROLE_SWITCH`, `GET_LE_AUTOCONNECT`, `SET_LE_AUTOCONNECT`,
`GET_LE_EXTENDED` and `SET_LE_EXTENDED`. The auto-connect pair comes with our
kernel changes (K58); without them no device could reconnect by itself. Stock
modules lack them, which is also how `bluetoothd` can tell that it runs on the
wrong ones. The extended pair (K309) says whether the kernel connects with LE
Extended Create Connection; `bluetoothd` turns it off at start, and a kernel
that does not know it (`EINVAL`) is one that does not read LE Enhanced
Connection Complete either.

**Everything after this is `bluetoothd`'s work:** reset, reading the address
and buffer sizes, name, class. These are HCI commands on the socket it now
holds, whose privilege was fixed when root opened it (K6). *Why the split:
replies come from the controller, and the service parses nothing.*

**The socket is always bound.** The sandbox refuses sending to a named
address (K6), and an unbound raw socket receives from every adapter (K41).

**When the adapter returns after being unplugged,** `bluetoothd` closes the
old socket and calls this again.

### `adapter_id`

Takes `adapter`. Returns `id`, Netgraph's ID of `ubt0hci` (`NGM_NODEINFO`),
or `ENXIO` if the node is missing. It only reads. `bluetoothd` asks every
5 seconds (D107) and compares the answer with the `id` that
`adapter_attach` returned: missing means the adapter is gone, a different
ID means the graph was rebuilt, as after a resume, and the adapter must be
set up again (D108).

### `l2cap_connect`

| Key | Type | Required | Meaning |
| --- | --- | --- | --- |
| `source` | address | Yes | The adapter to use |
| `peer` | address | Yes | The device |
| `peer-type` | string | Yes | `classic`, `le-public` or `le-random` |
| `channel` | string | Yes | From the table in section 4 |
| `encrypted` | bool | Yes | `att` only: let no data pass until the link is encrypted |
| `mtu` | number | No | Largest packet we accept; 48 to 65535. Refused for `smp` and `att` |

It creates a non-blocking socket, sets the options, binds to `source`, starts
the connect and returns `socket` at once, treating `EINPROGRESS` as success.
Rights: read, write, event, get socket options, get socket and peer name.

- **`source` is required.** Without it the kernel takes the first adapter
  that fits (K39), maybe not the one holding the bond.
- **`encrypted` and `mtu` are arguments** because the kernel accepts them
  only before the connect starts (K42). `encrypted` has no default, so that
  forgetting it is an error and not an unprotected link. For `smp` it must be
  false, since pairing is what creates the key.
- **`encrypted` only waits.** `bluetoothd` still has to start encryption (K4).
- **On a connect, it works for `att` and `smp` only.** On Classic channels
  `bluetoothd` connects, the kernel ignores it (K56). There it must be
  false, so that nobody relies on it, and the Classic engine checks
  encryption itself ([engine.md](engine.md), rule 9). Classic channels a
  device opens to us are another matter: see `l2cap_listen` below.
- **The result comes later.** `kqueue` reports the socket writable, and
  `SO_ERROR` says whether it worked.
- **`EHOSTUNREACH`** means that the adapter is absent, or that its address has
  not been read since it was attached: the kernel learns the route then (K43).

### `l2cap_listen`

Takes `source` and `channel`. Binds to that adapter only, listens with a
backlog of 4, returns `socket`, non-blocking. Rights: accept, plus those of
`l2cap_connect`. The service always sets `SO_L2CAP_ENCRYPTED` on it, and
`bluetoothd` cannot ask otherwise: the kernel then answers each channel
"pending" and holds it until the link is encrypted, then "successful", or
refuses it (G7c, K472), as HIDP 5.4.3.4.3 asks. Bound to the adapter's own
address, so it gets the channels even if base `bthidd` listens on the same
PSM bound to any address (the kernel prefers the exact match); one bound to
that address already gives `EADDRINUSE`.
*Why the extra ones: an accepted socket inherits the rights of the listening
one (K44).* `bluetoothd` accepts by itself, which the sandbox allows.

**Listen before connecting.** The kernel refuses to bind a channel that any
socket on the same adapter already uses, even an outgoing one (K42). So
`bluetoothd` opens its listening sockets first.

### `bthid_open`

No arguments. Opens `/dev/bthid` for reading and writing, non-blocking,
and returns `hid`. Rights: read, write, event, and only the four ioctls of
[bthid.md](bthid.md). The kernel limits how many devices can exist.

### `hcsecd_read`

No arguments (task G12). Reads `/etc/bluetooth/hcsecd.conf` and
`/var/db/hcsecd.keys`, fixed paths, without following a link, and
returns their text as `conf` and `keys`; a file that is absent is left
out. A file that is not a plain file, or is over 64 KiB, is refused.
`bluetoothd` parses them in its sandbox (PROVENANCE K595), once for each
adapter's folder.

## 4. Channels

| Name | Transport | Connect | Listen | From |
| --- | --- | --- | --- | --- |
| `att` | LE, CID 4 | Yes | No | Version 0 |
| `smp` | LE, CID 6 | Yes | No | Version 0 |
| `sdp` | Classic, PSM 0x0001 | Yes | No, `sdpd` does | G7b, connect only (D455) |
| `hid-control` | Classic, PSM 0x0011 | Yes | Yes | G7b, connect; listen in G7c |
| `hid-interrupt` | Classic, PSM 0x0013 | Yes | Yes | G7b, connect; listen in G7c |
| `avctp` | Classic, PSM 0x0017 | Yes | Yes | Media buttons |
| `avdtp` | Classic, PSM 0x0019 | Yes | Undecided | Not needed: the audio handoff is dropped, `virtual_oss` opens its own (D164) |

**A row is switched on in the change that first needs it.** Until then it is
refused like any unknown name. `l2cap_listen` allows only `hid-control`
and `hid-interrupt` (G7c). A name with the wrong `peer-type` is refused too: `att` and `smp`
are LE only, the PSM channels Classic only, and on those `encrypted` must be
false and `mtu`, if given, sets the incoming MTU (`SO_L2CAP_IMTU`; the
kernel's default, 672, is what HIDP asks for, K450).

Sensors and other BLE devices need nothing new: they all use `att`.

## 5. `sdpd_open`, not built

*Not needed so far. Classic HID reads a device's records over the `sdp`
channel of section 4, with `bluetoothd`'s own SDP client, `sdp.c` (D455).
`sdpd_open` would only be needed to advertise services of our own, such
as an AVRCP target.*

No arguments. Connects to `/var/run/sdp` and returns `socket`. `sdpd` lets
only root register services, judging by who connected (K45), so the connection
would have to be made here. `libsdp` opens its own connections, so it would
need a small addition to use this one.

## 6. Errors

| Error | Meaning |
| --- | --- |
| `EINVAL` | Unknown command; argument missing, unknown, of the wrong type or badly formed |
| `ENOTCAPABLE` | Well formed, but not allowed, such as a channel not switched on |
| `ENXIO` | No such adapter |
| Others | What the system call returned, saved before any cleanup |

On an error no descriptor is returned, and anything half built is removed.
`EINVAL` and `ENOTCAPABLE` never happen in correct operation, so the service
logs them: they mean a bug or an attack.

## 7. Starting and stopping

1. `bluetoothd` starts as root and checks that no other stack is running.
2. It calls `cap_init()` before opening anything else, so that the service
   inherits nothing, then opens the service and closes the first channel.
3. It opens its control socket, device store and settings directories, and the log.
4. It clears the supplementary groups, sets group and user, enters capability
   mode. *The groups must come first: the sandbox forbids it later (K38).*
5. Only now does it read saved devices or settings, attach adapters or accept
   clients.

**If the service dies,** the next call fails and `bluetoothd` exits; both are
restarted together. If `bluetoothd` dies, its channel closes and the service
ends by itself.

**Without Casper support,** the same functions run inside `bluetoothd`, with
the same checks and no sandbox, and it says so in the log at startup. Since
FreeBSD 15.1 base always builds with Casper (K167), so this path is kept
only for builds made by hand without `WITH_CASPER`.

**The log** goes through the `system.syslog` Casper service, opened from
the same `cap_init()`, as `rtsold` and `dhclient` do it (E2a, K168).

**As built (E2b, K171):** steps 3 and 4 are `sandbox.c`. Before the drop
it also warms up OpenSSL and caches the time zone data and `strerror(3)`'s
catalogs; each descriptor is limited to its listed rights (`sandbox.h`);
the settings files are opened, not read, before the sandbox. The store
must belong to the daemon's user: a new one is given to it, an old one
that is not is refused with the command that fixes it. The client socket's
name cannot be removed in capability mode, so it stays after a stop and
the next start replaces it.

**The user** is `_bluetooth`, uid and gid 27, home `/var/empty`, shell
`/usr/sbin/nologin` (D100). It is made with `pw(8)` (D99), as root:

    pw groupadd _bluetooth -g 27
    pw useradd _bluetooth -u 27 -g 27 -d /var/empty -s /usr/sbin/nologin \
        -c "Bluetooth Daemon"

**The group** `bluetooth`, gid 28, holds the people allowed Control on
the client socket (client.md, section 3; D113). It is made with `pw(8)`,
and people are added to it, as root:

    pw groupadd bluetooth -g 28
    pw groupmod bluetooth -m <user>

`bluetoothd` looks its number up before the sandbox; without the group,
only root has Control, and the log says so at start.

## 8. What a taken-over `bluetoothd` can still do

- Connect to any device in range, on the channels in the table.
- Control every adapter through raw HCI, and take adapters down.
- Create input devices, up to the kernel's limit, and type.
- Read the pairing keys, which it needs for its work, and `hcsecd`'s, the
  base stack's, through `hcsecd_read`.
- With `sdpd_open`, once built: advertise false services. It cannot touch those of other
  programs, because `sdpd` ties each to its connection (K45).

It can also use libcasper's own commands on its channel (K164): `clone`
opens another connection to the same service, `limit_get` reads the empty
limits, and `limit_set` without its argument stops the service, which only
ends `bluetoothd` too.

It cannot open other files, make network connections, run programs, use other
Bluetooth channels through the service, or become root by asking.

## 9. Tests

| # | Test | Needs |
| --- | --- | --- |
| 1 | Every argument missing, of the wrong type, too long, too short: an error, and the service survives | Nothing |
| 2 | Unknown command, unknown key, every channel not switched on: refused and logged | Nothing |
| 3 | Adapter names such as `ubt`, `ubt0x`, `ubt0:hook`, `../ubt0`: refused | Nothing |
| 4 | Each returned descriptor allows its listed rights and nothing else | Modules |
| 5 | `bthid_open` works from inside the sandbox; a direct `open` does not | `bthid` |
| 6 | Killing either process ends the other | Nothing |
| 7 | No descriptors build up in the service after many calls, half of them failing | Modules |
| 8 | Attach to a graph `rc.d` built; attach again; a missing adapter is `ENXIO` | Adapter |
| 9 | `hccontrol` and `l2control` still work while `bluetoothd` holds the adapter | Adapter |
| 10 | Connecting to an absent device returns at once, and a connected mouse keeps moving | Adapter, mouse |
| 11 | With two adapters, the connection uses `source` | Two adapters |

## 10. Open questions

None block version 0.
- If the service hangs, `bluetoothd` hangs with it. No command should wait
  long, so there is no watchdog. Test 10 will show whether that holds.
- Whether headphones that call us need `avdtp` listening while `virtual_oss`
  still makes its own connections. For the audio step.
