# Inside `bluetoothd`: the daemon and its engines

**Status: built.** The daemon and both engines exist; this describes them as
they are, apart from what is said otherwise below. Sections 3 and 4 are not
yet one set of calls that both engines provide: the daemon calls `le_*` and
`classic_*` separately (code review, B1). Section 9 is the order the parts
were planned in. This is internal to one program, so it can change at any
time. Marks such as **K54** refer to
[PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md).

## 1. The split

```text
        client.c          device_store.c          hid.c -> /dev/bthid
            \                   |                   /
             +------- the daemon: decides ---------+
             daemon.c daemon_attach.c daemon_devices.c
             daemon_pair.c daemon_gatt.c daemon_adapter.c
                                |
                      engine.h: section 3 and 4
                        /                 \
               LE engine: does        Classic engine: does
          le.c le_conn.c le_pair.c      classic.c classic_pair.c
            le_hid.c le_gatt.c          classic_hid.c sdp.c
                        \                 /
                 hci.c: a raw HCI socket for each engine
```

Each engine has its own socket on the adapter (D153); the kernel queues their
commands in one queue and sends them as the adapter has room
(`ng_hci_main.c:1080-1096`, K277). The adapter has one event mask, which
`le.c` sets for both. The daemon and each engine queue their events with
`evq.c`. `sdp.c` is the Classic engine's SDP client (D455): it sends one
SDP_SERVICE_SEARCH_ATTR_REQ and its continuations, does no I/O itself and
has its own timeout, so a slow device delays nobody, and reads HID and PnP
Information records from the answer, inside the sandbox. `classic_hid.c`
makes the Classic engine's connections to HID devices (G7b): it opens the
`sdp` channel through the Casper service, which makes the kernel page the
device; unless it holds the device's record it reads the HID and PnP records
with `sdp.c`, and the daemon is told with `ENGINE_SDP` and fetches the record
with `classic_sdp_get()`, as it fetches a GATT cache; once `classic.c` has the
link encrypted, it opens HID Control, then HID Interrupt, closes the `sdp`
channel and says `ENGINE_CONNECTED`. The daemon then makes the input device
from the record. Input reports come as `ENGINE_HID_REPORT`; output reports,
`SET` and `GET` go back with `classic_hid_send()`, `classic_hid_set()` and
`classic_hid_get()`. `classic.c` keeps a table of the ACL links it has seen,
and whether each is encrypted, for this. What `classic.c`, `classic_pair.c`
(pairing, Q10) and `classic_hid.c` share is in `classic_impl.h`, as
`le_impl.h` is for the LE engine.

A paired HID device may also connect to us (G7c). The Classic engine
listens on HID Control and HID Interrupt through the Casper service's
`l2cap_listen`, and the kernel holds each channel a device opens until
the link is encrypted ([casper.md](casper.md), `l2cap_listen`);
`cconn_accept()` then takes it, reads the records if it has none, and
goes on as above. `classic_unplug()` sends VIRTUAL_CABLE_UNPLUG to a
device whose record has a Virtual Cable when the daemon forgets it, and a
device's own unplug comes up as `ENGINE_UNPLUGGED`, after which the
daemon forgets it (G7d). Before connecting a device, `classic_hold()`
cancels a running inquiry and waits for name requests to end, since the
adapter refuses to page during an inquiry; the scan goes on when the
connection is made or fails (G7e).

**The daemon decides, an engine does.** Whether to pair, reconnect or refuse
is decided once, in the daemon, for every kind of device. An engine knows how
that is done over the air, and nothing about clients, files or permissions.

| | Daemon | Engine |
| --- | --- | --- |
| Who may ask | Yes | No |
| Which devices are known, and their settings | Yes | Told when needed |
| Files | Yes | Never |
| `/dev/bthid` | Yes (`hid.c`) | Hands over descriptors and reports |
| Radio protocols | No | Yes |
| Timers of a protocol, such as 30 seconds for pairing | No | Yes |

## 2. Rules

1. **Nothing waits.** A call starts work and returns. The result comes later,
   as an event.
2. **An event never arrives inside the call that caused it,** but on a later
   turn of the main loop. *Why: otherwise a device can disappear while the
   code that asked is still using it.*
3. **Every request ends exactly once,** with success or one error, also when
   it is cancelled, the link drops or the adapter vanishes. Every wait for
   the radio has a limit, so that a lost event cannot hold a request: 45
   seconds for Encryption Change, after which the link is ended (K226).
4. **Calls and events carry plain data and a device number,** never pointers
   into the other side. *Why: an engine could then run in a process of its own
   for each device later (roadmap 3.6).*
5. **All data from the radio is hostile.** The engine checks lengths and
   limits before anything reaches the daemon.
6. **Keys leave the engine in one event only,** `keys`, which goes to the
   store. They are never logged, and are wiped from memory after use.
7. **All scan and connect commands for LE go through one place** in `le.c`,
   because adapters refuse a mix of old and new ones (K19).
8. **Each engine reads only its own socket,** through its own `hci.c`. The
   kernel gives every raw socket a copy of each event its filter lets through
   (`ng_btsocket_hci_raw.c:499-532`, K338), so both engines see the events
   they both listen for, such as Disconnection Complete and Encryption Change.
   *Why: both engines share one adapter.* Events about an open link go by its
   number, and an engine ignores the numbers of links that are not its own.
   Classic also has events that come before there is a number, such as a
   request for a key or PIN; only the Classic engine listens for those
   (`hci_listen()`).
9. **No input or audio control passes on an unencrypted Classic link.** On
   channels `bluetoothd` opens, the kernel does not check this (K56), so the
   engine starts encryption itself and opens HID Control only once it is
   on. On channels a device opens to us, the kernel holds each one until
   the link is encrypted (G7c). Encrypted is not yet enough: after each
   Encryption Change (and a link encrypted from its set-up) the engine
   reads the key size with Read_Encryption_Key_Size, and the link counts as
   encrypted only with at least 16 octets, as the LE engine asks in
   pairing; a shorter key, a failed read or none drops the link with
   Authentication Failure, logged with the size (H1, D501). A device's
   channels are held until then, and a Control on a link the engine did
   not see come up is closed. An old device that cannot encrypt is not
   provided for.

## 3. What the daemon asks

Every engine provides these. An engine that lacks an optional one says so in
its features.

| Call | Meaning |
| --- | --- |
| `start`, `stop` | An adapter is ready, or going away |
| `scan` | On or off |
| `connect`, `disconnect` | One device, with its keys if it has any |
| `reconnect_set` | The devices to accept or reconnect by themselves, as one full list |
| `pair` | With what the user can do: show a code, enter one |
| `answer` | The user's reply to a question |
| `cancel` | Ends one request |
| `timing` | Optional: how quickly a device should respond (section 6) |
| `hid_send` | An output or feature report, or a request for one |
| `gatt_list`, `gatt_read`, `gatt_write`, `gatt_watch` | Optional: LE only |

`reconnect_set` replaces the whole list, so there is no difference to keep
track of after an error or a restart.

## 4. What an engine reports

| Event | Carries |
| --- | --- |
| `found` | Address, name, claimed kind, signal; for Classic, the Class of Device |
| `connected`, `disconnected` | Device; the reason when it ends |
| `secured` | The link is encrypted, and how strongly |
| `key_refused` | The device no longer accepts our key |
| `question` | What to show or ask ([client.md](client.md), section 6) |
| `needs_agreement` | This device cannot use a code |
| `keys` | New keys, for the store; for Classic, the link key and its Key_Type (G2b2a) |
| `hid_service` | One HID service: descriptor, vendor numbers, index |
| `hid_report` | One input report, exactly as `/dev/bthid` wants it |
| `hid_answer` | The result of a feature request |
| `hid_ready` | All services announced: input devices may be created |
| `cache` | A device's layout changed: the daemon fetches the bytes with `le_cache_get()`, and saves them without looking into them, or deletes its copy if there are none (D147) |
| `value`, `gatt_changed` | For GATT watchers |
| `battery` | Percentage |
| `done` | One request has ended, with its error |

The Classic engine does not keep the store: the daemon gives it the saved
link keys (`classic_keys()`) when it is set up, after a pairing and after
`forget`, and it answers Link Key Requests from them (G2b2a).

## 5. Decisions the daemon makes

**Starting.** First `reconnect_set` with an empty list, then every link found
open is secured or dropped, then the real list is set (roadmap 3.10).

**Pairing**
1. It checks that a client asked and that no other pairing runs.
2. On `needs_agreement` it goes on only if the client sent `agreed`. The
   engine stops there and does nothing until told. `fbsd-ble` had no such
   stop (K53).
3. On `keys` it saves them **before** telling the client that pairing worked.
   If saving fails, the pairing has failed and the keys are thrown away.

**`key_refused` never deletes a key.** The device may have been reset, or
something may be imitating it. The key is kept, the device is not reconnected
for now, and clients are told with the `key-refused` warning, so that they can
offer "Pair again". Only a user can pair it again or forget it. The old key is
replaced only once the new pairing has succeeded.

**Input devices**
- `hid.c` opens one `/dev/bthid` for each `hid_service`, once `hid_ready`
  arrives and the link is secured.
- On `disconnected` it sets the link down and keeps the input device (O2).
- If a device comes back with a different descriptor, its input device is
  made again, and clients get `abilities-changed`.

**A device with both Classic and LE** is one device with one record.
- It is reconnected over one transport only, the one last used, so it is in the
  reconnect list of one engine and never of both.
- It gets input devices from one transport at a time. *Why: otherwise every key
  press could arrive twice.*
- The second transport is opened only for something that the first cannot do,
  such as music from a device already connected over LE.

**A device that misbehaves** is dropped, with a growing wait before the next
try. The others notice nothing.

## 6. Timing

Neither the kernel nor the engine assumes a mouse (K19). The daemon picks one:

| Choice | For |
| --- | --- |
| `fast` | Input devices |
| `normal` | Everything else, and all devices until we know what they are |
| `slow` | A sensor that is only watched now and then |

A device may ask for other timing. The kernel passes the request on to the
adapter (K27), since the device knows its own battery best.

## 7. Memory and limits

First guesses, for each adapter: 16 connected devices, 256 known ones, 512
attributes and 32 waiting GATT requests for each device. Going over a limit is
an error for that request or device, never a crash.

## 8. Tests

An engine is tested without a radio: the simulated device answers in its
place, and a test plays the daemon. The daemon is tested with a fake engine
that produces any event in any order. Both check rules 2 and 3 throughout,
above all: cancelling at every step, and a link that drops at every step.

## 9. Which part comes when

| Stage | Parts |
| --- | --- |
| First working mouse | `start`, `scan`, `connect`, `reconnect_set`, `pair`, `answer`, the HID events except feature reports, `keys`, `done` |
| Phase 2a | All rules checked by tests; restart and failure handling |
| Phase 2b | Cache, feature reports, timing, GATT calls, battery |
| Phase 3 | The Classic engine, changing nothing above it if this design is right |
