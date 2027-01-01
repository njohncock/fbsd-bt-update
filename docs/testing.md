# Testing on the laptop

**Status: in use.** Every kernel change has gone through it; the latest
stage 3 boot was K475, for task G7c's kernel change (a Classic channel held
until the link is encrypted). The first runs: the rehearsal (section 5, K64), stage 2 for
`bthid` (tasks A2 to A8a), stage 3 boots with the unchanged modules
(section 6, task A1, K93) and with `fbsd-ble`'s kernel changes (task A9,
K122), and the kernel with extra checks (section 7,
task A8b, K90). Stage 1 runs for `le_crypto`, `le_sm`, `att`,
`gatt`, `hogp` and `device_store` (tasks B1 to B5, K96, K103, K108, K128,
K132).
Marks such as **K52** refer to
[PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md).

The test machine is a laptop in daily use: FreeBSD 15.1, UFS, an Intel AX201
adapter. A kernel fault stops the whole machine, so each kind of test uses the
least dangerous method that can do the job.

## 1. What "back to normal" means here

Until 2026-12-25 `/boot/kernel` held `fbsd-ble`'s modules. Since K174 it is
stock again, and stock `ng_ubt` lacks the fix without which the AX201 does
not appear as `ubt0`. **The way back from a test is the stock kernel:** the
laptop works, but without Bluetooth. Only `kernel.btupdate` has the fix,
in the `ng_ubt` copied from `fbsd-ble`.

`/etc/rc.resume` has one added line, `/bin/pkill -CONT -x bluetoothd`
(D138, K249). 15.1's kernel stops periodic `kqueue` timers that fall due
during a suspend, among them `bluetoothd`'s 5-second check, and only
`SIGCONT` restarts them (K248). `CURRENT` has the fix. **The line comes
out when the laptop moves to 16;** `etcupdate` shows it as a local
change meanwhile.

## 2. Three stages

| Stage | What runs | If it goes wrong |
| --- | --- | --- |
| 1. Programs | Unit tests: cryptography, parsing, a simulated device | A program stops |
| 2. `bthid` with a fake mouse | The new module, loaded by hand. No Bluetooth. | The laptop may crash. Nothing loads the module at boot, so it restarts normally. |
| 3. Changed Netgraph modules | A second kernel directory, chosen once in the boot menu | Restart: the normal kernel starts by itself (section 4) |

A change goes through every earlier stage that applies to it first.

## 3. Before the first kernel test

1. **No backup to another disk is required** (D53). UFS has no boot
   environments, so there is no earlier system to boot into if files are
   damaged; that risk is accepted by the owner. Commit and push before each
   test, as CLAUDE.md asks, so the repository at least is safe.
2. **Crash dumps are on** (`dumpdev` is `AUTO`, checked by the owner on
   2026-12-23). `AUTO` needs a swap partition to write to; `dumpon -l` names
   the device in use. After a crash, the next boot saves it to `/var/crash`,
   with a readable summary in
   `core.txt.N`. A dump holds whatever was in memory, possibly keys and
   passwords, so only relevant lines of the summary are ever shared.
3. **Have a wired mouse at hand,** and SSH from a second computer if there is
   one: it often still works when the screen does not.
4. **Rehearse** (section 5). This one is needed before booting any other kernel,
   not before loading `bthid` by hand.

## 4. How a test kernel is booted once

The test kernel is chosen by hand in the boot menu, under the kernel option,
which lists the kernel directories it finds in `/boot` (K52). Nothing is
written to the disk, so the next restart starts `kernel`, the default, by
itself. If the test kernel hangs or crashes, restarting is the way back.

This needs someone at the laptop for every test boot, which is always the
case here: the owner does not work on it remotely (D50).

`nextboot` is not used. It writes `/boot/nextboot.conf`, and the loader has to
mark that file as used before loading the test kernel, carrying on without a
warning if it cannot (K52). The test kernel would then start every time. If
`/boot/nextboot.conf` is ever found, remove it as root with `nextboot -D`.

## 5. The rehearsal

An unchanged copy of the kernel in use, so only the method is tested. As root:

```sh
cp -Rp /boot/kernel /boot/kernel.btupdate
shutdown -r now
```

Choose `kernel.btupdate` in the boot menu. After it starts,
`sysctl kern.bootfile` should name `/boot/kernel.btupdate`, and Bluetooth
should work as usual. Restart again, choosing nothing: it should now name
`/boot/kernel`.

Done on 2026-12-23, and it worked (K64).

**No changed kernel module is booted until all of this has worked.**

## 6. A stage 3 test

1. Save work and close programs.
2. Build as an ordinary user with `tools/build-modules.sh`. It builds against
   exactly the source the running kernel was built from, unchanged: the
   tree `tools/get-source.sh` chose, here `../freebsd-src-15.1`, checked
   again before each build (a git checkout at the kernel's commit with no
   changes, or the kernel's own pkgbase source package with no file
   changed; D49, D404). This laptop's `/usr/src` fails both (K403).
3. Replace only the modules under test in `/boot/kernel.btupdate`. Do not
   refresh it from `/boot/kernel` any more: since K174 that holds the stock
   `ng_ubt`, which does not attach the AX201; `kernel.btupdate` holds ours
   (L3, K195). After a FreeBSD update, rebuild it from `/boot/kernel` and put
   all of this repository's modules in: `tools/install-bth.sh -r -u`.
   `tools/install-bth.sh` puts in every module that changed, not only
   `bthid` (F11 part 3), so run it with `-n` first: any module not
   "already installed" is a kernel change, and this section applies.
4. Note the commit being tested, then restart and choose `kernel.btupdate` in
   the boot menu (section 4).
5. Stop `hcsecd` and `bthidd` by hand for this boot. They start again by
   themselves at the next normal one, since `rc.conf` is not touched.
6. Test, save the logs, and restart.

After any FreeBSD update, the test directory is out of date and is made again
before use.

## 7. A kernel with extra checks

The release kernel leaves out FreeBSD's checks for locking and memory
mistakes. `GENERIC-DEBUG` turns them on (`WITNESS`, `INVARIANTS`; K52). It is
slower, but finds faults that would otherwise show up later and at random.

- It goes in its own directory, such as `/boot/kernel.btdebug`, chosen in the
  boot menu.
- All its modules are built with it, so `ng_ubt` needs the AX201 fix in the
  source used.
- Graphics drivers from packages may not work with it. Tests that need no
  desktop can use the text console.
- Stage 2 runs on this kernel as well as the normal one.
- For `bthid` (task A8b): `tools/build-debug.sh` builds it, its modules and
  a matching `bthid.ko` from the clean `releng/15.1` clone, as an ordinary
  user, under `obj/debug`. It is installed with `make -C obj/debug/kernel
  install KODIR=/boot/kernel.btdebug` (root, asked for first), booted
  single-user from the boot menu, and tested with `tools/a8b-console.sh`,
  typed at the console, which saves its log in `/var/tmp` (D62). If the
  screen stops at `db>`: type `bt`, photograph it, then `reset`.

## 8. What to record

For each run: the commit, the kernel used, what was tried, what happened, and
the relevant log lines. Results go into docs/log.md as tests, with device
addresses left out.

## 9. Still to find out

- Answered: `dumpon -l` names `nda0p3`, a swap partition (K63).
- Whether a second computer can reach the laptop over SSH.

## 10. Fuzzing

Fuzzing needs no kernel, radio or root, so none of the rules above apply
to it. `tools/fuzz.sh` builds and runs libFuzzer targets for the code
that reads outside input (track H in docs/tasks.md), as an ordinary user,
with everything under `obj/fuzz`:

```sh
tools/fuzz.sh build                      # every target, and its seeds
tools/fuzz.sh seeds fuzz_sdp_answer      # once over the seeds alone
tools/fuzz.sh run fuzz_sdp_answer 300    # for 300 seconds
```

The targets are in `freebsd/usr.sbin/bluetooth/bluetoothd/tests/fuzz`,
built with base's clang under ASan and UBSan, warnings as errors. A
target `abort()`s where `sdp.c` breaks a promise of its own (a usable
record that does not save, a saved record that does not come back the
same), so that counts as a finding too. A run keeps its growing corpus
in `obj/fuzz/corpus/TARGET` for the next run, and a crash in
`obj/fuzz/crashes/TARGET`. A finding is cut down
(`obj/fuzz/TARGET -minimize_crash=1 FILE`), fixed, and repeated as a unit
test with the input's bytes; docs/log.md records its size and what it
broke, not the file. How long a run lasts is chosen with the owner just
before it.

`fuzz_hid_map` is built with `parse.c`, `data.c` and `descr.c` of
`libusbhid` from the `releng/15.1` clone beside this one (`USBHID_SRC`),
under the same sanitizers but their own warnings, and without UBSan's
`shift-base` check, which `parse.c:372` fails on every map with a vendor
Usage Page (K518, D519). A finding in `libusbhid` is recorded and base
is not changed; where `bluetoothd` reaches it, its own checks refuse
such a map first.

| Target | Input | Reads |
| --- | --- | --- |
| `fuzz_sdp_answer` | one octet of mode, then SDP responses, each a 2-octet length and its bytes, to a HID query as the Classic engine makes it | `sdp_query_input()`, `sdp_read_hid()`, `sdp_read_pnp()`, a save and restore |
| `fuzz_hid_map` | a 2-octet map length, a Report Map, then input reports, each a 2-octet length and its bytes | `hid_abilities()`, `hid_release_check()`, `hid_release_report()`, with `libusbhid`'s parser built in |
| `fuzz_gatt` | one octet of mode (bit 0: a PDU starting 0xFF gets the opcode of the response to the request outstanding), then PDUs, each a 2-octet length and its bytes, as an LE device's | `att.c`, `gatt.c` (client and GAP server), `hogp.c`'s setup |
| `fuzz_hogp_cache` | one octet of mode (bit 0: make the FNV-1 right first), then a HOGP `.cache` file | `hogp_start_cached()` |
| `fuzz_smp` | five setting octets for the simulated Peripheral, then an action octet for each PDU it sends: pass, drop, cut, change an octet, replace, add, or let the timer run out | `le_sm.c`, against `tests/smp_peer.c` |
| `fuzz_le_scan` | one octet of mode (bit 0: reports described and laid out by the target, else raw; bit 1: the extended commands), then records: an LE Advertising Report, an LE Extended Advertising Report, the scan off or on, or the clock moved on | `le.c` and `hci.c`'s report parsing, then `ad.c`, in the whole LE engine against `fuzz_adapter.c`'s fake adapter |
| `fuzz_classic_scan` | one octet of mode (bit 0: described, else raw), then records: Inquiry Result with RSSI, Extended Inquiry Result, Remote Name Request Complete, Inquiry Complete, the scan off or on, or the clock moved on | `classic.c`'s inquiry and names, then `ad.c`, in the whole Classic engine against the same fake adapter |
| `fuzz_le_hci` | records: a call on the engine (connect, pair, answer, cancel, disconnect, the reconnect list, the scan), an event laid out with a handle and a device's address, a raw event, how the next commands are answered, the clock, or channels failing | `hci.c`'s events and answers, `le.c` and `le_conn.c`'s links and encryption, against `fuzz_adapter.c` |
| `fuzz_classic_hci` | the same for Classic: pair, answer, PIN, cancel, connect, disconnect, unplug, the scan; fifteen Classic link and pairing events | `classic_pair.c`'s pairing, `classic.c`'s links, `classic_hid.c`'s connections, H1's key-size check |
| `fuzz_client` | a preload bit, then records: a client connecting as root, a member of `bluetooth`, or a View user; a request built from docs/client.md section 5 (keys of the right or wrong type, whole, in pieces or without its end); raw bytes; an event from `fake_le.c`; reading, not reading or closing; the clock | `client.c` and the daemon, with the store in `obj/fuzz/work/fuzz_client` |
| `fuzz_device_file` | one octet of mode (bit 0: the adapter file, else a device file), then its text | `device_store_parse()` or `device_store_adapter_parse()`, then a round trip through the formatter |
| `fuzz_store_dir` | a flags octet (bit 0: read first as another user), then up to 16 files laid out in a store folder: a device, temporary, `.damaged`, cache, SDP, adapter or junk name, a folder, or a link outside; contents from the input, a valid file with one line changed, a valid file, or empty; open to the group or not; one of four times | `device_store_load()`, `device_store_adapter_load()` and the cache and SDP loads, in `obj/fuzz/work/fuzz_store_dir`, checked against docs/store.md section 4 |
| `fuzz_sdp_saved` | one octet of mode (bit 0: make the file's FNV-1 right first), then a saved `<id>.sdp` file | `sdp_hid_restore()`, then `sdp_hid_save()` |

LeakSanitizer does not run on FreeBSD, so a leak goes unreported. `fuzz_gatt`
and `fuzz_hogp_cache`, `fuzz_smp`, `fuzz_le_scan` and `fuzz_classic_scan`
count each input's allocations through ASan's hooks instead, on the
fuzzing thread only, and stop on any left (K530, K536); `fuzz_le_hci` and
`fuzz_classic_hci` also count open descriptors, and so do `fuzz_client`
(K558) and `fuzz_store_dir` (K564), which `tools/fuzz.sh` gives a work
folder in `FUZZ_WORK`.  The four engine targets
share `tests/fuzz/fuzz_adapter.c`, which answers each command at once, as
the target and its input say, and drops the engine's log messages (K547,
K552).  The HCI targets run one input first, uncounted, on the fuzzing
thread, since `strerror()` and OpenSSL make some things once a thread.
