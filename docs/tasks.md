# First tasks, and how we work

**Status: in progress.** Done: tasks 1 to 4, A1 to A8 and B1 to B3. Left: A9,
B4 and B5. Covers Phase 1a and the parts of the first working mouse that need no
kernel; later tasks are planned when these have taught us something.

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

### Where the tracks meet

A8, A9 and B5 done: then the main loop, `hci.c`, `hid.c` and a small `btctl`
join them into the first working mouse. That is planned at that point.

## 6. Suggested start

Tasks 1 to 3, then **A2 to A4**. They give something to see early, a fake
mouse moving the real pointer, with the smallest amount of code and no
Bluetooth. Track B fills the days when the laptop is needed for other things.

## 7. Open

- A `main` branch: suggested once the first mouse works, so that `main` always
  holds something that runs.
