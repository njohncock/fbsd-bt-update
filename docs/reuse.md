# What is reused from `fbsd-ble`

**Status: carried out, apart from the two items marked for later in
section 2 and the three in section 3.** Copied: `btsm_crypto.c` and its
tests, now `le_crypto` (task B1; K95 to K98), with one change
(D67), and the kernel changes (task A9; K109 to K122), with D74's timing
in place of S2's, and the GATT and HOGP files (tasks B3 and B4; K104 to
K108, K125 to K128). Source: `fbsd-ble` `main` at
`4919de3`, frozen on 22 December 2026, plus one unmerged branch named below.
Its new files are BSD-2-Clause. Marks such as **K53** refer to
[PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md).

| Word | Meaning |
| --- | --- |
| **Keep** | Copied with its tests; only names and file layout change |
| **Change** | Copied, then altered as described |
| **Rewrite** | Used as an example of behaviour; the code is new |
| **Drop** | Not needed |

**Rules when copying**
1. The copy goes in unchanged first, in its own commit, then the changes.
   Notices stay as they are.
2. Before a part is used, its claims are checked at the original source in the
   last column, and that source is what PROVENANCE.md records. Section numbers
   here come from comments in the code and are not checked yet.
3. Comments naming `fbsd-ble`'s own K and D numbers are replaced: the same
   numbers mean other things here.
4. Tests come over in the same commit as the code they test.

## 1. Kernel (`sys/netgraph/bluetooth`)

One commit each here, in this order. All are needed for the first mouse,
except where noted.

| `fbsd-ble` change | Decision | Check against |
| --- | --- | --- |
| Encryption Key Refresh event definition (`3a6983d`) | Keep | Core Vol 4, Part E, 7.7.39 |
| LE auto-connect: accept list, background connection, new ioctls (`7011654`) | Keep, joined with the next one | Core Vol 4, Part E, 7.8.12 and 7.8.13 |
| Four ways to wait forever, fixed (`bcb7778`) | Keep, joined with the one above, so that no commit has the known faults | The same |
| Role of an LE connection recorded (`c306d19`) | Keep | Core Vol 4, Part E, 7.7.65.1 |
| Parameter update requests passed to the controller (`a3f0465`, first half) | Keep | Core Vol 3, Part A (LE signalling); K27 |
| Connection defaults made fast, for a mouse (`a3f0465`, second half) | **Change:** neutral defaults, then timing set for each device | K19 |
| One socket per fixed channel and device (branch `claude/quirky-maxwell-l69d71` at `7528046`, never merged) | Keep. **Easy to miss, since it is not on `main`.** | `ng_btsocket_l2cap.c` |
| Intel AX201 fix in `ng_ubt` (`71d5549`) | **Keep, as its own driver patch (D106, task L3).** It belongs to neither stack. *Earlier: drop, `ng_ubt` used unchanged.* | `fbsd-ble`'s K46; to be confirmed in L3 |
| Line wrapping and comment changes (`93ec3a0`, `ca882fb`) | Joined with the commits they belong to | |
| Changes to `ng_hci.4` and `ng_btsocket.4` | Keep, with the code they describe | |

## 2. Pairing

| From (`hcsecd/`) | To | Decision |
| --- | --- | --- |
| `btsm_crypto.c`, 583 lines | `le_crypto.c` | Keep |
| `btsm.c`, 832 lines | `le_pairing.c` | Change |
| `le.c`, 1030 lines | `le.c`, `hci.c`, `device.c`, `client.c` | Rewrite |
| `le_accept.c`, 323 lines | `le.c` | Change |
| `le_keys.c`, 463 lines | `device_store.c` | Rewrite; its waiting time after failures is kept |

**`btsm_crypto.c`** has tests with the specification's sample data. It uses
OpenSSL from base, which may load things on first use, so it must be started
up before the sandbox closes. *Not tested.* Check: Core Vol 3, Part H, 2.2.

**`btsm.c`** knows nothing of sockets or files, so it moves easily. It needs:
- **A stop before pairing without a code.** It went straight on (K53). Our
  rules need the user's agreement first ([client.md](client.md)). Done in
  task B2 (K103).
- **Comparing numbers,** for phones and computers. It only shows a code or
  uses none. The calculation is already in `btsm_crypto.c`. Phase 2b.
- **Later:** acting as the side that is connected to.

Check: Core Vol 3, Part H, 2.3 and 3.

**`le_accept.c`** reconnects every known device. It becomes a choice for each
device, using the control socket the Casper service hands over.

**`le.c`** shows the right order of events, above all securing links that were
open before the daemon started (K16), but it is built around `hcsecd`.

## 3. GATT and HID

| From (`bthidd/`) | To | Decision |
| --- | --- | --- |
| `gatt.c`, 1024 lines | `att.c`, `gatt.c` | Change |
| `hogp.c`, 580 lines | `hogp.c` | Change |
| `le_session.c`, 528 lines | `device.c`, `hid.c`, `le.c` | Rewrite |

**`gatt.c`** already sends one request at a time, confirms indications and
answers the few questions a device may ask us. It needs:
- **Values sent to whoever asked for them.** It had one receiver.
- **A limit on waiting requests** for each client.
- **What the cache needs:** noticing that a device's layout has changed.

All three were done in task B3 (K108), the limit as 32 for each device
(engine.md, section 7).

Check: Core Vol 3, Part F, 3.3 and 3.4, and Part G, 4.

**`hogp.c`** needs the most work of the parts we keep:
- **Several HID Services.** It uses only the first (K53). We need one report
  map, one set of reports and one `/dev/bthid` for each.
- **Plain reports.** It adds a Classic header byte, which `/dev/bthid` does
  not want.
- **Feature reports, and answers.** It sends output reports only. The kernel
  can also ask for a report, or set one and wait for the result.
- **The vendor number** is passed on only if USB issued it (K34).
- **Its fixed limits,** such as 64 characteristics, are looked at again.

The first two were done in task B4 (K128); the other three are left for
later tasks.

Check: HOGP v1.2, 4; HIDS v1.1, 2; DIS v1.2, 3.

## 4. Tests

| File | Decision |
| --- | --- |
| `btsm_crypto_test.c`, 13 tests | Keep |
| `btsm_test.c`, 22 tests | Keep, and add the new stop and number comparison |
| `gatt_test.c`, 18 tests | Keep, and add several receivers and the limit |
| `hogp_test.c`, 11 tests | Change: `two_hid_services` now expects both to work |
| `simdev.c`, `simdev.h`, the simulated device | Keep. Also used to send damaged data. |
| `le_keys_test.c` | Rewrite with the device store |
| `config_test.c` | Drop |

## 5. Dropped

| Part | Why |
| --- | --- |
| Changes to `hcsecd` and `bthidd` themselves | Replaced by `bluetoothd`. They stay installed on the laptop as the way back. |
| Turning reports into `uinput` and `vkbd` events | `hidbus` and its drivers do this |
| `bthidcontrol/le.c` | `btctl` replaces it. Its scan parsing is a useful example. |
| `local-install.sh` | It replaces system files, which we do not. **How it builds modules against `/usr/src` is reused** in `tools/build-modules.sh`, against a clean copy instead (D49). |
| `attprobe`, `gattprobe`, `lecancel` | One-off tools |
| Changes to `rc.d` scripts and `hccontrol` | Ours start separately; `hccontrol` is used unchanged |

## 6. What has no code to reuse

`bthid` in the kernel, the Casper service, the client protocol, `btctl`, the
main loop, the device store, the GATT cache, private addresses, and all of
Classic. `fbsd-ble` shortens the LE protocol work, not the new structure.

## 7. Order for the first mouse

1. Section 1, one commit at a time.
2. `le_crypto.c`, then `le_pairing.c`, with their tests.
3. `att.c` and `gatt.c`, then `hogp.c`, with the simulated device.
4. The new parts that join them.

Steps 2 and 3 run as ordinary programs, so they need no kernel test, and can
go on beside the `bthid` driver.
