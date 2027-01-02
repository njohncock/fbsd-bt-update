# Provenance

Where the knowledge and the code in this project come from, and under
which licences. Sources are kept to those whose licences match FreeBSD's
own, so that no source limits where the code can be used later. Test
results, laptop runs and the project's decisions are in
[docs/log.md](docs/log.md) (D180, D181).

The practice comes from `fbsd-ble` (S2), an earlier project by the same
owner. It is a source of code, not of facts: see rule 5.

## 1. Licence

Original code and changes in this repository are BSD-2-Clause
(`SPDX-License-Identifier: BSD-2-Clause`), the FreeBSD base system standard.

## 2. Rules

1. **Allowed sources.** Bluetooth SIG specifications, the FreeBSD source
   tree, public-domain material, and code under BSD-2-Clause, BSD-3-Clause,
   MIT, ISC or Apache-2.0. Since D162 also documents of other bodies that
   a Bluetooth SIG specification names as normative references and the
   SIG hosts, such as the 1394 Trade Association's AV/C documents, on the
   terms of rule 12.
2. **No GPL or other copyleft code.** It is not copied, translated or
   referenced. That includes BlueZ and the Linux kernel's Bluetooth code,
   and pages that reproduce them.
3. **No unlicensed code.** Code without an explicit licence header or a
   clear origin is not used. Licences are checked file by file, before the
   code is relied on.
4. **Every fact has a source.** Packet formats, opcodes, constants, state
   machines and cryptographic steps come from the specification, cited by
   volume, part and section. Facts about FreeBSD are cited by file, and by
   line where that helps, at a named commit.
5. **Facts are cited at their origin.** Knowledge that reached this project
   through `fbsd-ble` is confirmed again at the original source, and that
   source is what gets recorded. `fbsd-ble` itself is cited only for code
   taken from it, and as the place where the records of its hardware tests
   are kept (section 3.1).
6. **Memory is not a source.** What a person remembers, or an AI tool
   produces from its training, is checked against an allowed source before
   it is relied on, and that source is what gets cited.
7. **Recorded as we go.** A new source or licence, code taken or adapted
   from elsewhere, and a fact read in a source are added here in the same
   commit as the work they support. Test results, laptop runs and project
   decisions go to docs/log.md in the same way; a fact seen on hardware is
   cited by its entry there. K and D numbers go on across both files
   (D180, D181).
8. **Entries are not rewritten.** If one turns out wrong, a new entry
   corrects it, and the old one is marked with the number of the new one.
   An entry that was added in error, about something outside the
   project, may be removed instead, with the owner's permission each time.
   This holds for this file only: docs/log.md is an ordinary log and may
   be tidied (D180).
9. **Say how it is known.** Each fact carries one of the labels in
   section 5, so that what was only read is never mistaken for what was
   tested.
10. **Adapted files keep their notices.** Original copyright headers stay
   verbatim at the top, with new contributor lines below them, and the log
   says what was adapted from where.
11. **Status information is not code.** Project pages, issue trackers and
    mailing lists may be read to learn who is doing what. They are listed
    when they shape a decision.
12. **Specification documents are not committed.** They are free to read
    and implement, not to redistribute. Their text is not copied here.

## 3. Sources

| Id | Source | Version / where | Licence | Used for |
| --- | --- | --- | --- | --- |
| S1 | FreeBSD source, `main` | commit `eda7715f4ff00735ca7371708a17d95d54c406dd`, 2026-12-22 | BSD-2-Clause for the Bluetooth paths (K26); check each other file before adapting it | The stack being extended, and base patterns to follow. Paths below are relative to it. |
| S1a | FreeBSD source, `releng/15.1` | commit `3eb35a58c777061124012cd868fda7e47771c022` | as S1 | The development and test system |
| S1b | FreeBSD source, `releng/15.2` | commit `188a89823921121b43c933fdee8060a1775d8dab`, 2026-12-11; only `sys/netgraph/bluetooth`, `sys/dev/hid`, `sys/modules/netgraph/bluetooth`, `sys/modules/hid`, `ng_hci.4`, `ng_btsocket.4` and `newvers.sh` fetched | as S1 | Whether 15.2 needs its own patch (F12) |
| S1c | FreeBSD source, `main` | commit `b90ebb89476cad22dcffd4c3153f7188edfeb43c`, 2026-12-30; only `sys/netgraph/bluetooth`, `sys/dev/hid`, `sys/modules/netgraph/bluetooth`, `sys/modules/hid`, `ng_hci.4` and `ng_btsocket.4` fetched | as S1 | Whether the 16-CURRENT patch still applies (F12) |
| S2 | `njohncock/fbsd-ble` | commit `4919de3f6f22dcab52052dd5fc43deb97e495da6`, 2026-12-22 | BSD-2-Clause | Code to adapt: kernel LE changes, SMP, GATT, HOGP and their tests. Not a source of facts (rule 5). |
| S3 | Bluetooth Core Specification | v7.0, version date 2026-11-02, 3810 pages, SHA-256 `23757eead2262efd99e2a85786e25a60cfa1350db23c448314655258adf80343`. Cited as "Core, Vol N Part X, §n". | © Bluetooth SIG | Protocol facts |
| S4 | HID over GATT Profile | v1.2, version date 2026-04-21, SHA-256 `dd35da33c68ab7a002dd4af5d136511e2721931852ec24fcf351f150f13bfce3` | © Bluetooth SIG | HOGP |
| S5 | HID Service | v1.1, version date 2026-04-21, SHA-256 `6aedf9a034670c5ea69e151290732122bdf88f6f78eec92605062197cf1a9982` | © Bluetooth SIG | HOGP |
| S6 | Assigned Numbers | version date 2026-12-09, SHA-256 `3da270cedd8ba5158fdc96fe6f48bd7f5f158a37a1adb3a7ed367e5a8d4d7a9e` | © Bluetooth SIG | UUIDs, appearance values |
| S7 | **Layering considered and not used (D54); licence re-checked (K69).** `majintosh/freebsd-bthid` | commits `e0d265448` (final version) and two development branches | **None in the driver files** (K9) | Idea only: the `bthidbus` -> `bthid` -> `hidbus` layering. No code may be taken (X3). |
| S8 | `nextbsd/nextbsd-userland`, `src/Bluetooth/` | commit `773a329baa3101b39abf428627ded2dacbe91c86`, 2026-12-21 | Repository is BSD-2-Clause; 77 of its 84 top-level Bluetooth source files carry no notice of their own | Reference only: engine split, unified bond record, AVRCP scope. No code taken. Parts excluded (X4). |
| S9 | `kempe/blued` | `git.lysator.liu.se/kempe/blued`, commit `26dfd3d74c82f429cb290c45fa73825130f54041`, 2023-06-15, and branch `deny-not-pairing-fix-secure-simple-pairing` at `11cbe50` | Repository is BSD-2-Clause (`LICENSE`); most source files carry no notice of their own, except HID files that come from `bthidd` | Reference only, no code taken (D25). Reviewed 2026-12-22 (K35) |
| S10 | "martinfilla/bluetooth", FreeBSD Wiki | last edited 2026-08-13; read from a saved copy | None stated for the text; no code used | Orientation, and which gaps others see |
| S11 | FreeBSD Foundation laptop project, issue #113 | `github.com/FreeBSDFoundation/proj-laptop/issues/113`, as of 2026-11-24 | Status information | Who is working on Bluetooth |
| S12 | FreeBSD `CONTRIBUTING.md` | in S1 | BSD-2-Clause | Rules for contributions, including AI-generated changes |
| S13 | Project planning documents | an earlier roadmap, a list of architecture risks and an earlier provenance policy, by the project owner, 2026-12 | This project's own | Starting point of the design. Merged into ROADMAP.md and this file. |
| S14 | Device Information Service | v1.2, version date 2023-06-21, 16 pages, SHA-256 `b0addf04379b9e986fd506d905b5785bd7fd0a81006a8d047c30bd950f126e4c` | © Bluetooth SIG | PnP ID. Cited as "DIS". |
| S15 | Device Identification Specification | V12r00, adopted 2006-04-27, 20 pages, file `DI_SPEC_V12r00.pdf`, SHA-256 `a4b1f2461b2d0b7829f3b79300c261e5df0d5765b73b7262f99eadd26526f3ca`. Not the same as S14, the Device Information Service. Cited as "DI". | © Bluetooth SIG | The PnP Information SDP record of Classic devices, later |
| S16 | Supplement to the Bluetooth Core Specification (CSS) | v16, version date 2026-11-02, 44 pages, file `CSS_v16.pdf`, SHA-256 `835d97b23d8d3a19c5b09ef14e594d78fbea1a975d4e7552139c8e3853e31847`. Defines the AD data types | | |
| S17 | Audio/Video Remote Control Profile (AVRCP) | v1.6.3, version date 2024-10-01, 170 pages, file `AVRCP_v1.6.3.pdf`, SHA-256 `f4e78bc362486d0deada429dbd573bfe4c5072289cf48a2e2f12b9beba0bc5da`. Takes the PASS THROUGH command and its operation_ids from the AV/C Panel Subunit Specification v1.1 (its reference [2]), and AV/C frames from the AV/C General Specification v4.0 or v4.1 ([1]), both 1394 Trade Association documents hosted at bluetooth.com/specifications | © Bluetooth SIG | Media buttons, task G4 |
| S18 | Audio/Video Control Transport Protocol (AVCTP) | V14, adopted 2012-07-24, 33 pages, file `AVCTP_SPEC_V14.pdf`, SHA-256 `a438d9720d300aed460354a9fd345bf9ccb5d6716a86e8604ecb0ff0c9c7d12d` | © Bluetooth SIG | Media buttons, task G4 |
| S19 | AV/C Digital Interface Command Set General Specification | Version 4.1, TA Document 2001012, 108 pages, file `AVC Digital Interface Command Set - General Specification, Version 4.1, Document No 2001012.pdf`, SHA-256 `04678ca934e6a1670b8635ebbd2db4ba08334976d3c7e2d652c787765d7d96d3`, from bluetooth.com/specifications. AVRCP's reference [1] (S17) | © 1394 Trade Association, all rights reserved; admitted by D162, used as rule 12 says | AV/C frames for media buttons, task G4 |
| S20 | AV/C Panel Subunit Specification | Version 1.1, TA Document 2001001, 2001-05-08, 159 pages, file `AVC Panel Subunit, Version 1.1, Document No 2001001.pdf`, SHA-256 `3de69b14f4216f49ec7cd3be7e63526ef0e604c930c8c1ec27f87993b068166b`, from bluetooth.com/specifications. AVRCP's reference [2] (S17) | © 1394 Trade Association, all rights reserved; admitted by D162, used as rule 12 says | The PASS THROUGH command and its operation_ids, task G4 |
| S21 | Battery Service (BAS) | v1.1, revision date 2022-12-20, 30 pages, file `BAS_v1.1.pdf`, SHA-256 `8d7a2a01ae2342349f5b66da8d187b70031c877f791a46d0e371d711faf9db41`. Takes characteristic formats from the GSS (S22) | © Bluetooth SIG | The battery level, task F6a |
| S22 | GATT Specification Supplement (GSS) | version date 2026-12-18, 207 pages, file `GATT_Specification_Supplement.pdf`, SHA-256 `5207f366e7d77298cb0caedeb87784898c14f6e30bcdcf8b35daf8acc0d33408`. Characteristic formats; BAS's reference [3] | © Bluetooth SIG | Battery Level's format (3.30), task F6a |
| S23 | `pkg(8)` manual pages: `pkg-fetch(8)`, `pkg-rquery(8)`, `pkg-query(8)`, `pkg-check(8)` | pkg 2.9.2, as installed on the test laptop | BSD-2-Clause (`pkg query %L pkg`) | Options and query fields used by `tools/get-source.sh` and `tools/source.sh` (F11) |
| S24 | Human Interface Device Profile (HIDP) | v1.1.2_ed2, version date 2026-08-11, 126 pages, file `HID_v1.1.2_ed2.pdf`, SHA-256 `97ff3ef20b6b7de942981f5f10dd36b61c3a5d61eb5bd222eb37b6ccc3f916b1`. Cited as "HIDP". | © Bluetooth SIG | Classic HID, from task G7a |

### 3.1 Hardware tests

Made by the project owner on their own laptop with FreeBSD 15.1 and an
Intel AX201 adapter, running the `fbsd-ble` code. The test is the original
source; the full record of each is in the `PROVENANCE.md` of S2, at the
entry named.

| Id | Date | What was seen | Record |
| --- | --- | --- | --- |
| T1 | 2026-12-19 | The "KM BT5.0" LE mouse read over an encrypted link: its Report Map holds a mouse, a keyboard, consumer keys and system keys. It then moved the pointer, and an idle keyboard appeared beside it. | K33, K35 |
| T2 | 2026-12-19 | The same mouse advertises Appearance 0x03C2. | K36 |
| T3 | 2026-12-19 | `hcsecd` was not running when the mouse's link opened, and was started a minute later. Nothing encrypted the link, and the mouse was dead for about three minutes, until it was switched off. | K42 |
| T4 | 2026-12-20 | The mouse was switched off and on, and auto-connect had it back three seconds after the old link closed. It then asked for an 8.75 ms interval. | D28 |
| T5 | 2026-12-20 | Laptop suspend and resume: the USB bus attached `ubt0` again, and the mouse reconnected. | D27 |

## 4. Excluded Sources

| Id | Source | Reason |
| --- | --- | --- |
| X1 | BlueZ; Linux kernel Bluetooth code (`net/bluetooth`, `drivers/bluetooth`) and `drivers/hid/uhid.c` | GPL-2.0 |
| X2 | `takawata/FreeBSD-BLE` and derivatives, such as `rhaberkorn/FreeBSD-BLE` and `sebasoster73/FreeBSD-BLE` | No licence declared in the original, so its forks inherit an unknown status. The last was seen only as a web search result; treated as a derivative from its name and description. |
| X3 | Code of `majintosh/freebsd-bthid` | No licence header in its driver files. Usable only if the author adds one. |
| X4 | `firmware.c` and `firmware.h` in S8 | A comment in `firmware.c` cites a timing from Linux's `btintel`, so its origin is mixed. Firmware loading is outside this project anyway. |
| X5 | The macOS-derived parts of S8 (IOKit, CoreFoundation, Mach/MIG, SCPreferences) | Do not fit FreeBSD base |

**Read before exclusion.** The driver files in X3 were read in full while
the design was being made, and part of `firmware.c` in X4 was read during
the licence check. Nothing was copied from either. A new `bthid` driver
is therefore written from the FreeBSD interfaces (S1) and this project's
own specification, but it cannot be called clean-room.

## 5. Log

**Labels**

| Label | Meaning |
| --- | --- |
| **Read** | Seen in the source or specification named. Not run. |
| **Tested** | Run by this project, with the result recorded. |
| **Observed** | Seen in one of the hardware tests of section 3.1. |
| **Reported** | Someone else's statement, not checked. |
| **Judgement** | A choice or an estimate, with its reasons. |

The first **Tested** entries are K61 and K62. K entries are facts and D
entries are decisions. Newest last.

Since D180 and D181, test results, laptop runs and project decisions
are kept in [docs/log.md](docs/log.md), and the entries of that kind made
before then were moved there word for word, with their numbers. The
numbers here therefore have gaps: a K or D number missing here is in
docs/log.md. New entries go on with the next number, in whichever file
they belong.

### Facts

#### K1. The kernel ignores the LE buffer size (2026-12-22, Read)
The result of `LE_Read_Buffer_Size` is accepted and dropped
(`sys/netgraph/bluetooth/hci/ng_hci_cmds.c:824`), so LE packets are counted
against the Classic buffers. A controller reporting a length of zero shares
one pool (Core, Vol 4 Part E, §7.8.2).

#### K2. Some LE event mask constants are four bits too low (2026-12-22, Read)
`sys/netgraph/bluetooth/include/ng_hci.h:315` gives Connectionless IQ
Report as `0x10000` (bit 16). The specification puts it at bit 20, and the
constants after it are shifted the same way (Core, Vol 4 Part E, §7.8.1).
Nothing in the tree uses them.

#### K3. `ng_hci` recognises two of the SSP events (2026-12-22, Read)
IO Capability Request and Simple Pairing Complete
(`sys/netgraph/bluetooth/hci/ng_hci_evnt.c:123-124`). S10 notes the same
gap for User Confirmation Request.

#### K4. `SO_L2CAP_ENCRYPTED` waits for encryption but does not start it (2026-12-22, Read)
`sys/netgraph/bluetooth/socket/ng_btsocket_l2cap.c:468, 713, 2360`. The wait
ends only with the socket timeout, 300 seconds by default
(`sys/netgraph/bluetooth/common/ng_bluetooth.c:52`).

#### K5. A Long Term Key Request reaches only the Peripheral (2026-12-22, Read)
Core, Vol 4 Part E, §7.7.65.5. When a sleeping mouse advertises and we
connect, we are the Central, and must start encryption ourselves with LE
Enable Encryption (§7.8.24).

#### K6. Capability mode blocks new Bluetooth connections (2026-12-22, Read)
`bind(2)`, `connect(2)` and sends to an address are refused
(`sys/kern/uipc_syscalls.c:211, 479, 671`), and the Bluetooth sockets
implement no `pr_connectat`. A raw HCI socket's privilege is decided when it
is created (`socket/ng_btsocket_hci_raw.c:936`), so it survives dropping root.

#### K7. Only raw Bluetooth sockets are privilege-checked (2026-12-22, Read)
`PRIV_NETBLUETOOTH_RAW` is checked in `ng_btsocket_hci_raw.c:936` and
`ng_btsocket_l2cap_raw.c:635`. No check was found in `ng_btsocket_l2cap.c`,
which carries ATT and SMP.

#### K8. `ng_btsocket` cannot be unloaded (2026-12-22, Read)
`MOD_UNLOAD` returns `EBUSY` (`socket/ng_btsocket.c:234-236`), so changing
stacks takes a reboot.

#### K9. `freebsd-bthid` handles input only, and has no licence headers (2026-12-22, Read)
Its four driver files, `bthid.[ch]` and `bthidbus.[ch]`, contain no SPDX,
copyright or licence text. The tree they sit in has a `COPYRIGHT` file, but
rule 3 asks for an explicit header. The driver never sends output or answers
report requests, so its design settles nothing about that path.

#### K10. `hidbus` can be attached from another module (2026-12-22, Read)
Each transport registers `hidbus` on its own bus with `DRIVER_MODULE`
(`sys/dev/hid/hidbus.c:959-962`), so a new module can do so without changing
`hidbus`.

#### K11. libnv's own send and receive do not suit a single event loop (2026-12-22, Read)
`nvlist_send()` and `nvlist_recv()` (`sys/contrib/libnv/nvlist.c:1236,
1278`) block until the message is complete and trust the size it claims.
`nvlist_pack()` (`:1008`) gives the format without the transport.

#### K12. Peer credentials carry at most 16 groups (2026-12-22, Read)
`XU_NGROUPS`, `sys/sys/ucred.h:104`.

#### K13. How base splits privileges (2026-12-22, Read)
Private Casper services: `usr.sbin/syslogd/syslogd_cap.c:60`,
`usr.sbin/rtsold/cap_sendmsg.c:281`. A forked privileged parent:
`sbin/dhclient/dhclient.c:518`. A parent that connects and passes the socket
to a sandboxed worker: `sbin/hastd/primary.c:589`. `hcsecd` and `bthidd` do
neither.

#### K14. How base answers requests from the kernel (2026-12-22, Read)
By ioctl with an identifier: `sys/fs/autofs/autofs_ioctl.h:111`,
`sys/geom/gate/g_gate.h:70-71`; `iscsid` and `cuse(3)` also use ioctls.
`fuse` is the exception found, answering by `write(2)`. `vkbd(4)` and
`uinput` take input by plain `write(2)`.

#### K15. The controller can reconnect sleeping devices by itself (2026-12-22, Read and Observed)
LE Create Connection can wait for the first advertiser on the Filter Accept
List instead of one named device (Core, Vol 4 Part E, §7.8.12 and §7.8.16;
Vol 6 Part B, §4.3.4). Stock FreeBSD always names one device: it sets
`filter_policy` to 0 (`sys/netgraph/bluetooth/hci/ng_hci_ulpi.c:626`). The
method works on hardware (T4, T5).

#### K16. A link can stay unencrypted after a daemon restart (Observed)
T3; K4 explains the long wait. Judgement: pairing and HID living in separate
daemons made it possible.

#### K17. An ordinary mouse may declare a keyboard (Observed)
T1. It advertises only as a mouse: T2, with 0x03C2 being Mouse (S6, §2.6.3).

#### K18. A derived key must not replace a stronger one (2026-12-22, Read)
Core, Vol 3 Part C, §14.1. Bond records therefore need key size, MITM
protection and Secure Connections for each key.

#### K19. Rules that matter for devices other than HID (2026-12-22, Read)
Legacy and extended advertising commands may not be mixed (Core, Vol 4
Part E, §3.1.1), and LE Create Connection (§7.8.12) is a legacy one.
Indications must be confirmed (Core, Vol 3 Part F, §3.4.7.3). Clients with
and without a bond are treated differently in attribute caching (Core,
Vol 3 Part G, §2.5.2).

#### K20. What 15.1 and `main` differ in (2026-12-22, Read)
S1 against S1a, in the Bluetooth and HID paths: mostly `m_pullup()`
simplifications. With effect: several `NG_HCI_EVMSK_*` constants in 15.1's
`ng_hci.h` are wrong, and only `main` notifies `devd` when an adapter is
initialised or powered off.

#### K21. `virtual_oss` and Bluetooth audio (2026-12-22, Read)
It makes its own SDP query and connections (`lib/virtual_oss/bt/bt.c:327`),
and after a failure sleeps two seconds and tries again
(`usr.sbin/virtual_oss/virtual_oss/virtual_oss.c:275`). `ng_ubt(4)` lists
voice transfers as broken.

#### K22. `bthidd` starts before login (2026-12-22, Read)
`BEFORE: LOGIN`, `libexec/rc/rc.d/bthidd:7`.

#### K23. Who else is working on FreeBSD Bluetooth (2026-12-22, Reported)
S11: the Foundation's task is open and unassigned. Li-Wen Hsu reported in
September 2026 testing fixes for connection timeouts, with security and
kernel panic work to follow. S10 calls SSP the largest gap and suggests
adding it to `hcsecd`.

#### K24. FreeBSD's rules on AI-generated changes (2026-12-22, Read)
S12: pull requests are not for changes "generated by AI tools without
substantial human review and validation", and automated accounts must not
submit them. A project-wide policy was reported to be in preparation.

#### K25. Any local user can scan for LE devices (2026-12-22, Read)
Unprivileged raw HCI sockets may send LE Set Scan Parameters and LE Set Scan
Enable (`sys/netgraph/bluetooth/socket/ng_btsocket_hci_raw.c:877-880`), so
D5 does not stop a user from scanning without `bluetoothd`.

#### K26. Licences of the Bluetooth source files (2026-12-22, Read)
In S1, 163 C, header, lex and yacc files under `sys/netgraph/bluetooth`,
`usr.sbin/bluetooth`, `usr.bin/bluetooth`, `lib/libbluetooth` and
`lib/libsdp`. 156 have the SPDX tag BSD-2-Clause. The other seven, six in
`ath3kfw` and `hccontrol/le.c`, carry the two-clause BSD text without a tag.
None mentions the GPL.

#### K27. Requests for new LE timing are accepted but not applied (2026-12-22, Read)
A Peripheral may ask for other connection parameters (Core, Vol 3 Part A,
§4.20), which the Central applies with LE Connection Update (Vol 4 Part E,
§7.8.18). Stock FreeBSD answers "accepted" and does nothing
(`sys/netgraph/bluetooth/l2cap/ng_l2cap_evnt.c:360-365`). T4 shows a mouse
asking.

#### K28. What `hidbus` expects of a transport (2026-12-22, Read)
- The methods and their meaning are in `sys/dev/hid/hid_if.m`; any may sleep.
- Reports are truncated at 1024 bytes (`HID_RSIZE_MAX`,
  `sys/dev/hid/hidbus.c:52`). Names and serial numbers have 80 bytes
  (`struct hid_device_info`, `sys/dev/hid/hid.h`).
- `intr_setup` is called with a NULL callback to ask for polling
  (`hidbus_write_ivar()`), which must not replace the real one.
- Data starts with the report ID byte when IDs are used: `hkbd_set_leds()`,
  `hmt_attach()`, `hconf_set_feature_control()`.
- `hidraw_intr()` copies `len` bytes into a slot of `rdsize` bytes without
  comparing them, so the transport must enforce the limit.
- A driver may replace the descriptor (`hid_set_report_descr()`), which sets
  up the transport again with new sizes.

#### K29. How `usbhid` handles requests (2026-12-22, Read)
`usbhid_sync_xfer()` in `sys/dev/usb/input/usbhid.c` runs one request per
transfer at a time, others waiting, and gives up after
`USB_DEFAULT_TIMEOUT`, 5000 ms (`sys/dev/usb/usbdi.h:88`), with `ETIMEDOUT`.

#### K30. Attaching HID drivers (2026-12-22, Read)
- `hmt_attach()` makes up to three `get_report` calls and then sets the input
  mode, so a transport must be able to answer during attach.
- `hms_attach()` and `hkbd_attach()` ignore a failed `set_protocol`, and
  `hkbd_attach()` a failed `set_idle`.
- `device_detach()` returns `EBUSY` for a device still attaching
  (`sys/kern/subr_bus.c`).

#### K31. Suspend, and error numbers (2026-12-22, Read)
ACPI suspend calls `stop_all_proc()` before `DEVICE_SUSPEND()` and
`resume_all_proc()` after `DEVICE_RESUME()` (`sys/dev/acpica/acpi.c`: `main`
3768, 3806, 3865, 3900; 15.1 3394, 3432, 3527, 3555). Kernel-only error
values are negative, and `ELAST` is the largest real one
(`sys/sys/errno.h:184-190`). `autofs` answers an unknown request ID with
`ESRCH` (`autofs_ioctl_done()`, `sys/fs/autofs/autofs.c`).

#### K32. HID over GATT: services, IDs and procedures (2026-12-22, Read)
- A device may have several HID Services (HIDS §2.5.1), each with one Report
  Map (§2.6) of at most 512 octets (§2.6.1). Report IDs must be unique across
  them only when HID ISO is supported (HOGP §3.1.6).
- The host adds the report ID to data received and removes it from data sent
  (HOGP §4.8.1).
- Which GATT procedure serves which report operation: HIDS table 2.5.
- An ATT transaction times out after 30 seconds (Core, Vol 3 Part F).

#### K33. The HID layer in 15.1 and `main` (2026-12-22, Read)
`hid_if.m`, `hidbus.c`, `hidraw.c`, `hms.c`, `hconf.c` and `usbhid.c` are the
same in both. `main` raises two parser limits and corrects the position of
fields after a truncated item count (`sys/dev/hid/hid.c`).

#### K34. Who issued a vendor number (2026-12-22, Read)
- The PnP ID holds a vendor ID source, vendor ID, product ID and product
  version, in that order (DIS §3.9). Source 1 is the Bluetooth SIG, 2 the USB
  Implementers Forum; other values are reserved (table 3.2).
- At most one Device Information Service is primary, and it describes the
  device itself. Secondary ones belong to the service including them (§2).
- The host reads the PnP ID on first connecting and may cache it (HOGP §4.16).
- FreeBSD's `struct hid_device_info` has no field for the source. Its HID
  drivers list USB vendor numbers and mostly match the bus as well, as do its
  quirks (`hid_test_quirk` code in `sys/dev/hid/hidquirk.c`), so entries for
  `BUS_USB` do not match a Bluetooth device.

#### K35. How `blued` is built (2026-12-22, Read)
A Classic-only daemon for FreeBSD 13.2, in C++, last changed in June 2023.
- Three Casper services: L2CAP connect and listen, SDP, and `vkbd`/`uinput`
  (`lib/src/cap_*.cpp`). It opens the raw HCI socket first, then changes user
  and enters capability mode (`daemon/src/main.cpp`).
- Its L2CAP service takes any PSM, and its connect waits. Its SDP service
  runs `libsdp`, so replies from the radio are parsed outside the sandbox.
  It changes user and group but does not clear supplementary groups.
- SSP on `master`: IO Capability Request is answered with "no input, no
  output", and User Confirmation is accepted while pairing without asking.
  The number is not shown to a client. The branch adds refusals when not
  pairing, waits for Simple Pairing Complete, and saves the key when it
  arrives, noting that this can be after pairing completes.
- A PIN request is answered whether or not pairing was started
  (`lib/src/btdevice.cpp`, `process_state()`).

#### K36. Casper services and libnv (2026-12-22, Read)
- Getting a missing nvlist element aborts the program (`nv(9)`); check with
  `nvlist_exists_*` or use `dnv(9)`.
- libcasper waits for each command to return before the next
  (`service_message()`, `lib/libcasper/libcasper/service.c`).
- `syslogd` and `rtsold` register their services with no limit function.

#### K37. Raw HCI sockets see every event (2026-12-22, Read)
`ng_hci` copies each packet to raw sockets before processing it
(`ng_hci_mtap()`, called at `sys/netgraph/bluetooth/hci/ng_hci_main.c:765`).
An event it does not know, such as User Confirmation Request, is dropped by
the kernel with `EINVAL` but still reaches a program. This narrows K3: a
daemon can do SSP on the stock kernel, and that kernel change is tidying.

#### K38. Groups must be cleared before the sandbox (2026-12-22, Read)
`setgroups(2)` is not permitted in capability mode; `dhclient` calls it just
before entering (`sbin/dhclient/dhclient.c:557-561`).

#### K39. A connect without a source address picks an adapter itself (2026-12-22, Read)
`ng_btsocket_l2cap_connect()` uses the first route that fits when the socket
is not bound (`sys/netgraph/bluetooth/socket/ng_btsocket_l2cap.c`).

#### K40. How stock FreeBSD builds an adapter's graph (2026-12-22, Read)
`libexec/rc/rc.d/bluetooth`, `bluetooth_setup_stack()`: `ubtN` `hook` to
`ubtNhci` `drv`; `ubtNhci` `acl` to `ubtNl2cap` `hci`; then `raw`, `ctl` and
`l2c` to `btsock_hci_raw`, `btsock_l2c_raw` and `btsock_l2c`. HCI set-up
commands follow. The script is the same file in 15.1.

#### K41. An unbound raw HCI socket receives from every adapter (2026-12-22, Read)
`ng_btsocket_hci_raw_data_input()` compares node names only for bound sockets
(`sys/netgraph/bluetooth/socket/ng_btsocket_hci_raw.c`).

#### K42. L2CAP sockets: options and binding (2026-12-22, Read)
In `sys/netgraph/bluetooth/socket/ng_btsocket_l2cap.c`:
- Options, including `SO_L2CAP_ENCRYPTED` and the MTU, can be set only in the
  closed state; otherwise `EACCES` (`ng_btsocket_l2cap_ctloutput()`).
- Binding a PSM fails with `EADDRINUSE` if any socket with the same source
  address has it, in whatever state (`ng_btsocket_l2cap_bind()`).

#### K43. L2CAP routes appear once the address is known (2026-12-22, Read)
A route is added on `NGM_L2CAP_NODE_HOOK_INFO` with a non-zero address
(`ng_btsocket_l2cap_default_msg_input()`); without one, connect returns
`EHOSTUNREACH` (same file as K42).

#### K44. Accepted sockets inherit Capsicum rights (2026-12-22, Read)
`kern_accept4()` copies the listening descriptor's rights
(`sys/kern/uipc_syscalls.c`). `accept(2)`, `listen(2)` and `setuid(2)` are
allowed in capability mode; `bind(2)`, `connect(2)`, `open(2)` and
`setgroups(2)` are not (`sys/kern/syscalls.master`).

#### K45. `sdpd` lets only root change its records (2026-12-22, Read)
It takes the peer's user from `getpeereid(3)` at accept
(`usr.sbin/bluetooth/sdpd/server.c:353-363`) and checks it when registering,
updating or changing a service's state (`srr.c:72`, `sur.c:64`, `scr.c:64`).
A record can be changed only over the connection that registered it
(`scr.c`, `provider->fd != fd`).

#### K46. `SOCK_SEQPACKET` records can arrive in pieces (2026-12-22, Read)
Local seqpacket sockets share the stream code in `sys/kern/uipc_usrreq.c`.
`uipc_sosend_stream_or_seqpacket()` splits a message when space is short, and
a non-blocking send then stops part-way;
`uipc_soreceive_stream_or_seqpacket()` returns what is there and sets
`MSG_EOR` only at the end of the record (also `recv(2)`). Descriptors sent to
a receiver that gives no control buffer are freed (`unp_externalize()`). The
same in 15.1.

#### K47. Which 16 groups are passed on (2026-12-22, Read)
The effective group, then the supplementary groups in ascending order
(`cru2x()` and `groups_normalize()`, `sys/kern/kern_prot.c`). The
same in 15.1.

#### K48. An attribute value is at most 512 bytes (2026-12-22, Read)
Core, Vol 3 Part F, §3.2.9.

#### K49. LE pairing fails after 30 seconds of silence (2026-12-22, Read)
The Security Manager Timer; afterwards a new link is needed to try again
(Core, Vol 3 Part H, §3.4).

#### K50. Only root can read raw keyboard data (2026-12-22, Read)
Mode 0600, owner root: `hidraw` (`sys/dev/hid/hidraw.c:234-236`), evdev by
default (`sys/dev/evdev/evdev.c:101-103`), keyboards
(`sys/dev/kbd/kbd.c:461-462`). ACL data on a raw HCI socket needs privilege
(`ng_btsocket_hci_raw_filter()`). `hidraw` adds itself to every `hidbus`
(`hidraw_identify()`), so it should work above `bthid` too; not tested.

#### K51. How FreeBSD names source files (2026-12-23, Read)
Kernel Bluetooth files carry a prefix (`sys/netgraph/bluetooth/*/ng_*.c`).
Programs mostly do not: `bthidd`, `sdpd`, `btpand`, `hccontrol`, `iscsid` and
`dhclient` use plain names such as `client.c`. Some group related files, as
`bhyve` does with `pci_*.c` and `syslogd` with `syslogd_cap*.c`.
`libbluetooth` functions start with `bt_` (`lib/libbluetooth/hci.c`).

#### K52. One-time kernel boot and debug kernels on 15.1 (2026-12-23, Read)
FreeBSD `releng/15.1`. On UFS, `nextboot` writes `nextboot_enable="YES"` to
`/boot/nextboot.conf` (`sbin/reboot/reboot.c`, `write_nextboot()`). The loader
reads it and rewrites it as `"NO"` before loading the kernel, and ignores any
error in doing so (`stand/lua/config.lua`). It then puts the chosen kernel's
directory first in `module_path` (`config.loadKernel()`). The boot menu finds
kernel directories by itself (`kernels_autodetect`,
`stand/defaults/loader.conf`). `dumpdev` is `NO` by default, though the
installer offers to turn it on (`libexec/rc/rc.conf`,
`usr.sbin/bsdinstall/scripts/services`). `GENERIC-DEBUG` adds `WITNESS` and
`INVARIANTS` (`sys/amd64/conf/GENERIC-DEBUG`, `sys/conf/std.debug`).

#### K53. What `fbsd-ble`'s LE code does not do yet (2026-12-23, Read)
S2, about the code we take from it. `hogp.c` uses only the first HID Service's
reports, as its test `two_hid_services` states, and handles no Feature Reports.
`btsm.c` offers "display only", so it shows a code to keyboards and otherwise
pairs without one, with no step at which the user could agree
(`got_response()`). It acts only as the connecting side. `gatt.c` passes every
notification to a single receiver. The fix that allows one socket per fixed
channel and device is only on the branch `claude/quirky-maxwell-l69d71`, at
`7528046e150e27161cf808fcb85873c179d9a3fc`.

#### K54. What the Database Hash leaves out (2026-12-23, Read)
S3 (Core v7.0), Vol 3, Part G, 7.3.1: the hash covers the declarations of
services and characteristics, and the handle and type of some descriptors.
Every other attribute is ignored. That leaves out the value of the HID Report
Map and the Report Reference descriptors, so an equal hash does not prove that
a HID device still speaks the same way. Part G, 2.5.2: with a bond, the cache
is valid across connections; without one, it needs the hash checked on each
connection.

#### K55. Replacing a file safely in the sandbox (2026-12-23, Read)
FreeBSD `releng/15.1`. `rename(2)` guarantees that an existing target name
always refers to a file, even across a crash (`lib/libsys/rename.2`).
`openat`, `renameat`, `unlinkat`, `mkdirat` and `fsync` are allowed in
capability mode (`sys/kern/syscalls.master`). `renameat` needs `CAP_UNLINKAT`
on the target directory as well when it replaces a file (`rights(4)`).

#### K56. Classic links: encryption and addresses (2026-12-23, Read)
S1, `ng_btsocket_l2cap.c`: `SO_L2CAP_ENCRYPTED` holds a connection back only
for ATT and SMP (`ng_btsocket_l2cap_process_l2ca_con_req_rsp()`). For a Classic
PSM it has no such effect, and an accepted socket does not inherit it
(`ng_btsocket_l2cap_process_l2ca_con_ind()`). Narrows K4. S3, Vol 4, Part E
(Read BD_ADDR): on an adapter with both transports, the public address is the
same as the Classic one. HCI requests for a link key or PIN name the device by
address, not by link.

#### K57. Encryption Change for an unknown link (2026-12-23, Read)
S1, `ng_hci_evnt.c`, `encryption_change()`: if no link matches, `con` is NULL,
yet the function goes on to read `con->encryption_mode`, which would crash the
kernel. The same in `releng/15.1`, and in S2. Not tried, and it is not known
whether an adapter ever sends this.

#### K58. The control calls for LE auto-connect (2026-12-23, Read)
S2, `include/ng_btsocket.h`: `SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT` and
`SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT` turn the kernel's auto-connect on and
off. They are code from S2 that this project takes over, and are not in S1. A
sandboxed descriptor refuses any ioctl that is not on its list, so the list in
`docs/casper.md` has to name them.

#### K59. Licences of the files imported for task 2 (2026-12-23, Read)
S1: 58 files under `sys/netgraph/bluetooth` (48),
`sys/modules/netgraph/bluetooth` (8) and `share/man/man4/ng_hci.4` and
`ng_btsocket.4`. 45 carry the SPDX tag BSD-2-Clause. The two manual pages
carry the two-clause BSD text without a tag. Eleven carry no licence
notice: the eight module Makefiles, of 1 to 17 lines, and three `TODO`
notes in `hci/`, `l2cap/` and `socket/`. Their `$Id$` lines name the
same author as the rest of the stack. None of the 58 mentions the GPL.

#### K60. What `/usr/src` on the laptop is (2026-12-23, Read)
`uname -v` names the running kernel's source as
`releng/15.1-n283714-3eb35a58c777`, which is S1a. `/usr/src` has git records
for `stable/15` at `06c2e9b7685b`, 2025-12-03, with many files shown as
changed, so its records do not describe its contents. Compared with S1a,
`/usr/src/sys` and `/usr/src/share/mk` hold the same files with the same
contents, except `sys/netgraph/bluetooth/drivers/ubt/ng_ubt_intel.c` (the
AX201 fix) and 16 directories that S1a does not have, such as `sys/dev/aq`
and `sys/modules/ntsync`. So in the kernel source, `fbsd-ble`'s only change
there is the AX201 fix; its other kernel changes are in `/boot/kernel` only.

#### K65. How ioctl numbers are made, and who uses group 'B' (2026-12-23, Read)
S1 and S1a. An ioctl number holds a direction, a parameter length, an 8-bit
command group and an 8-bit command (`sys/sys/ioccom.h`). That header, the
manual pages of sections 2, 4 and 9, and `devfs` give no rule for choosing
a group, and several drivers share one, such as `'U'` for USB and `hidraw`
(`sys/dev/hid/hidraw.h:78-82`). An ioctl reaches only the driver behind the
descriptor it is made on: `kern_ioctl()` looks the descriptor up with
`fget()` (`sys/kern/sys_generic.c:842`; S1a `:774`). Group `'B'` is used by
the packet filter, numbers 102 to 134 (`sys/net/bpf.h`), the ACPI battery,
1, 3, 16 and 17 (`sys/dev/acpica/acpiio.h:193-199`), and `mpi3mr`, 1 and 2
(`sys/dev/mpi3mr/mpi3mr_app.h`). FreeBSD's Bluetooth sockets use `'b'`, 28
times in `sys/netgraph/bluetooth/include`. Found by searching headers for
`_IO*('B'`, so a group given through a macro could have been missed.

#### K66. What a device driver receives and how it unloads (2026-12-23, Read)
S1, with the same code in S1a.
- `FIONBIO` and `FIOASYNC` (group `'f'`, `sys/sys/filio.h:47-48`) are passed
  on to the driver's `d_ioctl`: `devfs` answers only `FIODTYPE` and
  `FIODGNAME` itself (`sys/fs/devfs/devfs_vnops.c:970-987`). `fcntl(F_SETFL)`
  sends `FIONBIO` when `O_NONBLOCK` changes and `FIOASYNC` when `O_ASYNC`
  changes, and fails if the driver refuses (`sys/kern/kern_descrip.c:665-676`).
  `hidraw` and `evdev` return 0 for `FIONBIO` (`sys/dev/hid/hidraw.c:620`,
  `sys/dev/evdev/cdev.c:437`).
- `devfs_set_cdevpriv(9)`: the destructor runs on the last close of a
  descriptor, and also if `d_open` fails after the data was set.
- `destroy_dev()` waits until no thread is inside the driver, then runs the
  destructors of descriptors still open (`sys/kern/kern_conf.c:1148-1167`).
  It must not be called from a destructor (`make_dev(9)`), whose EXAMPLES
  section also shows the `make_dev_args` idiom used in `bthid.c`.
- `kldunload` sends `MOD_QUIESCE`, then `MOD_UNLOAD`. With `-f`, an error
  from `MOD_QUIESCE` is ignored, but one from `MOD_UNLOAD` still stops the
  unload (`sys/kern/kern_linker.c:759-786`; `sys/kern/kern_module.c:240-250`).
- `sys/dev/evdev/uinput.c` (BSD-2-Clause, Klama and Kondratyev) was read as
  an example of one instance per open. No code was taken from it.

#### K69. `freebsd-bthid`'s licence, as its repository shows it (2026-12-23, Read)
GitHub's API, read on 2026-12-23: the repository is a fork of
`freebsd/freebsd-src`, described as "Repo for gsoc 2026 bthid project", with
branches `main`, `gsoc`, `bthidd_mod` and `final_patch`. Its only licence
file is FreeBSD's `COPYRIGHT`, which GitHub reports as "Other". On
`final_patch`, `bthid.[ch]` and `bthidbus.[ch]` begin with `#include` or
`#ifndef`, with no licence text, and neither do the patch prepared for
FreeBSD nor the commit titles. Only the first lines of each file and the
commit titles were read, to check the licence. The code was not. Its
commit titles show a design in which `bthidd` passes its socket
descriptors to the kernel, which reads reports from them. Its four files
add about 525 lines. Nothing of it is in S1. This confirms K9: X3 stands
unless the author adds a licence.

#### K70. How a program-made device can sit in the device tree (2026-12-23, Read)
S1, with the same code in S1a unless a line is given.
- `nvmf` adds a device under `root` from an ioctl on its control device,
  under `bus_topo_lock()`, with the nvlist as ivars
  (`sys/dev/nvmf/host/nvmf_ctldev.c:21-48`, BSD-2-Clause, Chelsio), and
  registers its driver on `root` (`sys/dev/nvmf/host/nvmf.c:1304`). It
  copies in and unpacks the nvlist with `nvlist_unpack(..., 0)`
  (`sys/dev/nvmf/nvmf_transport.c:271-291`). Only `nexus` and `nvmf`
  register on `root`. `cryptosoft`, `aesni` and `ossl` sit under `nexus`,
  added once at load. `nexus` is a separate file for each architecture, and
  `root_bus` one for all (`sys/kern/subr_bus.c:5222`).
- `hidbus` takes a `struct hid_device_info` as ivars and asks for
  `rdescsize` bytes of descriptor with `get_rdesc`
  (`sys/dev/hid/hidbus.c:341-381`). `hidbus_driver` is not static
  (`hidbus.c:951`), and each parent registers it with `DRIVER_MODULE`
  (`:959-962`). `usbhid` adds `hidbus` and calls `bus_attach_children()`
  (`sys/dev/usb/input/usbhid.c:817-850`). `hvhid` (BSD-2-Clause, Microsoft
  and Yuri) is a transport fed by messages: its `intr_setup` ignores a NULL
  callback and sets `rdsize` from `isize`, and it has no output or request
  methods (`sys/dev/hyperv/input/hv_hid.c:474-563`). Struct
  `hid_rdesc_info` holds the four maximum sizes (`sys/dev/hid/hid.h:298-312`).
  `BUS_BLUETOOTH` is `0x05` (`sys/dev/evdev/input.h:126`).
- `HID_MOUSE_BOOTPROTO_DESCR()` in `sys/dev/hid/hidrdesc.h:307`
  (BSD-2-Clause) is the descriptor `hms` uses for boot-protocol mice
  (`sys/dev/hid/hms.c:51`).
- `devctl detach` and `devctl delete` both end in the driver's detach
  method, and stop if it fails (`sys/kern/subr_bus.c:5817-5828, 5998-6013`).
  `bus_generic_detach()` detaches and deletes the children
  (`subr_bus.c:3534`; S1a `:3521`).
- `bus_topo_lock()` is Giant (`subr_bus.c:427`), which a sleeping thread
  gives up (`sys/kern/kern_synch.c:186, 261`).
- On unload, `driver_module_handler()` removes the driver before calling the
  module's own handler (`subr_bus.c:5282`; S1a `:5269`). A file's modules
  are unloaded in the reverse order of loading
  (`sys/kern/kern_module.c:134`).
- libnv is in every kernel (`sys/conf/files:627-630`). `nvlist_unpack()`
  fails if the packed list's flags differ from those asked for, and on a
  duplicate name unless `NV_FLAG_NO_UNIQUE` is set
  (`sys/contrib/libnv/nvlist.c:1121, 1213, 1656-1661`).
- `taskqueue_free()` waits for the queue's tasks and threads, which run in
  the kernel's own code. A thread from `kthread_add()` runs the module's
  code until it exits (`kthread(9)`).

#### K73. How input reaches HID drivers, and how to watch it (2026-12-23, Read)
S1, with the same code in S1a.
- A transport calls the `hid_intr_t` it got from `intr_setup` with one report
  (`sys/dev/hid/hid.h:314`). `hidbus_intr()` passes it to every active
  driver, taking each driver's mutex in turn (`sys/dev/hid/hidbus.c:559`).
  `hvhid` calls it with its own mutex held (`sys/dev/hyperv/input/hv_hid.c:
  318`). `hidbus_intr_start()` and `hidbus_intr_stop()` release the driver's
  mutex before calling the transport, holding only an `sx` lock, so the
  transport's lock is only ever taken before a driver's.
- `isize` is `hid_report_size_max()` of the input reports, which adds a byte
  for the report ID when IDs are used and returns whole bytes
  (`sys/dev/hid/hid.c:619-667`). `hidbus` caps it at 1024. `hidraw_intr()`
  copies `len` bytes into a slot of `rdsize` bytes without comparing them
  (`sys/dev/hid/hidraw.c:280`; K28).
- A method a transport does not provide returns `ENXIO`
  (`kobj_error_method()`, `sys/kern/subr_kobj.c:91`). `hkbd` sets its LEDs
  through `hid_write` while attaching and ignores the error
  (`sys/dev/hid/hkbd.c`, `KDSETLED` in `hkbd_attach()`), and ignores failed
  `set_protocol` and `set_idle`.
- `HID_KBD_BOOTPROTO_DESCR()` (`sys/dev/hid/hidrdesc.h:336`): the first input
  byte holds usages 0xE0 to 0xE7, one bit each, then a constant byte and six
  key codes. `hkbd.c:2059` names 0xE1 Left Shift, and evdev maps it to
  `KEY_LEFTSHIFT` (`sys/dev/evdev/evdev_utils.c:44`, entry 225). The mouse
  descriptor's report is three buttons padded to a byte, then X and Y as
  signed bytes (`hidrdesc.h:307`).
- `EVIOCGRAB` gives one evdev client all of a device's events
  (`sys/dev/evdev/cdev.c:542`, `sys/dev/evdev/evdev.c:884, 1089`). While
  its evdev device is grabbed, `hkbd` does not pass keys to the keyboard
  system (`hkbd.c:409, 562`). It pushes evdev events only if
  `kern.evdev.rcpt_mask` has `EVDEV_RCPT_HW_KBD` (8,
  `sys/dev/evdev/evdev.h:55`). On the laptop it is 12, which has it.

#### K76. How LED requests reach a transport, and how drivers wake readers (2026-12-23, Read)
S1, with the same code in S1a.
- `hkbd_set_leds()` builds the LED output report and calls `hid_write()` with
  the console lock (Giant) released (`sys/dev/hid/hkbd.c`, `SYSCONS_UNLOCK()`
  before `hid_write`). `hid_write()` calls the parent's `write` method
  (`sys/dev/hid/hid.c:1072`), and `hidbus_write()` passes it to the
  transport's `write` unless the device has the `HQ_NOWRITE` quirk
  (`sys/dev/hid/hidbus.c:758`). The method is `write(dev, child, data,
  len)` (`sys/dev/hid/hid_if.m:120`).
- `hkbd` sets its LEDs once while attaching (`KDSETLED` in `hkbd_attach()`,
  `hkbd.c:1065`). A failed `KDSETLED` returns before the new state is stored
  (`hkbd.c:1682-1694`). Caps Lock is usage 2 of the LED page
  (`hkbd.c:953`); the boot keyboard's output report is Num, Caps and Scroll
  Lock, one bit each, padded to a byte, without an ID
  (`sys/dev/hid/hidrdesc.h:352`).
- Every keyboard that registers joins `kbdmux` (`kbd_register()`,
  `sys/dev/kbd/kbd.c:202-231`), which puts it in raw mode
  (`sys/dev/kbdmux/kbdmux.c:1020`) and sends `KDSETLED` to all its members
  (`kbdmux.c:1143`). `hkbd` swaps the Caps Lock LED for AltGr only in
  translated mode (`hkbd.c:1673`).
- Writing an `EV_LED` event to an evdev device calls the driver's
  `ev_event` method with no evdev lock held (`sys/dev/evdev/cdev.c`,
  `evdev_write()`; `sys/dev/evdev/evdev.c:1004`). `hkbd_ev_event()` takes
  Giant and calls `kbd_ev_event()`, which sends `KDSETLED` when the state
  changes (`sys/dev/kbd/kbd.c:1475-1495`). `LED_CAPSL` is 1
  (`input-event-codes.h:859`).
- `poll` and `kqueue` in drivers that queue records for a program:
  `hidraw` (`sys/dev/hid/hidraw.c:947, 973, 1026`, BSD-2-Clause) and
  `uinput` (`sys/dev/evdev/uinput.c:375, 404`, BSD two-clause text). A
  `selinfo` whose knlist uses the driver's mutex; `selrecord` when nothing
  waits; on a new record `wakeup`, `selwakeuppri` and `KNOTE_LOCKED`; on
  teardown `knlist_clear`, `seldrain`, `knlist_destroy`. `struct filterops`
  has `f_copy`, set to `knote_triv_copy` in both 15.1 and `main`
  (`sys/sys/event.h:289` in S1a). evdev sets `kn_data` to the bytes waiting
  (`sys/dev/evdev/cdev.c:376`).

#### K79. How HID drivers ask a device questions, and how a touchpad is described (2026-12-24, Read)
S1, with the same code in S1a.
- `get_report(dev, child, data, maxlen, actlen, type, id)` and
  `set_report(dev, child, data, len, type, id)` (`sys/dev/hid/hid_if.m:135,
  151`); `hidbus` passes them straight to the transport
  (`sys/dev/hid/hidbus.c`). `usbhid` lets one request run at a time, waits
  with a timeout of `USB_DEFAULT_TIMEOUT`, and sets `actlen` to `maxlen`
  (`sys/dev/usb/input/usbhid.c:478-605`). Mice and keyboards never ask:
  `hms` and `hkbd` call neither. Drivers that do: `hmt`, `hconf`,
  `bcm5974`, `ietp`, `hpen`, `ps4dshock`, `ps5dsense`, `xb360gp`, `u2f`.
- `hmt` attaches to a Digitizer Touch Pad or Touch Screen collection that
  has a Contact Count Maximum feature, a finger collection with Tip
  Switch, X, Y and Contact Identifier, a contact count or one finger, and
  for a touchpad a button (`hmt_hid_parse()`, `sys/dev/hid/hmt.c:655-860`;
  the required usages at `hmt.c:103`). It takes the contact maximum from
  the descriptor's Logical Maximum (`hmt.c:707`). While attaching it asks
  `GET` of the Contact Count Maximum and Button Type feature reports, and
  keeps the descriptor's values when they fail (`hmt.c:321-358`), then has
  `hconf` `SET` the Input Mode to 3, multitouch touchpad
  (`hmt_set_input_mode()`, `hmt.c:865`; `sys/dev/hid/hconf.h:34`;
  `hconf_set_feature_control()` in `sys/dev/hid/hconf.c`). The report sent
  starts with its ID. Its evdev device gets `ABS_MT_SLOT` 0 to contacts - 1
  (`hmt.c:430`). `hconf` attaches to any Device Configuration collection
  and uses the controls it finds (`hconf.c:131, 209-225`). Both are loaded
  on the laptop, for its own touchpad.
- The item bytes of a report descriptor, as FreeBSD reads them
  (`hid_get_item()`, `sys/dev/hid/hid.c:239`): a prefix of tag << 4 |
  type << 2 | size, size 3 meaning 4 bytes; type 0 Main (tags 8 Input, 9
  Output, 10 Collection, 11 Feature, 12 End Collection), 1 Global (0 Usage
  Page, 1 and 2 Logical Minimum and Maximum, 7 Report Size, 8 Report ID, 9
  Report Count), 2 Local (0 Usage, 1 and 2 Usage Minimum and Maximum). The
  usage numbers are in `sys/dev/hid/hid.h:35-164`; collections Application
  1 and Physical 0 appear in `sys/dev/hid/hidrdesc.h`; data flags
  `HIO_CONST` 1, `HIO_VARIABLE` 2, `HIO_RELATIVE` 4 (`hid.h:185`).
- Sleeping with Giant held gives it up, and on waking takes Giant back
  before the interlock (`_sleep()`, `sys/kern/kern_synch.c`; `DROP_GIANT`
  and `PICKUP_GIANT`, `sys/sys/mutex.h:543-561`). So a driver that holds the
  bus topology lock may sleep on a transport's mutex, as with `usbhid`.
- `ELAST` is 97 in 15.1 (`sys/sys/errno.h:184` in S1a).

#### K82. Suspend, resume and release reports in FreeBSD's HID drivers (2026-12-24, Read)
S1, with the same code in S1a.
- `device_suspend` and `device_resume` default to doing nothing
  (`null_suspend`, `null_resume`; `sys/kern/device_if.m:289, 311`), so a
  transport that does not provide them never passes suspend to `hidbus`,
  which uses `bus_generic_suspend` and `bus_generic_resume`
  (`sys/dev/hid/hidbus.c:923`). On resume `hconf` sets again every control
  not at its default, such as the input mode (`hconf_resume()`,
  `sys/dev/hid/hconf.c`), and `hkbd` clears its key state (`hkbd_resume()`,
  `sys/dev/hid/hkbd.c`).
- `devctl suspend` and `devctl resume` call `BUS_SUSPEND_CHILD` and
  `BUS_RESUME_CHILD` of the parent, by default `DEVICE_SUSPEND` and
  `DEVICE_RESUME` of that device alone (`sys/kern/subr_bus.c:3606-3634,
  5880-5900`; `sys/kern/bus_if.m:839, 850`). `libdevctl` offers
  `devctl_suspend()` and `devctl_resume()` (`/usr/include/devctl.h:36`).
  Unlike ACPI suspend (K31), this does not stop programs.
- `hgame` attaches to Joystick and Game Pad collections (`hgame_devs`,
  `sys/dev/hid/hgame.c:77`; BSD-2-Clause) and maps X to `ABS_X` and the hat
  switch through a callback that turns 0 to 7 into directions and any
  larger value into the centre (`hgame_hat_switch_cb()`, `hgame.c:85-105`).
  `hidmap` passes a callback the raw value, in range or not, and leaves a
  variable with a null state unchanged when its value is out of range
  (`sys/dev/hid/hidmap.c:225-262`). `HIO_NULLSTATE` is 0x40
  (`sys/dev/hid/hid.h:191`). `hgame.ko` is on the laptop but not loaded.
- `HUG_GAME_PAD` 5, `HUG_HAT_SWITCH` 0x39 (`hid.h:73, 87`). Evdev:
  `BTN_LEFT` 0x110, `BTN_TRIGGER` 0x120, `ABS_X` 0, `ABS_HAT0X` 0x10,
  `KEY_F13` 183 (`input-event-codes.h:254-787`); evdev maps HID usage 0x68
  to `KEY_F13` (`sys/dev/evdev/evdev_utils.c:44`, entry 104).

#### K85. How `hidraw` reaches a device (2026-12-24, Read)
S1, with the same code in S1a. `hidraw` adds a child of its own to every
`hidbus` (`hidraw_identify()`, `sys/dev/hid/hidraw.c:189`), with the
`hidbus`'s unit number and an index of 0xFF (`hidraw.c:77`), and attaches
only to that (`hidraw_probe()`). Its `HIDIOCGFEATURE` takes the report ID
from the first byte of the buffer and, when it is 0, asks for the rest
(`hidraw.c:903-930`); it does not serialise requests, so two threads can
ask at once. `hidraw.ko` is on the laptop but not loaded.

#### K95. `fbsd-ble`'s LE crypto files are copied unchanged (2026-12-24, Tested)
Task B1, step 1. `btsm_crypto.c`, `btsm_crypto.h` and
`tests/btsm_crypto_test.c` were taken with `git show` from S2 at `4919de3`
(`freebsd/usr.sbin/bluetooth/hcsecd/`), where they last changed in
`93ec3a0`, and put under `freebsd/usr.sbin/bluetooth/bluetoothd/` with
their names kept. Their git object IDs equal the originals:
`0fc466d1`, `ba7fd249` and `98da7692`. All three carry the same full
BSD-2-Clause notice, "Copyright (c) 2026 The fbsd-ble authors" (rule 3,
checked file by file). Their comments cite only the Core specification,
with no `fbsd-ble` K or D numbers. The section numbers they cite are not
checked yet (`docs/reuse.md`, rule 2). Not built: they have no Makefile
yet, and nothing uses them.

#### K97. `le_crypto` checked against the Core specification (2026-12-24, Read and Tested)
Task B1, step 3, against S3 (checksum matched). Read: the function names
and definitions `e`, `ah`, `c1`, `s1`, AES-CMAC, `f4`, `f5`, `f6`, `g2`,
`h6` and `h7` are Core, Vol 3, Part H, Sections 2.2.1 to 2.2.11, and the
code follows each: byte order (Section 2.2 and 1.2.1), the order of the
inputs, the address type octet of A1 and A2, Counter and Length in `f5`,
IOcap with AuthReq most significant (2.2.8), `ah` and `g2` taking the
least significant 24 and 32 bits. `f5`'s SALT and keyID "btle" (2.2.7),
and the keyIDs and SALTs "tmp1", "tmp2", "lebr" and "brle" (2.4.2.4,
2.4.2.5) are as written there. The public key check follows 2.3.5.6.1
and Vol 2, Part H, Section 7.6. Tested by script and read: all 83 hex
values in the tests occur in 2.2.3, 2.2.4, 2.4.2.5, Appendix D.1 to
D.12 or Vol 2, Part G, Section 7.1.2 (both P-256 data sets), except the
test's p, which equals 7.6's decimal p. The `g2` display example
(0x012eb72a, 838762) is 2.2.9's. Two corrections: the header cited
Section 3.3 for the byte order, which only draws it; 1.2.1 states it.
One difference: 7.6 says private keys "shall be between 1 and r÷2", and
`le_crypto_p256_generate()` took any value from 1 to r - 1 (D67). The
debug key (2.3.5.6.1) and the four sample private keys are within 1 to
r÷2. For B2, not crypto: 2.3.5.6.1 requires pairing to fail if both
public keys have the same X coordinate and neither is the debug key.

#### K99. `fbsd-ble`'s LE pairing files are copied unchanged (2026-12-24, Tested)
Task B2, step 1. `btsm.c`, `btsm.h` and `tests/btsm_test.c` were taken
with `git show` from S2 at `4919de3` (`freebsd/usr.sbin/bluetooth/hcsecd/`),
where they last changed in `ca882fb`, and put under
`freebsd/usr.sbin/bluetooth/bluetoothd/` with their names kept. Their git
object IDs equal the originals: `33dc6b58`, `dab04518` and `905130e8`.
All three carry the full BSD-2-Clause notice of K95, word for word
(rule 3, checked file by file). Their comments cite only the Core
specification, with no `fbsd-ble` K or D numbers. The section numbers
they cite are not checked yet. Not built: no Makefile names them yet.

#### K101. `le_pairing` checked against the Core specification (2026-12-24, Read)
Task B2, step 3, against S3, Vol 3, Part H. As written there: the command
codes (Table 3.3), IO capabilities (Table 3.4), AuthReq bits (Figure 3.3,
Table 3.6), Pairing Failed reasons 0x01 to 0x0B (Table 3.7), the 30 s
timer and when it restarts and stops (3.4), the largest PDU, 65 octets
(Table 3.2), and every command's length (3.5, 3.6). Our Pairing Request
(3.5.1); the checks on the Pairing Response, including reserved values,
key sizes 7 to 16 and no keys we did not ask for (3.5.2, 3.6.1); the key
size rule and masking (2.3.4), with our minimum of 16. The method chosen
for a DisplayOnly initiator that sets MITM (Tables 2.6, 2.7 and 2.8), and
`authenticated` only for Secure Connections Passkey Entry: in v7.0, Table
2.8 marks LE legacy Passkey Entry Unauthenticated. Legacy phase 2: TK
from the passkey (2.3.5.3, its example 019655), the confirm exchange,
refusing a confirm equal to our own, STK = s1(TK, LP_RAND_R, LP_RAND_I)
(2.3.5.5). Secure Connections: a new key pair for each pairing (2.3.6);
the debug key refused with Invalid Parameters and a same-X or invalid
key with DHKey Check Failed (2.3.5.6.1, 3.5.5); the arguments of f4 in
stage 1, Cai = f4(PKax, PKbx, Nai, rai) and Cbi = f4(PKbx, PKax, Nbi,
rbi), 20 rounds (2.3.5.6.2, 2.3.5.6.3, Figure 2.4 read as an image); f5
and f6 in stage 2 (Figure 2.6). Encryption with EDIV and Rand zero
(2.4.4, 2.4.4.1); key distribution order and formats (3.6.1 to 3.6.5);
Pairing Not Supported for a Pairing Request (2.3); a Security Request
ignored while pairing (2.4.6); reserved codes ignored (3.3). Every
section the comments cite says what they claim. Differences:
`LE_PAIRING_DIST_LINK_KEY` was 0x04, where Figure 3.11 puts LinkKey at
bit 3 (0x08) and bit 2 is "Previously used"; nothing used it. Received
reserved reasons were passed on, where Table 3.7 says they should be
treated as 0x08. Reasons 0x0C to 0x10 were not defined. Open: which
passkey bit goes into which round. Figure 2.4 shows ra1 to ra20 without
saying which end ra1 is, and the text does not say; the code takes the
least significant bit first. A wrong order would make every Secure
Connections Passkey Entry fail, not pair insecurely; to be confirmed the
first time a real keyboard pairs. For the daemon (B5): the growing wait
after failed pairings (2.3.6) is not in the engine.

#### K104. `fbsd-ble`'s GATT files are copied unchanged (2026-12-25, Read)
Task B3, step 1. From `fbsd-ble` at `4919de3`,
`freebsd/usr.sbin/bluetooth/bthidd/`: `gatt.c` (1024 lines), `gatt.h`
(151), `tests/gatt_test.c` (876, 18 tests), `tests/simdev.c` (300) and
`tests/simdev.h` (97), the simulated device, which B4 will also use.
Copied under their original names into
`freebsd/usr.sbin/bluetooth/bluetoothd/`. Each file's git object ID
equals the original's (`bb175fa5`, `fc7e34e4`, `5c9a898e`, `77299e00`,
`9ed28213`). All five carry the full BSD-2-Clause notice, "Copyright (c)
2026 The fbsd-ble authors", word for word the same as `btsm.c`'s (K99).
None mentions GPL code. No `fbsd-ble` K or D numbers; `gatt.h` names
`bthidd` and `hcsecd`'s `btsm.c` in its opening comment, to be reworded
when the file is renamed. Not built: no Makefile names them yet.

#### K105. `gatt` builds unchanged in content; the simulated device is renamed (2026-12-25, Tested)
Task B3, step 2, a rename only; splitting out `att.c` is step 2b (D71).
`gatt.c` keeps its name and functions, which already follow roadmap
3.13. The simulated device's shared helpers take its file's name, as
3.13 asks: `add`, `service`, `characteristic`, `end_service`, `sfind`,
`answer`, `is_request`, `sim_reset`, `sim_send` and `run` became
`simdev_add` and so on, with `sfind` becoming `simdev_find`. They were
replaced only where called or declared, since several are common words
in comments. `gatt.h`'s opening comment names `bluetoothd` and
`le_pairing.c` in place of `bthidd` and `hcsecd`'s `btsm.c`. Contributor
line added below each notice; four test lines rewrapped. In
`tests/Makefile` the GATT test builds without OpenSSL, and the OpenSSL
flag and library now go only to the two programs that use them; `ldd`
shows `gatt_test` without `libcrypto`. A token comparison with the step
1 copy, after the same renames, finds only the reworded comment. Built
with `WARNS=6` and `-Werror`: no warnings. `kyua test`: 61 of 61
passed, the 18 GATT tests among them.

#### K106. `att.c` split out of `gatt.c` (2026-12-25, Tested)
Task B3, step 2b (D71). `att.c` and `att.h` (335 and 167 lines) hold the
ATT bearer: the transaction queue with one request outstanding, the 30 s
timer, ATT_MTU and answering the peer's Exchange MTU Request, checking
that a response answers the outstanding request (an Error Response must
be 5 octets and name it), passing notifications and indications on and
confirming indications, ignoring unknown commands, and refusing requests
when nobody serves them. The ATT opcodes and error codes moved there.
`gatt.c` (now 862 lines) keeps the procedures, each a transaction with
three functions (send the next request, take a response, report the
result), what an Error Response means for each procedure, the reply
parsers, and the GAP Service, which `att.c` calls for the peer's other
requests. The code was moved, not rewritten, except for those
connections; the parsers and the GAP Service keep their bodies. The
public `gatt_*` interface is unchanged, and `gatt.h` gives the ATT
values under its old `GATT_*` names, so `gatt_test.c` and the simulated
device are byte for byte as in step 2. One difference, unreachable
today: a procedure that asks for more but has nothing to send now
finishes with success, where the old code left it queued. Built with
`WARNS=6` and `-Werror`: no warnings. `kyua test`: 61 of 61 passed; `nm`
shows the GATT test program using the 13 `att_*` functions.

#### K107. `att` and `gatt` checked against the Core specification (2026-12-25, Read)
Task B3, step 3, against S3. As written there: every ATT opcode (Part F,
Table 3.42) and error code (Table 3.4) the code defines; one request
outstanding (3.3.2); the 30 s transaction timeout and the dead bearer
after it (3.3.3; Part G 4.14); the Error Response format (3.4.1.1); MTU
exchange either way, the same Rx MTU in our request and response, and
the default kept when either value is below 23 (3.4.2.1, 3.4.2.2);
notifications with an invalid handle ignored and indications confirmed
even then (3.4.7.1, 3.4.7.2). Our server: handle 0x0000 for unsupported
and invalid requests, Invalid Handle and Attribute Not Found with the
starting handle, values cut to min(ATT_MTU-4, 253) and min(ATT_MTU-6,
251) (3.3, 3.4.3, 3.4.4). The GATT procedures: Exchange MTU once,
default kept on Request Not Supported (Part G 4.3.1); Discover All
Primary Services, All Characteristics and All Descriptors, their ranges
and end conditions (4.4.1, 4.6.1, 4.7.1); Read and Read Long, ending on
a short part, Attribute Not Long or Invalid Offset (4.8.1, 4.8.3;
Part F 3.4.4.5); writes of at most ATT_MTU-3 (4.9.1, 4.9.3). Property
bits (Part G, Table 3.5), CCC bits (Table 3.11), the 512-octet limit
(Part F 3.2.9), the Base UUID (Part B 2.5.1). The 17 UUIDs used in the
code and tests (0x2800 to 0x2803, 0x2902, 0x2908, 0x1800, 0x1801,
0x2A00, 0x2A01, 0x2A05, 0x1812, 0x180F, 0x2A19, 0x2A4A, 0x2A4B, 0x2A4D)
match S3's Assigned Numbers. Our GAP Service has the two
characteristics a Central needs, Device Name of at most 248 octets and
Appearance (Part C 12, Tables 12.1 and 12.2); our server never changes,
so it has no Service Changed (Part G 7.1). The simulated device's raw
opcodes and error codes match the same tables. Every other section the
comments cite says what they claim. One difference: two comments cited
Part F 3.4 for ignoring unsupported commands and refusing unsupported
requests, which 3.3 states; corrected. Notes: a client must support the
Service Changed indication (Part G, Table 7.1), which is task B3 step
4. If Link Layer privacy is ever used, a Central's GAP Service must also
hold Central Address Resolution (Part C, Table 12.2, C.2). A PDU longer
than ATT_MTU is accepted, not dropped, on purpose. Correction to K106:
after its last two edits the files are `att.c` 336 lines, `att.h` 174
and `gatt.c` 863, not 335, 167 and 862. Rebuilt: no warnings; `kyua
test`: 61 of 61 passed.

#### K109. The Encryption Key Refresh Complete event is defined (2026-12-25, Read; only compiled)
Task A9, commit 1. From S2 `3a6983d`, its change to
`sys/netgraph/bluetooth/include/ng_hci.h` only (the rest of that commit is
`hcsecd`, not taken), applied unchanged with `git apply`: the event code
`NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL` 0x30 and a packed structure of a
1-octet status and a 2-octet connection handle. S1 and our import already
had the same base file (S2's import `6d3225b` equals ours, D48, file for
file under `sys/netgraph/bluetooth` and the two manual pages). Checked
against Core, Vol 4 Part E, §7.7.39: version 1 of the event is 0x30 with
Status (1 octet) and Connection_Handle (2 octets, 12 bits meaningful).
Version 2 (0x5B, with MIC_Length and two key schedule fields) is not
defined; a controller sends it only if the host turns it on in the event
mask. No code uses the definition yet. `tools/build-modules.sh`: all
modules built, no warnings. Nothing loaded.

#### K110. Initial LE connection timing in the specification (2026-12-25, Read)
Core, Vol 3 Part C, §9.3.12.2: on connecting, a Central should use
TGAP(initial_conn_interval) with Peripheral latency 0, until it has
nothing more to do or the Peripheral asks for other timing; Appendix A
recommends 30 ms to 50 ms for it on the LE 1M PHY (90 ms to 150 ms on
the Coded PHY). The supervision timeout has no recommended value: Core,
Vol 4 Part E, §7.8.12 allows 100 ms to 32 s and requires it to be longer
than (1 + latency) × Connection_Interval_Max × 2. HOGP v1.2, Table 7.4
(for its SCI feature) uses (1 + latency) × Subrate max × interval max × 2,
with Subrate max 4. S1 opens LE connections at 18.75 ms (0x000f) with a
32 s timeout (0x0c80); S2 changed that to 7.5 ms to 15 ms and 2 s, HOGP's
Default mode (S2 `a3f0465`).

#### K111. LE auto-connect and one LE initiation at a time (2026-12-25, Read; only compiled)
Task A9, commit 2. From S2, the kernel parts of `7011654` and `bcb7778`
together (reuse.md section 1), applied unchanged with `git apply`; their
`hcsecd` and `bthidd` parts are not taken. Also from S2 `43cc92c`, the
parts of `ng_hci.4` and `ng_btsocket.4` that describe auto-connect; its
wording about LE links in the connection list waits for the role commit
(`c306d19`). What it does: `ng_hci` keeps one LE Create Connection
pending at a time, requests wait (`NG_HCI_CON_LE_DEFERRED`), a background
one with Initiator_Filter_Policy 0x01 runs while the new node setting
`NGM_HCI_NODE_SET_LE_AUTOCONNECT` is on, a timed-out initiation is
cancelled, a refused one fails at once, an unrequested LE connection
reaches L2CAP with its handle, and two raw-socket ioctls (K58) read and
set the setting. Checked against Core, Vol 4 Part E: §7.8.12 (OCF 0x000D;
only one pending, else Command Disallowed 0x0C; pending until an LE
Connection Complete event; scan values 0x0004 to 0x4000 in 0.625 ms, the
window no longer than the interval; filter policy 0x01 ignores the peer
address), §7.8.13 (OCF 0x000E; Command Disallowed when nothing is
pending; a successful cancel is followed by LE Connection Complete with
Unknown Connection Identifier 0x02), §7.8.16 (the Filter Accept List
cannot change while such a command is pending) and Vol 1 Part F (0x02,
0x0C). Connection timing is still S1's (18.75 ms, 32 s) until D74's
commit. One disagreement with §7.8.12, fixed in the next commit (K112).
`tools/build-modules.sh`: all modules built, no warnings. Nothing
loaded.

#### K112. A Peripheral-role connection leaves the LE initiation pending (2026-12-25, Read; only compiled)
Task A9, commit 3, changing K111. Core, Vol 4 Part E, §7.8.12: "If a
connection is created with the local device in the Peripheral role while
this command is pending, then this command remains pending." S2's
`le_connection_complete()` ended the pending initiation on every LE
Connection Complete event. Now an event with Status 0x00 and Role 0x01
(§7.7.65.1: 0x00 Central, 0x01 Peripheral; `NG_HCI_ROLE_SLAVE` is 0x01)
leaves it pending, is not matched to a waiting request, and is announced
as a connection nobody requested. A failure is not checked for its role:
§7.7.65.1 sends a failure only to the host that issued the command. An
unreadable event still ends the initiation, as in S2. The Role field
comes before the wrongly sized field of K113, so it is read correctly.
Never seen in use: the host is Central for a mouse. Also, `ng_hci.4` no
longer names `hcsecd(8)` as filling the Filter Accept List, since
FreeBSD's own `hcsecd` does not. `tools/build-modules.sh`: all modules
built, no warnings. Nothing loaded.

#### K113. Peripheral_Latency has the wrong size in `ng_hci.h` (2026-12-25, Read)
Core, Vol 4 Part E, §7.7.65.1: Peripheral_Latency in the LE Connection
Complete event is 2 octets. In `ng_hci_le_connection_complete_ep` it is
`u_int8_t latency`, so `supervision_timeout` and `master_clock_accuracy`
after it are read one octet early, and the structure is one octet
short. The same in S1, in `releng/15.1` (`3eb35a5`) and in our import.
Nothing reads these fields yet. To be fixed in its own commit in task
A9, beside K57.

#### K114. The role of an LE connection is recorded (2026-12-25, Read; only compiled)
Task A9, commit 4. From S2 `c306d19`, applied unchanged with `git apply`
(two lines in `le_connection_complete()`): the Role of the LE Connection
Complete event is stored in the connection, which `NGM_HCI_NODE_GET_CON_LIST`
reports. Before, it stayed 0, so every LE link was listed as master.
Checked against Core, Vol 4 Part E, §7.7.65.1: Role is 1 octet, 0x00 for
Central and 0x01 for Peripheral, the same values as `NG_HCI_ROLE_MASTER`
and `NG_HCI_ROLE_SLAVE` in `ng_hci.h`; it comes before the field of K113,
so it is read at the right place. Also the wording held back in K111, from
S2 `43cc92c`: `ng_hci.4` and `ng_btsocket.4` now say the connection list
includes LE links, and what link type and role mean for them.
`tools/build-modules.sh`: all modules built, no warnings. `mandoc -Tlint`:
no messages. Nothing loaded.

#### K115. Connection parameter update requests reach the controller (2026-12-25, Read; only compiled)
Task A9, commit 5, closing K27. From S2 `a3f0465`, its kernel changes
applied unchanged with `git apply`, except the new default timing in
`ng_hci_le_send_create()`, which is left out and becomes D74's commit;
its `PROVENANCE.md` is not taken. L2CAP now checks a Peripheral's
L2CAP_CONNECTION_PARAMETER_UPDATE_REQ and either rejects it or accepts
it and sends the new message `NGM_HCI_LP_LE_CON_UPDATE_REQ` (11, the next
free LP number) to `ng_hci`, which sends HCI_LE_Connection_Update for an
open LE connection on which we are Central. Checked against Core, Vol 3
Part A, §4.20 (code 0x12; the Central's host may accept and deliver the
parameters with HCI_LE_Connection_Update, or reject them; fields as in
LL_CONNECTION_PARAM_REQ) and §4.21 (code 0x13; result 0x0000 accepted,
0x0001 rejected, 2 octets); Vol 6 Part B, §2.4.2.16 (Interval_Max not
below Interval_Min; units 1.25 ms and 10 ms); and Vol 4 Part E, §7.8.18
(OCF 0x0013; intervals 0x0006 to 0x0C80, latency up to 0x01F3, timeout
0x000A to 0x0C80; timeout in ms larger than (1 + Max_Latency) ×
Subrate_Factor × Connection_Interval_Max × 2). The code's test
4 × Timeout > (1 + Latency) × Interval_Max is that rule in these units
with Subrate_Factor 1; nothing here turns subrating on. The constants
used (`NG_HCI_OCF_LE_CONNECTION_UPDATE` 0x0013, accept 0 and reject 1,
the response sent with `htole16`) were checked in our tree. New
connections keep S1's timing for now. `tools/build-modules.sh`: all
modules built, no warnings. Nothing loaded.

#### K116. A parameter update request is accepted before `ng_hci` acts on it (2026-12-25, Read)
In K115's code, L2CAP answers "accepted" once its message to `ng_hci` is
sent. `ng_hci` may still refuse it, for instance on a link where we are
Peripheral, and L2CAP is not told. Core, Vol 3 Part A, §4.20 says a
Peripheral's host that receives the request answers with
L2CAP_COMMAND_REJECT_RSP, reason 0x0000. Not met in use: the host is
Central for a mouse. Not fixed in A9.

#### K117. New LE connections use D74's timing (2026-12-25, Read; only compiled)
Task A9, commit 6. New code, not from S2 (D74 replaces S2's timing). In
`ng_hci_le_send_create()`, used for both requested and background
connections: Connection_Interval_Min 0x0018 (30 ms) and _Max 0x0028
(50 ms), Max_Latency 0, Supervision_Timeout 0x0190 (4 s), in place of
S1's 0x000f, 0x000f, 0 and 0x0c80. Within the ranges of Core, Vol 4
Part E, §7.8.12 (0x0006 to 0x0C80 for the intervals, 0x000A to 0x0C80
for the timeout), and 4000 ms is larger than (1 + 0) × 50 ms × 2 =
100 ms. The interval is GAP's recommendation of K110. Scan values and
CE lengths are unchanged. `tools/build-modules.sh`: all modules built,
no warnings. Nothing loaded.

#### K118. One socket per fixed channel and device (2026-12-25, Read; only compiled)
Task A9, commit 7. From S2's branch `claude/quirky-maxwell-l69d71`, the
changes to `ng_btsocket_l2cap.c` and `ng_btsocket.4` between its base
`4ae2c5c` and `7528046` (commits `d53be62` and `7528046`), applied
unchanged with `git apply`; its `bthidcontrol` and `PROVENANCE.md`
changes are not taken. `connect()` on the ATT or SMP channel of a device
fails with `EADDRINUSE` while another socket is connecting or connected
to that channel of that device. S2's reasons, checked in our tree:
`ng_btsocket_l2cap_pcb_by_cid()` picks a fixed-channel socket by adapter
address, channel ID and type, not by remote device, taking the first in
the list; `ng_btsocket_l2cap_attach()` adds sockets at the head
(`LIST_INSERT_HEAD`), so the newest socket would get the traffic;
`ng_btsocket_l2cap_detach()` sets the state to closed and takes the
socket off the list at once, so a program that closes and reconnects is
not refused. The new check runs in `connect()` with the routing and
sockets locks held and before the socket's own lock, taking each other
socket's lock in turn: the order the connectionless receive path in
`ng_btsocket_l2cap_data_input()` already uses (sockets list, then socket). It
stays under the sockets lock until the state becomes connecting, so two
connects cannot both pass. `NG_L2CAP_ATT_CID` 0x0004 and
`NG_L2CAP_SMP_CID` 0x0006, as named in the manual page, are in
`ng_l2cap.h`. Matched by remote address only, not by adapter as well:
two adapters reaching one device would be refused (Judgement: harmless
with one adapter). `tools/build-modules.sh`: all modules built, no
warnings. `mandoc -Tlint`: no messages. Nothing loaded.

#### K119. Encryption Change for an unknown link no longer crashes (2026-12-25, Read; only compiled)
Task A9, commit 8, fixing K57. New code. In `encryption_change()`
(`ng_hci_evnt.c`), the change is passed up with `ng_hci_lp_enc_change()`
only when a connection matches the handle; that function reads
`con->unit` at once, so a NULL `con` would crash the kernel. Both cases
did: a success for an unknown handle (warned, then went on) and a
failure for one (not warned). A failure for an unknown handle is now
warned about too. Core, Vol 4 Part E, §7.7.8: version 1 of the event is
0x08 with Status (1 octet; 0x01 to 0xFF means the attempt failed),
Connection_Handle (2 octets) and Encryption_Enabled, matching
`ng_hci_encryption_change_ep`. Still not known whether an adapter ever
sends such an event. `tools/build-modules.sh`: all modules built, no
warnings. Nothing loaded.

#### K120. Peripheral_Latency is 2 octets in `ng_hci.h` (2026-12-25, Read; only compiled)
Task A9, commit 9, fixing K113. New code: `latency` in
`ng_hci_le_connection_complete_ep` is now `u_int16_t`. Core, Vol 4
Part E, §7.7.65.1, after the subevent code: Status 1, Connection_Handle
2, Role 1, Peer_Address_Type 1, Peer_Address 6, Connection_Interval 2,
Peripheral_Latency 2, Supervision_Timeout 2, Central_Clock_Accuracy 1
octets, 18 in all. A small program built against our header printed
size 18, `supervision_timeout` at offset 15 and `master_clock_accuracy`
at 17, as the specification gives. `le_event()` removes the subevent
code before `le_connection_complete()` pulls up `sizeof(*ep)`, now the
event's full 18 octets. The kernel reads none of the moved fields. In
`releng/15.1`, `hccontrol`'s `le_connect` output (`le.c`, around line
1077) prints these fields through the same structure, built against the
installed header, so it stays wrong there until a new header is
installed; it also prints the interval as 6.25 × N ms, where §7.7.65.1
gives 1.25 × N ms. `hccontrol` is used unchanged (reuse.md section 5),
so neither is fixed here. `tools/build-modules.sh`: all modules built,
no warnings. Nothing loaded.

#### K123. The kernel comments no longer name `fbsd-ble`'s numbers (2026-12-25, Read; only compiled)
Fixes K121's five comments (reuse.md, rule 3), the "still to fix" of D76.
The kernel part of S2's `ca882fb` was applied unchanged with `git apply`:
it changes only those comments, in `ng_hci_cmds.c`, `ng_hci_evnt.c`,
`ng_hci_ulpi.c` (two) and `ng_l2cap_llpi.c`, with the same full notices as
before. Its one new claim, that L2CAP needs the connection handle that
LP_ConnectCfm carries to use the link, was checked in our
`ng_l2cap_lp_con_cfm()`: it stores `con_handle` and only then delivers
queued data. Afterwards no K or D number is left in
`freebsd/sys/netgraph/bluetooth`. `93ec3a0`'s kernel part, two line
wraps in code (`ng_hci_le_cancel()`, `ng_l2cap_process_cmd_urq()`), is
still not applied. `tools/build-modules.sh`: all modules built, no
warnings. Nothing loaded.

#### K124. `93ec3a0`'s two line wraps are applied (2026-12-25, Read; only compiled)
Completes K123, with the owner's agreement. The kernel part of S2's
`93ec3a0` was applied unchanged with `git apply`: in `ng_hci_le_cancel()`
one continuation line is indented one tab less, and in
`ng_l2cap_process_cmd_urq()` a `printf` argument is re-wrapped, both to
stay within 80 columns. Formatting only. Afterwards our
`sys/netgraph/bluetooth/l2cap` is identical to S2 at `4919de3`
(`git diff --no-index`). The one line over 80 columns left in
`ng_hci_ulpi.c`, the declaration of `ng_hci_lp_le_con_req()`, is
FreeBSD's own and stays. `tools/build-modules.sh`: all modules built, no
warnings. Nothing loaded.

#### K125. `fbsd-ble`'s HOGP files are copied unchanged (2026-12-25, Read)
Task B4, step 1, with the plan the owner agreed: several HID Services,
plain reports, and a service without a usable Input Report skipped
unless none has one. From `fbsd-ble` at `4919de3`,
`freebsd/usr.sbin/bluetooth/bthidd/`, where they last changed in
`ca882fb`: `hogp.c` (580 lines), `hogp.h` (105) and `tests/hogp_test.c`
(445, 11 tests). Copied with `git show` under their original names into
`freebsd/usr.sbin/bluetooth/bluetoothd/`. Each file's git object ID
equals the original's (`2c808b81`, `ad966ad3`, `9f58e08d`). All three
carry the full BSD-2-Clause notice, "Copyright (c) 2026 The fbsd-ble
authors", word for word the same as `gatt.c`'s at `4919de3` (K104).
None mentions GPL code, and none names `fbsd-ble`'s K or D numbers.
`hogp.h` names `bthidd`'s `hid_interrupt()` in its opening comment, to
be reworded when plain reports replace the Classic header. Not built: no
Makefile names them yet.

Read for the plan, in S4 and S5 (checksums matched): a HID Device may
have several HID Services, for descriptors over 512 octets (HOGP §2.5;
HIDS §2.6.1), and the Report Host discovers all of them, their Report
Maps and Report characteristics, and enables notifications on every
Input Report (HOGP §4.5.1, §4.6.1, §4.8). Each HID Service has one Report
Map (HIDS §2.6). Report IDs must be unique across HID Services only for
HID ISO (HOGP §3.1.6), so in general they may repeat. All HID
Information characteristics hold the same values (HIDS §2.10). S14, DIS
v1.2, is not in `refs/` at present; B4 keeps the PnP ID reading as it is
and does not need it.

#### K134. casper.md: `adapter_list` waits as long as the kernel (2026-12-25, Read)
Changes docs/casper.md section 3, which said the kernel's reply to
`adapter_list` is awaited for at most 1 second. The wait is the kernel's,
`ng_btsocket_hci_raw_ioctl_timeout`, 5 seconds by default (K133); the
service cannot shorten it. Agreed with the owner.

#### K137. Names and Appearance in advertising data (2026-12-25, Read)
Closes the first open point of K136, with S16. CSS v16, Part A, 1.2: the
Shortened and Complete Local Name are `utf8s`, and a shortened name holds
only contiguous characters from the beginning of the full name; 1.12:
Appearance is a `uint16`, an Assigned Numbers value. The types are those
of Core v7.0, Vol 1 Part E, 2.9: values are stored little-endian in the
fewest octets, so a `uint16` is 2 octets, least significant first. This
is what `le.c` does: Appearance only when exactly 2 octets, read
little-endian; a name as its bytes, a complete one kept over a shortened
one. Whether the bytes are valid UTF-8 is checked by the daemon before a
client sees them (docs/client.md, section 4). No code changed.

#### K164. libcasper and libnv, for task E1 (2026-12-25, Read)
From the releng/15.1 clone (S1a, `3eb35a58c777`):
- `CREATE_SERVICE()` registers a service from a constructor
  (`lib/libcasper/libcasper/libcasper_service.h:56`), so a program can
  hold its own service; `syslogd` does (`usr.sbin/syslogd/syslogd_cap.c:60`,
  `CREATE_SERVICE("syslogd.casper", NULL, ..., CASPER_SERVICE_STDIO)`),
  calling `cap_init()`, `cap_service_open()` and then `cap_close()` on the
  first channel (`syslogd.c:2554-2563`), with `-DWITH_CASPER` and
  `LIBADD+= casper` when `MK_CASPER` is not `no` (its Makefile, line 16).
- A service process starts with `service_start()` (`service.c`): it sets
  the process title to the service's name and, with flags 0, puts
  `/dev/null` on stdio, calls `setsid()` and closes every descriptor but
  its channel and process descriptor (`service_clean()`, `stdnull()`).
  It ends when it has no connections left.
- `service_message()` reads `cmd` without checking it, answers
  `limit_set`, `limit_get` and `clone` itself, and passes anything else
  to the command function with `cmd` still in the request; the reply
  always gets `error`, a number. With no limit function `limit_set`
  answers `EOPNOTSUPP`, but takes `limits` first with
  `nvlist_take_nvlist()`, which aborts the service if it is missing
  (K36). `clone` opens another connection to the same service.
- `cap_xfer_nvlist()` is `nvlist_xfer()` (`libcasper.c:298`), which
  sends, destroys the request either way, and waits for the reply
  (`sys/contrib/libnv/nvlist.c:1346`).
- libnv sends with flags 0 (`lib/libnv/msgio.c:133`, `sendmsg`; `:433`,
  `send`); neither library touches SIGPIPE, so a send to a service that
  has gone raises it, unless the socket has `SO_NOSIGPIPE`.
- `bmake` compares modification times to the second: a source changed in
  the same second as its object was built is not rebuilt. Seen in K165.

#### K167. Logging in the sandbox, and Casper always built (2026-12-25, Read)
From the releng/15.1 clone (S1a, `3eb35a58c777`):
- libc's `syslog(3)` connects to the log socket on first use, or at
  `openlog()` with `LOG_NDELAY`, and reconnects with `connect(2)` after a
  failed send (`lib/libc/gen/syslog.c:289-305, 369-396`), which capability
  mode refuses (K6); it formats the time with `localtime_r()` (`:176`),
  which needs the time zone data loaded before the sandbox
  (`caph_cache_tzdata()`, `lib/libcapsicum/capsicum_helpers.h:134`).
- `rtsold` and `dhclient`, both sandboxed, log through the `system.syslog`
  Casper service: `cap_openlog()` and `cap_syslog()`
  (`usr.sbin/rtsold/rtsold.c:228`, `sbin/dhclient/dhclient.c:386`,
  `sbin/dhclient/errwarn.c`). The client formats the message itself with
  `vsnprintf()` and sends it with `cap_xfer_nvlist()`, dropping it
  silently if the transfer fails
  (`lib/libcasper/services/cap_syslog/cap_syslog.c:59-75`); with
  `LOG_PERROR` it passes its standard error to the service, which writes
  there (`:89-90, 161-166`). The service is registered with flags 0
  (`:222`). Library `cap_syslog`, header `<casper/cap_syslog.h>`.
- FreeBSD's `printf(3)` expands `%m` (`lib/libc/stdio/vfprintf.c:819`),
  so a message formatted before it is sent keeps it.
- `CASPER` is one of the required options, always `yes`; `WITHOUT_CASPER`
  is ignored with the warning "it is no longer supported"
  (`share/mk/src.opts.mk:226`, `share/mk/bsd.mkopt.mk:97-105`). Seen when
  building `bluetoothd` with it.

#### K173. How Bluetooth is started on FreeBSD 15.1, for task E4 (2026-12-25, Read; Observed)
In releng/15.1:
- `libexec/rc/rc.d/bluetooth` has `KEYWORD: nojail nostart`: it is never
  run at boot, only for one device at a time, by `devd`
  (`sbin/devd/bluetooth.conf`: on attach of `ubt[0-9]+`, priority 100,
  `service bluetooth quietstart $device-name`; on detach, `quietstop`).
- `hcsecd`, `sdpd` and `bthidd` are separate boot services with
  `REQUIRE: DAEMON` and `BEFORE: LOGIN`; `bthidd` also requires `hcsecd`.
  They work with whatever adapter graphs exist.
- devd.conf(5), lines 84 to 89: when two statements match one event, only
  the one with the highest priority runs. A rule of our own for `ubt`
  would replace the stock one, not add to it.
- `bthidd` writes `/var/run/bthidd.pid` (`bthidd.h:39`); FreeBSD's
  `hcsecd` writes no pidfile. `kinfo_getallproc(3)` in libutil lists all
  processes.
- Read only, to be confirmed: a raw HCI socket is told nothing when its
  node goes; its `send` fails with `ENETDOWN` only when the whole
  `btsock_hci_raw` node is gone (`ng_btsocket_hci_raw.c:1592`).
On the laptop (`usbconfig`, `dmesg`): the adapter is internal, an Intel
AX201 on USB (`ugen0.5`, `ubt0`), so it cannot be unplugged; a USB reset
or `service bluetooth restart ubt0` stands in for that. The laptop's
`rc.conf` enables `bluetooth`, `ubt` loading, `hcsecd`, `sdpd` and
`bthidd`, with fbsd-ble's builds in `/etc/rc.d`.

#### K175. A wrong reference in D106 (2026-12-25)
D106 rests on "K46", but the AX201 fix's facts are in `fbsd-ble`'s own
K46 (S2), not this file's K46 (about `SOCK_SEQPACKET`). They came through
`fbsd-ble`, so task L3 confirms them at their original source,
`iwmbtfw(8)`'s detection in FreeBSD's source, before the patch is written.

#### K176. The AX201 leaves and returns across a resume (2026-12-25, Observed; Read)
This boot's kernel buffer and the previous one show no suspend; the lid
is set to do nothing (`hw.acpi.lid_switch_state: NONE`, suspend state S3).
The rotated system log (`messages.1.bz2`, `fbsd-ble` installed then)
holds two suspends, 2026-12-19 and 12-20. On the 12-20 resume, at
00:49:33, `ugen0.5` and `ubt0` were logged as disconnected and detached;
at 00:49:35 they attached again; at 00:49:42 `hcsecd` set LE auto-connect
on `ubt0hci` again, so the graph had been rebuilt by then; at 00:49:43 the
mouse was working. So a resume is a detach and an attach, and the graph
is gone and back within about 9 s.

Consequence for E4b's check every few seconds: the graph can go and come
back between two checks, and the new `ubt0hci` has the same name, so a
socket bound by name and an ioctl by name would seem fine while the
controller has lost what `bluetoothd` set up. Netgraph gives each new node
a new ID (`ng_base.c:676`, `nd_ID = V_nextID++`), and `NGM_NODEINFO`
returns it (`ng_message.h:125`), so comparing the node's ID tells a new
graph from the old one. Read, not tried.

#### K177. FreeBSD's Bluetooth tools, for roadmap 3.9 (2026-12-25, Read)
releng/15.1 has 18 Bluetooth tools: `usr.sbin/bluetooth` holds
`ath3kfw`, `bcmfw`, `bluetooth-config`, `bthidcontrol`, `bthidd`,
`btpand`, `hccontrol`, `hcsecd`, `iwmbtfw`, `l2control`, `l2ping`,
`rfcomm_pppd`, `rtlbtfw`, `sdpcontrol` and `sdpd`; `usr.bin/bluetooth`
holds `bthost`, `btsockstat` and `rfcomm_sppd`. `bluetooth-config.sh`
lists adapters and scans with `hccontrol` (lines 43 to 136), starts
`service bluetooth start` for an adapter without a graph (57, 71), adds
the device to `/etc/bluetooth/hosts` (171 to 190), then enables `hcsecd`
if it is not (203 to 209) and writes a block into its configuration,
asking for `service hcsecd restart` (213 to 236). Roadmap 3.9 now lists
all 18; it had left out the four firmware loaders, `bthost` and
`bluetooth-config`, and two of its rows predated D103.

#### K195. Task L3: the AX201 fix as its own driver patch (2026-12-25, Tested; Read)
`ng_ubt_intel.c` was already in the tree unchanged from `main`
(`8e20177`; identical to `main` `eda7715` and to `releng/15.1`). The fix
from `fbsd-ble`'s `71d5549` (owner's own code, BSD) applied: in the 8260
case of `ubt_intel_probe()`, when Intel Read Version does not report
`fw_variant` 0x23, the TLV image-type test that the 9260 case already
uses (`ubt_intel_get_img_type() == 0x03`) is tried before refusing. The
file is now byte-identical to `fbsd-ble`'s after that commit.

Its facts confirmed at the original source, FreeBSD `main`'s
`usr.sbin/bluetooth/iwmbtfw` (D106; they came through `fbsd-ble`'s own
K46): `main.c` lines 77 to 85, the ID table, files `8087:0026` under
the 8260 family; `main.c` lines 232 to 288, `iwmbt_identify()`, decides
again at run time: a legacy Read Version answer (`hw_platform` 0x37)
is the 8260 family, otherwise the TLV answer is parsed and `hw_variant`
below 0x17 is 8260, else 9260; `iwmbt_fw.h` line 57,
`FW_VARIANT_OPERATIONAL` 0x23; lines 139 and 140, TLV image types
bootloader 0x01 and operational 0x03. The laptop's firmware files are
named in the TLV style (`ibt-0040-0041.sfi`).

`tools/build-modules.sh`: all modules built, no warnings; `ng_ubt.ko`
SHA-256 begins `f2d8852b7c7598a2`, byte-identical to
`/boot/kernel.btupdate/ng_ubt.ko` (K174), the driver that has attached
the AX201 as `ubt0` all day, including after K188's USB reset. L3's
"Done when" is met without installing anything.

#### K200. SSP in FreeBSD's programs: none (2026-12-26, Read)
In `main` at `eda7715` (`newvers.sh`: 16.0-CURRENT; no `stable/16` in
the clone) and in `releng/15.1`: `ng_hci` accepts two SSP events, IO
Capability Request and Simple Pairing Complete, and `ng_hci.h` has the
SSP reply commands, from `4ae0fa8a2f8b` ("ng_hci: add support for
Bluetooth Secure Simple Pairing", 2025-01-27, PR 265066). No program
uses them: `hcsecd` handles PIN codes and link keys only, `hccontrol`
names the SSP commands only in its table for printing (`util.c`),
`libbluetooth` has nothing. So no SSP event reaches the kernel with
base's programs, and D3 cannot be shown on hardware before Phase 3.
Work outside `main` was not searched.

#### K246. F2, part 1: the readings (2026-12-27, Read)
Read in FreeBSD's source, `main` (`eda7715`) unless said, and in this
tree. No fault found, so no code before the laptop test (D137).

(1) ACPI suspend reaches `bthid`. `acpi.c` calls `stop_all_proc()`
(line 3768), then `DEVICE_SUSPEND(root_bus)` (3806); on waking
`DEVICE_RESUME(root_bus)` (3865), then `resume_all_proc()` (3900), as K31.
`root`'s `device_suspend` is `bus_generic_suspend` (`subr_bus.c:5189`),
which suspends each child in reverse order through `BUS_SUSPEND_CHILD`,
by default `bus_generic_suspend_child` (`bus_if.m:840`), which calls
`DEVICE_SUSPEND(child)` (`subr_bus.c:3593`); `root_resume` calls
`bus_generic_resume` (5125). The same in `releng/15.1` (lines differ in
`acpi.c`). Each `bthid` is a child of `root` (`bthid.c:745`), so
`bthid_suspend()` runs: it marks the instance suspended, wakes waiting
questions and suspends its `hidbus` (`bthid.c:650`); `bthid_resume()`
resumes it first, then clears the mark (671). As `devctl` did in K84.

(2) The clock. Every deadline in `bluetoothd` is relative and read from
`CLOCK_MONOTONIC`: `att.c:62`, `hci.c:64`, `le_pairing.c:139`,
`daemon.c:138`; the timers are `kqueue` `EVFILT_TIMER`s (`daemon.c:709`,
the 5-second check; `le.c:319`, the next deadline, one-shot). Whether
`CLOCK_MONOTONIC` counts the time asleep is not settled by reading:
`clock_gettime(2)` lists it with `CLOCK_BOOTTIME`, "Increments in SI
seconds, even while the system is suspended", and `_clock_id.h:85`
defines `CLOCK_BOOTTIME` as `CLOCK_MONOTONIC`; but `kern_clock_gettime()`
answers `CLOCK_MONOTONIC` with `nanouptime()`, as `CLOCK_UPTIME`, which the
same page says increments "while the machine is running", and on waking
`acpi_resync_clock()` calls `inittodr()` (`acpi.c:3928`), whose
`tc_setclock()` steps the time of day by moving the boot time
(`kern_tc.c:1298`), not the uptime. Nothing read adds the time asleep to
the uptime; whether the hardware counter runs through S3 was not read.
The laptop test can tell: `kern.boottime` moving forward by the time
asleep means the uptime did not count it. Either way is safe: if the
clock jumps, waiting pairings, ATT requests and HCI commands time out on
waking (`hci_timer()` ends the command with `ETIMEDOUT`, a failed
request, not an exit), on links and an adapter already gone; if not, the
5-second check runs within 5 seconds of waking.

(3) Waking to find the adapter gone. Programs stay stopped until
devices have resumed, so `ubt0` may well have gone and come back before
`bluetoothd` runs again; then its next check finds the same name with a
new node ID, "set up again; attaching again" (`daemon_check()`,
`daemon.c:636`), the path of K187 and K188. Otherwise, "has gone;
waiting for it", then "is back". `detach()` (592) ends scans and
connects with `ENXIO`, ends a pairing, marks each device not connected,
tells `bthid` the link is down and tells clients; the devices, their
input devices and the clients stay. The sockets meanwhile: the raw HCI
socket is attached to `ng_btsocket_hci_raw`'s own node, not to
`ubt0hci`, and only the program disconnects it
(`ng_btsocket_hci_raw_disconnect()`), so when the adapter goes it falls
quiet rather than reading an error again and again, and `le_run()`
cannot spin on it; the SMP and ATT sockets are taken off the `kqueue` at
their first error or end (`le.c:1108`, `le.c:1343`). Read in this
tree's `ng_btsocket_hci_raw.c`, which is the one running.

#### K252. F3a, part 1: `libusbhid` read (2026-12-27, Read)
Read in full: `lib/libusbhid/parse.c`, `data.c` and `descr.c`, and the
headers `usbhid.h` and `usbvar.h`, identical in S1 and S1a. Each carries
an SPDX BSD-2-Clause line and the full two-clause notice, copyright
Lennart Augustsson (D140). `hid_use_report_desc()` copies the bytes into
memory it allocates (`descr.c:155` to 168), so parsing needs no
descriptor or `ioctl` and works in capability mode; `hid_init()` and the
usage names are not needed. The `HIO_*` flags come from
`sys/dev/hid/hid.h:185` to 193, through `dev/usb/usbhid.h:33`, as do the
usage pages and usages (`HUP_GENERIC_DESKTOP` 0x0001, `HUP_KEYBOARD`
0x0007, `HUP_BUTTON` 0x0009, `HUG_HAT_SWITCH` 0x0039, lines 35 to 87).

(1) What is bounded. Reading never passes the end: `hid_get_byte()`
returns 0 at the end and moves at most to it (`parse.c:182` to 207). Long
items are skipped (269 to 274, 306 to 308). Push and Pop are checked
against `MAXPUSH` 4 and stop the parse when wrong (403 to 426). Usages
beyond `MAXUSAGE` 100 are dropped (440 to 445, 470 to 479). An End
Collection at level 0 ends the parse (357 to 360), which a caller cannot
tell from the real end.

(2) What is not checked. `hid_start_parse()` uses `malloc()` without
checking it (157, 158). Report Size and Report Count are taken as any
32-bit value (394, 401); `report_size` is an `int32_t` and may be
negative or over 32; bit positions are `uint32_t` sums that can wrap
(251). A Report ID may be any 32-bit value (397), while `hid_set_data()`
writes only its low byte (`data.c:97`). Past `MAXID` 64 report IDs,
positions start again at 0 (`parse.c:139` to 146).

(3) More than 255 variable fields in one main item: only 255 are
returned (321 to 327), and since the position moves only as each is
returned (251), every later field of that report is placed too early.
The kernel's copy of this parser had the same fault at `MAXLOCCNT`; S1
fixed it there on 2026-12-06 (`7d5c3cf5c4aa`, "hid: Account for
truncated variable items in the report layout", PR 300050), which S1a
lacks (`MAXLOCCNT` 2048, no `nskip`). `libusbhid` is fixed in neither.

(4) `data.c`. `hid_get_data()` and `hid_set_data()` take no length.
Both skip or write the ID byte when `report_ID` is above 0 (51, 52; 96,
97). `hid_get_data()` limits the size to 32 bits (60, 61) but not the
offset; `hid_set_data()` limits neither, and for a size over 32,
`1 << hsize` (103) is undefined in C. `hid_get_data()` sign-extends only
if the logical minimum or maximum is negative (74 to 77).

(5) Items. A variable item is returned once for each field with
`report_count` 1 (321 to 333); an array item once, with its count
(335, 336). `flags` holds the Main item's bits (316, 342, 353).

So F3a's module checks, before touching a field: `report_size` from 1 to
32; the field inside the report, after the ID byte; a Report ID from 1
to 255 when IDs are used; the `malloc()`. A descriptor with more than 64
report IDs, or a variable item of more than 255 fields, cannot be laid
out by `libusbhid`; what then is decided before the code. No fault in
`libusbhid` is fixed here.

#### K258. F3b, part 1: the readings (2026-12-27, Read)
(1) Core, Vol 3 Part H, §2.3.5.1, Table 2.8 (pages 1527, 1528): with the
initiator DisplayOnly, as `bluetoothd` declares itself (`le_pairing.h`),
a responder that is DisplayOnly, DisplayYesNo or NoInputNoOutput gets
Just Works, Unauthenticated; one that is KeyboardOnly or KeyboardDisplay
gets Passkey Entry, the initiator displaying and the responder typing,
whose key is Unauthenticated for LE Legacy Pairing and Authenticated
for LE Secure Connections. Numeric Comparison, Authenticated in Secure
Connections, never arises for a DisplayOnly initiator. So
`le_pairing.c:758`, "only Secure Connections Passkey Entry is MITM", is
right for this host; and a keyboard that types a code in Legacy Pairing
gets an unauthenticated key. "Did not use a code" (client.md section 6)
is therefore not the same as "the key is not authenticated".

(2) In this tree. The engine ends a pairing when the keys are saved
(`le.c:976`), before HOGP starts. The daemon keeps a found device's
Appearance (`daemon.c:843` to 845) and passes it to clients, whose
`kind_word()` turns it into a word (`client.c:409` to 431, Assigned
Numbers 2.6.2 and 2.6.3); `save_paired()` (`daemon.c:896`) never sets the
record's `kind`, so it is `unknown` after a restart. A `show-code`
question reaches the daemon as `ENGINE_QUESTION` with `ENGINE_Q_SHOW_CODE`
during the pairing (`daemon.c:1204`). `device_store` already reads,
checks and writes `abilities` (`device_store.c:93`, 170, 282).
`hid_ready()` (`daemon.c:1112`) has every HID service's Report Map.

#### K266. F4b: the readings (2026-12-27, Read)
(1) Core v7.0, Vol 3, Part G. 2.5.2: with a bond the attribute cache is
valid across connections, and a bonded client not connected when a
service changes is sent a Service Changed indication when it reconnects;
the client "shall" cache "the Attribute Handles of all server attributes
and the GATT service characteristics values"; a Database Hash different
from the one last read makes the whole cache invalid until discovery; an
indicated range is invalid, and requests inside it are void. A server
whose services cannot change has no Service Changed characteristic, and
its client need never discover again. 2.5.2.1: Robust Caching, with the
error Database Out Of Sync (0x12), is used only with a client that sets
its bit in Client Supported Features (7.2, Table 7.6: octet 0, bit 0);
a server shall not use a feature whose bit the client did not set (7.2).
7.1: Service Changed (0x2A05) is indicated; its value is two handles,
start and end of the affected range. 7.3: Database Hash (0x2B2A), 128
bits, read with Read Using Characteristic UUID over 0x0001 to 0xFFFF.
3.3.3.3 (line 71382 of the text): a Client Characteristic Configuration
is kept across connections for bonded devices. (2) HOGP v1.2: 7.3.1,
"The GATT database should be cached for fast reconnection"; 4.8, the
Report Host shall enable notifications of every Input Report; 4.16, the
PnP ID is read on first connection "and may be cached afterwards".
(3) In this tree: `hogp.c` keeps, for each connection, the services, HID
services with their Report Maps, characteristics, reports (value handle,
CCCD, Report Reference ID and type) and PnP ID (`hogp.c:73` to 128), and
discovers only HID, Device Information and Battery services: not the
GATT service, so neither Service Changed nor the Database Hash.
`gatt_watch_changed()` (`gatt.h:161`) exists and is unused. `hogp_free()`
turns notifications off at the device when it can (`hogp.h`), as when
`bluetoothd` stops. engine.md section 4 already has a `cache` event,
store.md sections 4 to 6 the file `<id>.cache`, its limit of 65536
bytes, deletion when damaged, and deletion by `forget`.

#### K272. F5a: private addresses, the reading (2026-12-27, Read; Tested, read-only)
As D149. Read in `refs/Core_v7.0.pdf`: Vol 3 Part C 10.7 (two privacy
modes; with Controller-based privacy "all incoming events from the
Controller to the Host will use the peer's device identity, if the peer's
device address has been resolved"; local or peer IRK all zeros where not
used); Vol 6 Part B 4.3.1, 4.3.4 and 4.7 ("The Filter Accept List and
filter policies set by the Host are applied to the associated Identity
Address once the Resolvable Private Address has been resolved"; "the
Address returned to the Host is the peer device's Identity Address"; in
network privacy mode the Controller accepts only the peer's RPAs, in
device privacy mode its Identity Address as well); Vol 4 Part E 7.8.38
LE Add Device To Resolving List (OCF 0x0027: Peer_Identity_Address_Type
0x00 public or 0x01 random static, Peer_Identity_Address, Peer_IRK,
Local_IRK; the entry starts in network privacy mode; not while address
resolution is enabled and scanning, advertising or a create connection
is pending), 7.8.44 LE Set Address Resolution Enable (OCF 0x002D, the
same restriction), 7.8.77 LE Set Privacy Mode (OCF 0x004E, 0x01 device
privacy mode), 7.7.65.1 (the LE Connection Complete event gives only
types 0x00 and 0x01, and is not sent if the Enhanced one is unmasked)
and 7.7.65.10 (types 0x02 and 0x03 for a resolved RPA). Read in S1a:
`ng_hci_evnt.c:471`, `le_connection_complete()`, handles only the LE
Connection Complete event and keys the connection by its address and
type (0 public, else random); the Enhanced event is not handled, and
`hci.c` does not unmask it. `le.c:1577` already accepts advertising
report address types up to 0x03. On the laptop, as root, read-only, the
owner agreeing: `hccontrol read_local_supported_commands` on `ubt0hci`
lists LE Add Device To, Remove Device From and Clear Resolving List,
Read Resolving List Size, Set Address Resolution Enable, Set Privacy
Mode and Set Resolvable Private Address Timeout; the LE features include
LL Privacy. The two saved devices: the mouse public, no IRK; the K580
random static, with an IRK. So the K580 gave an IRK but advertises with
its identity address: with resolution on and the default network
privacy mode it would no longer be accepted. Judgement: controller
resolution, (A), needs no kernel change; device privacy mode for every
entry.

#### K276. G1: Classic pairing and sound, the reading (2026-12-27, Read; Tested, read-only)
As D152. Read in `refs/Core_v7.0.pdf`, Vol 4 Part E: 7.7.23 Link Key
Request (0x17, BD_ADDR; answered by 7.1.10 Link Key Request Reply, OCF
0x000B, or 7.1.11 Negative Reply, 0x000C, before the remote LMP
timeout); 7.7.24 Link Key Notification (0x18, BD_ADDR, Link_Key, Key_Type:
0x04 and 0x05 unauthenticated and authenticated from P-192, 0x07 and 0x08
from P-256, the latter only with Secure Connections host support); 7.7.40
IO Capability Request (0x31), 7.7.41 Response (0x32; IO_Capability 0x00
to 0x03, Authentication_Requirements 0x00 to 0x05), 7.7.42 User
Confirmation Request (0x33, a Numeric_Value up to 999999; a Host with no
input and no output replies with the Reply), 7.7.43 User Passkey Request
(0x34), 7.7.44 Remote OOB Data Request (0x35), 7.7.45 Simple Pairing
Complete (0x36); 7.1.29 IO Capability Request Reply (OCF 0x002B), 7.1.30
User Confirmation Request Reply (0x002C), 7.1.36 IO Capability Request
Negative Reply (0x0034, never with reason 0x37); 7.3.59 Write Simple
Pairing Mode (OCF 0x0056; disabled by default; a Host shall not disable
it; before paging where pairing is intended); 7.3.1 Set Event Mask: the
default is bits 0 to 44, so Extended Inquiry Result (bit 46) and the SSP
events (bits 48 to 53) must be asked for; Link Key Request and
Notification (22, 23) are in the default. Section locations for Inquiry
(7.1.1), Create Connection (7.1.5), Remote Name Request (7.1.19) and the
Extended Inquiry Result (7.7.38) noted for G2a. Read in this tree and S1a:
`ng_hci_evnt.c:107-131` passes every SSP and link key event on unchanged,
answering none; `rc.d/bluetooth` writes neither Simple Pairing Mode nor
an event mask; `bluetoothd`'s mask (`le.c:90`) is the default plus LE
Meta. Base's `lib/virtual_oss/bt` (BSD licence, Hans Petter Selasky and
others, checked in `bt.c`'s header) finds the A2DP PSM by SDP
(`bt.c:327`) and opens two L2CAP connections itself (`bt.c:497-542`),
asking for no encryption; a speaker's own authentication arrives as a
Link Key Request. `virtual_oss(8)`: `-P /dev/bluetooth/<address>`. On the
laptop, as root, read-only, the owner agreeing: base `hccontrol` has no
command to read Simple Pairing Mode, so it stays "off" by reading; one
inquiry, only classes and names printed, found three audio/video devices:
"Smart TV" (2c:04:14), "TV" (0c:24:3c) and one of class 24:04:04 that did
not answer a Remote Name Request, taken to be the UE BOOM 2 (in pairing
mode). A first try printed nothing: its class parsing failed and the
scratch files were deleted.

#### K281. G2b: what decides Secure Simple Pairing on this adapter (2026-12-27, Read; Tested, read-only)
The "pending FreeBSD work on SSP" that roadmap Phase 3 step 1 asks to
check first is `4ae0fa8a2f8b` (PR 265066), already in 15.1 and `main`
(K200): nothing pending. Base's `hcsecd.conf` defaults to `pin nopin`
and gives no PIN of its own (`hcsecd.c:228-234`). On the laptop, as
root, read-only, the owner agreeing, addresses and keys hidden:
`/etc/bluetooth/hcsecd.conf` has an entry "UE BOOM 2" with `pin "0000"`
and no key, and entries for the mouse and keyboard with neither;
`/var/db/hcsecd.keys` exists (102 octets, 2026-12-25 23:04), not read;
`rc.conf` has `hcsecd_enable` and `bthidd_enable` "NO". So base paired
the speaker by PIN "0000". `hccontrol read_local_supported_commands`
lists Read and Write Simple Pairing Mode, IO Capability Request Reply
and Negative Reply, User Confirmation Request Reply and Negative Reply,
Write Simple Pairing Debug Mode and Read Local Simple Pairing Options;
`read_local_supported_features` gives byte 6 0x7b, bit 51 "Secure Simple
Pairing (Controller Support)" set. So the AX201 supports SSP, and K279's
refusal (Command Disallowed, not Unknown HCI Command) came from its
state. Read in `refs/Core_v7.0.pdf`: SSP is BR/EDR pairing; with the mode
off the Link Manager rejects SSP procedures with 0x37 (Vol 2 Part C,
after Table 4.23); LE pairing is SMP (Vol 3 Part H), apart; GAP, Vol 3
Part C, security mode 4: "When the device is in Bondable Mode, it shall
enable Secure Simple Pairing mode prior to entering Connectable Mode or
establishing a link", and a device in security mode 4 still answers a
legacy device's requests; 7.1.15: with the mode on, Link Key Request
comes first and SSP starts only after a negative reply. K279's write
came after two LE links had been taken over: not the order GAP asks for;
whether the AX201 counts LE links is not known. Read in S1a: base's
`rc.d/bluetooth` resets the adapter each time `ubt0` attaches (line 132)
and can be run as `service bluetooth restart ubt0`, which shuts the graph
down and builds it again (lines 224-317); after a bare `hccontrol reset`
`ng_hci` ends every connection and drops its initialized flag
(`ng_hci_cmds.c:628-655`), so the node must be set up again, as that
script does. Simple Pairing Mode therefore lasts until the next reset:
boot, resume, replug or that restart. With the mode on, base's `hcsecd`
cannot pair SSP devices; it does not run beside `bth` (D105).

#### K287. G2b2: Classic pairing, the reading (2026-12-27, Read)
In this tree, `ng_hci_evnt.c` `con_compl`: a Connection Complete with no
connection the kernel asked for is taken as one opened "from the RAW
hook", and a connection descriptor is made for it, so a Classic link
opened by `bluetoothd`'s raw socket is tracked like any other; the
adapter socket is privileged (K7), so the pairing commands pass the
raw-socket filter (`ng_btsocket_hci_raw.c:684-690`). client.md section 6
already has the `enter-pin` question (Classic), answered by `answer` with
`code`; `answer` is not built (`client.c:980`, "no question waits") and
`btctl` asks for no code. Read in `refs/Core_v7.0.pdf`: Create
Connection (Vol 4 Part E 7.1.5, OCF 0x0005: BD_ADDR, Packet_Type,
Page_Scan_Repetition_Mode, Reserved 0x00, Clock_Offset with bit 15 the
valid flag, Allow_Role_Switch); PIN Code Request (7.7.22, 0x16), to be
answered "before the remote Link Manager detects LMP response timeout",
30 seconds (Vol 2 Part C 2.4.1), as Link Key Request is (7.1.10,
7.1.11). The event and command sections for the rest of the pairing
were located (7.1.6, 7.1.10 to 7.1.13, 7.1.29 to 7.1.31, 7.1.36, 7.7.3,
7.7.5, 7.7.6, 7.7.22 to 7.7.24, 7.7.40 to 7.7.45) and are read with the
code.

#### K301. F6a: the facts before the code (2026-12-27)
The caches of the mouse and the K580, read as root with only the format
bytes ("BTHC", version 1) and the byte after the number of HID services
printed (`hogp.c` `hogp_cache()`): `have_battery` is 1 for both. BAS v1.1
(S21) 3.1: Battery Level (mandatory: Read; optional: Notify) is a
percentage from 0 to 100, notified on change while notifications are on,
and on reconnection with a bonded client if it changed meanwhile; a
device with more than one Battery Service marks each with a
Characteristic Presentation Format descriptor, "main" for its own
battery (3.1.2.1). GSS (S22) 3.30: Battery Level is one uint8, 0 to 100,
other values reserved. Assigned Numbers (S5): Battery Service 0x180F,
Battery Level 0x2A19.

#### K308. Extended advertising: the adapter, the rules and the kernel (2026-12-27, Tested and Read)
As root, `hccontrol le_read_local_supported_features` (read only): the
AX201 sets bit 12, LE Extended Advertising (Vol 6 Part B 4.6), among
others. Read in Core: Vol 4 Part E 3.1.1, once a Host has issued a legacy
advertising command since power-on or reset, every extended one is
refused with Command Disallowed (0x0C), and the other way round; LE
Create Connection and LE Set Scan Parameters and Enable are legacy, with
LE Extended Create Connection (7.8.66, OCF 0x0043 for v1), Set Extended
Scan Parameters (7.8.64, 0x0041) and Enable (7.8.65) their extended
counterparts. 7.8.66: Extended Create Connection gives a Command Status,
then an LE Enhanced Connection Complete event (7.7.65.10, subevent 0x0A
for v1), which, if unmasked with LE Connection Complete, is sent instead of
it for every connection; LE Create Connection Cancel (7.8.13) cancels
either command. Read in our kernel: `ng_hci` itself sends LE Create
Connection, for socket connects and the background list
(`ng_hci_le_send_create()`), and handles only subevent 0x01
(`ng_hci_evnt.c`); bluetoothd's LE event mask is 0x1F, subevents 1 to 5.
So extended scanning in bluetoothd needs the kernel to connect with the
extended command first.

#### K312. Extended scanning: the rules (2026-12-27, Read)
Read in Core (S1) Vol 4 Part E, for F6c2. 3.1.1 and its Table 3.2: since
power-on or reset, after one legacy advertising command an extended one is
refused with Command Disallowed (0x0C), and the other way round; LE
Create Connection, LE Set Scan Parameters and Enable and the LE
Advertising Report event are legacy. 7.8.3: LE Read Local Supported
Features Page 0, OCF 0x0003, eight octets of features. 7.8.64: LE Set
Extended Scan Parameters, OCF 0x0041 (Own_Address_Type, Scanning_Filter_Policy,
Scanning_PHYs bit 0 LE 1M and bit 2 Coded, then Scan_Type, Scan_Interval
and Scan_Window for each PHY set; Command Disallowed while scanning).
7.8.65: LE Set Extended Scan Enable, OCF 0x0042 (Enable, Filter_Duplicates,
Duration in 10 ms, Period in 1.28 s; Duration 0 scans until disabled).
7.7.65.13: LE Extended Advertising Report, subevent 0x0D, Num_Reports 1 to
10, the fields given as arrays of Num_Reports elements: Event_Type (2
octets; bit 0 connectable, 1 scannable, 2 directed, 3 scan response, 4
legacy PDU, bits 5 and 6 data status, 0b00 complete), Address_Type (0x02
and 0x03 resolved identities, 0xFF anonymous), Address, Primary_PHY,
Secondary_PHY, Advertising_SID, TX_Power, RSSI (0x7F not available),
Periodic_Advertising_Interval (2), Direct_Address_Type, Direct_Address,
Data_Length (0 to 229), then the data; reported only after LE Set Extended
Scan Enable, for legacy and extended PDUs alike; data may be split over
reports marked incomplete. 7.8.1: LE event mask bit 12 for it. 7.8.57:
advertising data up to 0x0672 (1650) octets. 7.8.66: a connection made on
a PHY not set in Initiating_PHYs uses the parameters of one that is, so
LE 1M alone serves a 2M secondary channel. Read in our code: `ng_hci`
sends no LE command but Create Connection, extended or legacy, and its
cancel, and frees LE subevents it does not know; base's `rc.d/bluetooth`
sends no LE command; bluetoothd sets the reconnect list only after its LE
start sequence ends (`daemon.c`, E_START).

#### K316. The K580's `state=5` message explained (2026-12-27, Tested and Read)
The message of K311 and K315. Read: `bluetoothd` opens the ATT channel to a
paired device with "encrypted" (`le.c`, `open_channels`), so the kernel
holds the socket in `NG_BTSOCKET_L2CAP_W4_ENC_CHANGE` (5) once the channel
opens on an unencrypted link (`ng_btsocket_l2cap.c`, the L2CA_Connect
response) and drops, with this message, anything that comes before
encryption; the `dcid` printed is the connection handle. Tested: a
read-only tap of the session's, as root, not in the repository (incoming
ACL on CIDs 4 and 6 and the link events, opcodes, handles and lengths
only, never values), while the owner switched the K580 off and on and
pressed a letter, which appeared: LE Enhanced Connection Complete, 0.13 s
later one ATT Handle Value Notification (0x1B) of attribute 0x001D with
one octet, 0.29 s before Encryption Change; then the usual setup and the
key reports. `btctl gatt list`: 0x001D is the K580's Battery Level
(0x2A19). The kernel message came at the same moment. Why only since the
evening: F6a's bluetoothd, from 16:59, turned the K580's battery
notifications on, which a bonded device keeps; its reconnects at 16:59 and
17:34 joined links already encrypted ("encrypted in 0 ms"), and its first
fresh link after F6a was at 18:26, after the F6c1 reboot; the last fresh
link before F6a, at 16:44, had no message. Effect: that notification is
lost; F6a reads the level itself once the device is ready, and the key
press is not lost. Dropping data before the encryption the channel
requires is wanted, as the Battery and HID Services need it; a
notification needs no answer, so ATT does not time out (Core Vol 3 Part F
3.3.3).

#### K317. GATT writes: the rules (2026-12-27, Read)
For F6b2. Core (S1) Vol 3 Part F: 3.4.5.1, ATT_WRITE_REQ, opcode 0x12, a
handle and a value of 0 to ATT_MTU-3 octets, answered by ATT_WRITE_RSP
(3.4.5.2, 0x13); 3.4.5.3, ATT_WRITE_CMD, 0x52, the same fields, no answer.
Part G: 4.9.1, Write Without Response, uses the command and writes only the
first ATT_MTU-3 octets; 4.9.3, Write Characteristic Value, uses the request,
likewise; 4.9.4, Write Long Characteristic Value, uses Prepare and Execute
Write; 4.12.3, Write Characteristic Descriptor, uses the request. Read in
our code: `gatt.c` (S2, adapted) has `gatt_write()`, refusing more than
ATT_MTU-3 octets with EMSGSIZE, `gatt_write_cmd()`, shared subscriptions
writing the CCC only when the subscribers' bits change, confirmed
indications, `gatt_watch_changed()` and `gatt_forget()`; HOGP already
watches Service Changed for HID devices (`hogp.c`); F6b1's `le_gatt_read()`
checks the generation, the handle and the HID Service. client.md section
5 gives `gatt-write`, `gatt-watch`, `value` and `gatt-changed`, and says a
value is at most 512 bytes.

#### K337. How FreeBSD's makefiles build objects that several programs share (2026-12-27, Read)
For K336 (docs/log.md). FreeBSD `releng/15.1` (S1a), `share/mk`:
`bsd.progs.mk` gathers the sources that more than one of `PROGS` names
into `_PROGS_COMMON_SRCS` and their objects into `_PROGS_COMMON_OBJS`,
makes each program's target depend on those objects, and builds each
program in a sub-make with `_RECURSING_PROGS` and `PROG` set and
`DEPENDFILE=.depend.<program>`. `bsd.dep.mk` adds `-MD -MF` to the compile
of an object only when it is in `DEPENDOBJS`, made from `OBJS` or `SRCS`,
and reads back only the dependency files of `DEPENDOBJS`; in the top-level
make, where no program is chosen, these are empty, so the shared objects
are compiled there without dependency files. Without one, an object is
guessed to depend on its source only. Our `tests/Makefile` names
`_PROGS_COMMON_OBJS` and `_RECURSING_PROGS`, internal names of
`bsd.progs.mk`, and no code of it.

#### K338. Several raw HCI sockets on one adapter: who gets each event (2026-12-27, Read)
For docs/engine.md, rule 8. FreeBSD `releng/15.1` (S1a),
`sys/netgraph/bluetooth/socket/ng_btsocket_hci_raw.c:499-532`: for each
packet from a node, the kernel walks every raw HCI socket, skips one bound
to another node or whose filter refuses the packet
(`ng_btsocket_hci_raw_filter()`), and gives each of the others its own
copy (`m_dup`, `sbappendaddr`). So two sockets on one adapter both receive
an event that both filters let through.

#### K340. HCI values for `hci_codes.h`, looked up again (2026-12-27, Read)
For Q3 (review C1). `refs/Core_v7.0.pdf`. Vol 4 Part E: the OGF of the
Link Control commands is 0x01 (7.1) and of the Controller and Baseband
commands 0x03 (7.3); OCFs 7.1.33 User Passkey Request Negative Reply
0x002F, 7.1.35 Remote OOB Data Request Negative Reply 0x0033, 7.3.50
Write Inquiry Mode 0x0045, 7.3.58 Read Simple Pairing Mode 0x0055; event
codes 7.7.33 Inquiry Result with RSSI 0x22, 7.7.38 Extended Inquiry Result
0x2F, 7.7.40 IO Capability Request 0x31, 7.7.41 IO Capability Response
0x32, 7.7.42 User Confirmation Request 0x33, 7.7.43 User Passkey Request
0x34, 7.7.44 Remote OOB Data Request 0x35, 7.7.45 Simple Pairing Complete
0x36. Vol 1 Part F, the error codes: 2.5 Authentication Failure 0x05, 2.6
PIN or Key Missing 0x06, 2.7 Memory Capacity Exceeded 0x07, 2.11
Connection Already Exists 0x0B, 2.12 Command Disallowed 0x0C, 2.19 Remote
User Terminated Connection 0x13, 2.24 Pairing Not Allowed 0x18, 2.31
Unspecified Error 0x1F, 2.58 Connection Terminated due to MIC Failure
0x3D. Read in our `sys/netgraph/bluetooth/include/ng_hci.h` (from S1a,
changed): it names the opcode macro, both OGFs, 14 of the commands
`classic.c` sends (three SSP replies without the usual `NG_HCI_OCF_`
prefix) and 8 of its events, but none of the above, nor any error code
or the LE resolving-list commands that `hci.c` defines.

#### K352. GATT notifications and indications: the rules (2026-12-27, Read)
For F6b2b. `refs/Core_v7.0.pdf`, Vol 3. Part F: 3.4.7.1
ATT_HANDLE_VALUE_NTF, opcode 0x1B, a handle and a value of 0 to
ATT_MTU-3 octets, ignored if either is invalid; 3.4.7.2
ATT_HANDLE_VALUE_IND, 0x1D, the same fields, which the client shall
confirm with ATT_HANDLE_VALUE_CFM (3.4.7.3, 0x1E), even when invalid,
then discarding it; a longer value is cut to ATT_MTU-3 and the rest read
with Read Blob. Part G: 3.3.1.1, the property bits, Notify 0x10 and
Indicate 0x20, each requiring a Client Characteristic Configuration
descriptor; 3.3.3.3, that descriptor (UUID 0x2902), two octets, bit 0
Notification and bit 1 Indication, each to be set only if the
characteristic has the matching property; with both set the server
notifies unless a higher layer wants acknowledgment, and may refuse
both; the default 0x0000; one descriptor between a client and a server
whatever the number of bearers; 4.10 and 4.11, the procedures. Read in
our code: `gatt.h`'s `GATT_PROP_NOTIFY`, `GATT_PROP_INDICATE`,
`GATT_CCC_NOTIFY`, `GATT_CCC_INDICATE` and `GATT_UUID_CCC` match;
`att.c` confirms each indication after passing it on and ignores
ATT_MULTIPLE_HANDLE_VALUE_NTF, which we never enable.

#### K356. A build within the same second (2026-12-28, Read)
Found in K349 and met again in K353: a source edited by a script in the
same second as its object was built was not rebuilt. The cause is in
FreeBSD's `make`: `contrib/bmake/dir.c` (`releng/15.1`, about lines 424
to 432) keeps each file's `st_mtime`, whole seconds, so the two times are
equal and the object counts as up to date. No Makefile rule can tell them
apart, and `make` is not this project's, so nothing is changed in the
build: docs/settings.md now says that a script editing a file straight
after a build removes that file's object first, or waits a second, as
K349 and K353 did. K332's other problem, shared test objects left stale
by a changed header, was already mended in K336. A small fix as D179,
agreed in the session; only read and written, nothing built.

#### K364. G2b2c: Numeric Comparison and the passkey notification (2026-12-28, Read)
Read in `refs/Core_v7.0.pdf`. Vol 3 Part C 5.2.2.6 (pages 1271 to
1272), Table 5.7, with the initiator DisplayYesNo: a DisplayYesNo
responder gives "Numeric Comparison: Both Display, Both Confirm",
authenticated; a KeyboardOnly responder "Passkey Entry: Initiator
Display, Responder Input", authenticated; DisplayOnly and NoInputNoOutput
responders automatic confirmation, unauthenticated. The table applies
only if one or both devices set an Authentication_Requirements value
with MITM Protection Required; if neither does, stage 1 works as if
both were DisplayOnly (numeric comparison with automatic confirmation).
Vol 4 Part E: 7.7.48 User Passkey Notification (0x3B; BD_ADDR, 6
octets; Passkey, 4 octets, 0x00000000 to 0x000F423F; given when the
local device is DisplayOnly or DisplayYesNo and the remote KeyboardOnly,
only with Simple Pairing enabled); 7.3.1 Set Event Mask: bit 49 IO
Capability Response, 50 User Confirmation Request, 58 User Passkey
Notification, 59 Keypress Notification, "All other bits Reserved for
future use" (54 and 57 among them); Key_Type 0x05 and 0x08
authenticated, as K276. Read in this tree: `ng_hci_evnt.c:129` passes
0x3B on; a stock kernel drops it (K211). Read in releng/15.1's
`sys/netgraph/bluetooth/include/ng_hci.h:283`:
`NG_HCI_EVMSK_USER_PASSKEY_NOTIFICATION` is `0x0200000000000000`, bit
57, where 7.3.1 gives bit 58; not used here.

#### K377. F6b2c: Service Changed for clients, the rules (2026-12-28, Read)
For F6b2c, adding to K266. `refs/Core_v7.0.pdf` (checksum as S3), Vol 3
Part G. 2.5.2 (pages 1440 to 1441): for a client without a bond that does
not read the Database Hash, "the attribute cache is valid only during the
connection", and such a client "shall receive an indication when the
service change occurs only during the current connection"; a client
receiving the indication "shall consider its attribute cache invalid over
the affected Attribute Handle range"; "Any outstanding request
transaction shall be considered invalid if the Attribute Handle is
contained within the affected Attribute Handle range"; service discovery
comes before any service with an attribute in the range is used; the
range runs from the start to the last handle of the changed service
definition, and 0x0001 to 0xFFFF asks for everything to be found again; an
indication during a discovery may, with the Database Hash, let it go on.
7.1 (pages 1490 to 1491): Service Changed (0x2A05) has the property
Indicate (0x20) and is neither readable nor writable; indications are
"considered lost" if the client has not enabled them in the Client
Characteristic Configuration; "The client shall support Characteristic
Value Indication of the Service Changed characteristic"; one instance in
the GATT service; it exists only if the services can change; its handle
"shall not change if the server has a trusted relationship with any
client". Read in our code: `gatt.c:218` passes a Service Changed
indication of exactly 4 octets on as start and end when start is not 0
and start <= end, to every subscriber to the handle, each subscriber
allowed to leave during the delivery; `gatt_watch_changed()` shares the
CCC with other subscribers, as HOGP's; `le_browse.c` keeps one layout for
each connection, found on the first `gatt-list` (F6b1), and does not
watch Service Changed, so today a non-HID device's layout and watches stay
in use after a change.

#### K477. HIDP: unplug, suspend, link loss and refreshing encryption (2026-12-30, Read)
S24 (HIDP v1.1.2). 3.1.2.2, Table 3.3: HID_CONTROL is message type 1
(bits 7..4); operation 3 SUSPEND, 4 EXIT_SUSPEND, 5
VIRTUAL_CABLE_UNPLUG; an unsupported operation is ignored by the
device. 3.1.2.2.2: SUSPEND tells the device it may power down logic not
needed to wake the host, and it may disconnect; "If the Bluetooth HID
Host exits suspend mode, then it shall send an EXIT_SUSPEND Control
Operation request to any connected Bluetooth HID devices". 3.1.2.2.3:
either side may send VIRTUAL_CABLE_UNPLUG; the sender and the recipient
"shall destroy or invalidate all Bluetooth bonding and Virtual Cable
information" stored for the other; the recipient "shall not send a
HANDSHAKE message but shall acknowledge this command by sending back an
L2CAP Disconnect Request signal for the Interrupt channel", then for
Control, then "should" disconnect the ACL link if no other profile uses
it, and "should discard any control transfers which are pending"; it is
the only HID_CONTROL a device may send, and a host "shall ignore all
other HID_CONTROL messages sent by Bluetooth HID devices". 3.2.1.3:
HID_CONTROL has no HANDSHAKE response. 4.5: a device with a Virtual
Cable declares HIDVirtualCable TRUE; 4.5.1: the cable is established
once both channels are open; 4.5.2: an unplug destroys the bond on both
sides, and "L2CAP or ACL disconnections shall NOT be interpreted as a
Virtual Cable Unplug event". 5.2.2: the channels close Interrupt first,
then Control; a baseband disconnection without closing them means both
"shall be treated as having been closed simultaneously". 5.3.4.11
(HIDRemoteWake, 0x020A): the host "may" send SUSPEND to a device able to
wake it. 5.4.3.4.3, headed Backwards Compatibility, applies to devices
"compliant to Bluetooth Core Specification versions prior to
v2.1+EDR"; its bullets include encryption before the Control channel
(K469) and stopping and restarting encryption at least once per clock
rollover period (about 23.3 hours). This corrects K469, which gave those
bullets without their heading; D468's reading of the encryption rule is
also in Core (K470, Vol 3 Part C 5.2.2.2) and stands. S3 (Core v7.0),
Vol 0, Part D, Table 4.2: Encryption Pause and Resume came in 2.1 + EDR,
a type 1 feature (a Controller feature the Host cannot configure,
Table 4.1). Vol 2, Part H, 1.3: if both devices support it, "the
encryption keys shall be refreshed by the Link Manager at least once
every 2^28 ticks of the Bluetooth clock (about 23.3 hours) when E0
encryption is used"; 1.2: without encryption pause, stopping and
restarting encryption "can cause user data to be sent in the clear or a
disconnection to occur". Vol 2, Part C, 4.2.5.8: the Link Manager
refreshes by pausing and resuming at once; if not refreshed before the
rollover "the link shall be terminated immediately"; 3.3 (feature
definitions): the pause sequences are used only when both sides set the
Pause Encryption bit. S1a (FreeBSD 15.1): `ng_l2cap` disconnects an ACL
link `discon_timo` seconds after its last channel closes, 5 by default
(`ng_l2cap_main.c:121`, `ng_l2cap_misc.c:196-217`). `hgame` maps Generic
Desktop X, Y, Z, Rx, Ry, Rz to ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY,
ABS_RZ (`sys/dev/hid/hgame.c:65-70`). S1 (`main`): `ps5dsense` matches
only BUS_USB, vendor Sony, product 0x0ce6 (line 257); it replaces the
controller's report descriptor with its own (`ps5ds_rdesc`, lines 73 on,
set by `hid_set_report_descr()` at 369-370), which names the right stick
Rx and Ry and the L2 and R2 triggers Z and Rz (lines 78-88), and then
maps those usages unchanged (229-234). `ps4dshock` does the same
(`ps4dshock_rdesc`, line 69, set at 1125-1126). `xb360gp` maps X, Y, Rx,
Ry, Z, Rz unchanged (`xb360gp.c:87-92`). So FreeBSD's gamepad drivers
give programs the right stick on ABS_RX and ABS_RY and the triggers on
ABS_Z and ABS_RZ; `hgame`, for other controllers, keeps the device's own
names.

#### K482. What EBUSY means on a Classic L2CAP connect (2026-12-30, Read)
S1a (FreeBSD 15.1): `ng_btsocket_l2cap_result2errno()` in
`sys/netgraph/bluetooth/socket/ng_btsocket_l2cap.c` (line 2865) turns an
HCI status of 0x0c, "Command disallowed", into EBUSY (lines 2909-2910);
this project's copy keeps the mapping (line 3124). Used by task G7e's
draft for K480's "SDP: Device busy".

#### K489. ps5dsense_bt adapted from ps5dsense; where modules install (2026-12-31, Code)
`freebsd/sys/dev/hid/ps5dsense_bt.c` is adapted from S1's (`main`)
`sys/dev/hid/ps5dsense.c` (BSD-2-Clause, Copyright 2020 Vladimir
Kondratyev and 2026 Christos Longros; checked in the file), whose notice
is kept verbatim with this project's line below it: the map macros, with
`.flat = 15` on the sticks and none on the triggers
(`ps5dsense.c:215-224`), the evdev codes for buttons 1 to 13 and button
14 left unmapped (235-249), the Game Pad top-level collection in the
device table (256-259), and `hgame_hat_switch_cb` for the hat (252).
The probe, attach, detach and module declarations follow this
project's `xbox_btgp.c` (K441), which has them from FreeBSD's
`xb360gp.c`. Changed: the device's own report descriptor is kept, not
replaced (ps5dsense's `ps5ds_rdesc` is for USB's layout, K477), and its
usages are mapped instead: Z and Rz to ABS_RX and ABS_RY, Rx and Ry to
ABS_Z and ABS_RZ (the layout K452 read); matching by
`HID_BVP(BUS_BLUETOOTH, 0x054c, 0x0ce6)`; `hgame_final_cb` for
ps5dsense's own `ps5ds_final_cb`, which is the same
(`ps5dsense.c:261-274`, `hgame.c:170-183` in S1a); no LEDs, output
report, touchpad, sensors or button 15 (KEY_MICMUTE, which this report
has no bit for: buttons 1 to 14, K452). `hgame_hat_switch_cb()` reads
values from 0 and anything above 7 as the centre (`hgame.c:85-105` in
S1a), as this report's hat (0 to 7 with a null state) needs.
`ds_desc` in `freebsd/tests/sys/hid/bthid_descs.h` is the controller's
own descriptor, the 320 octets of bluetoothd's `tests/ds_desc.h` (K452);
it holds no address or key. S1a `share/mk/bsd.own.mk:173`:
`KMODDIR?= /boot/modules`, so a module's plain `make install` puts it
there.

### Decisions

The reasons, and what was not chosen, are in ROADMAP.md. This table records
what each decision rests on. The project owner made D1 to D20 on 2026-12-22.
D21 onwards were settled while writing the specifications the owner asked
for, and are proposals until the owner or a test changes them.

| Id | Decision | Roadmap | Rests on |
| --- | --- | --- | --- |
| D19 | Facts from `fbsd-ble` are confirmed and recorded at their original source | Rule 5 | Owner's rule. K4, K15, K16, K17, K20, K23 and the licence check (K26) were re-sourced under it the same day. |
| D25 | `blued` is a reference only; its lessons became rules for the Casper service | 3.6 | K35 to K39 |
| D36 | What is kept, changed, rewritten or dropped from `fbsd-ble`, as in `docs/reuse.md`, copied unchanged first and then altered. Asked for by the owner; the details are proposals | 4 | K53, K16, K19, K27, K34 |
| D46 | `LICENSE` holds the BSD-2-Clause text, copied word for word from the first licence in FreeBSD's `COPYRIGHT` file, with the copyright line "2026 fbsd-bt-update contributors" for now. The holder's name was chosen by the owner and may change | 1 | Rule 1; S1, `COPYRIGHT`, lines 7 to 26, compared on 2026-12-23 with a copy fetched by commit ID from FreeBSD's GitHub mirror |
| D47 | Files of the FreeBSD source tree itself (S1, S1a) that carry no licence notice may be used: their origin is clear and FreeBSD's `COPYRIGHT` covers them, which is the "clear origin" of rule 3. This does not reach other repositories, even forks of FreeBSD: `freebsd-bthid` stays excluded (K9, X3). Decided by the owner | 3.7 | K59; S1, `COPYRIGHT` |
| D48 | Task 2: FreeBSD's Netgraph Bluetooth source is imported unchanged under `freebsd/`, with its module Makefiles and the manual pages `ng_hci.4` and `ng_btsocket.4`, so that every file we later change first appears as FreeBSD has it. Taken with `git archive` at S1 and checked file by file by git object ID: all 58 equal. `ng_ubt` comes along but is not changed (`docs/reuse.md`). The scope was decided by the owner | 4 | K59, D47 |
| D65 | An entry added in error may be removed, not only corrected, with the owner's permission each time (rule 8). First used for two entries about the development laptop's sound setup, which is not part of the project (removed in `d5f842f`). Decided by the owner | — | — |
| D71 | B3 keeps `fbsd-ble`'s `gatt.c` whole while renaming, then splits out `att.c` as its own step: the ATT layer there must work differently inside, not merely move, and the 18 old tests unchanged check it. Decided by the owner | 3.13 | K104, K105 |
| D75 | In task A9, S2's auto-connect commits go in as one unchanged commit with their manual pages, though over 300 lines, since splitting them would make a state that never existed and has known faults; the Peripheral-role fix (K112) follows as its own commit; K113 is fixed later in A9, beside K57. Decided by the owner | 3.1 | K111, K112, K113 |
| D106 | E4a and E4b agreed as in docs/tasks.md; E4c added (base's `hcsecd` and `bthidd` on our kernel). The AX201 fix (S2 `71d5549`) is kept in this project as its own driver patch, task L3, since it belongs to neither stack; corrects docs/reuse.md's "drop". How E4b notices the adapter going is still being discussed. Decided by the owner | 3.7 | K46, K173, K174 |
| D162 | Admitted as sources, by the owner: documents of other bodies that a Bluetooth SIG specification names as normative references and the SIG hosts, here the 1394 Trade Association's AV/C General Specification 4.1 and AV/C Panel Subunit Specification 1.1, named by AVRCP v1.6.3 (S19, S20). Used as the SIG's specifications are: formats and constants looked up and cited by section, no text copied, the files kept out of git (rule 12). Rule 1 extended | Rules 1, 12 | S17, S19, S20 |
| D180 | (Corrected by D181.) PROVENANCE.md split, by the owner: it records sources and their licences, code taken or adapted from elsewhere, and the origin of facts, as first intended; test results, laptop runs and project decisions go to a new `docs/log.md`, existing ones moved there word for word with their numbers (task P1). Rule 8 (entries are not rewritten) applies to PROVENANCE.md only; docs/log.md is an ordinary log. An entry holding any source fact stays whole; facts seen on hardware move with their test record and are cited by it. Rule 8 traced: in the first commit (`e483818`), from the owner's planning documents (S13) or that session, not from `fbsd-ble`; changed once by D65 | docs/tasks.md (P1); rules 7 and 8 | S13, D65, D179 |
| D181 | Corrects D180 on mixed entries, by the owner, after the counts: an entry is sorted by its main subject. It stays in PROVENANCE.md if it is mainly a reading of a source (labelled Read, Reported or Observed) or about a licence or code taken or adapted from elsewhere; a test or laptop report moves whole to docs/log.md even if it cites a source on the side, its citations kept there word for word. Estimated: about 149 K and 22 D entries stay, PROVENANCE.md from about 500 KB to about 200 KB, against about 310 KB had any source fact kept an entry. A full check of where facts came from may then need docs/log.md as well | docs/tasks.md (P1) | D180 |

The engine split and unified bond record come from S8, the bridge layering
from S7, and many of the design's safeguards, such as one descriptor per
device, the ATT queue and holding HID reports until their IDs are known,
from S13.

#### K388. S2: the evdev event layout, and what can hold up `bluetoothd`'s loop (2026-12-29, Read)
For `tools/mouse-gaps.py`, from FreeBSD releng/15.1 (`../freebsd-src-15.1`
at `3eb35a58c777`), both files BSD-2-Clause (Tymoshenko, Kondratyev):
`sys/dev/evdev/input.h` (SHA-256 begins `cd30f12e285f849d`), `struct
input_event` is `struct timeval time; uint16_t type; uint16_t code;
int32_t value;`; `sys/dev/evdev/input-event-codes.h` (`fc9c4946818cefce`):
`EV_SYN` 0x00, `EV_REL` 0x02, `SYN_REPORT` 0, `SYN_DROPPED` 3.
`sys/sys/_timeval.h`: `time_t tv_sec; suseconds_t tv_usec;`;
`sys/x86/include/_types.h` and `sys/sys/_types.h`: on LP64 `__time_t` is
64 bits and `__suseconds_t` a `long`, so the event is 24 bytes, as Python's
`struct.calcsize("@qlHHi")` gives. No code copied; the layout and four
numbers only.

The reading of S2's step 1, of this repository at `4677513`:
`bluetoothd.c` runs one `kevent` loop, calling `clients_run()` and
`daemon_run()`; the ATT and SMP sockets are made `SOCK_NONBLOCK` by
Casper (`priv.c`, `cmd_connect`), the HCI socket and client sockets are
read with `MSG_DONTWAIT` and clients written with `MSG_DONTWAIT`
(`hci.c:548`, `client.c:294`, `:1544`). What waits: (1) every 5 s
(`CHECK_MS`, D107) `daemon_check()` calls `le_adapter_id()`, a Casper
round trip whose `node_id()` makes an `SIOC_HCI_RAW_NODE_LIST_NAMES`
ioctl; in `ng_btsocket_hci_raw.c` that sends `NGM_LISTNAMES` and
`msleep`s for the answer up to `ng_btsocket_hci_raw_ioctl_timeout`, 5 s;
(2) `device_store_save()` writes a file, `fsync`s it, renames it and
`fsync`s the directory (`device_store.c:698`), called on pairing,
settings, a device's first abilities or report map, and the reconnect
default (`daemon_devices.c`, `daemon_pair.c`); not on a client's GATT
request; (3) Casper round trips to attach an adapter, open a channel or
`/dev/bthid` (`priv_adapter_attach`, `priv_bthid_open`); (4) `syslog`.

#### K390. A correction to K388 (2026-12-29, Read)
Casper's handler that makes the ATT and SMP sockets `SOCK_NONBLOCK` is
`cmd_l2cap_connect` in `priv.c`, not `cmd_connect` as K388 says.

#### K392. F5c: when address resolution may be switched, and what the kernel leaves pending (2026-12-29, Read)
`refs/Core_v7.0.pdf` (checksum as S3), Vol 4 Part E 7.8.44, LE Set Address
Resolution Enable (OCF 0x002D), pages 2423 to 2424: "This command shall not
be used when: Advertising (other than periodic advertising) is enabled,
Scanning is enabled, or an HCI_LE_Create_Connection,
HCI_LE_Extended_Create_Connection, or
HCI_LE_Periodic_Advertising_Create_Sync command is pending"; enabling it when
enabled, or disabling it when disabled, has no effect. Our kernel,
`freebsd/sys/netgraph/bluetooth/hci/ng_hci_ulpi.c`:
`ng_hci_le_set_autoconnect()` with auto-connect off cancels only when
`le_initiating && le_background`, so a connection asked for directly (a
deferred request, as for `btctl connect`) stays pending until it completes,
fails or times out; `ng_hci_le_initiate()` starts the oldest deferred
request first. `bluetoothd`'s `hci.c` (at `b113a6b`) turns auto-connect off
before the resolving list's steps (`rs_start()`), parks them while its own
scan runs, and otherwise retries Command Disallowed `HCI_RETRIES` (20)
times `HCI_RETRY_MS` (50 ms) apart; then `res_done()` takes the refusal
as final: for Enable off it sets `no_privacy`, as if the adapter could not
resolve, for Enable on it logs the warning of K389, and in both the
accept list is then marked as given, so the same list is not written
again. What was pending at 11:25:01 is not known from reading; no HCI
trace was taken.

#### K407. pkg's package files, as get-source.sh uses them (2026-12-30, Read and Tested)
Read in S23: `pkg-rquery(8)` gives a package's installed size (`%s`, `b`
for bytes, `h` for human-readable) and no field for the download size;
`pkg-fetch(8)` takes `-U` (no catalogue update), `-y` (assume yes) and
`-o` (where to put the files). Tested on the laptop, as an ordinary user:
`pkg fetch` with nothing on standard input prints "N MiB to be
downloaded", asks, and fetches nothing; with `-y` it fetched
`FreeBSD-src-sys-15.1p8` into `-o`'s `Hashed/` folder, and pkg offered no
older version than the newest. `pkg query -F file` reads a package file
that is not installed. In a package's file list (`%Fp %Fs`, and
`+MANIFEST` in the file) each sum is `1$` and a SHA-256 in hex: of the
file's contents for a regular file, and of the link's target text for a
symbolic link. All 33,186 regular files and 62 links of
`FreeBSD-src-sys-15.1p8` matched by that rule, unpacked with `tar`. The sum
`FreeBSD-kernel-generic-15.1p8` records for `/boot/kernel/kernel` is the
running kernel's (`d54a8a06eb4f4793`), and that file holds the running
kernel's `uname -v` string. `pkg check -s` exits 1 when a file differs and
0 when none does.

#### K420. patch(1)'s backups, and 15.2's Bluetooth files (2026-12-30, Read)
Read in S1 and S1a, `usr.bin/patch/backupfile.c` line 220: the backup
types patch's `-V` takes are `none`, `never`, `simple`, `nil`, `existing`,
`t` and `numbered`, `none` meaning no backup; patch(1) lists only the
others. Read in S1b against S1a and S1: of the files the patches cover,
15.2 changes `ng_l2cap_llpi.c` (one message, "staring" to "starting"),
`ng_hci.4` and `ng_btsocket.4`, each now the same as in S1; 13 files of
`sys/netgraph/bluetooth` still differ between S1b and S1. Outside them,
15.2 changes `sys/dev/hid/hidbus.h`: `HIDBUS_IVAR_USAGE` now starts at
`BUS_IVARS_PRIVATE`, which moves every hidbus ivar number, and
`bthid.c` uses that header; it adds `ps5dsense`, and changes `ietp.c`
and `u2f.c`. `newvers.sh` there says `REVISION="15.2"`,
`BRANCH="RELEASE"`.

#### K424. main since S1, in the patched paths (2026-12-30, Read)
Read in S1c against S1: of the files the patches cover, only
`drivers/ubt/ng_ubt_intel.c` changed: before computing `datalen`, the
event's length is now refused if it is less than
`UBT_HCI_EVENT_COMPL_HEAD_SIZE + 1` or more than
`UBT_INTEL_MAX_EVT_SIZE - sizeof(struct ubt_hci_evhdr)` (a check against
underflow and reading past the buffer). This project's copy does not
have it. Outside them, `sys/dev/hid/hid.h` adds `HUP_WACOM_DIGITIZERS`
(0xff0d), and `hidrdesc.h` and `hpen.c` changed.

#### K427. main's length check in ng_ubt_intel.c, adopted (2026-12-30, Code)
The six lines K424 describes, copied unchanged from S1c's
`sys/netgraph/bluetooth/drivers/ubt/ng_ubt_intel.c`
(`ubt_intel_get_img_type()`, before `datalen` is computed) into
`freebsd/`'s copy, BSD-2-Clause as the file. This project's AX201 fix
(L3, K195) calls that function. The file now differs from S1c only by
that fix, and every other patched file is the same in S1 and S1c, so
`freebsd/`'s kernel files are main's at S1c with this project's changes.


#### K432. hgame maps only Generic Desktop axes; Simulation page 0xC4 and 0xC5 (2026-12-30, Read)
`hgame_map` (`sys/dev/hid/hgame.c:62-74`, BSD-2-Clause; the same in
15.1 and S1) maps buttons 1 to 57 and, on the Generic Desktop page only,
X, Y, Z, Rx, Ry and Rz to `ABS_X` to `ABS_RZ`, the hat switch and the
D-pad usages; any other usage in a Game Pad or Joystick collection gets
no evdev event. FreeBSD's usage table names page 2 "Simulation
Controls", and in it 0xC4 "Accelerator" and 0xC5 "Brake"
(`share/misc/usb_hid_usages:84,125,126`; the file has no licence header
and only these facts were taken). evdev has `ABS_GAS` (0x09) and
`ABS_BRAKE` (0x0a) (`/usr/include/dev/evdev/input-event-codes.h:785-786`
on 15.1).

#### K437. hgame's hat switch assumes a logical minimum of 0 (2026-12-30, Read)
`hgame_hat_switch_cb()` (`sys/dev/hid/hgame.c:85-105` in 15.1, BSD-2-Clause)
indexes its nine-entry table, up first and centre last, with the field's
raw value (`idx = MIN(nitems(hat_switch_map) - 1, (u_int)ctx.data)`,
line 102), without subtracting the field's logical minimum. A hat
declared from 1 to 8 with a null state, reporting 0 when released, is
therefore read one step round: released as up, up as up-right, right as
down-right. `hidmap` checks values against `lmin` and `lmax` for keys and
plain axes (`hidmap.c:225-282`), not for a callback.

#### K439. Consumer usage 0xB2 is Record; evdev's KEY_RECORD (2026-12-30, Read)
FreeBSD's usage table names page 12 "Consumer" and in it 0xB2 "Record"
(`share/misc/usb_hid_usages:609,681`). evdev has `KEY_RECORD` (167)
(`/usr/include/dev/evdev/input-event-codes.h:237` on 15.1).

#### K441. xbox_btgp adapted from xb360gp and hgame (2026-12-30, Code)
`freebsd/sys/dev/hid/xbox_btgp.c` is adapted from FreeBSD 15.1's
`sys/dev/hid/xb360gp.c` (`3eb35a58c777`, BSD-2-Clause, Copyright 2020
Vladimir Kondratyev and Val Packett), whose notice is kept verbatim with
this project's line below it: the map macros with xb360gp's `fuzz`
(16), the evdev codes for each button and axis, the probe, attach and
detach on `hidmap`, `hgame_final_cb` and the module declarations.
Changed: no identify method, quirk or LED report (the controller has
its own Report Map, and xb360gp's LED report is for the Xbox 360 pad);
matching by `HID_BVP(BUS_BLUETOOTH, 0x045e, 0x0b13)` with
`HID_TLC(HUP_GENERIC_DESKTOP, HUG_GAME_PAD)` and `HIDMAP_PROBE`, as
`ps4dshock.c` does for USB (`ps4dshock.c:773-780`, `1130-1138`); the
button numbers, axes and Share from K438 and K440; the triggers on
Simulation Controls (K432); `struct hidmap` as softc, as `ps4dshead`
has. `xbox_btgp_hat_switch_cb()` is `hgame_hat_switch_cb()`
(`hgame.c:85-105`, same licence and authors) with the logical minimum
taken off and out-of-range values read as the centre (K437). The usage
numbers 0xC4, 0xC5 and 0xB2 are K432 and K439. `opt_kbd.h` in the
module's `SRCS` as `sys/modules/hid/xb360gp/Makefile` has it, since
`evdev.h` includes `kbdreg.h`, which needs it. The `flat` of 2048 for
the sticks is this project's (Judgement): K438 saw them rest up to about
1,800 from the centre, more than xb360gp's 128. `xbox_desc` in
`freebsd/tests/sys/hid/bthid_descs.h` is the controller's own Report
Map, as it sent it (K433), not written from FreeBSD's sources as K79's
descriptors were; it holds no address or key.

#### K450. Classic HID: what HIDP, DI and Assigned Numbers say (2026-12-30, Read)
S24 (HIDP). **Channels:** two L2CAP channels, Control and Interrupt
(5.2), on PSMs 0x0011 HID_Control and 0x0013 HID_Interrupt (S6, 2.5);
the Control channel is opened first and closed last; the connection is
established when both are open; a baseband disconnect closes both at
once (5.2.2). A host in Report Protocol Mode uses an MTU of at least 672
(5.2.3.1). **Messages** (3.1.1, Table 3.1): one header octet, type in
bits 7..4 and a parameter in 3..0: HANDSHAKE 0 (device only, Control
only; results 0 SUCCESSFUL, 1 NOT_READY, 2 ERR_INVALID_REPORT_ID, 3
ERR_UNSUPPORTED_REQUEST, 4 ERR_INVALID_PARAMETER, 0xE ERR_UNKNOWN, 0xF
ERR_FATAL), HID_CONTROL 1 (3 SUSPEND, 4 EXIT_SUSPEND, 5
VIRTUAL_CABLE_UNPLUG; the only one a device may send is the unplug),
GET_REPORT 4 (bit 3 Size: a 2-octet little-endian BufferSize follows;
bits 1..0 report type 1 Input, 2 Output, 3 Feature; a Report ID octet
follows when the descriptor declares IDs), SET_REPORT 5, GET_PROTOCOL 6,
SET_PROTOCOL 7 (bit 0: 0 Boot, 1 Report; the default is Report),
GET_IDLE 8 and SET_IDLE 9 deprecated (a host shall not send GET_IDLE and
should not send SET_IDLE), DATA 0xA (bits 1..0 report type, 0 Other),
DATC 0xB deprecated (shall not be sent). DATA is the only type on the
Interrupt channel: input reports from the device, output reports to it
(3.2.2); a report whose length does not match the descriptor, or whose
ID is unknown, is ignored (3.2). A host has at most one Control transfer
outstanding, apart from an unplug (3.2.1); SET_* is answered by
HANDSHAKE, GET_* by DATA or an error HANDSHAKE. **Virtual cable** (4.5,
3.1.2.2.3): either side may send VIRTUAL_CABLE_UNPLUG; both then delete
the bond; the receiver answers by closing Interrupt, then Control, not
by HANDSHAKE; an L2CAP or ACL disconnect is not an unplug (4.5.2).
**Reconnection** (5.4.2, Table 5.7): HIDReconnectInitiate (0x0205) TRUE
means the device pages the host, which must be page scanning;
HIDNormallyConnectable (0x020D) TRUE means the device stays in page scan
and the host may page it; a device-initiated reconnection is followed by
the device opening Control and Interrupt again; attempts may stop after
about 30 s (5.1.5). The host sets the link supervision timeout,
HIDSupervisionTimeout (0x020C) as a guide, 2 s if absent (5.1.6).
**SDP record** (5.3.3, Table 5.3): service class 0x1124; Protocol
Descriptor List with the Control PSM; Additional Protocol Descriptor
Lists (0x000D) with the Interrupt PSM; HIDParserVersion 0x0201,
HIDDeviceSubclass 0x0202, HIDCountryCode 0x0203, HIDVirtualCable
0x0204, HIDReconnectInitiate 0x0205, HIDDescriptorList 0x0206 (a
sequence of (type, data) pairs, type 0x22 Report, data an octet array
as a text string, 5.3.4.7), HIDLANGIDBaseList 0x0207, HIDBatteryPower
0x0209, HIDRemoteWake 0x020A, HIDNormallyConnectable 0x020D,
HIDBootDevice 0x020E. **Security** (5.4.3): SSP, legacy pairing,
encryption and Security Mode 4 required; a host shall offer unbonding
other than the unplug; when pairing as it opens the Control channel, a
host should ask for General Bonding (5.4.3.4.1); with a bonded device,
encryption shall be on before the host opens the Control channel or
answers a Connect Request with success (5.4.3.4.3, stated for devices
before v2.1+EDR); a wrong or missing link key shall not start pairing
by itself but drop the link; encryption is restarted at least once per
clock rollover, about 23.3 hours. S15 (DI), 5: the PnP Information
record (service class 0x1200, S6) has SpecificationID 0x0200, VendorID
0x0201, ProductID 0x0202, Version 0x0203, PrimaryRecord 0x0204 and
VendorIDSource 0x0205 (1 Bluetooth SIG, 2 USB-IF).

#### K451. Classic HID in FreeBSD's source today (2026-12-30, Read)
S1, BSD-2-Clause throughout (`usr.sbin/bluetooth/bthidd/*`,
`bthidcontrol/*`, `lib/libsdp/*`). `bthidd` listens on PSMs 0x11 and
0x13 for any address (`server.c:85-148`) and also connects out
(`client.c`); it takes devices from `bthidd.conf`, which `bthidcontrol
query` writes after reading, through `libsdp`, the HID record's Protocol
Descriptor List, Additional Protocol Descriptor Lists,
HIDReconnectInitiate, HIDDescriptorList, HIDBatteryPower and
HIDNormallyConnectable, and the PnP Information record's VendorID,
ProductID and Version (`bthidcontrol/sdp.c:58-80, 116-170`). `libsdp`
opens its own L2CAP connection (`sdp_open()`); ROADMAP 3.6 and
casper.md section 5 already note that it needs a way to use a socket
opened elsewhere. In this project's kernel, `ng_l2cap` accepts every
incoming Classic ACL link at once (`ng_l2cap_lp_con_ind()` answers
LP_ConnectRsp with status 0x00, `ng_l2cap_llpi.c`), and an accepted L2CAP
socket on a Classic PSM is not held back for encryption (K56). So a
listening `bluetoothd` would have the Control channel accepted before
the link is encrypted, against HIDP 5.4.3.4.3 for bonded devices: to be
settled in the plan. `classic.c` has pairing, link keys and securing a
link to a paired device (G2b), but no L2CAP listener and no handling of
a device that connects to us.

#### K457. SDP, the client side (2026-12-30, Read)
S3 (Core v7.0), Vol 3, Part B. **Byte order** big-endian (4.1). **PDU**
(4.2): PDU ID (1 octet), TransactionID (2), ParameterLength (2), then
the parameters. IDs: 0x01 SDP_ERROR_RSP, 0x02/0x03 SERVICE_SEARCH
REQ/RSP, 0x04/0x05 SERVICE_ATTR REQ/RSP, 0x06/0x07
SERVICE_SEARCH_ATTR REQ/RSP. A response carries its request's
TransactionID; one request outstanding per connection (4). **Errors**
(4.4.1): SDP_ERROR_RSP with a 2-octet ErrorCode, 0x0001 to 0x0006
(version, record handle, syntax, PDU size, continuation state,
resources). **Continuation** (4.3): an InfoLength octet, at most 16,
then that many opaque octets; the client repeats the request with a new
TransactionID and the state; a response may be split anywhere, so a
partial response is only a slice of the whole. **SERVICE_SEARCH_ATTR_REQ**
(4.7.1): ServiceSearchPattern (a sequence of 1 to 12 UUIDs),
MaximumAttributeByteCount (2 octets, 0x0007 to 0xFFFF), AttributeIDList
(a sequence of 16-bit IDs or 32-bit ranges, high 16 bits first, in
ascending order), ContinuationState. **RSP** (4.7.2):
AttributeListsByteCount (2 octets, 0x0002 to 0xFFFF, never more than
the maximum asked), AttributeLists (when whole: a sequence of one
sequence per matching record, each of attribute ID and value pairs in
ascending ID order, only attributes with values), ContinuationState
(0 when complete). **Data elements** (3.2, 3.3): header octet, type in
the high 5 bits (0 nil, 1 unsigned, 2 signed, 3 UUID, 4 text, 5
boolean, 6 sequence, 7 alternative, 8 URL), size index in the low 3
(0 to 4: 1, 2, 4, 8, 16 octets, nil 0; 5, 6, 7: an 8, 16 or 32-bit
length follows); allowed sizes per type in Table 3.1 (UUID 2, 4 or 16;
text, sequence, alternative and URL only 5 to 7; boolean and nil size 0
index); a boolean other than 0 is true. **UUIDs** (2.5.1): 16 and
32-bit values are aliases within the Base UUID
00000000-0000-1000-8000-00805F9B34FB and are widened before comparing.
**Attributes** (5.1): ServiceRecordHandle is a 32-bit unsigned;
ProtocolDescriptorList a sequence of protocol descriptors, each a
sequence of a protocol UUID and parameters such as the L2CAP PSM as a
uint16 (or an alternative of such stacks); AdditionalProtocolDescriptor
Lists a sequence of ProtocolDescriptorLists (5.1.6). S6 (Assigned
Numbers): attribute IDs 0x0000 ServiceRecordHandle, 0x0001
ServiceClassIDList, 0x0004 ProtocolDescriptorList, 0x0009
BluetoothProfileDescriptorList, 0x000D AdditionalProtocolDescriptorLists;
protocol UUIDs 0x0100 L2CAP, 0x0011 HID Protocol; service class 0x1124
HID (with K450 for the HID attributes and 0x1200 PnPInformation).

#### K461. HIDP: report IDs in payloads (2026-12-30, Read)
S24 (HIDP). GET_REPORT (3.1.2.3, Table 3.4): in Report Protocol Mode a
1-octet ReportID follows the request octet only if the report descriptor
declares Report ID items, and not otherwise; the payload a device returns
(as DATA) has the Report ID first if IDs are declared, and none
otherwise; with the Size bit, a 2-octet BufferSize follows the ReportID.
SET_REPORT (3.1.2.4, Table 3.5): one report per transfer; if IDs are
declared for that report type, a 1-octet Report ID is the first octet of
the payload; the payload plus the header must be shorter than the MTU.
3.2: reports carried on Interrupt are asynchronous and not acknowledged;
those on Control are always started by SET_REPORT or GET_REPORT; in
Report Protocol Mode a report whose length does not match the descriptor,
or whose Report ID is not known, is ignored. HANDSHAKE (3.1.2.1, Table
3.2), HID_CONTROL (Table 3.3), Control transfers (3.2.1) and Interrupt
transfers (3.2.2) are where K450 says. These are the same rules as
bthid's for report IDs in data (docs/bthid.md, 4), so `classic_conn.c`
passes data through and adds or takes only the header octet.


#### K469. Security for a HID device connecting to us (2026-12-30, Read)
S24 (HIDP v1.1.2), 5.4.2: with HIDReconnectInitiate TRUE and
HIDNormallyConnectable FALSE the device restores the connection and the
host "shall enter page scan mode if it has created a Virtual Cable with
the device, the device is disconnected and the Bluetooth HID Host is
powered on"; the device pages the host, may switch roles, re-opens the
Control and Interrupt channels, and may authenticate the host (Table
5.7). 5.4.3.4.2: hosts "shall use Security Mode 4" with devices compliant
to the Core specification. 5.4.3.4.3: for a bonded device the host
"shall enable encryption … before sending an L2CAP Connect Request to
open the HID L2CAP Control channel and before sending an L2CAP Connect
Response with a result code of 'Connection Successful' (0x0000) after an
L2CAP Connect Request is received"; on a wrong or missing link key it
"shall not automatically initiate pairing, and shall disconnect the
link"; encryption is stopped and restarted at least once per clock
rollover (about 23.3 hours). S3 (Core v7.0), Vol 4, Part E, 6.16 and
7.3.24: Authentication_Enable (0x00 not required, 0x01 for all
connections) authenticates at connection setup, but "shall only apply
… when the remote device's Host or BR/EDR Controller does not support
Secure Simple Pairing or when the local Host does not support Secure
Simple Pairing"; Core v7.0 has no HCI command for an encryption mode
(Encryption_Mode appears only in LMP, LMP_ENCRYPTION_MODE_REQ). S1a
(FreeBSD 15.1): `rc.d/bluetooth` sets those two through `hccontrol
write_authentication_enable` and `write_encryption_mode` (lines
173-198), both off by default (264, 268); `bthidd`'s source has no
encryption check. This project's kernel: `ng_l2cap` sends an
L2CA_ConnectRsp of NG_L2CAP_PENDING and keeps the channel waiting for a
later one (`ng_l2cap_ulpi.c`, `ng_l2cap_l2ca_con_rsp_req()`), and gives
an encryption change to every channel of the link
(`ng_l2cap_llpi.c`, `ng_l2cap_enc_change()`). amd64 GENERIC has no
Bluetooth or netgraph lines; `ng_btsocket_l2cap.c` is built into
`ng_btsocket.ko`.

#### K470. L2CAP's pending answer, and the responding side's security (2026-12-30, Read)
S3 (Core v7.0), Vol 3, Part A, 4.3: an L2CAP_CONNECTION_RSP with result
"pending" shall be followed by another; results 0x0000 successful,
0x0001 pending, 0x0002 refused PSM not supported, 0x0003 refused
security block, 0x0004 refused no resources (Table 4.6); status, only
with pending, 0x0000 no further information, 0x0001 authentication
pending, 0x0002 authorization pending (Table 4.7). 6.2.2: after a
pending answer the requester uses ERTX, implementation-dependent, at
least 60 and at most 300 seconds. Vol 3, Part C, 5.2.2.2: in Security
Mode 4, with a sufficient link key and authentication not yet done, the
responder "shall authenticate the remote device and enable encryption
after the channel establishment request is received but before a
channel establishment confirmation … is sent"; a pending answer goes
out before security procedures that may prompt the user; if
authentication or pairing fails, "the result code shall be set to
0x0003 (connection refused - security block)". The same section ends:
if the remote device has indicated support for Secure Simple Pairing, a
channel request for a service other than SDP arrives, and encryption is
not yet enabled, "the local device shall disconnect the ACL link with
error code 0x05 - Authentication Failure" (5.2.2.1: an initiator in
Security Mode 4 pairs and enables encryption before sending its
request).

#### K500. The encryption key size: what Core v7.0 asks of a host (2026-12-31, Read)
Core v7.0 (`refs/Core_v7.0.pdf`), read for task H1. Vol 4 Part E 7.5.7,
HCI_Read_Encryption_Key_Size: OCF 0x0008 (in the Status Parameters
group, OGF 0x05, 7.5), command parameter Connection_Handle; returns
Status, Connection_Handle and Key_Size, "Encryption key size in octets";
"All BR/EDR Controllers shall implement this command"; an ACL connection
that is not encrypted gives Insufficient Security (0x2F). Vol 3 Part C
5.2.2.8: "A device shall enforce an encryption key with at least 128-bit
equivalent strength for all services that require Security Mode 4,
Level 4. For all other services that require encryption, a device shall
enforce an encryption key with at least 56-bit equivalent strength and
should enforce an encryption key with at least 128-bit equivalent
strength"; "After encryption has been enabled, the Host should check the
encryption key size using the HCI_Read_Encryption_Key_Size command".
Errata listed in Vol 1 (the security errata table): 26039, BR/EDR shall
no longer negotiate or use a key of fewer than 7 octets; 26041,
implementations shall not let a user set the encryption key size.

#### K501. Who may set the key size; the adapter's own minimum (2026-12-31, Read)
Core v7.0, for task H1. Vol 2 Part H 3: "A device shall not allow the end
user to set the encryption key size." Vol 4 Part E 7.3.102,
HCI_Set_Min_Encryption_Key_Size, OCF 0x0084: the host sets the minimum
key size, 0x07 to 0x10 octets, default vendor-specific; the controller
then "shall not negotiate a key size smaller than this value for any
subsequent connection", existing connections unaffected; a controller
without it answers Unsupported Feature or Parameter Value (0x11). Listed
as a Core 5.3 feature, with Encryption Change [v2], in Vol 1's feature
table.

#### K509. libFuzzer, and an SDP error code (2026-12-31, Read)
For task H2a. libFuzzer is part of base's LLVM (clang's
`-fsanitize=fuzzer`, in `/usr/lib/clang`), under Apache 2.0 with the
LLVM exception, as the rest of base's clang; it is linked only into the
fuzz targets in `obj/fuzz`, which are never installed or distributed,
and no code of it is copied. Core v7.0 Vol 3 Part B 4.4.1, the
SDP_ErrorResponse's ErrorCode: 0x0003, Invalid request syntax, used in
one seed of `tests/fuzz/mkseeds.c`.

#### K518. Two faults of `libusbhid` found by fuzzing (2026-12-31, Tested and Read)
For task H2b. S1a's `lib/libusbhid/parse.c` (identical in S1), read
again at the lines the sanitizers named, and the kernel's parser beside
it. (1) `parse.c:290` to 296 sign-extend a one- and two-byte item value
into `dval`, and line 372 sets `c->_usage_page = dval << 16`: for a
vendor Usage Page, 0xFF00 to 0xFFFF, `dval` is negative, and a left
shift of a negative value is undefined in C. UBSan reported it on the
seeds alone: the K580's map (page 0xFF43, -189) and the DualSense's
(0xFF00, -256). Base's clang gives the value meant (0xFF430000), so
`HID_PAGE()` finds the vendor's page and those fields are left alone, as
the laptop tests showed. The kernel's copy shifts an unsigned value
(`sys/dev/hid/hid.c:415`, `uval << 16`). (2) Lines 393 to 401 keep
Report Size and Report Count masked to the item's width (`dval & mask`)
in `int32_t`s, so only a four-byte one can be negative; line 251 adds
`c->report_size * c->report_count` to the position, an `int32_t`
product that overflows, undefined, for a four-byte size such as
0x81018FD1 with a count of 5, the input that found it. Together with
K252 (2). (1) is reached by every map with a vendor page, so maps are
not refused for it (D519); (2) is kept from `libusbhid` by
`hid_map_items_ok()`. Neither is changed in base.

#### K544. How `voss_bt` chooses SBC stereo, and says when it falls back to mono (2026-12-31, Read)
Read in S1a (`releng/15.1`), base's `lib/virtual_oss/bt` (BSD licence, as
K277 checked). With two channels asked for, `bt.c:459-467` sets SBC
`MODE_STEREO` (not joint stereo), 8 bands, loudness allocation.
`avdtp.c:469-472`: if the sink's capabilities lack that frequency and
mode, it prints `backend_bt: No frequency and mode match` and
`auto_config_failed` (`avdtp.c:514-518`) retries once in `MODE_MONO`;
`bt.c:587-594` then reports one channel. AAC is tried first only when
built with `HAVE_LIBAV` (`avdtp.c:450-463`); the package
`virtual_oss_bluetooth`'s `LIBAV` option is off by default, and the
laptop's `voss_bt.so` links no libav, so it is SBC alone. `DPRINTF` is a
plain `printf` (`bt.c:49`, `avdtp.c:46`): with `-B` it is lost, and
written to a file it is buffered until exit, so `stdbuf -o0` is needed
to see it at once. `bt.c:492` prints the A2DP PSM found.


#### K571. What error codes 0x05 and 0x06 mean, for task G9 (2027-01-01, Read)
`refs/Core_v7.0.pdf`, Vol 1 Part F, page 427 (values in K340): 2.5
Authentication Failure (0x05) "indicates that pairing or authentication
failed due to incorrect results in the pairing or authentication
procedure. This could be due to an incorrect PIN or Link Key"; 2.6 PIN
or Key Missing (0x06) "is used when pairing failed because of a missing
PIN, or authentication failed because of a missing Key".

#### K576. What GAP says when authentication with a stored link key fails, for G9b (2027-01-01, Read)
`refs/Core_v7.0.pdf`, Vol 3 Part C, 5.2.2.3 "Secure Simple Pairing after
authentication failure", page 1269: a stored link key's authentication
"may fail if the remote device has deleted the link key", and Table 5.2
"defines what shall be done": for Combination, Unauthenticated and
Authenticated keys with the devices bonded, "Notify user of security
failure"; not bonded, automatically pair again or notify the user and
ask (Option 2 recommended for Combination and Authenticated, Option 1
for Unauthenticated). "Non-bonded authenticated or unauthenticated link
keys may be considered disposable by either device and may be deleted at
any time." 5.2.2.1.1 (page 1263) disconnects with "error code 0x05 -
Authentication Failure" when security fails in channel establishment.

#### K585. L2CAP's command length and Echo Response, and base's `l2ping` and `rc.d/bluetooth`, for G10 (2027-01-01, Read)
`refs/Core_v7.0.pdf`, Vol 3 Part A, section 4, page 1055: a signaling
command's Data Length "indicates the size in octets of the data field of
the command only, i.e., it does not cover the Code, Identifier, and Data
Length fields." 4.9 "L2CAP_ECHO_RSP (code 0x09)", page 1064: its Echo Data
"is optional and implementation specific. It may contain the contents of
the Echo Data field in the L2CAP_ECHO_REQ packet, different data, or no
data at all. L2CAP entities should ignore the contents of this field if
present." FreeBSD releng/15.1 (the clone at 3eb35a58c777):
`usr.sbin/bluetooth/l2ping/l2ping.c:83-87` sends by default
`NG_L2CAP_MTU_MINIMUM` (48) less the 4-octet command header, 44 octets;
`sys/netgraph/bluetooth/l2cap/ng_l2cap_evnt.c:191-200`, unchanged in this
project, drops a command whose Data Length is more than the octets that
follow; `libexec/rc/rc.d/bluetooth:289-291`, when `start` cannot build the
graph (as when it is built already), runs `bluetooth_shutdown_stack`,
which shuts the `hci` and `l2cap` nodes down; line 211 writes
`local_name` to the adapter with `hccontrol change_local_name` when the
graph is built.

#### K590. What a Reset does to `ng_hci`, for G11 (2027-01-01, Read)
This project's copy of `sys/netgraph/bluetooth/hci`, as in `CURRENT`:
`ng_hci_cmds.c:642-679`, on the Command Complete of a Reset whoever sent
it, ends every connection (`ng_hci_lp_discon_ind`, reason 0x16), empties
the recorded ACL, SCO and LE buffers, and clears `NG_HCI_UNIT_INITED`
(`ng_hci.h:581-583`: `NG_HCI_UNIT_READY` is CONNECTED and INITED);
`ng_hci_main.c:415-429` sets INITED again only on `NGM_HCI_NODE_INIT`
("hccontrol initialize"), and until then ACL data from the adapter is not
forwarded (`ng_hci_main.c:868`) and LE auto-connect is refused (`:731`).
`ng_btsocket_hci_raw.c:676-724` answers `SIOC_HCI_RAW_NODE_GET_STATE` on
a raw socket bound to the node; `bluetoothd.casper` already allows it on
the engine's socket (`priv.c:293`). FreeBSD releng/15.1's
`libexec/rc/rc.d/bluetooth` (the clone at 3eb35a58c777) reads the address,
features and buffer sizes, writes scanning, class, authentication,
encryption, role switching and the name, then runs `hccontrol initialize`.

#### K595. What `hcsecd` keeps, for importing its pairings (2027-01-01, Read)
FreeBSD releng/15.1 (the clone at 3eb35a58c777), `usr.sbin/bluetooth/hcsecd`:
`parser.y:69-140` reads `/etc/bluetooth/hcsecd.conf` as `device { bdaddr
…; name "…"; key 0x…|nokey; pin "…"|nopin; }` blocks, a second block for
one address ignored; `hcsecd.h:39` keeps link keys in
`/var/db/hcsecd.keys`; `parser.y:292-350` reads it as lines of an address,
a space and up to 32 hex digits, `#` lines skipped, and restores a key only
for an address with a block in the configuration; `parser.y:354-395`
writes it mode 0600, through a `.tmp` file and `rename`, a key's bytes in
the order held, key[0] first; `hcsecd.h:41-48`: an entry holds an
address, a name, a key and a PIN, and no key type, so whether a key was
authenticated is not kept. On the laptop `/var/db/hcsecd.keys` is root's,
0600, 102 bytes, of 2026-12-29.

#### K599. FreeBSD's shipped `hcsecd.conf`, for G12 (2027-01-02, Read)
FreeBSD releng/15.1 (the clone at 3eb35a58c777),
`usr.sbin/bluetooth/hcsecd/hcsecd.conf`, installed as
`/etc/bluetooth/hcsecd.conf`, has three example entries: "Default entry"
at 00:00:00:00:00:00 with no key or PIN; "Dummy" at 00:01:02:03:04:05
with PIN "0000"; and "Dummy" at 00:11:22:33:44:55 with the key
`0x00112233445566778899aabbccddeeff`, commented "16 bytes key (hex
string)".

#### K613. Secure Connections for Classic, the reading (2027-01-02, Read; Tested, read-only)
Read in `refs/Core_v7.0.pdf`. Vol 1 Part C 7.1 (page 364): "BR/EDR Secure
Connections" is the first of v4.1's new features; Vol 1 section 4 (page
220) gives it as version 4.1 (Secure Simple Pairing 2.1 + EDR, LE Secure
Connections 4.2); Vol 1's revision history dates 4.1 2013-12-03. Vol 1
Part A 5.1 (page 308): it "upgrades Secure Simple Pairing to use the P-256
elliptic curve and device authentication to use FIPS-approved algorithms
(HMAC-SHA-256 and AES-CTR)" and "adds message integrity (AES-CCM)". Vol 2
Part C 4.2.1 (page 647): legacy authentication when at least one device
lacks Secure Connections (Controller Support) or (Host Support), secure
authentication when both have both; 4.2.7.2 (page 665): P-192 when at
least one device does not support Secure Connections, P-256 when both do.
Vol 1 Part A 5.3 (page 314): Secure Connections Only mode, for when "high
security" matters more than "backwards compatibility", enforced by the
Host, on BR/EDR and LE together. Vol 2 Part C Table 3.3: feature page 1,
bit 67 (byte 0 bit 3) Secure Connections (Host Support); Table 3.4 (page
620): page 2, bit 136 (byte 1 bit 0) Secure Connections (Controller
Support), 137 Ping, 138 Slot Availability Mask, 139 Train nudging. Vol 4
Part E 6.39 (page 1773): Secure_Connections_Host_Support, 0x00 disabled
(the default), 0x01 enabled; once enabled, the Controller uses the
enhanced Encryption_Enabled of 7.7.8 and Key_Type of 7.7.24; 7.3.92 Write
Secure Connections Host Support (OCF 0x007A, in base's `ng_hci.h`); 7.4.4
Read Local Extended Features (OCF 0x0004: Page_Number; Status,
Page_Number, Max_Page_Number, 8 octets). 7.7.8 Encryption Change (page
2099): Encryption_Enabled 0x00 off, 0x01 E0 on BR/EDR (AES-CCM on LE),
0x02 AES-CCM on BR/EDR. Read in the code: `hci.c` and the kernel's
`ng_hci_evnt.c` take any value other than 0x00 as encrypted, and
`daemon_pair.c:187-188` already saves 0x07 and 0x08 as `sc yes`. On the
laptop, as root with a scratch program sending 7.4.4 for pages 1 and 2
(nothing written): page 1 `01 00 …`, bit 67 clear, only bit 64 (Secure
Simple Pairing, Host) set; page 2 `20 0b 00 …`, bits 133, 136, 137 and
139; Max_Page_Number 2. The AX201 supports Secure Connections; the host
setting has never been turned on (D211).

#### K622. Pairing started by the other device, the reading (2027-01-02, Read; Tested, read-only)
Read in `refs/Core_v7.0.pdf`, Vol 3 Part C (GAP). 4.1 (page 1252): a
device is non-discoverable or in one discoverable mode; "After being made
discoverable, the Bluetooth device shall be discoverable for at least
TGAP(103)"; 4.1.1: non-discoverable "shall never enter the INQUIRY_SCAN
state". 4.1.2 (page 1253): limited discoverable mode is for "a limited
period of time, during temporary conditions, or for a specific event",
"should not be" used "for more than TGAP(104)", and 4.1.2.2 (page 1254)
sets bit 13 of the Major Service Class in the Class of Device; 4.1.3:
general discoverable mode is for being discoverable "continuously or for
no specific condition". Table A.1: TGAP(103) 30.72 s, required; TGAP(104)
1 min, recommended. 4.3: "In bondable mode the Bluetooth device accepts
bonding initiated by the remote device, and in non-bondable mode it does
not"; 4.3.1.1: in non-bondable mode, with Secure Simple Pairing on both
sides, the Host "shall respond to an IO capability request" asking for
dedicated or general bonding "with a negative response", and to
LMP_IN_RAND with Pairing Not Allowed (0x18); 4.3.2.1: in bondable mode the
Host "shall respond to a user confirmation request with a positive
response". Read in the code: `classic_pair.c` answers an IO Capability
Request outside the laptop's own pairing with a negative reply, 0x18, and
declines confirmations, PINs and passkeys likewise, so `bluetoothd` is in
non-bondable mode except while `btctl pair` runs. On the laptop, as root
(read only, `hccontrol read_scan_enable`): "Inquiry Scan disabled. Page
Scan enabled [0x2]": the laptop is not discoverable, and is connectable.

#### K624. Pairing started by the other device, the reading continued (2027-01-02, Read)
Read in `refs/Core_v7.0.pdf`, adding to K622. Vol 4 Part E 7.7.42 (page
2149): to a User Confirmation Request "the Host shall reply with either"
the Reply or the Negative Reply; a Host with DisplayYesNo or KeyboardOnly
"shall display the Numeric_Value" and "shall reply based on the yes/no
response from the user"; a Host with no input and no output shall reply
with the Reply. 7.1.29 (page 1826): with Authentication_Requirements set
to a "MITM Protection Not Required" value by both Hosts, Just Works is
used; a Host that sets a "MITM Protection Required" value "shall verify
that the resulting Link Key type meets the security requirements
requested". Vol 3 Part C 5.2.2.6 (page 1271): if one or both set MITM
Protection Required, the IO capabilities choose the method (Table 5.7).
7.3.45 Write Current IAC LAP (page 1955; OCF 0x003A; Num_Current_IAC,
IAC_LAP[i]): it replaces the IACs scanned for during inquiry scan; if more
are given than the Controller supports, only the first are stored, with
Success. The Controller shall support at least the GIAC.

#### K627. Pairing started by the other device: the codes and commands (2027-01-02, Read)
Read for G14, adding to K622 and K624. In `refs/Assigned_Numbers.pdf`,
2.2 Special LAPs (page 11): Limited Inquiry Access Code (LIAC) 0x9E8B00,
General Inquiry Access Code (GIAC) 0x9E8B33; 2.8.1 Major Service Classes
(page 46): bit 13, Limited Discoverable Mode. In `refs/Core_v7.0.pdf`,
Vol 3 Part C 4.1.2.1 (page 1254): a device in limited discoverable mode
"shall enter the INQUIRY_SCAN state at least once in TGAP(102) and scan
for the GIAC and the LIAC for at least TGAP(101)"; 4.1.3.2 (page 1255):
"A device in general discoverable mode shall not respond to a LIAC
inquiry". Vol 4 Part E: 7.3.25 Read Class of Device (page 1928, OCF
0x0023; returns Status, Class_Of_Device); 7.3.26 Write Class of Device
(page 1929, OCF 0x0024; Class_Of_Device, 3 octets); 7.3.43 Read Number Of
Supported IAC (page 1954, OCF 0x0038; returns Status, Num_Supported_IAC,
1 octet); 7.3.44 Read Current IAC LAP (page 1955, OCF 0x0039; returns
Status, Num_Current_IAC, IAC_LAP[i]). FreeBSD's `ng_hci.h` names the same
OCFs `NG_HCI_OCF_READ_UNIT_CLASS`, `WRITE_UNIT_CLASS`,
`READ_SUPPORTED_IAC_NUM`, `READ_IAC_LAP` and `WRITE_IAC_LAP`, which
`classic_impl.h` uses; the tests keep their own copies of the values.

#### K631. The Class of Device of a device that connects (2027-01-02, Read)
Read in `refs/Core_v7.0.pdf`, Vol 4 Part E 7.7.4 Connection Request event
(page 2093): event code 0x04, parameters BD_ADDR (6 octets),
Class_Of_Device (3 octets; "Class of Device for the device, which
requests the connection", 0x000000 "Unknown Class of Device") and
Link_Type (1 octet; 0x00 SCO, 0x01 ACL, 0x02 eSCO); the Host answers an
ACL request with Accept or Reject Connection Request. Read in FreeBSD's
code, this project's copy: `ng_hci_main.c` gives a copy of every packet
from the adapter to the raw hook (`ng_hci_mtap()`, line 856) before
`ng_hci_evnt.c` processes it, where `con_req()` handles the request;
`ng_btsocket_hci_raw.c` keeps from unprivileged sockets only Return Link
Keys, Link Key Notification and Vendor events. So a raw HCI socket that
asks for event 0x04 sees each Connection Request without answering it.
