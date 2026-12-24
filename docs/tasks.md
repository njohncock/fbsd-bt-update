# First tasks, and how we work

**Status: track C in progress.** Done: tasks 1 to 4, A1 to A9 and B1 to B5
(D78). They covered Phase 1a and the parts of the first working mouse that
need no kernel. Track C, the rest of that mouse, is in section 5 (D79); C1
to C5 are done (D80 to D85).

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
6. The result goes into PROVENANCE.md. The task is ticked, or fixed first.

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
Building the graph itself through `libnetgraph` stays in Phase 2a (roadmap).

**What C8 changes on the laptop, each step asked first:** `bthid.ko`
loaded; `fbsd-ble`'s `hcsecd` and `bthidd` stopped, since two programs must
not both answer the mouse; `bluetoothd` run by hand as root. The mouse has
to be paired again, because the store does not import `fbsd-ble`'s keys
(store.md, section 6). A mouse may keep a bond with only one host, so going
back may need pairing it again with `fbsd-ble`'s tools; that is checked
before C8 starts.

## 6. Suggested start

Tasks 1 to 3, then **A2 to A4**. They give something to see early, a fake
mouse moving the real pointer, with the smallest amount of code and no
Bluetooth. Track B fills the days when the laptop is needed for other things.

## 7. Open

- A `main` branch: suggested once the first mouse works, so that `main` always
  holds something that runs.
