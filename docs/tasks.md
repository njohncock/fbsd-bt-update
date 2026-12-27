# First tasks, and how we work

**Status: the first working mouse is done (D114).** Done: tasks 1 to 4, A1
to A9 and B1 to B5 (D78), which covered Phase 1a and the parts of the mouse
that need no kernel, and track C, the rest of it (section 5; C1 to C7, D80
to D89; C8, D114). What comes after is at the end of section 5.

## 1. Who does what

| | AI assistant | Owner |
| --- | --- | --- |
| Writes code and documents | Yes | If they like |
| Explains each change in plain words | Yes | Asks until it is clear |
| Builds it and runs tests that touch neither the kernel nor Bluetooth | Yes, on the FreeBSD laptop | |
| Loads modules, reboots, stops or starts services | Only after asking, each time | Agrees, or does it |
| Moves the mouse, types, listens, and says how it felt | No | Yes |
| Decides that a task is done | No | Yes |

Coding is planned to happen in a session on the laptop itself, which starts
from [CLAUDE.md](../CLAUDE.md). A session elsewhere can still write and read, but not
run anything on FreeBSD.

**A compile check is not a test.** It finds typing mistakes, not wrong
behaviour. The two are never reported as the same thing.

## 2. One task at a time

1. The assistant says what the task will do and which documents it follows.
2. It writes the code and its tests, in small commits.
3. It says what was checked, what was not, and what could go wrong.
4. It gives the exact steps to try it, and the way back.
5. It is tried, by whoever section 1 says, and the result is told as it was.
   **Everything is committed and pushed before a kernel test,** because a crash
   also ends the assistant's session.
6. The result goes into docs/log.md. The task is ticked, or fixed first.

**If a document turns out to be wrong,** the document is changed in the same
commit as the code, and the reason is recorded. Neither quietly wins.

**If a task grows,** it is split. Around 300 new lines is a good moment to ask.

## 3. Rules for code

- C, in FreeBSD's `style(9)`. The naming rule is in roadmap 3.13.
- Only libraries from the FreeBSD base system.
- Everything lies under `freebsd/`, laid out like FreeBSD's own source.
- Imported files go in unchanged, in a commit of their own.
- New files carry the BSD-2-Clause identifier and a copyright line.
- Numbers and formats come from a source that PROVENANCE.md allows, never
  from memory, and the comment names it.
- Comments say why, not what.
- Each commit builds by itself. Its message says whether it has been run.
- The use of AI is stated openly, in README.md and in each commit.

## 4. Rules for the laptop

- [testing.md](testing.md) applies to anything in the kernel.
- The assistant never assumes that a step was run.
- Nothing changes `/boot/kernel`, `/etc/bluetooth` or `fbsd-ble`'s programs.
- Any log that is shared is read first, and device addresses are taken out.

## 5. The tasks

There are two tracks after the start. **Track B needs no kernel test,** so it
can go on whenever the laptop must not be restarted.

### Start

| # | Task | Done when |
| --- | --- | --- |
| 1 | Licence file (`CLAUDE.md`, the rules for every session, is done) | It is in the repository |
| 2 | Import FreeBSD's Netgraph Bluetooth source from `CURRENT`, unchanged | It is identical to the original, file by file |
| 3 | A build script, `tools/build-modules.sh`: makes modules from our source against a clean copy of the running kernel's source, installs nothing (not `/usr/src`: PROVENANCE D49) | The unchanged source builds on 15.1 |
| 4 | Rehearsal, with the laptop's own kernel copied unchanged ([testing.md](testing.md), section 5) | The second restart returns to normal |

### Track A: kernel

| # | Task | Done when |
| --- | --- | --- |
| A1 | Boot the *unchanged* `CURRENT` modules once | `ubt0` appears and the speaker still plays. LE auto-connect is missing, as expected |
| A2 | `bthid`, empty: the module loads, `/dev/bthid` answers what version it is, the module unloads | Loaded and unloaded many times without a complaint |
| A3 | `bthid` creates a device and removes it on close. The fake-device program begins here | A fake mouse shows up and goes away |
| A4 | Input reports | The fake mouse moves the pointer, the fake keyboard types |
| A5 | Requests from the kernel: LEDs | Caps Lock reaches the test program |
| A6 | Questions and answers, with late and missing ones | Tests 3 to 5 in [bthid.md](bthid.md) |
| A7 | Link state, releasing keys, suspend | Tests 7, 8 and 11 |
| A8a | Limits, damage, closing and killing at every moment, on the normal kernel | Tests 6, 9 and 10 in [bthid.md](bthid.md), with `hidraw` loaded |
| A8b | The same, on the kernel with extra checks (`GENERIC-DEBUG`, booted single-user) | Test 12: no fault and no `WITNESS` warning about `bthid` |
| A9 | The `fbsd-ble` kernel changes, one commit each, in the order of [reuse.md](reuse.md), and the fix for a missing link (K57) | The mouse reconnects by itself, using `fbsd-ble`'s old programs |

A2 to A8 do not touch Bluetooth at all. A2 needs the dump device
([testing.md](testing.md), section 3). A1, A8 and A9 boot another kernel, so they
need task 4 first. A1 and A9 can wait until they are
finished, or go first.

### Track B: programs

| # | Task | Done when |
| --- | --- | --- |
| B1 | `le_crypto.c` with its tests | The specification's sample data come out right |
| B2 | `le_pairing.c` with its tests, then the stop before pairing without a code | Old tests pass, and a new one for the stop |
| B3 | `att.c` and `gatt.c` with the simulated device | Old tests pass, new ones for several receivers |
| B4 | `hogp.c` for several HID services | `two_hid_services` expects both to work |
| B5 | `device_store.c` | The tests in [store.md](store.md), section 7 |

### Track C: the first working mouse (agreed, D79)

The milestone of the roadmap: the LE mouse paired through a slim
`bluetoothd` and a minimal `btctl`, moving the pointer through `/dev/bthid`.
What it must do is in [checklists.md](checklists.md), "Milestone: one working
mouse". It joins tracks A and B with the parts that have no code to reuse
([reuse.md](reuse.md), section 6). Each part follows
[engine.md](engine.md): the daemon decides, the engine does, nothing waits,
and every request ends once.

C1 to C7 are tested without a radio, like track B: a fake control socket, the
simulated device, a fake engine, a fake `/dev/bthid`. Only C8 uses the
adapter and the mouse.

| # | Task | Done when |
| --- | --- | --- |
| C1 | `priv.c`: the one internal interface for privileged actions (roadmap 3.6), run inside `bluetoothd` for now, as [casper.md](casper.md) section 7 allows: `adapter_list`, `adapter_attach`, `l2cap_connect` (ATT and SMP, by name), `bthid_open`, with the service's argument checks | Tests 1 to 3 of casper.md section 9, adapted to the functions, pass |
| C2 | `hci.c`: one raw HCI socket per adapter; the LE events handed out by link; commands sent one at a time; the auto-connect list set as `fbsd-ble` does it (accept list, then the node's auto-connect setting, K111) | Tests with event bytes played over a socket pair pass, damaged events among them |
| C3 | `le.c`, connections: `start` (including the event masks, so that LE events arrive on a stock system: K135), `scan`, `connect`, `reconnect_set`; on a connection, the SMP and ATT sockets, encryption with a saved key, and `connected`, `secured`, `key_refused`, `disconnected` | Tests with a fake `hci.c` and the simulated device: a link that drops at each step, a refused key |
| C4 | `le.c`, pairing through `le_pairing.c`: `pair`, `answer`, `needs_agreement`, `keys` | Pairing through the engine with the test peer, cancelled and dropped at each step |
| C5 | `le.c`, HID through `hogp.c` once the link is encrypted: `hid_service`, `hid_report`, `hid_ready`, output reports | The simulated mouse's reports arrive as events; a drop during setup ends cleanly |
| C6 | `bluetoothd.c`, `device.c`, `pairing.c`, `hid.c`: the main loop (`kqueue`, timers, events queued for the next turn), known devices from the store, the reconnect list, keys saved before success is told, `forget`, one `/dev/bthid` for each HID service, kept through a sleep (O2), the adapter's name from `local_name` in its configuration, as `/etc/rc.d/bluetooth` reads it (D84) | Tests with a fake engine giving events in any order, and a fake `/dev/bthid` |
| C7 | `client.c` and `btctl`: `hello`, `devices`, `scan`, `pair`, `answer`, `forget`; the socket for root only | The tests of [client.md](client.md) section 10 that apply, damaged messages among them |
| C8 | The mouse, on the laptop | Every box of the milestone in checklists.md |

**Likely to be split** when started, at around 300 new lines: C3, C6 and C7.

**For the milestone only:** adapters are set up as today, by
`service bluetooth start`; `bluetoothd` attaches to the graph that exists.
Building the graph itself through `libnetgraph` stays in Phase 2a (roadmap). *Dropped by D103: `rc.d/bluetooth` keeps building it.*

**What C8 changes on the laptop, each step asked first:** `bthid.ko`
loaded; `fbsd-ble`'s `hcsecd` and `bthidd` stopped, since two programs must
not both answer the mouse; `bluetoothd` run by hand as root. The mouse has
to be paired again, because the store does not import `fbsd-ble`'s keys
(store.md, section 6). A mouse may keep a bond with only one host, so going
back may need pairing it again with `fbsd-ble`'s tools; that is checked
before C8 starts.

### After the mouse: tracks D and E (draft in part)

**Status: L1, L2 (D93), D1 (D94), E1 (D97), E2a, E2b and E3 (D100), E4a,
E4b, E4c and L3 (D106), L4 (D109), E5 (D113), D2 to D4 (D115), the split of E6
(D120), E6a (D121) agreed;
D1 (D95), E1 (D98), E2a (D101), E2b and E3 (D102), E4a and L4 (D110), E4b
(D111), E4c and L3 (D112), D4 (D116), D2 (D117), D3 (D118), E5 (D119), E6a (D122), E6b (D124),
E7 (D126), E8 (D128) done, so Phase 2a is complete; E9 (D130) done; E10 (D132) done; track F's order and F1 (D133, D134) agreed; F1 (D136) done; F2 (D137) agreed, F2 (D139) done; F3 split, F3a (D140) agreed, F3 done: F3a (D143), F3b (D145); F4 done: F4a (D146, K265), F4b (D148); F5 done: F5a (K272), F5b (D151);
the rest a draft** for the
owner to review. No code is written for a task until it is agreed. Task
names and order may all change.

Two tracks again, as before. **Track D is the rest of the kernel work**
(checklists.md, "Phase 1b"); each task needs a kernel test, so it suits days
when the laptop can be restarted. **Track E is Phase 2a, a safe daemon**
(roadmap, Phase 2a; checklists.md); most of it is tested without a radio,
like track C. Phase 1b only has to be done before Phase 2b ends, so the two
tracks can be mixed.

#### Loose ends from C8

| # | Task | Done when |
| --- | --- | --- |
| L1 | `bluetoothd`'s Makefile builds `tests/` too, so that one `make` builds both (K156) | A clean build makes `bluetoothd` and the tests; `kyua test` passes |
| L2 | client.md section 11 places `show-code` in Phase 2b, but it already works on the laptop (K160); the document is brought in line | The document says what exists |

#### Track D: the rest of the kernel (Phase 1b)

| # | Task | Done when |
| --- | --- | --- |
| D1 | The LE event mask constants in `ng_hci.h` corrected (K2), each value looked up in Core Vol 4 Part E §7.8.1. Nothing in the tree uses them, so it changes no behaviour | Every constant checked against the specification, line by line; the modules build. Box: "the event constants match the specification" |
| D2 | In two parts (D115). **D2a:** `ng_hci` keeps the result of LE Read Buffer Size (K1, K199) and counts LE links against the LE buffers, or the shared ones when the length is 0 (Core Vol 4 Part E §7.8.2); `get_le_buffer` shows the counts to `ngctl`; `bluetoothd` sends the command on attach. **D2b:** `NODE_UP` carries the LE size, and L2CAP cuts LE packets to it | On the laptop: the LE counts start at what the adapter reported (251 × 6 on the AX201), go down and come back during use, never below 0 or above the total, and both devices work. D2b's cutting, which HID packets never reach, is checked by reading. Box: "LE data never exceeds the buffers" |
| D3 | `ng_hci` accepts the remaining SSP events quietly (K3); raw sockets already get them (K37), so this is tidying. No program in base does SSP (K200) | Checked by reading against Core §7.7; shown on hardware with `bluetoothd`'s Classic engine in Phase 3. Box: "the remaining SSP events no longer cause errors" |
| D4 | Connecting to ATT or SMP needs `PRIV_NETBLUETOOTH_RAW`, with the `sysctl` `net.bluetooth.l2cap.sockets.seq.le_fixed_privileged` to turn the check off (O6, D6, K7); its own patch. Listening needs a PSM, which fixed channels have not, so `connect()` is the only way in | On the laptop: root gets past the check, an ordinary user gets `EPERM`, and with the `sysctl` at 0 the user gets past it again; both devices still work under `bluetoothd`. The checklist's last Phase 1b box |

D2 and D3 change `ng_hci`, D4 changes `ng_btsocket`, which cannot be unloaded
(K8): each is tried by restarting on `kernel.btupdate`, as A9 and C8 were.

#### Track E: a safe daemon (Phase 2a)

The roadmap's order: **the sandbox first, before other features.**

| # | Task | Done when |
| --- | --- | --- |
| E1 | `bluetoothd.casper`: `priv.c`'s four functions become a libcasper service with the same checks (casper.md sections 2, 3, 6), and still run inside `bluetoothd` without Casper support (section 7) | Tests 1 to 3, 6 and 7 of casper.md section 9 (test 7 with the modules loaded) |
| E2a | Logging through the `system.syslog` Casper service, as `rtsold` and `dhclient` do; plain `syslog()` without Casper support | The tests pass unchanged; on the laptop the log is as before, with `-d` too |
| E2b | Starting in the order of casper.md section 7: `cap_init()` first, then the socket, store, settings files and log, OpenSSL and the time zone data, then the groups, user and group `_bluetooth`, and capability mode; each descriptor limited to its listed rights; settings, store and adapter only after | Tests 4 and 5 of casper.md, in capability mode as an ordinary user; on the laptop both devices work with `bluetoothd` running as `_bluetooth` |
| E3 | The user and group `_bluetooth`, made with `pw(8)`, not by patching `master.passwd` (D99); numbers free in base, in the ports lists and on the laptop, recorded in casper.md section 7. The people's group `bluetooth` comes with E5 | Made on the laptop with `pw`, an `/etc` change asked first; `/var/db/bluetooth` given to `_bluetooth`, a `/var/db` change asked first, so that stored devices stay paired |
| E4a | **Starting as a service, and switching stacks (D104).** Our own startup script `bth`, enabled with `bth_enable` (roadmap 3.7); the stock `rc.d/bluetooth` and its `devd` rule stay untouched (D103). Like `hcsecd`: `REQUIRE: DAEMON`, `BEFORE: LOGIN`. It runs `bluetoothd` under `daemon(8)` with a pidfile and restart on exit (casper.md 7: "restarted together"); the adapter is `bth_adapter`, default `ubt0`. `bth` refuses to start while `hcsecd_enable` or `bthidd_enable` is set, saying which lines to change; before the sandbox `bluetoothd` also refuses while base's `hcsecd` or `bthidd` runs, found in the process list (`kinfo_getallproc(3)`, K173). On stop it turns LE auto-connect off, leaving the adapter as base expects | Tests: the other-stack check against a fake process list. On the laptop: `service bth onestart` and `onestop` with both devices working; with `hcsecd` running it refuses and says why; killing `bluetoothd` gets it restarted |
| E4b | **The graph comes and goes.** At start the graph may not be there yet (devd builds it, K173): `bluetoothd` waits for it. While running it asks `bluetoothd.casper` every 5 seconds for the ID of its adapter's node (`adapter_id`, D107, D108): missing means gone, a new ID means rebuilt, as after a resume (K176); when it is gone it closes the adapter's devices and links and waits, and when it is back it attaches again and sets up LE. Clients stay connected throughout. **Likely to be split** | Tests: with a simulated adapter that goes and returns, devices are released and come back, nothing leaks. On the laptop, each asked first: `service bluetooth restart ubt0`, and a USB reset of the adapter (`usbconfig`), each leaving both devices working without pairing again |
| E4c | **Base still works on our kernel** (roadmap 3.7, point 4): base's `hcsecd` and `bthidd`, now the installed ones (K174), start on `kernel.btupdate` with `bluetoothd` stopped, and `bluetoothd` starts again after them are stopped, without a restart of the laptop | On the laptop, each step asked first: both start and log no error, `hccontrol` works, and the mouse and keyboard work again under `bluetoothd` afterwards |
| L3 | **The AX201 fix** (S2 `71d5549`) kept as its own small driver patch to `ng_ubt_intel.c`, separate from either stack (D106): imported unchanged from `main`, then the fix, its facts confirmed at their original source, `iwmbtfw(8)`'s detection in FreeBSD's source (they came through `fbsd-ble`'s own K46, not this repository's) | It builds; `kernel.btupdate`'s `ng_ubt` built from it attaches the AX201 as `ubt0` |
| L4 | **HID setup waits for its ATT channel** (roadmap 3.10, K180): on a link taken over after a crash the channel may still be connecting when `secured()` starts HID over GATT; `hid_start` waits until `channel_ready()` has seen the ATT channel connect, whichever comes first. A failed ATT send logs its `errno` | A test with the ATT channel still connecting at takeover fails without the fix. On the laptop: the SIGKILL crash test, several times, both devices coming back by themselves |
| E5 | The client socket open to all (`0666`), with the level decided once from `LOCAL_PEERCRED` and the `bluetooth` group (client.md section 3), and the limits of section 9 | Tests 3 to 5 and 7 of client.md section 10 |
| E6a | **Devices (D120).** `connect`, `disconnect` and `device-set` (`alias`, `reconnect`), `alias` in device lists, and `btctl connect`, `disconnect` and `set`, as settings.md describes | Test 3 of client.md section 10 covers the three requests at both levels; tests with the simulated device for settings.md's rules (the setting lasts across restarts, stays when paired again, goes with `forget`; off does not end a link; `disconnect` keeps a device away until `connect` or a restart; `btctl` refuses a name two devices share); test 1 with damaged versions of the new requests. On the laptop: the mouse disconnected stays away and comes back on `connect`; reconnect off and on |
| E6b | **Adapters (D120).** `adapters`, `adapter` events (the adapter going and coming back, as E4b sees it), `refresh` (the check at once instead of within 5 seconds), `adapter-set`, and `btctl adapters` and `refresh`. To decide before it is planned: what `powered` off means for LE, and whether it lasts; whether `adapter-set name` outlasts a restart, beside `local_name` in the configuration file; `default` taking only the one adapter until Phase 3; the `devd` rule kept in the repository, installed only with the owner's agreement | As E6a: test 3 extended, a test for each rule, test 1 extended, and a laptop check. With E6a, client.md tests 1 to 7 and 9 pass: the Phase 2a box |
| E6c | **Abilities (D120), not in Phase 2a.** `abilities` in the `pair` reply and the device lists, and the warnings `keyboard-without-code` and `abilities-changed` (client.md section 6). They need the HID report descriptor read, which `bluetoothd` does not do yet; planned with the release of held keys that D86 left for a descriptor parser (bthid.md section 6) | To be written when it is planned |
| E7 | Damaged radio data from the simulated device, at every step, never stops the daemon | Tests with damaged events, ATT and SMP packets and HID reports. A Phase 2a box |
| E8 | On the laptop: the mouse and keyboard served by the sandboxed daemon | Every box of the milestone again, the socket now open to all with permissions checked; casper.md test 10. The Phase 2a boxes |
| E9 | **Pairing without keeping a scan running (D129).** Found devices are kept 60 s after their scan ends (client.md section 4); `btctl pair NAME [-y] [-t seconds]` scans by itself, 30 s by default, waits 2 s after the first match, refuses when two devices share the name, and pairs while the scan runs; an expired ID gets a clear message; settings.md "Pairing a device" | `daemon_test` (pair at 59 s, not at 61 s, a new scan keeps the ID), `match_test` for the choice; on the laptop, scan then pair by ID within the minute, and `btctl pair NAME` in one command |
| E10 | **Names given to the kernel are printable ASCII (D131).** `bthid.c` passes `hw.name` through `bthid_printable()`; `hid.c`'s `make_name()` uses the same rule | `hid_test` with each kind of bad byte; the `bthid` test program with an escape-code name; on the laptop, `bthid.ko` reloaded and the test run, both devices then working |

**Not here** (Phase 2b or later): the GATT cache, RPA resolution, Battery
Service, `rc.d` and `devd`, `daemon(8)`, releasing held keys when a device
sleeps (D86, which needs a HID descriptor parser), and output reports shown
on hardware (K160: the keyboard has no lights).

**Suggested order:** L1 and L2; D1, which is small and needs no restart;
then E1 and E2, the sandbox; D2 to D4 on days when the laptop can be
restarted; then E3 to E8.

### Track F: Phase 2b, complete LE support (order agreed, D133)

From the audit in K236. Each task is planned in full and agreed before
its code.

| Task | What | Done when |
| --- | --- | --- |
| F1 | **Starting at boot (D133, D134, agreed).** `bth` loads `bthid` itself (`required_modules`), `bthid.ko` in `/boot/kernel.btupdate`; `service bth refresh` runs `btctl refresh`; no `devd` rule of our own: `bluetoothd`'s 5-second check, and settings.md shows an optional rule (D134); the start after a restart (roadmap 3.10) confirmed by reading; settings.md "Starting at boot". The switch stays `bth_enable` with `hcsecd` and `bthidd` off. `kernel.btupdate` is still chosen in the boot menu | On the laptop: installed and restarted, `service bth refresh` answered, a reboot into `kernel.btupdate` started `bth` by itself with both devices and the keyboard at a text login prompt; settings.md followed word for word works |
| F2 | **Suspend and resume (D137, agreed; done, D139).** Read first, in FreeBSD's source: that ACPI suspend reaches `bthid`, a child of `root` (`bthid.c:745`), through the generic bus code; how `bluetoothd`'s clock and `kqueue` timers behave while programs are stopped across S3 (K31), looked up, not assumed; and, against E4b's code, what happens to links and waiting requests when `bluetoothd` wakes to find the adapter gone. A fault found is fixed, with tests (such as a simulated adapter gone for a suspend's length while the clock jumps), before the laptop test. Nothing new for noticing a resume: E4b's 5-second check, no `resume` keyword in `rc.d/bth` unless the test shows a delay that gets in the way. Roadmap 3.7's `service bluetooth resume` belongs to the later replacement; side by side, E4b does that work. On the laptop, each root step asked first, everything committed and pushed and the plan written down before, the owner at the laptop: (1) both devices connected on `kernel.btupdate`, `acpiconf -s 3`, woken by the power button; (2) the same with the mouse asleep or off; (3) several in a row, the number chosen just before. Way back if it does not wake: hold the power button; the next boot is the normal kernel, where `bth` stops harmlessly (K244). Long runs of repeated suspends stay with roadmap Phase 3, step 3 | The readings recorded, with tests for any fix. On the laptop: `ubt0` leaves and returns, `bluetoothd` logs the adapter going and back without restarting, both devices come back without pairing again and with the same input devices (O2), the keyboard types and the mouse moves, several times in a row; the times taken recorded. The checklist box "Both survive laptop suspend and resume" |
| F3a | **Held keys released (D140, agreed; done, D143).** The Report Map read with base's `libusbhid` (BSD-2-Clause, from NetBSD; base's `bthidd` links it), its constants (`HIO_*`, usage pages and usages) cited from `sys/dev/hid/hid.h`. Read first: `libusbhid`'s `parse.c` and `data.c` in S1 and S1a, file by file, their limits (`MAXUSAGE`, `MAXPUSH`, `MAXID`) and what they do with a malformed or hostile descriptor, which comes from the remote device; `hid_get_data()` and `hid_set_data()` take no report length, so each field is checked against the report before it is touched. Code: a small module in `bluetoothd` giving, from a Report Map, each input report ID's length and the fields to change, by bthid.md section 6's table; `hid.c` keeps the last input report for each report ID and, in `hid_link_down()`, writes the release reports before `set_link(false)`, only for reports that held something. Tests: hand-built descriptors (a mouse; a keyboard with modifier bits and a key array; a gamepad with a hat switch and a stick; with and without report IDs) checked byte by byte; the owner's two devices' Report Maps, captured on the laptop with each root step asked first; a last report holding nothing writes nothing; malformed and hostile descriptors never crash; bthid.md test 8 through the fake device. On the laptop, each root step asked first: a key held on the keyboard and the keyboard switched off; the mouse button held in a drag and the mouse switched off | The reading recorded; the tests pass. On the laptop the held key stops repeating and the drag ends when the device is switched off, and both come back as before. The checklist box "No key stays held down when a keyboard drops out while typing" |
| F3b | **Abilities (E6c, D120; agreed, D144; done, D145).** From the top-level application collections of each HID service's Report Map, read with F3a's `libusbhid`, usage numbers from `sys/dev/hid/hid.h`: `pointer` (Mouse, Pointer), `keyboard` (Keyboard, Keypad), `gamepad` (Joystick, Game Pad), `system-keys` (System Control), `consumer-keys` (Consumer Control), `touch` (Digitizer Touch Screen, Touch Pad), `pen` (Digitizer Pen); anything else ignored; several services give the union, in that order. Saved in the device's `abilities` line and sent to clients as a list of strings in device lists and `device` events; `btctl devices` shows them. The `pair` reply goes out before the Report Map is read (`le.c:976`), so it carries only `warnings`, and a `device` event carries the abilities once HID setup has read them; client.md section 6 reworded. `abilities-changed` in a `device` event only when a saved, non-empty set gains a word; the saved set is replaced either way. `keyboard-without-code` in the `pair` reply when the advertised kind is a keyboard and the key is not authenticated, checked first against the Core specification (`le_pairing.c:758` cites Table 2.8). Also: the advertised kind (client.c's word from the Appearance) saved in the `kind` line at pairing (store.md), so that it outlasts a restart. Tests: abilities from hand-built maps and the owner's two; `daemon_test` for abilities sent and saved, no warning the first time, `abilities-changed` on a gain and not on a loss, `keyboard-without-code` for a keyboard paired without a code and not with one, nor for a mouse, the kind saved; `client_test` for the encoding. On the laptop, each root step asked first: after installing, `btctl devices` shows each device's abilities and kind, without pairing again | The reading recorded; the tests pass. On the laptop `btctl devices` shows `pointer,keyboard,consumer-keys,system-keys` for the mouse and `keyboard,consumer-keys,system-keys` for the keyboard, and their kinds after a restart of `bth` where they were advertised |
| F4a | **How long a connection takes to become usable (D146, agreed).** `bluetoothd` logs one `info` line each time a device's input devices are ready, giving the time from the link coming up to encryption, and from encryption to the HID services being read, from a clock that only goes forward. Tests with the fake engine's clock. On the laptop, each root step asked first: both devices woken several times, and one restart of `bth`, and the times read | The tests pass; the times recorded for both devices; the owner decides from them whether F4b goes ahead |
| F4b | **The GATT cache, for paired devices (D146; agreed, D147; done, D148).** HOGP also discovers the GATT service: Service Changed (0x2A05) and the Database Hash (0x2B2A). After a full discovery the engine sends its `cache` event and the daemon saves the bytes as `<id>.cache` (store.md 4 to 6, engine.md 4). At the next connection of that paired device the daemon gives the engine the cache with the key; after encryption HOGP reads the Database Hash if the device has one (a different one means full discovery), turns on Service Changed indications, always turns on every Input Report's notifications again, and is ready, without discovering or reading Report Maps, Report References, HID Information or PnP ID. A Service Changed indication, or a request failing as if the layout moved, drops the cache, discovers again and makes the input devices again if anything differs. Once per start of `bluetoothd`, for each device, the Report Map and Report References are read again in the background after it is usable (store.md 5, K54), a difference making its input devices again. The file: our own format, versioned, with lengths and a checksum, read as untrusted, deleted if damaged, by `forget` and when a device is paired again. No Robust Caching: its Client Supported Features bit is not set (K266). Tests: written, used with discovery skipped; dropped for each reason; files cut at every length and random bytes; a changed Report Map; with the fake engine and `gatt.c`'s test device. On the laptop, each root step asked first: the timing line for three wakes of each device, and one device's cache file deleted and rebuilt | The tests pass; on the laptop both devices usable sooner after a wake than in K265, with the times recorded, and a deleted cache rebuilt |
| F5a | **Private addresses: finding out (D149, agreed; done, K272).** No code. Read in `refs/`: Core Vol 6 Part B 1.3.2 (private addresses) and 4.3 (filter policies with the resolving list); Vol 3 Part C 10.7 (privacy); Vol 4 Part E, the resolving-list commands, Set Address Resolution Enable, Set Privacy Mode, and the LE Connection Complete and Enhanced Connection Complete events. In FreeBSD's source: how `ng_hci` and `ng_l2cap` keep and match a connection's address and type. On the laptop, two read-only root commands, each asked first: the AX201's supported commands, and each saved device's address type only, nothing else printed. Then (A) the controller resolves, or (B) `bluetoothd` scans and resolves with `ah()`, proposed with F5b's plan | The reading recorded; the owner agrees F5b's plan |
| F5b | **Private addresses: the controller resolves (D150, agreed; done, D151).** `bluetoothd` passes each saved IRK to the engine with the device's keys. In `hci.c`'s reconnect-list sequence, between turning the kernel's auto-connect off and writing the accept list: address resolution off; the resolving list cleared; each device with an IRK and an identity address added (its IRK, an all-zero local IRK) and set to device privacy mode (Core Vol 4 Part E 7.8.38, 7.8.77; K272); resolution on if any was added. An unchanged list is not rewritten. The list size is read once; a device that does not fit, or an adapter without the commands, logged once and reconnecting by identity address as now. A change during a scan waits for it to end. Scan reports of type 0x02 or 0x03 are taken as the identity address, public or random. Not done: our own private address, the Enhanced connection event. Tests with the simulated controller (`hci_test`, `le_test`): the commands in order, unchanged lists, devices without an IRK, a full list, an adapter refusing, disallowed while scanning, resolved types recognised; `daemon_test`: the IRK passed. On the laptop, each root step asked first: install and restart `bth`, a log line saying resolution is on for one device, both devices reconnecting after a wake and a restart (the K580, random static with an IRK, shows device privacy mode working) | The tests pass; the laptop test passes; the checklist box "A device that changes its private address is still recognised" ticked on the simulated tests (D149) |
| F6a | **The battery level (D167; done, D168).** `hogp.c` also notes, in the first Battery Service (0x180F), Battery Level (0x2A19): its value handle and, if it can notify, its CCCD; they go into the cache, which becomes version 2 (an older one is discarded and the layout read again). Once the device is ready, the level is read (one uint8, 0 to 100, GSS 3.30; anything else ignored) and notifications are turned on where offered (BAS 3.1.1). The level goes into the device's `battery` (client.md) only while it is connected; it is not saved. A change sends a `device` event; `btctl devices` and `btctl watch` show `battery N%`. Not handled: more than one Battery Service (BAS 3.1.2.1's "main"). Tests with the simulated device: read, notify, no service, over 100, short, the old cache, gone after disconnection. On the laptop, each root step asked: install, restart `bth`, `btctl devices`. **Done when:** the tests pass and the mouse and the K580 show a plausible level on the laptop; the checklist box is then ticked | Agreed |
| F6b1 | **Connect, list, read (D169, agreed; done, D175).** `connect` takes a device only found by a scan (D121); without a key the link is not encrypted and the reply comes once it is up; no record is saved for it (client.md corrected). `gatt-list`: the first request on a connection discovers every service, characteristic and descriptor; the reply gives each attribute's handle, UUID, type and properties, in pages, with a `generation` that changes with each discovery. `gatt-read`: the generation and handle checked; a handle inside a HID Service gets `not-allowed`, root included; values up to 512 bytes (K48), with Read Blob added to `gatt.c` for the rest (Core Vol 3 Part F and G, looked up); the device's ATT errors given as reply words. `btctl gatt list DEVICE` (with names for well-known UUIDs) and `btctl gatt read DEVICE HANDLE` (hex, and text if printable). Tests with a simulated non-HID device and the simulated mouse. On the laptop, each root step asked: install, restart `bth`; the owner's Android phone with nRF Connect as a GATT server with a readable value; `btctl scan`, `connect`, `gatt list`, `gatt read`; on the K580, its Battery Level read, and a read in its HID Service refused. **Done when:** the tests pass, the phone's value and the K580's battery read correctly, and the HID read is refused | Done |
| F6b2a | **`gatt-write` (D177, agreed; done, D178).** The checks of `gatt-read`: the generation, the handle in the layout, the HID Service closed (`not-allowed`). `response` true: a Write Request (Core Vol 3 Part F 3.4.5.1; Part G 4.9.3, and 4.12.3 for a descriptor), replied to once the device answers, its ATT errors as for reads; false: a Write Command (Part F 3.4.5.3; Part G 4.9.1), replied to at once. A characteristic needs the Write property (0x08) for one and Write Without Response (0x04) for the other (Part G 3.3.1.1), else `not-allowed`; a descriptor only with a response, and never the Client Characteristic Configuration (0x2902), which is `bluetoothd`'s (client.md). Values up to ATT_MTU-3 octets, longer ones `bad-request`; long writes (Part G 4.9.4) later; client.md corrected. `btctl gatt write DEVICE HANDLE HEX [--no-response]`. Tests with the simulated non-HID device and the simulated mouse; sanitizers; deliberate faults. On the laptop, each root step asked: install, restart `bth`; the phone in nRF Connect, a write to a writable characteristic and the bytes seen there. **Done when:** the tests pass and the phone shows what was written, as the owner judges | Done |
| F6b2b | **`gatt-watch` and `value` events (D201; agreed, D202).** **Rules first,** looked up in `refs/` and recorded: notifications and indications (Core Vol 3 Part F 3.4.7.1 to 3.4.7.3; Part G 4.10, 4.11), the CCC bits (Part G 3.3.3.3), which property allows which (3.3.1.1). **Engine** (`le_browse.c`, `le.h`): `le_gatt_watch(l, req, dev, gen, handle, on)`. On: the checks of `gatt-read` (connected, `generation`, the handle in the layout, not in a HID Service: EPERM); a characteristic only, with Notify or Indicate (Notify chosen if it has both) and a CCC descriptor in its range, otherwise EPERM. One `gatt_subscribe()` for each handle, in up to 16 slots for each connection (EBUSY past that); the request ends when the device answers the CCC write (its ATT error as for reads); a second request while that write waits shares its result (up to 4 waiting); a handle already watched ends at once. Off: `gatt_unsubscribe()`, ended at once; waiting requests end with ECANCELED. gatt.c already shares a CCC between subscribers (HOGP's battery among them) and confirms indications (K19). A new event, `ENGINE_GATT_NOTIFY` (dev, the handle in `code`, the value in `report`), droppable in `le_queue()` like HID reports. Watches end with the link (D177). **Daemon** (`daemon_gatt.c`): `daemon_gatt_watch(d, req, id, gen, handle, on)`, with `gatt_dev()`'s checks. Watchers are counted for each device and handle, up to 16 handles a device: every on is passed to the engine, which checks it and answers at once for a handle it watches already, and off only when the count goes back to 0 (D203); a watch counts from its request, and a failed one is taken back. Values become `DAEMON_VALUE` (device ID, handle, value). Where a link ends (`link_down()`, and the detach in `daemon_attach.c`), the counts of that device go, and a `DAEMON_GATT_ENDED` (device ID) is told, also for a device without a record such as the phone, which gets no `device` event. **Clients** (`client.c`, `client_proto.h`, client.md): `gatt-watch` (Control; `device`, `generation`, `handle`, `on`); each client holds up to 16 watches (`limit` past that); `on` for a handle it already watches, or `off` for one it does not, is `ok` with nothing done; a second request on a handle whose first is not answered is `busy`. A client that goes ends its watches, answered or not. `value` events (`device`, `handle`, [`value`], none when empty) go only to the clients watching, and may be dropped for a slow client (`lost`). **New, for agreement:** a `gatt-ended` event (`device`) to each client that watched that device, when its link goes. `gatt-watch` added to `features`. client.md sections 5, 7 and 9 to match. **btctl:** `btctl gatt watch DEVICE HANDLE [-t seconds]`: `generation` from the list as `gatt read`; prints `watching`, then each value as `gatt read` prints one; ends after `-t`, at ^C, or with a message on `gatt-ended`; closing the socket ends the watch. **Tests:** `le_test` (on and off and the CCC written, Notify and Indicate, a value passed on and an indication confirmed, every refusal, the 16 slots, a shared waiting request, a refused CCC write, off while waiting, the link dropping); `daemon_test` (two watchers, one engine call; the last off; a failed on taken back; values; the link ending, with and without a record); `client_test` (the keys and levels, values only to watchers, client.md test 10 with two clients, a client going, `busy`, `limit`, `gatt-ended`, `lost`). Plain and under ASan and UBSan, deliberate faults. **Laptop,** each root step asked: install, restart `bth`; the K580's Battery Level watched, then unwatched with HOGP's battery still notified; a watch on a handle in the K580's HID Service refused; the phone (nRF Connect) with a characteristic that notifies and one that indicates, values seen; the phone turned off, `gatt-ended` seen. About 600 lines with tests | The tests pass, plain and under the sanitizers; on the laptop the K580's battery and the phone's values are watched and end as described; the owner agrees |
| F6b2c | `gatt-changed`: Service Changed (Part G 7.1) watched for a device without HOGP, HOGP's used for one with it; the layout dropped, the generation changed, watches dropped without writing (`gatt_forget`), `gatt-changed` to the watchers (D177) | Draft |
| F6c1 | **The kernel: LE Enhanced Connection Complete and extended connections (D171, agreed; done, D172).** `ng_hci`: handle LE Enhanced Connection Complete (7.7.65.10, v1, subevent 0x0A) as LE Connection Complete is now, the peer address types 0x02 and 0x03 (resolved identities) taken as public and random; a new node message, set and read, says whether LE connections are made with LE Extended Create Connection (7.8.66, v1, LE 1M only, the same timing as now, both for socket connects and the background list) or the legacy command; off by default and after a reset; a refused Command Status for either ends the initiation; LE Create Connection Cancel for both. bluetoothd: if the kernel accepts the message (a stock kernel does not), it unmasks the enhanced event and decodes it in `hci.c` as it decodes 0x01; it leaves extended connections off until F6c2. Tests: hci_test and le_test for the event; the kernel by reading and on the laptop. On the laptop, each root step asked, after committing, pushing and writing down: build and install `kernel.btupdate`, reboot to it; the mouse and K580 reconnect, the speaker plays, a pairing, a suspend; then, with `bth` stopped and the adapter reset, a small program of the session (as root, not in the repository) unmasks the enhanced event, sets the message on and opens an ATT channel to the K580, so that the kernel connects with the extended command; then the adapter is reset and `bth` started again. **Done when:** the tests pass and those laptop steps pass as the owner judges | Done |
| F6c2 | **bluetoothd: extended scanning (D173, agreed; done, D174).** At the end of the LE start sequence, `bluetoothd` reads the LE features (7.8.3); if bit 12 (LE Extended Advertising) is set and the kernel has F6c1's setting, it sends LE Set Extended Scan Parameters (7.8.64), which is also the test: accepted, the kernel's extended connections are turned on and read back and scanning is extended; refused with Command Disallowed (0x0C), something sent legacy commands since the last reset (3.1.1) and it stays legacy; one log line says which. A stock kernel or an adapter without bit 12 stays legacy, as now. Extended scanning: the same values as now (active, 60 ms interval, 30 ms window, LE 1M only); LE Set Extended Scan Enable (7.8.65) with duplicate filtering, Duration and Period 0; stopped with Enable 0. LE event mask bit 12 added when the kernel has the setting. `hci.c` decodes LE Extended Advertising Report (7.7.65.13, subevent 0x0D), fields arrayed by Num_Reports, Data_Length up to 229, lengths checked as for 0x02; address types 0x02 and 0x03 as identity addresses, 0xFF skipped; connectable from Event_Type bit 0; RSSI 0x7F not known. Reports with a data status other than complete are dropped (F6c2b). Tests: hci_test for the decoder (one and several reports, bad lengths, anonymous, over 229, incomplete dropped); le_test for each way the mode is chosen and for the scan commands. On the laptop, each root step asked, after committing, pushing and writing down: install `bluetoothd`, reset the adapter, start `bth`; the log says extended; the mouse and K580 reconnect; the speaker plays; `btctl scan`; then F6b1's phone steps. **Done when:** the tests pass, the log shows extended mode, both devices reconnect, the phone is found by name and its value read correctly, as the owner judges | Done |
| F6c2b | Extended advertising data split across several reports put back together (up to 1650 octets, 7.8.57), if the phone test shows it is needed | Draft |
| F7 | Manual pages for `btctl(1)` and `bluetoothd(8)`; settings.md followed word for word | Draft |
| F8 | client.md tests 8, 10 and 11; the reconnect box in full. The second-adapter box waits for hardware | Draft |

### Track G: Phase 3 begins, a Classic speaker (D152)

Started before F6 to F8, which wait, by the owner's choice. The first
device is a UE BOOM 2 speaker, unpaired. Each task is planned in full and
agreed before its code.

| Task | What | Done when |
| --- | --- | --- |
| G1 | **Classic pairing and sound: finding out (D152, agreed; done, K276).** No code. Read in `refs/`, Core Vol 4 Part E: Inquiry and Remote Name Request, Create Connection, the SSP events and replies (IO Capability Request and Reply, User Confirmation Request and Reply, Simple Pairing Complete), Link Key Request and Notification, Write Simple Pairing Mode; Vol 3 Part C 5.2. In FreeBSD's source: what `ng_hci` does with these events and who receives them, whether `rc.d/bluetooth` turns SSP on, how `virtual_oss`'s `bt` backend connects and what it needs of authentication, and what `hcsecd` does today (base code, reference only). On the laptop, read-only root steps each asked first: the adapter's Simple Pairing Mode, and one inquiry with the speaker in pairing mode, for its class and name, no address recorded. Then G2's and G3's plans | The reading recorded; the owner agrees G2's plan |
| G2a | **Classic set-up and scan (D153, agreed; done, D154).** A second engine, `classic.c`, beside `le.c` (roadmap 3.13), with its own raw HCI socket on the same adapter and the same kinds of engine events. Once at start: the SSP events (bits 48 to 53) and Extended Inquiry Result (46) added to the event mask, Write Simple Pairing Mode on, Write Inquiry Mode extended. `btctl scan` also runs a Classic inquiry; found devices give their class, and their name from the inquiry data or else a Remote Name Request. The daemon stops skipping Classic-only records. Tests with the simulated adapter: the set-up commands, inquiry and EIR parsing with damaged data. On the laptop, each root step asked first: install and restart `bth`, `btctl scan` shows the UE BOOM 2, mouse and keyboard unaffected | The tests pass; the laptop test passes |
| G2b1 | **Secure Simple Pairing on (D155, agreed; done, D156).** `classic.c` reads Simple Pairing Mode and, if off, writes it on (7.3.59); a refusal is logged and the engine goes on. The daemon lets the Classic set-up end before LE's reconnect list is set, so the mode is written before links come up, as GAP asks (Vol 3 Part C, security mode 4). Tests with the simulated adapter: written, refused, already on; the reconnect list waiting for the Classic set-up, and not waiting without it. On the laptop, each root step asked first: install and restart `bth`, then `service bluetooth restart ubt0` to reset the adapter; expected "Secure Simple Pairing turned on" and both HID devices back by themselves | The tests pass; the laptop shows the mode written after an adapter reset, or why not |
| G2b2a | **SSP Just Works and link keys (D157, agreed; done, D158).** `btctl pair` of a Classic device: Create Connection (7.1.5, clock data from the inquiry), Authentication Requested (7.1.15). Link Key Request: declined during a pairing, otherwise answered from the store or declined. IO Capability Request: DisplayYesNo, no OOB, no MITM, dedicated bonding. User Confirmation Request: agreement as for LE (`needs-confirmation`, `btctl` asks or `-y`); passkey and OOB refused; PIN Code Request declined with a clear error until G2b2b; SSP requests outside a pairing declined. Link Key Notification: saved as `key link` with its type, a debug key refused; `paired` counts a link key. Authentication Complete: the link closed, the reply sent. Tests with the simulated adapter. On the laptop, each root step asked: install, restart `bth`, `btctl pair "UE BOOM 2"` with the owner agreeing | The tests pass; the speaker paired on the laptop, shown as paired Classic and still listed after a `bth` restart; HID devices unaffected. A stored key answered on hardware is shown in G3 |
| G2b2b | **PIN pairing, and Secure Simple Pairing switchable (D165; done, D166).** **PIN:** a PIN Code Request during our pairing becomes the `enter-pin` question (client.md 6) with `seconds`; the `answer`'s `code`, 1 to 16 characters, is sent as PIN Code Request Reply (7.1.12, OCF 0x000D: BD_ADDR, PIN_Code_Length 1 to 16, PIN_Code 16 octets); no answer within 25 s (the 30 s LMP response timeout), a refusal or a cancel: Negative Reply. A client without `can-enter` gets no question: the pairing fails, logged. `btctl pair` asks "PIN for <name>:" on the terminal, or takes `--pin <pin>`. The key (type 0x00) saved as not authenticated. **SSP switchable:** `btctl adapter ssp off|on`, saved in the `adapter` file as a line `ssp off`; that file then says format version 1, so an older `bluetoothd` leaves it alone rather than setting it aside (store.md 4). At the Classic engine's start, off: the mode is not written, and if the adapter has it on already, a log line says it stays on until the adapter is reset; on: as G2b1. A change takes effect at the next start of the engine (`service bth restart`, or after a reset). Tests with the simulated adapter. On the laptop, each root step asked: install, `btctl adapter ssp off`, `service bluetooth restart ubt0`, forget and pair the speaker with `btctl pair "UE BOOM 2" --pin 0000` (its PIN in base's `hcsecd.conf`, K281), a tone through `virtual_oss`; then `ssp on`, a reset, the speaker paired by SSP again. **Done when:** the tests pass, the speaker pairs by PIN and plays, and SSP is back on afterwards | Agreed |
| G3 | **Sound through unmodified `virtual_oss` (D159, agreed; done, D160).** No code planned; a fault found gets its own small task. On the laptop, each root step asked: (1) `virtual_oss` started as root to `/dev/bluetooth/ueboom2` (K294); the owner plays music of their choice to `/dev/dsp.bt` (for example `mpg123 -a /dev/dsp.bt`) while using the K580 and the mouse, the length chosen just before; (2) during play the speaker switched off, then on: silence, no hang or `bluetoothd` warning, sound back by itself (`virtual_oss` retries every 2 s, `virtual_oss.c:271`; each new link secured, K293); (3) the log checked, `virtual_oss` stopped as root. A "Playing sound" section in docs/settings.md: the command, the 26-character device names and so an `/etc/bluetooth/hosts` name, the backend from the `virtual_oss_bluetooth` package. Not in G3: AVRCP buttons, the speaker connecting by itself, `virtual_oss` at boot, PIN pairing. **Done when:** (1) and (2) pass on the laptop as the owner judges, no warnings in the log, the section written; then the checklist boxes for music, Classic and LE together, and drop-out are ticked | Done |
| G4a | **AVRCP, finding out (D161, agreed; done, D163).** No `bluetoothd` code. The specifications in `refs/` (AVRCP v1.6.3, AVCTP V14, S17, S18) and those AVRCP depends on. The read-only monitor extended to print, from L2CAP signalling, the PSM and result of each channel request, without addresses or data; during a `virtual_oss` session the owner presses each speaker button, each root step asked. Then a G4b plan: roles, the SDP record (base `sdpd` has no AVRCP record, `sdpd/profile.c:65-76`), presses delivered as media keys through a synthetic `bthid` consumer-control device. **Done when:** what the speaker sends is known and G4b is planned | Done |
| G4b | **Media buttons through AVRCP (put off, D163).** Waits for a device that sends PASS THROUGH (headphones, or a speaker with play and pause): the UE BOOM 2 sends none, only volume reports (K297). Design kept for then: `bluetoothd` listens on PSM 0x0017 itself, which also keeps other users off it (any user may listen on a Classic PSM, K296); it answers each AV/C command as AV/C General 8.3 says (PASS THROUGH ACCEPTED, the rest NOT IMPLEMENTED within 100 ms); PASS THROUGH presses become media keys through a synthetic `bthid` consumer-control device; EVENT_VOLUME_CHANGED reports are logged. Volume following and SetAbsoluteVolume are not planned: the `virtual_oss` handoff they went with is dropped (D164) | Draft |

### Track P: the project's records (D180)

| Task | What | Done when |
| --- | --- | --- |
| P1 | **PROVENANCE.md split (D180, D181, agreed; done, D182).** A new `docs/log.md`, laid out as PROVENANCE.md section 5 (Facts, then Decisions, the same labels). **Stay in PROVENANCE.md:** sections 1 to 4 and 3.1; K entries recording a source or its licence, code taken or adapted from elsewhere, or a reading of an allowed source (a specification section, a FreeBSD file); D entries about sources or licences. Each entry is sorted by its main subject (D181). **Move to docs/log.md:** laptop plans and results, with what devices were seen to do; reports of this project's code built and tested, with any source they cite on the side; project decisions (plans, splits, done, process rules). Entries move word for word with their numbers; numbering goes on across both files. Rules: 7 narrowed to sources, licences, adapted code and facts, a fact seen on hardware cited by its log entry; 8 for PROVENANCE.md only, docs/log.md an ordinary log that may be tidied. CLAUDE.md, README.md and docs/testing.md to match. Each entry classified by hand; the counts and doubtful entries shown to the owner before anything moves; a script checks every entry is in exactly one file, unchanged | The script finds every entry once and unchanged; PROVENANCE.md holds only what is listed; the owner has looked at the result |

### Track R: refactors from the code review (D183)

No behaviour changes. Functions move, not rewritten; the only edit inside a
body is a prefix on a helper that becomes shared and whose name would clash
(such as `done()` in both `le.c` and `daemon.c`). Each task is two commits:
the split in the present order, then the functions reordered within each
file (file comment; helpers before callers; the order of what the file
handles; its public calls last). After each commit a script compares every
function by name with the original, unchanged but for those prefixes, and
the existing tests pass unchanged, plain and under ASan and UBSan.

| Task | What | Done when |
| --- | --- | --- |
| R1 | **`le.c` split (D183, agreed; done, D184).** `le.c`: set-up, the event queue, commands, the start sequence, scanning and advertising reports; `le_conn.c`: connections, `le_connect`, `le_disconnect`, `le_reconnect_set`; `le_pair.c`: the pairing glue, `le_pair`, `le_answer`; `le_hid.c`: HID set-up, the GATT cache, `le_hid_send`; `le_browse.c`: GATT for clients; `le_impl.h`: the shared structures and helpers. The Makefiles of `bluetoothd` and its tests list the new files. On the laptop, each root step asked: install, restart `bth`, both devices reconnect | The script finds every function after both commits; the tests pass unchanged; the devices reconnect; the owner agrees |
| R2 | **`daemon.c` split (D183, agreed; grouping changed, D185; done, D186).** `daemon.c`: the core (telling and replying to clients, the device and request tables, the reconnect list, `daemon_new`, `daemon_free`, the event loop, `done()`, `handle()`); `daemon_attach.c`: the adapter appearing and going, saved devices and caches given to the engines, `daemon_check`, `daemon_refresh`; `daemon_pair.c`: pairing and saving keys; `daemon_devices.c`: found devices, scanning, connect, disconnect, forget, `device-set`, links going down, HID set-up, the device lists, the words that describe a device; `daemon_gatt.c`; `daemon_adapter.c`: adapter settings; `daemon_impl.h`. As R1 otherwise, with its third commit (the includes), after it | As R1 |

### Track Q: other items from the code review (D187)

The review's own letters (A1, B3 and so on) are kept in each task's title;
the Q numbers only avoid a clash with the older tracks B and C.

| Task | What | Done when |
| --- | --- | --- |
| Q1 | **Review B4: a smaller `struct engine_event` (D187, agreed; done, D188).** In `engine.h`, `found`, `keys`, `hid` and `report` go into an anonymous union, each kind using at most one of them (FOUND, KEYS, HID_SERVICE, HID_REPORT and GATT_VALUE), so no use elsewhere changes; the small fields stay outside it. 1,444 bytes become about 576. A `_Static_assert` keeps the struct under 1 KB. Checked first by reading: every producer and reader in the program uses only its kind's part, and every wipe of an event covers the whole struct. A test that fills two parts of one event is put right. Laptop: install, the mouse and K580 reconnect, typing and the mouse work | The tests pass unchanged, plain and under ASan and UBSan; the laptop check passes; the owner agrees |
| Q2 | **Review B3: one shared event queue (D189, agreed; done, D190).** A small module, `evq.c` and `evq.h`: a queue of fixed-size items with push, pop (the first, wiping the slot it leaves), length and free (wiped, then freed); growing takes a new array and wipes the old. No state of its own: each caller keeps its queue in its own struct. Used by `le.c`, `classic.c`, the daemon's engine events (`on_engine`, `daemon_run`) and its client events (`tell`). Each caller keeps its own policy: its limit, what may be dropped (FOUND, and HID_REPORT for LE), aborting or logging when out of memory, and waking its loop. Only wiping changes: `classic.c`'s `deliver()` left the slot it freed and its copy unwiped (a link key could stay in memory), and `tell()` wiped nothing. Tests: `evq_test` (order, growth, drops only of droppable items past the limit, the freed slot zero, out of memory through a test hook); the suite unchanged, plain and under ASan and UBSan, built clean. Laptop: install, reconnects, typing, the speaker | The tests pass; the laptop check passes; the owner agrees |
| Q3 | **Review C1: HCI constants in one place (D191, agreed; done, D192).** `classic.c` uses `ng_hci.h`'s names where it has the value, through short local aliases; a new userland header, `hci_codes.h`, holds what `ng_hci.h` lacks (the SSP and inquiry-result events, four commands, every error code used), each value looked up again in Core v7.0, and `classic.c`, `le_impl.h` and `hci.c` include it, so each error code is defined once. The kernel header is not changed. The tests keep their own copies on purpose. | **Done when:** the disassembly of the changed objects matches before and after (or any difference is explained), the tests pass plain and under the sanitizers, and the owner agrees. |
| Q4 | **Review C2: one clock module (D193, agreed; done, D194).** `clock.c`/`clock.h`: `clock_ms()` and `clock_s()`, each read once from `CLOCK_MONOTONIC`, each with one test hook (two, because the tests drive seconds and milliseconds separately). `att.c`, `classic.c`, `daemon.c`, `hci.c`, `le_pairing.c` drop their copies; the tests use the two new hooks. `btctl` keeps its own copy. | **Done when:** the tests pass plain and under the sanitizers, the shared laptop check after Q6 passes, and the owner agrees. |
| Q5 | **Review C3: table dispatch in `client.c` (D193, agreed; done, D194).** Each `ops[]` entry gets a handler and, where needed, a kind; `request()` calls it, without the chain of `strcmp`s; `watch`, `scan` and `cancel` become small functions, and "hello first" uses a flag. | As Q4. |
| Q6 | **Review C4: a shared protocol header for `btctl` and the daemon (D193, agreed; done, D194).** `bluetoothd/client_proto.h`: the socket path, the version, the largest message, the 17 request names and the event, error and warning words `btctl` compares against; `client.h` and `btctl.c` include it. Key names stay as text. | As Q4. |

### Track S: performance (D198)

| Task | What | Done when |
| --- | --- | --- |
| S1 | **Battery and Service Changed after ready (D198; agreed, D199; done, D200).** On every HID setup, from discovery or from the cache, `hogp.c` waits for the Service Changed CCC write, the Battery Level read and the Battery Level CCC write before calling `ready`. ATT has one request outstanding at a time (Core Vol 3 Part F 3.3.2), so each costs a round trip at 30 to 50 ms (Part C 9.3.12.2). They are still started in the same place and at the same moment (`start_notifications()`), right after the Input Reports are subscribed, so they are queued after the Input Report CCC writes and the Service Changed subscriber is still in place before any answer can arrive (nothing is received until that call returns), and they and are not counted in `pending`: `ready` comes when the Input Reports are subscribed. Their callbacks become their own, which never call `done()`: a battery value is still passed on, errors are ignored (an ATT error already was; a closed link ends the connection anyway). This matters because `rediscover()` may now run while they are outstanding, and a late `done()` would upset the next setup's count. Nothing else changes: the Input Report writes, the hash check, the cache and `hogp_verify()`. `hogp_test` changed only where it checks that order, with a test that `ready` comes before the battery's and Service Changed's answers and that a late answer after `rediscover()` leaves the new setup alone. Laptop: install, restart `bth`, a few reconnects of the mouse and K580 each, the "HID services read in" times compared with K348 (mouse 473 ms, K580 653 ms), the battery still shown, typing and the mouse working | The tests pass plain and under ASan and UBSan; the laptop times are lower and the devices work; the owner agrees |

## 6. Suggested start

Tasks 1 to 3, then **A2 to A4**. They give something to see early, a fake
mouse moving the real pointer, with the smallest amount of code and no
Bluetooth. Track B fills the days when the laptop is needed for other things.

## 7. Open

- A `main` branch: suggested once the first mouse works, so that `main` always
  holds something that runs.
- After a resume, the stock `rc.d/bluetooth` takes 12 s from `ubt0`
  returning to its graph being ready, most of the time before the devices
  are back (K250). Where the time goes: a possible task after F2, left
  for now by the owner.
