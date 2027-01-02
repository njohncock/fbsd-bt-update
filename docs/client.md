# The client protocol: talking to `bluetoothd`

**Status:** experimental, version 0. Built and in use, with `btctl` as its
client, except what section 11 leaves for later: `enter-code`, the LE
`compare`, `gatt-changed` and `adapter-set default`. Facts marked K are in
[PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md);
unmarked choices, limits included, are this project's own.

## 1. The idea

`btctl`, a GUI, or any other program talks to `bluetoothd` over a local
socket. All of them use the same messages, and none gets special treatment.

**`bluetoothd` never talks to the user.** It sends facts and questions. The
client decides how to show them, and in which language.

There are three kinds of message:

| Kind | Direction | Has |
| --- | --- | --- |
| Request | Client to `bluetoothd` | `id`, `op` |
| Reply | Back | `id`, `error` |
| Event | `bluetoothd` to client, unasked | `event` |

```text
client                                   bluetoothd
  | id=7 op="pair" device="k3f…"            |
  | --------------------------------------> |
  |        event="question" id=7            |
  |        kind="show-code" code="042917"   |
  | <-------------------------------------- |
  |     (the user types it on the keyboard) |
  |                    id=7 error="ok"      |
  | <-------------------------------------- |
```

**Every request gets exactly one reply, when it is finished.** For pairing
that can take a minute, and other requests may be answered meanwhile. The
client matches replies by `id`, which it chooses: any number but 0, not in use
by another of its unfinished requests.

## 2. The socket

`/var/run/bluetoothd.sock`, type `SOCK_SEQPACKET`, mode 0666. Opening it to
everyone is safe because permission is checked for each request (section 3).
In the first milestone, before that check, the mode was 0600; it is 0666
since task E5.

**A message is one packed nvlist, ended with `MSG_EOR`.**

- **It may arrive in pieces.** On FreeBSD these sockets are built on a
  stream: a non-blocking send can accept part of a message, and a receive can
  return part of one (K46). A sender carries on with the rest. A receiver
  collects pieces until one comes with `MSG_EOR`, and only then unpacks it.
- **Size:** at most 8192 bytes to `bluetoothd` and 32768 from it. Longer lists
  are split (section 4). A client that exceeds the limit is disconnected.
- **No descriptors** in version 0. `bluetoothd` receives without room for
  them, so the kernel discards any that are sent (K46).
- **It never uses `nvlist_send()` or `nvlist_recv()`,** which wait (K11).

**Reading what a client sent.** Any local user can send anything, so
`bluetoothd` checks that each key exists and has the right type before
reading it (K36), refuses keys it does not know, and accepts no nvlist inside
a request. libnv checks sizes and types while unpacking; that was read, not
proven, so it is also tested with damaged messages (section 10).

## 3. Who may do what

Decided once, when a client connects, from the credentials the kernel gives
(`LOCAL_PEERCRED`). There are two levels:

| Level | Who | May do |
| --- | --- | --- |
| View | Any local user | The requests marked View in section 5 |
| Control | Root, or a member of the group `bluetooth` | Everything |

The check is made in one place, and a request without a level in the table is
refused. The group's number is looked up before the sandbox starts.

**Users in many groups.** The kernel passes on at most 16 (K12): the effective
group first, then the others from the lowest number up (K47). A `bluetooth`
group with a low number, as system groups have, is therefore nearly always
among them. If the list is full and the group is not in it, the client gets
View, and the log says why. `newgrp bluetooth` always works, because it makes
that group the first. *Not chosen: looking the user up in the group database,
which would need two more Casper services for a rare case.*

A new member has to log in again, as with any group. `hello` returns the
level, so that a GUI can explain this.

## 4. Common rules

**Devices** are named by `device`, an ID made by `bluetoothd`. Clients must
not take it apart.
- For a known device it is the random ID in its record. It stays the same
  across restarts, belongs to one adapter, and is the one given to
  `/dev/bthid`, so a client can match it to the input device.
- For a device only found by scanning, it is valid until 60 seconds after
  that scan ends (D129), or until pairing or connecting gives the device a
  record, which keeps the ID. A device seen again by a later scan inside the
  60 seconds keeps its ID, and its 60 seconds start again when that scan
  ends. A device being paired is kept until the pairing ends.

**Adapters** are named by their Bluetooth address, as text. Where `adapter` is
optional, leaving it out means the default one.

**Text from devices is not to be trusted.** Anyone nearby can choose a
device's name. `bluetoothd` replaces invalid UTF-8 and control characters, and
cuts names to 248 bytes. A client must still not treat a name as markup or as
part of a command.

**Lists** come in parts. A reply holds as many `items` as fit, and `next` if
there are more; the client repeats the request with `from` set to that value.

**Growing later.** Clients ignore events and keys they do not know;
`bluetoothd` refuses them. New abilities are announced by name in `features`,
so a client asks for what it needs and does not compare versions.

## 5. Requests

A key in brackets is optional. "Classic" means that it arrives with the
Classic engine.

### Looking

| `op` | Level | Keys | Reply |
| --- | --- | --- | --- |
| `hello` | View | `version` | `version`, `level`, `features` |
| `adapters` | View | [`from`] | Adapters (below) |
| `devices` | View | [`adapter`, `from`] | Known devices (below) |
| `watch` | View | `on` | Starts or stops `adapter` and `device` events |

`hello` comes first; anything else before it gets `bad-request`. While the
protocol is experimental, the versions must be equal.

To follow the state without missing anything: `watch` first, then read the
lists, then apply events.

### Adapters

| `op` | Level | Keys | Effect |
| --- | --- | --- | --- |
| `adapter-set` | Control | [`adapter`, `on`, `default`, `name`] or [`adapter`, `ssp`] | Changes what is given; at least one key |
| `refresh` | Control | `reason`: `adapters` or `resume` | Checks the adapter at once; for `devd` rules through `btctl` |

- **`on`** false turns the adapter off until `bluetoothd` restarts; a
  permanent off is `rc.conf` (D123). Off is not a power state: HCI has no
  command for one, and the adapter keeps its power, left unused (D124).
  While off, scans end and new ones, `connect` and `pair` get
  `adapter-off`; the adapter connects to no device and every link is
  ended, so Bluetooth keyboards and mice stop. On sets the reconnect list
  again. Off stays off when the adapter goes and comes back.
- **`ssp`** (task G2b2b, D165), given alone, saves whether Secure Simple
  Pairing is turned on, from the next start of the Classic engine. Off,
  Classic devices pair with a PIN (`enter-pin`); a mode already on stays
  on until the adapter is reset.
- **`name`** is the name devices that connect are given (D84). It is cleaned
  as names are (section 4), saved, and wins over `local_name` in
  `/etc/bluetooth`; an empty one removes it, and `local_name`, else
  "host (ubt0)", is used again. Open links keep the name they were given.
- **`default`** is refused with `bad-request` until Phase 3: with one
  adapter there is nothing to choose, and lists give `default` true.
- **`refresh`** checks at once what is otherwise checked every 5 seconds
  (D107): whether the adapter has gone, come or been built again. At most
  once a second; more are answered `ok` without a check. The `devd` rule
  that sends it is chosen in Phase 2b (D123).
- **An adapter that goes** ends the scans with `no-adapter`, and requests
  for it get `no-adapter` until it is back.

### Finding and connecting

| `op` | Level | Keys | Effect |
| --- | --- | --- | --- |
| `scan` | Control | [`adapter`, `transport`] | Sends `found` events until cancelled |
| `connect` | Control | `device` | Replies once the link is encrypted, or with why not |
| `disconnect` | Control | `device` | Ends the link, and keeps the device away until `connect` or a restart; replies at once |
| `device-set` | Control | `device`, [`alias`, `reconnect`] | Changes its settings ([settings.md](settings.md)); at least one key |
| `forget` | Control | `device` | Removes keys, record and input device |
| `cancel` | Control | `request` | Ends one of this client's own requests, which replies `cancelled` |

- **Scans are shared.** The adapter scans while at least one client wants it.
- **`transport`** in `scan`, `classic` or `le`, chooses which devices this
  client is sent: those found or saved that way, as `transport` in a device
  entry (section 7) and its LE counterpart. Both engines still scan, as the
  scan is shared. A device found both ways is sent to both. Any other value
  is `bad-request` (K540).
- **`connect` works without pairing,** which many sensors never need. It
  makes no record (D169): a device with a private address, such as a phone,
  cannot be found again by a saved one. Records for unpaired sensors with
  fixed addresses, and reconnecting them, are left for later. *From Phase 2b, with the `gatt-` requests (D121);
  until then `connect` takes known devices only, and a device only found by
  a scan gets `no-device`.*
- **`connect`** uses the saved key, and its reply comes once the link is
  encrypted: `ok`, also if it already was; `unreachable` if the device did
  not answer within the kernel's connect timeout (60 seconds by default);
  `rejected` if it refused the key; `busy` while it is being paired. If the
  key had been refused before, a link it accepts again lets the device
  reconnect again.
- **`disconnect`** takes the device off the reconnect list, and ends its
  link once the adapter has the new list, so that it cannot come straight
  back. It replies `ok` at once, even if no link was open: the device is
  kept away either way. A restart of `bluetoothd` forgets this.
- **A paired Classic HID device** (task G7b) is connected by the Classic
  engine: its SDP record is read or taken from `<id>.sdp`, then, once the
  link is encrypted, its HID channels are opened, and the reply comes once
  they are: `ok`, also if it was connected; `rejected` if the link was not
  encrypted; `failed` if it has no HID record (the log says so);
  `unreachable` if it did not answer within 30 seconds at a step. A device
  that says it does not stay connectable (HIDNormallyConnectable false, as
  the DualSense) answers only while it is in pairing mode; otherwise it
  connects to us when woken (task G7c): `bluetoothd` accepts its HID
  channels once the link is encrypted, if it is paired and has a saved
  record, that is, after it was connected once; no client asked, so the
  device just shows as connected. After a Classic pairing, a peripheral
  (Class of Device major class 0x05) is connected once by `bluetoothd`
  itself. `disconnect` closes its HID channels at once and replies `ok`;
  there is no reconnect list for Classic yet. `forget` of a connected
  device whose record says it has a Virtual Cable (HIDVirtualCable true)
  first sends it VIRTUAL_CABLE_UNPLUG, so that it forgets us too, and
  closes the channels once it does or after 2 seconds (task G7d). A
  device that sends VIRTUAL_CABLE_UNPLUG itself is forgotten as if
  `forget` had been given: clients see it removed. A Classic scan pauses
  while `bluetoothd` connects a device, as it does for a pairing, since
  the adapter refuses to page during an inquiry; it goes on once the link
  is up or the attempt has ended (task G7e). Programs that open Classic
  channels themselves, such as `virtual_oss`, are not covered: during a
  scan their connection may fail at once with EBUSY.
- **`alias`** is cleaned as names are (section 4) before it is saved, and an
  empty one removes it. Devices then carry it beside their own `name`.
  `reconnect` takes effect at once, and turning it off leaves an open link
  as it is.
- **When a client goes away,** its scans, pairings and unfinished requests are
  cancelled. Connections stay.

### Pairing

| `op` | Level | Keys | |
| --- | --- | --- | --- |
| `pair` | Control | `device`, `can-show`, `can-enter`, [`agreed`, `transport`] | Section 6 |
| `pair-incoming` | Control | [`adapter`], `seconds`, `can-show`, `can-enter` | Classic; section 6 |
| `answer` | Control | `request`, and `accept` or `code` | Section 6 |

### GATT: sensors and other BLE devices

| `op` | Level | Keys | Reply |
| --- | --- | --- | --- |
| `gatt-list` | Control | `device`, [`from`] | `generation` and attributes |
| `gatt-read` | Control | `device`, `generation`, `handle` | [`value`] |
| `gatt-write` | Control | `device`, `generation`, `handle`, [`value`], `response` | |
| `gatt-watch` | Control | `device`, `generation`, `handle`, `on` | Then `value` events |

- **Nothing here knows about kinds of device.** An attribute is a handle, a
  UUID, a type (service, characteristic or descriptor) and its properties.
  In `gatt-list`'s `items`: `handle`; `type`; `uuid`, four hex digits for a
  16-bit UUID, otherwise 8-4-4-4-12; `end` for a service, its last handle;
  `properties` for a characteristic, as Vol 3 Part G, 3.3.1.1; `closed` for
  one inside a HID Service. A characteristic's `handle` is its value's. In
  pages, with `next`, as `devices` (F6b1, D169).
- **A device's ATT error** gives `device-error` with `code`; Insufficient
  Authentication, Insufficient Encryption and Encryption Key Size Too Short
  give `needs-pairing`, with `code` too. A handle not in the layout is
  `bad-request`; a device not connected is `not-connected`.
- **A value is at most 512 bytes** (K48), so it always fits in one message.
  An empty value is sent without the `value` key, in either direction,
  because libnv does not carry an empty binary (K318).
- **`gatt-write`** (F6b2a, D177) needs the same `generation` and `handle`
  as `gatt-read`. With `response` true it sends a Write Request and replies
  once the device answers; with false a Write Command, replied to at once,
  with no word from the device. A characteristic must have the Write
  property for the one and Write Without Response for the other; a
  descriptor can be written only with a response, and never the Client
  Characteristic Configuration. Otherwise `not-allowed`. For now a written
  value is at most ATT_MTU-3 octets, which depends on the device; a longer
  one is `bad-request`.
- **`gatt-watch` covers notifications and indications** (F6b2b, D201).
  `bluetoothd` turns them on and off at the device, shares them between
  clients, and confirms indications (K19). Clients cannot write that
  setting themselves. It needs the same `generation` and `handle` as
  `gatt-read`, and a characteristic with Notify or Indicate and a Client
  Characteristic Configuration (Vol 3 Part G 3.3.1.1, 3.3.3.3), otherwise
  `not-allowed`; Notify is used when it has both. `on` true is replied to
  once the device has taken the setting, or at once if the value is
  watched already; `on` false at once. On for a handle the client already
  watches, or off for one it does not, is `ok` with nothing done; a second
  request on a handle whose first is not answered is `busy`. Each value
  then comes as a `value` event, to the clients watching it only. Watches
  end with the client's connection, with the device's link and with a
  change of its layout; when the link goes, each client that watched the
  device gets one `gatt-ended`, also for a device without a record, which
  has no `device` events.
- **`generation` guards against old handles.** If the device's layout
  changes, requests with the old number get `stale` instead of reaching the
  wrong attribute. `bluetoothd` learns of a change from the device's
  Service Changed indication (Vol 3 Part G 2.5.2, 7.1), which it turns on
  once the device has been listed (F6b2c, D217), or only listens for when
  the device offers no Client Characteristic Configuration for it (D219). Then the whole layout is
  dropped, the next `gatt-list` finds it again with a new `generation`,
  every watch on the device ends, and each client that watched it gets one
  `gatt-changed`. A request waiting for the device on a handle in the
  changed range gets `stale` whatever the device answers; for a
  `gatt-write` that means it may or may not have been written. A client
  that only listed learns of the change from `stale`.
- **The HID Service is closed to clients,** with `not-allowed`, root included.
  *Why: whoever could watch a keyboard's reports could read everything typed
  on it, passwords included, no matter who is logged in.* Root is not locked
  out: with the `hidraw` module loaded, `/dev/hidrawN` shows root the raw
  reports and the descriptor, as for a USB device (K50). If a device fails
  before its input device exists, the debug log of `bluetoothd` has to help.

## 6. Pairing

The client says what it can do for the user: `can-show` a code, `can-enter`
one. A GUI or an interactive `btctl` sets both; a script sets neither.
`bluetoothd` works out the method from that and from the device's abilities.

**Which engine pairs** (K540): with `transport`, `classic` or `le`, that one;
a device not found or saved that way gets `wrong-transport`. Without it, a
device found by inquiry pairs over Classic unless it is saved as LE, and
any other over LE. A device found both ways, such as headphones that also
advertise, so pairs over Classic: some take no LE connection at all.

**Questions** are events carrying the `id` of the `pair` request.

| `kind` | With | The client | Answer |
| --- | --- | --- | --- |
| `show-code` | `code` | Shows it; the user types it on the device | None |
| `compare` | `code`, [`name`, `address`] | Asks whether the device shows the same | `accept` |
| `enter-code` | | Asks for the 6 digits that the device shows | `code` |
| `enter-pin` | | Asks for a PIN of 1 to 16 characters (Classic) | `code` |
| `incoming` | [`name`], `address` | Asks whether to let this device in (Classic) | `accept` |

- **Codes are text,** because `042917` begins with a zero.
- **`seconds`** in each question says how long there is to answer. For LE it
  is less than the 30 seconds after which the specification makes the pairing
  fail (K49).
- **A device that cannot use a code** needs the user's agreement. Without
  `agreed` set to true, the reply is `needs-confirmation`; the client asks,
  then sends `pair` again with it. Clicking Pair beside a named device counts,
  so a GUI may send it at once. `btctl` asks, or takes `--yes`.
- **One pairing at a time.** Others get `busy`.
- **An unanswered question** ends in `timed-out`. No answer is never taken as
  a yes.

**A successful reply** may carry `warnings`:

| Warning | Meaning |
| --- | --- |
| `keyboard-without-code` | It advertises itself as a keyboard but no code was shown to type during this pairing |

The reply goes out as soon as the keys are saved, before the device's Report
Map is read, so it does not carry `abilities` (D144). They follow in a
`device` event once the Report Map has been read, and again whenever they
change. `abilities` is plain information: ordinary mice often declare a
keyboard too (K17). Another warning, `abilities-changed`, comes in such a
`device` event when a paired device declares something it did not declare
before; one it stops declaring is replaced without a warning.

`key-refused` also comes in a `device` event: a paired device no longer
accepts the saved key. It may have been reset or paired elsewhere, or something
may be imitating it. `bluetoothd` keeps the key and stops reconnecting. A
client should say so and offer to pair again, which is an ordinary `pair` that
the user has to start; it must never do that by itself. GAP asks that the user
be told, for a bonded device, and not that it be paired again (Vol 3 Part C,
5.2.2.3, Table 5.2; K576). Classic devices send it too since task G9b, on an
Authentication Failure or PIN or Key Missing; until the key works again, the
device carries `key-refused` (section 7), and a `connect` to it answers
`rejected`.

**A pairing the device starts** (Classic, task G14, D625): `pair-incoming`
opens a window of `seconds`, 31 to 60, for one device not yet paired to pair
from its own side, as a phone does from its Bluetooth screen. Its questions
carry the `id` of the `pair-incoming` request and the device's `address`,
and its `name` once known: `compare` with the number when both sides can
show one, otherwise `incoming`, which the user must accept. A keyboard gets
`show-code`. The reply is `ok` once the device is saved, `timed-out` if no
device paired in the window, and `cancelled` after a `cancel`; it counts as
the one pairing at a time, so a `pair` meanwhile gets `busy`, and the other
way round. `adapter` is taken but ignored, as there is one adapter.

- **Discoverable.** While the window is open the adapter answers inquiries,
  in limited discoverable mode (GAP 4.1.2) if it can, and it stays so for
  at least 30.72 s (TGAP(103)) from the start, even if the window closes
  sooner; afterwards everything is put back as it was.
- **Declined even in the window:** a device already paired (`forget` it
  first), one asking to pair without bonding, and a PIN. Declining the PIN
  is a deviation from GAP 4.3.2.1, which has a bondable device accept one
  from a device without Secure Simple Pairing; such old devices are paired
  with `pair` from here (D625).
- **Outside a window,** any pairing a device starts is declined, as before.

**Pairing keys are never sent to any client,** root included.

## 7. Events

| `event` | To | Carries |
| --- | --- | --- |
| `adapter` | Watchers | One adapter, or its address and `removed` |
| `device` | Watchers | One device, or its ID and `removed`; [`warnings`] |
| `found` | Scanning clients | `device`, `adapter`, `name`, `address`, `kind`, `transport`, [`class`], `signal`, `paired` |
| `question` | The pairing client | Section 6 |
| `value` | GATT watchers | `device`, `handle`, [`value`] |
| `gatt-ended` | GATT watchers | `device`: its link went, and their watches with it |
| `gatt-changed` | GATT watchers | `device`: its layout changed, and their watches ended with it; list again |
| `lost` | A slow client | `count` |

An **adapter** is `address`, `unit` (such as `ubt0`), `name`, `on`,
`ssp` (G2b2b), `default`. A **device** is `device`, `adapter`, `name`, [`alias`], `address`,
`kind`, `transport`, [`class`], `paired`, `connected`, `reconnect`,
[`key-refused`], [`abilities`], [`battery`].

- `key-refused` (task G9b) is true while the device refuses its saved key
  (section 6), and absent otherwise. It clears once the key works again, or
  the device is paired again.

- `connected` says whether the link is up now. A sleeping mouse shows false
  although its input device is still there (O2).
- `battery` (task F6a, D167) is the Battery Level of the device's first
  Battery Service, a percentage from 0 to 100 (BAS 3.1, GSS 3.30). It is
  given only while the device is connected and has said one, and is not
  saved. A change comes as a `device` event.
- `kind` comes from what the device advertises, such as `mouse`, and is
  `unknown` if it says nothing. It is a claim, not a fact. It is saved at
  pairing. A Classic device claims it with its Class of Device: `headset`,
  `speaker`, `headphones`, `audio`, `computer`, `phone`, and for
  peripherals the words above (G2a).
- `transport` is `le`, or `classic` for a device found by inquiry or saved
  as Classic. `class` is its Class of Device as a number (Assigned Numbers
  2.8), when found by inquiry.
- `abilities` is a list of words, from the top-level collections of its
  Report Maps: `pointer`, `keyboard`, `gamepad`, `system-keys`,
  `consumer-keys`, `touch`, `pen`, in that order. It is left out when there
  are none, or before the Report Map has been read (D144).
- `found` is sent at most once a second for each device.
- `advertisement`, for sensors that only broadcast, is a reserved name.

**Slow clients.** Events wait in a queue of 256 for each client. When it is
full, new ones are dropped and one `lost` event is sent once there is room;
the client then reads the lists again. Questions and replies are never
dropped: their number is limited by the client's own requests. Neither is
`gatt-ended` or `gatt-changed`; a `value` may be. No client can
delay another, or a mouse.

## 8. Errors

`error` is one of these words. A client turns it into a sentence.

| `error` | Meaning |
| --- | --- |
| `ok` | Done |
| `bad-request` | Key missing, unknown, or of the wrong type or size; no `hello`; `id` in use |
| `unknown-op` | No such request here |
| `version` | The versions differ; the reply gives ours |
| `not-permitted` | Needs Control |
| `not-allowed` | Refused for everyone, such as the HID Service |
| `no-adapter`, `no-device` | It does not exist, or no longer |
| `adapter-off` | The adapter is turned off (`adapter-set`) |
| `not-connected` | Needs a connection |
| `unreachable` | The device did not respond |
| `busy` | Another pairing is running, or a `gatt-watch` on the same handle waits |
| `limit` | Too many requests or clients |
| `needs-confirmation` | See section 6 |
| `rejected` | The device or the user refused, or the code was wrong |
| `timed-out` | Nobody answered in time |
| `cancelled` | By this client |
| `needs-pairing` | The device wants a paired or stronger link |
| `wrong-transport` | `pair` with a `transport` the device was not found or saved by |
| `stale` | Old `generation` |
| `device-error` | The device answered with an error; `code` has its number |
| `failed` | Anything else; the log has details |

## 9. Limits and restarts

| What | Limit |
| --- | --- |
| Clients | 64, of which 16 are kept for Control |
| Unfinished requests for each client | 16 |
| Waiting events for each client | 256 |
| Replies waiting for each client, not yet read | 256 KiB; past that the client is closed |
| GATT watches for each client, answered or waiting | 16 |
| Watched handles for each device, all clients together | 16 |

**If `bluetoothd` restarts,** the socket closes. A client connects again after
a short wait, says `hello` and reads the lists; the IDs of known devices are
still valid. Scans, pairings and watches are not resumed.

## 10. Tests

None of the first six needs an adapter.

| # | Test |
| --- | --- |
| 1 | Damaged, cut, oversized and random messages: `bluetoothd` survives, and other clients notice nothing |
| 2 | Messages sent byte by byte, and several at once, are understood in both directions |
| 3 | Every request at both levels: exactly the table in section 5 |
| 4 | A user in 20 groups, with `bluetooth` listed, cut off, and after `newgrp` |
| 5 | A client that never reads: gets `lost`, and delays nobody |
| 6 | A client that disappears during a scan and a pairing: both end |
| 7 | Descriptors sent by a client do not build up |
| 8 | Each question in section 6, answered, refused, ignored and cancelled |
| 9 | Names with control characters, bad UTF-8 and terminal codes |
| 10 | A sensor read and watched by two clients at once |
| 11 | The HID Service is refused to root |

## 11. Which part comes when

| Stage | Parts |
| --- | --- |
| First working mouse | `hello`, `devices`, `scan`, `pair`, `answer`, `forget`, `watch` (D88); the `show-code` question, from tasks C4 and C7, which pairs keyboards (K160); root only |
| Phase 2a | Everything else, except the parts below |
| Phase 2b | `compare` (Classic: task G2b2c, D208), `enter-code`; the `gatt-` requests; `battery`; `connect` without pairing, for a device only found (D121) |
| Phase 3 | `enter-pin` and `adapter-set ssp` (task G2b2b, D165); `pair-incoming`, `incoming` (task G14); `adapter-set default`, with several adapters (D123) |

**Open, but blocking nothing:** whether to offer a small C library, so that
other programs need not write the message handling themselves. Passing
sockets to `virtual_oss`, which would have brought descriptors into the
protocol, was dropped: `virtual_oss` is not changed (D164).
