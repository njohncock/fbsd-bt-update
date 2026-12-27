# Provenance

Where every piece of knowledge and every decision in this project comes
from. The aim is code that could be merged into the FreeBSD base system, so
each source must be one whose use cannot stop that.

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
7. **Recorded as we go.** A new source, fact or decision is added here in
   the same commit as the work it supports.
8. **Entries are not rewritten.** If one turns out wrong, a new entry
   corrects it, and the old one is marked with the number of the new one.
   An entry that was added in error, about something outside the
   project, may be removed instead, with the owner's permission each time.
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

#### K61. Building modules outside FreeBSD's tree (2026-12-23, Read and Tested)
S1a: `MAKEOBJDIRPREFIX` works only from the environment
(`share/mk/bsd.obj.mk:18-23`), and without an object directory the build
writes into the source directory. `sys/conf/config.mk:90-93` lists the
`*_if.m` files with `find ${SYSDIR:tA}`, which does not follow links in a
tree of links. Tested: with the module Makefiles linked from `freebsd/`,
`make` took `bluetooth/Makefile.inc`'s `.include "../Makefile.inc"` back to
the same file and spun without end, because it works in the directory's
real location, where `freebsd/sys/modules/netgraph/` has no `Makefile.inc`.
Copying the module Makefiles into the tree avoids it.

#### K62. The unchanged import builds on 15.1 (2026-12-23, Tested)
`tools/build-modules.sh`, as added with this entry, on the laptop, against
S1a, from the import of D48. All six modules built (`ng_bluetooth`,
`ng_hci`, `ng_l2cap`, `ng_btsocket`, `ng_ubt`, `ubtbcmfw`) with no compiler
warnings. The compiler's dependency lists show that all 45 Bluetooth
sources and headers it read came from `freebsd/`, and nothing from
`/usr/src`. The script refused a base at another commit, a base with an
added file and a missing base, and left `freebsd/` unchanged. Only
compiled: nothing was loaded.

#### K63. Where a crash dump would go (2026-12-23, Tested)
On the laptop, `dumpon -l` names `nda0p3`, a swap partition of 3.9 GB
(`swapinfo`), and `dumpdev` is `AUTO`. No crash has been tried, so whether a
dump is actually saved is not known.

#### K64. Choosing a test kernel in the boot menu (2026-12-23, Tested)
The owner copied `/boot/kernel` to `/boot/kernel.btupdate`, restarted, and
chose `kernel.btupdate` in the boot menu. `sysctl kern.bootfile` named the
copy, and Bluetooth worked as usual (owner). The next restart, choosing
nothing, started `/boot/kernel/kernel`. The assistant checked that afterwards,
without root: `kern.bootfile`, a boot at 21:27, `ubt0hci` answering
`hccontrol read_bd_addr`, and the same 860 file names in both directories.
`nextboot` was not used and `/boot/nextboot.conf` does not exist, so whether
the loader can mark that file as used on this laptop is not known (D50).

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

#### K67. The empty `bthid` builds on 15.1 (2026-12-23, Tested)
`tools/build-modules.sh`, as changed with this entry, against S1a: `bthid.ko`
and `bthid_info` built with no compiler warnings, beside the six Netgraph
modules. The dependency list shows `bthid.c` and `bthid.h` read from
`freebsd/`. Run without the module, `bthid_info` reports that `/dev/bthid`
does not exist and exits 1. The changed check for writes into `freebsd/`
reported a file touched after the start mark. Only compiled: nothing was
loaded.

#### K68. The empty `bthid` loads, answers and unloads on 15.1 (2026-12-23, Tested)
On the laptop, with `doas`, the module built from `c971e7f` (`bthid.ko`,
SHA-256 `d7a64cc17d4728bff0af736fcbaf0f85cb2124f41dd6307ade00a259d2993e31`).
`kldload` made `/dev/bthid`, `crw------- root wheel`. `bthid_info` passed all
23 checks: the values of `BTHID_GET_INFO`, `EINVAL` from `read` and `write`,
`ENOTTY` for an unknown ioctl, non-blocking mode, `FIOASYNC` refused on and
accepted off, and a second instance. With `/dev/bthid` held open,
`kldunload` and `kldunload -f` both failed with "Device busy". After it was
closed, `kldunload` removed the module and `/dev/bthid`. Then 100 rounds of
`kldload`, `bthid_info` and `kldunload` all succeeded. The system log had no
new kernel messages during the test; `hdac1` timeouts shown by `dmesg` were
logged before it, the last at 21:50. Memory use was not measured.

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

#### K71. `bthid` with `BTHID_CREATE` builds on 15.1 (2026-12-23, Tested)
`tools/build-modules.sh`, as changed with this entry, against S1a:
`bthid.ko`, `bthid_info` and `bthid_fake` built with no compiler warnings.
Every symbol `bthid.ko` leaves undefined is in the running
`/boot/kernel/kernel`, including `hidbus_driver`. Only compiled: nothing
was loaded.

#### K72. A fake mouse appears and goes away through `bthid` on 15.1 (2026-12-23, Tested)
On the laptop, with `doas`, the module built from `f4d30a6` (SHA-256
`38947c38f55fa5600681d8e5205ae4dc77f5d6aaf13e4ef25335547d9ebad7e1`).
`kldstat -v` showed `root/bthid`, `bthid/hidbus` and `bthid` loaded in that
order, and `bthid_info` passed. `bthid_fake` created the mouse: `devinfo`
showed `bthid0 -> hidbus4 -> hms1`, `hms1` reported "3 buttons and [XY]
coordinates", `hw.bthid.devices` was 1, and an input device with the
mouse's name and bus type `0x05` existed. All of it was gone when `close`
returned. All 12 `BTHID_CREATE` errors, `EBUSY` for a second create,
`EEXIST` for a duplicate device ID, `EMSGSIZE` and then the `READY` record,
`EAGAIN` after it, and a close straight after creating behaved as
`docs/bthid.md` says. Then 20 rounds of `bthid_fake` all passed and left
nothing behind. `devctl detach`, `devctl delete` and `devctl delete -f` of
`bthid0` all failed with "Device busy", and the mouse stayed. `kldunload`,
also with `-f`, failed while `/dev/bthid` was open, then succeeded,
removing `/dev/bthid` and `hw.bthid`. The kernel logged nothing but the
expected attach and detach lines. On the first run one check failed in the
test program itself: a device's `%desc` comes from `sysctl` without a
closing NUL (16 bytes for a 16-character name), so the program now ends
such strings by their length. The module was unchanged by that fix.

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

#### K74. `bthid` with input reports builds on 15.1 (2026-12-23, Tested)
`tools/build-modules.sh` against S1a: `bthid.ko` and the new `bthid_fake`
built with no compiler warnings, and every symbol `bthid.ko` leaves
undefined, now including `hid_report_size_max`, is in the running kernel.
Only compiled: nothing was loaded.

#### K75. Input reports move a fake mouse and press a fake key on 15.1 (2026-12-23, Tested)
On the laptop, with `doas`, the module built from `f8a10c9` (SHA-256
`68ca43b4fa13b5db6f9783579625e9bbf355bda5fc7e785dccff6dd7d3b2bd3e`).
`bthid_info` passed. `bthid_fake`, with its devices grabbed, passed all 45
checks at the first run: a report of right 5 and up 3 came out of evdev as
`REL_X 5` and `REL_Y -3`, and the move back as `-5` and `3`; the fake
keyboard (`hkbd2`) gave `KEY_LEFTSHIFT` 1, then 0. Writes of 0 bytes, of
one byte more than the report (4 for the mouse, 9 for the keyboard) and of
1025 bytes were refused with `EINVAL` and `EMSGSIZE`. With `-v`, all 40
steps were accepted, and the owner saw the pointer move round a square.
Then 20 rounds of the grabbed test passed and left nothing behind. The
module unloaded cleanly; the kernel logged only the expected attach and
detach lines.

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

#### K77. `bthid` with output records builds on 15.1 (2026-12-23, Tested)
`tools/build-modules.sh` against S1a: `bthid.ko` and `bthid_fake` built with
no compiler warnings, and all 84 symbols `bthid.ko` leaves undefined are in
the running kernel. Only compiled: nothing was loaded.

#### K78. Keyboard LEDs reach the program as `OUTPUT` on 15.1 (2026-12-23, Tested)
On the laptop, with `doas`, the module built from `f2c110b` (SHA-256
`9b88bd58ab1485cfdfb7a895df43130feb0d00452db64d9155e6bd2f09e685fb`).
`bthid_info` passed, and `bthid_fake` passed every check at the first run.
The fake keyboard sent 2 LED `OUTPUT` records before `READY`, while
attaching. Caps Lock set through its evdev device arrived as `OUTPUT`
(type 2, ID 0, one byte: `0x03` on and `0x01` off, Num Lock being on), and
`poll` and `kqueue` saw it, with `kn_data` 17, and saw nothing when the
queue was empty. 70 LED changes left exactly the first 64 records, in
order. 20 more rounds passed; afterwards `vmstat -m` showed no `bthid`
memory in use after 1976 allocations. The owner then ran `bthid_fake -c`
and pressed Caps Lock twice on the laptop's keyboard: both changes arrived
as `OUTPUT`, on then off, and the run passed. The module unloaded cleanly;
the kernel logged only the expected attach and detach lines.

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

#### K80. `bthid` with questions builds on 15.1 (2026-12-24, Tested)
`tools/build-modules.sh` against S1a: `bthid.ko` (SHA-256
`5ac6a46752ae7d6b5d1ada40ee1a52ef528263cd225ffd842eaf4b1898d5c9f1`),
`bthid_fake` and `bthid_info` built with no compiler warnings, and all 87
symbols `bthid.ko` leaves undefined are in the running kernel. Only
compiled: nothing was loaded.

#### K81. Questions and answers work with a fake touchpad on 15.1 (2026-12-24, Tested)
On the laptop, with `doas`, the module built from `41e58df` (SHA-256
`5ac6a46752ae7d6b5d1ada40ee1a52ef528263cd225ffd842eaf4b1898d5c9f1`).
`bthid_info` passed. `bthid_fake` passed every check at the first run, in
about 6 seconds. `hmt` and `hconf` attached to the fake touchpad and asked
`GET` of feature reports 2 and 3 and `SET` of report 4 (`04 03`) before
`READY`. An answer before the question was read, under a wrong number,
with reserved set, with an error above 97, too long, with the wrong ID,
empty, with an error and data, and from a bad address were refused with
`ESRCH`, `EINVAL`, `EMSGSIZE` and `EFAULT`; the right answer gave a
touchpad of 3 contacts. Answered with `EIO`, late, or not read at all,
the touchpad still attached, with the descriptor's 5. A late answer got
`ESRCH` and the next question took its own answer; unread questions were
gone when they timed out. Closing with a question open took under 0.01
seconds with the timeout at 5. 10 more runs passed; `hw.bthid.timeout_ms`
was back at 5000, and `vmstat -m` showed no `bthid` memory in use after
2457 allocations. The kernel logged 55 fake touchpads, 11 with 3
contacts and 44 with 5, and nothing unexpected. The real Bluetooth mouse,
on the old stack, disconnected from its side and reconnected during the
runs; `bthid` does not touch Bluetooth.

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

#### K83. `bthid` with link state and suspend builds on 15.1 (2026-12-24, Tested)
`tools/build-modules.sh` against S1a, now linking the tests with
`-ldevctl`: `bthid.ko` (SHA-256
`ccae5f2f12576e0ba9a0a924eb1aa6d1e7e665a5c73e1243502cf8736056b6c6`) and the
tests built with no compiler warnings, and all 91 symbols `bthid.ko` leaves
undefined are in the running kernel. Only compiled: nothing was loaded.

#### K84. Link state, release reports and suspend work on 15.1 (2026-12-24, Tested)
On the laptop, with `doas`, the module built from `7f7501f` (SHA-256
`ccae5f2f12576e0ba9a0a924eb1aa6d1e7e665a5c73e1243502cf8736056b6c6`), with
`hgame.ko` loaded. `bthid_info` passed. The first run of `bthid_fake`
failed 5 checks, all on the keyboard after the LED checks: `hkbd` echoes
each LED change into its evdev device (`evdev_push_leds()`,
`sys/dev/hid/hkbd.c:1689`), nothing read them, the queue filled and evdev
replaced it with `SYN_DROPPED` (`sys/dev/evdev/cdev.c:833-840`), so the
program read stale frames. The program was fixed to empty the evdev queue
before each check; the module was byte-identical (`cmp`). Then every check
passed: link down ended the touchpad's open question at once, no further
question was asked and `READY` followed within 0.01 seconds; with the link
down an LED change still came as `OUTPUT` and input was delivered;
`SET_LINK` refused 2 and use before `CREATE`. Release reports freed the
mouse's left button, F13 in the keyboard's key array, and the gamepad's
button, with its hat centred by the value 8 and no event for the stick.
`devctl` suspend and resume of the touchpad took under 0.01 seconds with
nothing asked, the touchpad kept its 3 contacts, Shift worked after the
keyboard's resume, and closing while suspended left nothing. 10 more runs
passed; `vmstat -m` showed no `bthid` memory in use after 3052
allocations. Both modules unloaded cleanly, and the kernel logged nothing
unexpected.

#### K85. How `hidraw` reaches a device (2026-12-24, Read)
S1, with the same code in S1a. `hidraw` adds a child of its own to every
`hidbus` (`hidraw_identify()`, `sys/dev/hid/hidraw.c:189`), with the
`hidbus`'s unit number and an index of 0xFF (`hidraw.c:77`), and attaches
only to that (`hidraw_probe()`). Its `HIDIOCGFEATURE` takes the report ID
from the first byte of the buffer and, when it is 0, asks for the rest
(`hidraw.c:903-930`); it does not serialise requests, so two threads can
ask at once. `hidraw.ko` is on the laptop but not loaded.

#### K86. The A8a tests build on 15.1 (2026-12-24, Tested)
`tools/build-modules.sh` against S1a, linking the tests with `-lpthread`
too: `bthid_stress` is new, and the touchpad descriptor moved to
`tests/sys/hid/bthid_descs.h` with a vendor-defined one. No compiler
warnings. `bthid.ko` is byte-identical to the module tested in K84 (`cmp`):
A8a changes no kernel code. Only compiled: nothing was run.

#### K87. Closing and killing at every moment, and the limits, on 15.1 (2026-12-24, Tested)
On the laptop, with `doas`, the module tested in K84 (byte-identical,
`ccae5f2f...56b6c6`), with `hidraw.ko` and `hgame.ko` loaded. `bthid_info`
passed. `bthid_stress` passed every check at the first run, in about one
second. Killed with `SIGKILL`, and closed, while attaching, with a
question open, with two `hidraw` questions from another process in
flight, and while another thread wrote input: each time the end took at
most 0.10 seconds with the timeout at 5, both `hidraw` questions ended with
`ENXIO`, and nothing was left. While `hidraw` read the device, a 4-byte
report arrived and a 5-byte one was refused with `EMSGSIZE`. 32 devices
existed at once and the 33rd got `ENOSPC`; with `hw.bthid.max_devices` at
2, the third got `ENOSPC`; the setting was put back. Four threads created
and closed 50 devices each without a failure. `bthid_fake` passed too.
Then both programs ran 5 more times each and passed; `vmstat -m` showed no
`bthid` memory in use after 7482 allocations. All three modules unloaded
cleanly, and the kernel logged no warning, error or panic.

#### K88. `GENERIC-DEBUG` and a matching `bthid.ko` build as an ordinary user (2026-12-24, Tested)
`tools/build-debug.sh`: `config -d` and `make` of `GENERIC-DEBUG` from S1a,
the clean `releng/15.1` clone at the running kernel's commit, into
`obj/debug`, in under 3 minutes on the laptop. The kernel and 857 modules
built; its `opt_global.h` defines `INVARIANTS`, `INVARIANT_SUPPORT` and
`WITNESS`. `bthid.ko` built against it (`KERNBUILDDIR`), with its own
`KASSERT` messages compiled in (SHA-256
`3823ba4213689a456af965161b616e6721d2445e5892cd2534abd6d41f923abd`). 68
compiler warnings, none in `bthid`: 66 are the linker noting firmware and
assembler objects without a `.note.GNU-stack` section, one an unused
function in ZFS. The clone was not written to. Nothing was installed.
`GENERIC-DEBUG` includes `DDB`, so a fault stops at the debugger prompt.

#### K89. The kernel with extra checks is in `/boot/kernel.btdebug` (2026-12-24, Tested)
Installed with `doas`, with the owner's agreement: `make install
KODIR=/boot/kernel.btdebug WITHOUT_KERNEL_SYMBOLS=yes` from `obj/debug/kernel`
(K88), so nothing went to `/usr/lib/debug`. 861 files, about 160 MB.
`/boot/kernel`, `/boot/kernel.btupdate` and `/boot/kernel.old` were not
changed, nor `loader.conf`: it starts only when chosen in the boot menu.

#### K90. `bthid`'s tests on `GENERIC-DEBUG` (2026-12-24, Tested)
The owner booted `/boot/kernel.btdebug` single-user from the boot menu and
ran `tools/a8b-console.sh` at the console, which loaded the `bthid.ko` of
K88 (SHA-256 checked in the log: `3823ba42...923abd`) with `hms`, `hmt`,
`hconf`, `hidmap`, `hgame` and `hidraw`. `bthid_info`, `bthid_fake` and
`bthid_stress` passed, then 5 rounds of `bthid_stress -r 200` and
`bthid_fake` passed: 13 runs, none failed. `vmstat -m` showed no `bthid`
memory in use after 19480 allocations, and `bthid` unloaded cleanly. No
`INVARIANTS` assertion fired, the kernel did not stop at the debugger, and
`WITNESS` recorded no lock order reversal (`debug.witness.badstacks`
lists none) and printed no warning naming `bthid`. The only kernel
warnings were the laptop's usual ACPI firmware messages at boot. The
log's `commit:` line is empty: `git` run as root gave nothing in a
repository owned by the owner; the test ran at commit `1caba51`, and the
module's checksum ties it to K88. The log stays in `/var/tmp`, outside the
repository. The normal kernel started again afterwards.

#### K91. The console script's commit line works as root (2026-12-24, Tested)
Run with `doas`, with the owner's agreement, as user 0: `git -c
safe.directory=<repository> -C <repository> rev-parse --short=12 HEAD`
printed `5d109ed39c98`. The same without `-c` failed with "detected dubious
ownership in repository", which is why K90's log had an empty line (D63).
Only that command was run; no file was changed.

#### K92. The unchanged modules are in `/boot/kernel.btupdate` (2026-12-24, Tested)
Task A1. Built by `tools/build-modules.sh` at `64f3c93`, against S1a, from
the unchanged import of D48, with no compiler warnings. Installed with
`doas`, with the owner's agreement, into `/boot/kernel.btupdate`, which
was still identical to `/boot/kernel` (`diff -r`), then `kldxref`. SHA-256:

- `ng_bluetooth.ko` `b1a09d5c6a1ea4644f2912ddc4e02e3c0c91b41161fdb4638847693b750c2740`
- `ng_hci.ko` `baddf5f7a9adbcf646f5912c89e1d143ec7b0f4ce9c78791b2dcb96e42ec8c96`
- `ng_l2cap.ko` `4248015b31e7d7a45c26174b601ccd5cb307841b34ba5054e36a274e7b8d4404`
- `ng_btsocket.ko` `4cdabc71ea63780114895c833536b0b4e5a4811426796e9b6ee90c87717bba33`

Afterwards only these four files differ from `/boot/kernel`. `ng_ubt.ko`,
with the AX201 fix, is `fbsd-ble`'s, as `docs/testing.md`, section 6,
says. `/boot/kernel` and `loader.conf` were not changed.

#### K93. The first boot of the unchanged modules (2026-12-24, Tested; playback not yet, see K94)
Task A1, booted from `/boot/kernel.btupdate` (`kern.bootfile`), the K92
modules loaded. `ubt0` attached. The Classic speaker connected: its ACL
link was open and encrypted, the two A2DP L2CAP channels (PSM 25) were
open, and `virtual_oss` made `/dev/dsp.<alias>`. Playback has not been
checked yet. As expected, neither LE device reconnected: `fbsd-ble`'s
`bthidd` tried each in turn, each try timed out after 60 s and was
cancelled. Not expected: afterwards `hccontrol read_connection_list`
still showed an LE connection in `W4_CONN_COMPLETE`, the kernel logged
`ng_l2cap_lp_con_cfm: ubt0l2cap - unexpected LP_ConnectCfm event.
Connection does not exist`, and a scan from `fbsd-btgui` failed. Probably
the controller refuses to scan while an LE connection is pending. This
was read from the connection list and logs, not checked by sending a scan
command. All of this was read with ordinary user commands (`hccontrol`,
`btsockstat`, logs); nothing was changed.

#### K94. The speaker plays on the unchanged modules (2026-12-24, Tested)
Task A1, the same boot as K93; completes K93's "playback not yet". The
speaker's `/dev/dsp.<alias>` was added to PulseAudio as `fbsd-btgui` adds
it (`module-oss`), and a 1.5 s 440 Hz tone at low volume was played to it
with `paplay`, twice. The owner heard it the second time. The ACL link
stayed open throughout.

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

#### K96. `le_crypto` builds and its 13 tests pass on 15.1 (2026-12-24, Tested)
Task B1, step 2. The K95 files were renamed `le_crypto.c`, `le_crypto.h`
and `tests/le_crypto_test.c`, with `btsm_*` becoming `le_crypto_*` and
`BTSM_*` becoming `LE_CRYPTO_*` (roadmap 3.13: functions start with the
name of their file). Lines the longer names pushed past 80 columns were
rewrapped, and "Copyright (c) 2026 fbsd-bt-update contributors" was added
below the original notice (rule 10). Compared token by token with K95
after the same renaming, nothing else differs. The function names `e`,
`ah`, `c1`, `s1`, `f4` to `f6`, `g2`, `h6` and `h7` are kept, from the
specification's own names; that is checked in step 3. `tests/Makefile`
is `fbsd-ble`'s, with the other tests taken out. Built as an ordinary
user with `bsd.test.mk` from the clean S1a clone (`-m`), `SRCTOP` the
`freebsd/` tree and `MAKEOBJDIRPREFIX` under `obj/`, `WARNS=6` with
`-Werror`: no warnings. `kyua test`: 13 of 13 passed. That the sample
values in the tests are the specification's is not yet checked (step 3).
OpenSSL is not yet started before a sandbox (`docs/reuse.md`): B1 has
none.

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

#### K98. Private keys are kept between 1 and r÷2 (2026-12-24, Tested)
Task B1. `le_crypto.c` compares the private value with r / 2, r taken
in decimal as Vol 2, Part H, Section 7.6 prints it. `generate` makes
another key while the value is above it (up to 64 tries), and `import`
refuses such a key. New test `p256_private_range`: the debug key is
accepted, and the consistent pair (r - d, x, p - y) built from it is
refused; 32 generated keys all succeed. That test fails against the
previous `le_crypto.c` (import accepted the pair) and passes with the
change. Built with `WARNS=6` and `-Werror`, no warnings; `kyua test`: 14
of 14 passed. Not tested: that generated keys are in range, since
nothing outside the file can read a private value; generation uses the
same check that the test shows working in `import`.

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

#### K100. `le_pairing` builds and its 22 tests pass on 15.1 (2026-12-24, Tested)
Task B2, step 2. The K99 files were renamed `le_pairing.c`,
`le_pairing.h` and `tests/le_pairing_test.c`. Names were changed by a
fixed list, whole words only: the crypto names they use became K96's
`le_crypto_*` and `LE_CRYPTO_*`, `btsm_pair()` became
`le_pairing_start()`, and every other `btsm_*` and `BTSM_*` became
`le_pairing_*` and `LE_PAIRING_*` (roadmap 3.13). Two comments naming
`btsm_crypto.h` and `btsm_crypto.c` first became `le_pairing_crypto.*`,
and were corrected before the commit. Lines past 80 columns were
rewrapped, the header's `#define` blocks and one struct's comments
realigned, and the contributor line added (rule 10). Compared token by
token with K99 after the same renaming, nothing else differs. The test
was added to `tests/Makefile`, linked with `le_crypto.c`. Built as in
K96, `WARNS=6` with `-Werror`: no warnings. `kyua test`: 36 of 36 passed,
the 22 of `le_pairing_test` and the 14 of `le_crypto_test`. The
constants and rules in the code are not yet checked against the
specification (step 3).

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

#### K102. `le_pairing`: LinkKey, reserved reasons, all reasons (2026-12-24, Tested)
Task B2. `LE_PAIRING_DIST_LINK_KEY` is 0x08 (Figure 3.11). Reasons 0x0C
to 0x10 are defined (Table 3.7). A Pairing Failed from the device with a
reserved reason (0x00, or above 0x10) is reported as 0x08. New test
`remote_failure_reserved`: 0x00, 0x11 and 0xff arrive as 0x08, and 0x10
as 0x10. Against the previous `le_pairing.c` it fails three times (the
three reserved values passed on), and with the change it passes. The
columns of `struct le_pairing_conn` and the state list were realigned
after the rename. Built with `WARNS=6` and `-Werror`: no warnings. `kyua
test`: 37 of 37 passed.

#### K103. `le_pairing` stops before Just Works (2026-12-24, Tested)
Task B2, step 4, the stop of roadmap 3.11 rule 4 and engine.md section
5 that `fbsd-ble` lacked (K53). When the Pairing Response leads to Just
Works, the engine enters a new state, `LE_PAIRING_W4_AGREEMENT`, calls
the new `needs_agreement` callback and sends nothing more.
`le_pairing_agree()` goes on with the method; `le_pairing_reject()`,
which before worked only when idle, now also ends a waiting pairing,
sending Pairing Failed with the caller's reason and reporting a local
failure. The state is set before the callback, so the daemon may answer
from inside it. The 30 s timer is not restarted while waiting, because
3.4 restarts it only when a command is queued; it ends the pairing as
before. A command from the device while waiting ends the pairing with
Unspecified Reason. Passkey Entry does not stop. Which reason to send on
refusal is the daemon's choice, not the engine's. Six new tests:
`agreement_stop` and `agreement_inline` (legacy and Secure Connections),
`agreement_refused`, `agreement_timeout`, `agreement_unexpected_pdu` and
`no_agreement_for_passkey`. The test harness agrees automatically unless
a test holds the answer, so the old Just Works tests run through the
stop. Against a copy with the stop disabled the five stop tests fail and
`no_agreement_for_passkey` passes. Built with `WARNS=6` and `-Werror`: no
warnings. `kyua test`: 43 of 43 passed.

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

#### K108. Several receivers, the request limit and Service Changed (2026-12-25, Tested)
Task B3, step 4, the three items of reuse.md section 3 (D72).
`gatt_subscribe()` adds a receiver for one handle's notifications and
indications, and `gatt_unsubscribe()` removes it; every value goes to
each subscriber to its handle, after the general `value` callback, which
may now be NULL. Indications are confirmed once, after all of them.
Subscribers may subscribe and unsubscribe during a delivery: those
removed are skipped and freed after it, those added get the next value.
Given a CCC handle, the client writes the Client Characteristic
Configuration (Part G 3.3.3.3) only when the bits all subscribers want
change: on for the first, off after the last. A refused write is
remembered, so the next change writes again. A subscriber whose bits
are already requested is told "done" at once, even if the first
subscriber's write is still on its way (Judgement: acceptable, since the
values follow when it lands, and a failure makes the next subscription
write again). `att.c` refuses a 33rd waiting transaction with EBUSY
(engine.md section 7); a procedure counts once however many requests it
sends. `gatt_watch_changed()` subscribes to the Service Changed value
with indications on and reports each range; an indication shorter or
longer than 4 octets, with start 0 or start after end, or a
notification, is not reported (Judgement: Part G 7.1 defines the value
as two handles, start and end, and handle 0 is invalid), and
indications are confirmed either way. Finding the Service Changed handle
is left to discovery (B4 and the daemon). Reading the code back found a
use after free on a path where the bearer dies inside the CCC write;
fixed by looking the CCC record up again. Six new tests:
`subscribe_two`, `subscribe_during_delivery`, `subscribe_indication`,
`subscribe_errors`, `queue_limit`, `service_changed`. Six deliberate
breaks in a scratch copy (no limit, first subscriber only, writing the
CCC every time, values to subscribers added during a delivery, no check
of the Service Changed range, no retry after a refused write) each make
the matching test fail. All 24 GATT tests pass under AddressSanitizer
and UndefinedBehaviorSanitizer with no reports; leaks were not checked.
Built with `WARNS=6` and `-Werror`: no warnings. `kyua test`: 67 of 67
passed.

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

#### K121. The A9 modules are in `/boot/kernel.btupdate` (2026-12-25, Tested)
Task A9. Built by `tools/build-modules.sh` at `8b4617f`, against S1a, with
no compiler warnings. Installed with `doas`, with the owner's agreement,
by `install -o root -g wheel -m 555` into `/boot/kernel.btupdate`, which
until then differed from `/boot/kernel` only in K92's four modules, then
`kldxref`. SHA-256:

- `ng_bluetooth.ko` `b1a09d5c6a1ea4644f2912ddc4e02e3c0c91b41161fdb4638847693b750c2740` (as in K92)
- `ng_hci.ko` `52ba55e86cd25832e6ed8c12f334f03545e38a953d5f6da007d83d12cede5065`
- `ng_l2cap.ko` `93f56f6f3989b404c7423da986f5eb97fc26bcbf294cef275ee1dc6805e3484a`
- `ng_btsocket.ko` `5099295e2c245c6ca2e07e388b6081d30afe956b4ee480096445d07f109e0eb8`

Afterwards `ng_bluetooth.ko`, `ng_hci.ko` and `ng_btsocket.ko` differ
from `/boot/kernel`; `ng_l2cap.ko` is byte for byte the one already there
from S2. Our `l2cap` sources differ from S2 `main` only in one comment
and one line wrap. `ng_ubt.ko` is S2's, with the AX201 fix.
`/boot/kernel`, `loader.conf` and `/etc` were not changed, and
`/boot/nextboot.conf` does not exist.

Found while comparing: S2's `93ec3a0` and `ca882fb` were not applied,
though reuse.md section 1 joins them with the commits they belong to.
Their kernel parts change only comments and line wrapping, but five
comments in our tree still name S2's own numbers (K8, K9, K19, D11),
against reuse.md's rule 3: `ng_hci_cmds.c`, `ng_hci_evnt.c`,
`ng_hci_ulpi.c` (two) and `ng_l2cap_llpi.c`. Behaviour is not affected.

#### K122. The mouse reconnects by itself on the A9 modules (2026-12-25, Tested)
Task A9, booted from `/boot/kernel.btupdate` (`kern.bootfile`) with the
K121 modules loaded, and `fbsd-ble`'s `hcsecd` and `bthidd` (D64). No
crash. `ubt0` attached and `hcsecd` logged `LE auto-connect on 'ubt0hci':
2 device(s)`. About a minute after boot the mouse reconnected without
being asked, and `bthidd` logged HID over GATT ready (4 input reports, 1
output report). The owner saw the pointer move. The mouse was then
switched off for more than 4 s: `hcsecd` logged the link closed with
Connection Timeout (0x08), the supervision timeout of K117. When it was
switched on it reconnected by itself, 13 s after the close, on a new
handle, and the owner saw the pointer move again. Each time,
`hccontrol read_connection_list` showed only the mouse's link, encrypted
and `OPEN`, and nothing left in `W4_CONN_COMPLETE` (unlike K93). The
second paired LE device was asleep and did not connect. The speaker was
not checked. Read with ordinary user commands and logs; nothing was
changed.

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

#### K126. `hogp` builds and fbsd-ble's 11 tests pass unchanged in content (2026-12-25, Tested)
Task B4, step 2a, names only. In `tests/hogp_test.c` the simulated
device's helpers take their K105 names (`simdev_add`, `simdev_service`,
`simdev_characteristic`, `simdev_end_service`, `simdev_reset`,
`simdev_send`, `simdev_run`), replaced only where called, and five lines
are rewrapped to stay within 80 columns. Contributor line added below
each notice of the three K125 files. `hogp.c` and `hogp.h` are otherwise
unchanged, and so is what every test checks. `tests/Makefile` builds
`hogp_test` from `hogp_test.c`, `simdev.c`, `hogp.c`, `gatt.c` and
`att.c`, without OpenSSL. Built with `WARNS=6`, which adds `-Wall`,
`-Wshadow`, `-Wcast-qual` and `-Werror` among others: no warnings.
`kyua test`: 78 of 78 passed, the 11 HOGP tests among them.

#### K127. `hogp.c` subscribes to each Input Report (2026-12-25, Tested)
Task B4, step 2b. `hogp.c` no longer needs every notification handed to
it: `hogp_value()` is gone, and phase 5 calls `gatt_subscribe()` (K108)
for each usable Input Report with a CCC, in place of writing the CCC
itself. Each report's notifications then reach it alone, with the Report
ID put in front as before (HOGP §4.8.1); other handles, Boot reports
among them, have no subscriber and are ignored (HOGP §4.14). The
subscription is counted before it starts, as `START` does, since its CCC
write may end at once; one that cannot start returns NULL without a
callback (read in `subscribe()`), and counts as `GATT_ERR_CLOSED`.
`hogp_free()` unsubscribes, which turns notifications off at the device
while the bearer works. It must come before `gatt_free()`, and while
setup runs only if `gatt_free()` follows at once: `att_free()` drops
queued procedures without calling back (read in `att.c`), but a live
client would call into the freed `hogp`. That rule is written in
`hogp.h`. The test's `gatt_ops` has no `value` callback. One new test,
`free_turns_off`; with the unsubscribe loop removed in a scratch build
it fails, on all four CCCs. Built with `WARNS=6`: no warnings. `kyua
test`: 79 of 79 passed. The 12 HOGP tests also pass under
AddressSanitizer and UndefinedBehaviorSanitizer with no reports; leaks
were not checked.

#### K128. `hogp.c` uses every HID Service, with plain reports (2026-12-25, Tested)
Task B4, step 3, as agreed with the owner (K125, and the interface
described before this step). Each HID Service has its own record: Report
Map, HID Information, External Report References, and counts of Input
and Output Reports; each Report belongs to its service. HOGP §4.5.1,
§4.6.1, §4.7 and §4.8 are now followed for all of them, not the first
only.
- **Index:** a service's place among the device's HID Services in
  handle order, counting unusable ones. Services arrive in handle order:
  each request starts after the last service returned (Core, Vol 3 Part
  G, §4.4.1), and each response lists them "ordered sequentially based
  on the attribute handles" (Part F, §3.4.4.10). Once one
  is left out for lack of room (8 services of all kinds), all later
  HID Services are too, so no index is skipped (Judgement).
- **Interface:** `hogp_info()` keeps what concerns the device (PnP ID,
  Battery, HID Services found); `hogp_service(h, index)` gives one
  service's, or NULL. `input` and `hogp_output()` carry the index, and
  reports are plain: the Report ID if the service's reports have one,
  then the data (HOGP §4.8.1; bthid.md, `write`). The Classic
  `0xa1`/`0xa2` header is gone.
- **The Report Map is always read;** `hogp_new()` lost its option.
- **Unusable services:** a service is usable if its Report Map was read
  and it has an Input Report with a CCC and a valid Report Reference.
  Others get no notifications, and output to them is refused. Setup
  fails with `HOGP_ERR_NO_REPORTS` only if no service is usable. A
  Report Map read the device refuses (an ATT error, Core Vol 3 Part F
  §3.4.1.1) makes only that service unusable; a dead bearer still ends
  setup (Judgement, extending the owner's rule to a missing map). A
  refused CCC write still fails the whole setup, as before.
- **Limits** unchanged: 8 services, 64 characteristics, 32 Reports for
  all HID Services together, 8 External Report References per service.

Tests: the 12 old ones changed only for the interface (plain reports,
the index, the map always read, the counts per service).
`two_hid_services` now expects both services to work: two alike, so
Report IDs repeat, and each report goes to and from its own service. Two
new: `report_map_per_service`, and `unusable_service_skipped` (a refused
map; no usable Input Report; neither service usable). The latter first
found that output to an unusable service was still sent; fixed. Five
deliberate breaks in scratch builds (only the first HID Service; one map
for all; every report from service 0; output ignoring the service; a
map refusal ending setup) each make the matching test fail. Error codes
0x02 Read Not Permitted and 0x03 Write Not Permitted, used by the tests,
checked in Core Vol 3 Part F, Table 3.4. Built with `WARNS=6`: no
warnings. `kyua test`: 81 of 81 passed. The 14 HOGP tests pass under
AddressSanitizer and UndefinedBehaviorSanitizer with no reports; leaks
were not checked. Only the simulated device was used.

#### K129. The device file format is written and read strictly (2026-12-25, Tested)
Task B5, part B5a, with the plan the owner agreed: B5 does all six tests
of store.md section 7 except the cache rows and the `adapter` file, in
four parts (B5a format, B5b safe writing and `forget`, B5c reading a
directory, B5d the sandbox), with the details below marked "agreed". New
files `device_store.c`, `device_store.h` and `tests/device_store_test.c`,
BSD-2-Clause, "fbsd-bt-update contributors".

Facts, looked up: LTK and IRK 16 octets, EDIV 2, Rand 8 (Core Vol 3 Part
H §3.6.2 to §3.6.4); key size 7 to 16 octets (Part H §2.3.4); identity
address type 0 public, 1 static random (Part H §3.6.5); a static random
address has `0b11` in bits 47:46 (Vol 6 Part B §1.3.2, Table 1.2) and
its other 46 bits are neither all 0 nor all 1 (§1.3.2.1); the Device
Name is 0 to 248 octets (Vol 3 Part C §12.1), which bounds `name` and
`alias`.

The format, store.md section 2, as written:
- First line `bluetooth-device 0`, last `end`; `address`, `transport`
  and `reconnect` required; other lines at most once, any order on
  reading, one fixed order on writing (agreed).
- Address written most significant octet first, kept least significant
  first as in `le_crypto.h`. Keys and Rand in SMP's octet order; EDIV
  and `hid` numbers as 4 hex digits. Hex is lower case only.
- `ediv` and `rand` appear exactly when the key was not made with SC
  (agreed); with SC they must be zero. Every strength word is required.
- `kind` and `abilities`: words of `a-z`, `0-9` and `-`, any word
  (agreed), at most 32 and 128 characters (Judgement: first guesses, like
  store.md's limits).
- Names: only the canonical `%xx` form reads back (`%41` for `A` is
  refused), so a file reads back exactly as written. An empty name is no
  line.
- `key csrk` is refused (agreed). A number other than 0 in the first
  line is a newer version, told apart from damage; `00` is damage.
- Also refused (Judgement): a random address with Classic, since a
  Classic address is public (K56); an LTK or IRK without LE; a link key
  without Classic; `last` unless the transport is `both`.
- `device_store_format()` refuses (EINVAL) any device that
  `device_store_parse()` would refuse, and ENOSPC if it does not fit.
  Parsing fills a copy and changes the result only on success.

Tests, store.md section 7, tests 1 and 2: `round_trip_all_lines` (every
line, every octet value in names, three devices, written, read, written
again byte for byte), `exact_text` (the text itself),
`cut_off_everywhere` (every length of a full file), `random_and_changed`
(20000 random inputs, and every octet of a full file changed eight ways:
each is a valid device or damage with nothing changed),
`refused_files` (56 files this version would not write),
`newer_version`, `format_refuses`. Eight deliberate breaks in scratch
builds (non-canonical escape accepted; space written plain; upper-case
hex accepted; data after `end` accepted; parsing straight into the
result; EDIV with SC; any random address as static; required lines not
required) each make at least one test fail. Built with `WARNS=6`: no
warnings. `kyua test`: 88 of 88 passed. The 7 tests pass under
AddressSanitizer and UndefinedBehaviorSanitizer with no reports; leaks
were not checked. Nothing writes files yet.

#### K130. Device files are saved safely and forgotten (2026-12-25, Tested)
Task B5, part B5b, as agreed. `device_store_save()` follows store.md
section 3 in an adapter's directory, given as a descriptor: write
`<id>.device.tmp`, `fsync` it, `renameat` it over `<id>.device`, `fsync`
the directory (K55). The ID is 128 bits from `arc4random_buf(3)`,
written as 32 lower-case hex digits (agreed). The temporary file is
opened with `O_NOFOLLOW` and mode 0600; on any failure before the rename
it is removed and the old file stays. A failed flush of the directory
after the rename is reported as EIO: the new file is then in place but
may not survive a power cut (Judgement: the caller must not tell the
user it was saved). `device_store_forget()` removes `<id>.cache`,
`<id>.device.tmp` and `<id>.device`, in that order, so a stop in between
leaves a device without its cache, which store.md section 1 allows, never
a cache without its device (Judgement); it succeeds when they are
absent (store.md section 6), then flushes the directory. With
`DEVICE_STORE_TESTING` only, a hook is called at each of six steps.

Tests, store.md section 7: test 3, `stop_at_each_step`, stops a child
process at each step, with and without an old file: up to the rename the
old file (or none) is there, from it on the new one, byte for byte.
Test 4, `disk_full`: a file size limit (`RLIMIT_FSIZE`, `SIGXFSZ`
ignored) makes the write fail with EFBIG, at no room, part way into the
first half and into the second; the old file stays, no temporary file is
left, and the error is returned. A full disk (ENOSPC) takes the same
path but was not made. Also `ids_and_names`, `save_and_replace` (mode
0600), `save_refuses_invalid`, `save_fails_cleanly` (a failed rename; a
planted link not followed), `forget`. Seven deliberate breaks in scratch
builds (writing straight to the name; the temporary file left after a
failure; links followed; mode 0644; `forget` failing on a missing file;
`forget` skipping the temporary file; an error not reported) each make
a test fail. Not testable here: a missing `fsync`, and a real power cut,
since a stopped process leaves the kernel's caches in place. Built with
`WARNS=6`: no warnings. `kyua test`: 95 of 95 passed. The 14 store tests
pass under AddressSanitizer and UndefinedBehaviorSanitizer with no
reports; leaks were not checked. Only temporary directories in the test
work directory were used.

#### K131. An adapter's directory is read as store.md section 4 says (2026-12-25, Tested)
Task B5, part B5c, as agreed. `device_store_load(dirfd, uid, found,
log, arg)` reads the names in the directory, then the device files in
name order, and calls `found` for each usable device and `log` for each
file left out, deleted or renamed. The table of section 4, without the
cache rows:
- `<id>.device.tmp`: deleted.
- Damaged, including longer than 4096 bytes: renamed to
  `<id>.device.damaged`, replacing an older one, and the rest goes on.
  `.damaged` files are left alone afterwards.
- A newer format version: left alone, not used.
- Not owned by `uid`, open to group or others, not a regular file, or a
  link: not used, not renamed. Opened with `O_NOFOLLOW` and `O_NONBLOCK`,
  so a FIFO left there cannot stop the daemon (Judgement).
- Two files with the same address and address type: both stay, the
  newer is used; newer means the later modification time, and on equal
  times the first file name (agreed).
- More than 256 device files: those after the 256th usable one, in name
  order, are not used.
- Other names, among them `adapter`, `.cache` files and IDs not in lower
  case, are left alone and not logged.
Test 5 of section 7: `load_good_and_empty`, `load_temporary`,
`load_damaged`, `load_newer`, `load_owner_and_mode` (another uid stands
for another owner, since changing owners needs root; modes 0640, 0604,
0660 refused, 0700 taken; a link, a FIFO, a directory),
`load_same_address`, `load_limit_and_others`. Ten deliberate breaks in
scratch builds (temporary files kept; damaged not renamed; a newer
version renamed as damaged; owner not checked; mode not checked; links
followed; FIFO waited on; the older file used; address type ignored;
no limit) each make a test fail. The link break was at first not
caught, because the link led to a file of the same address and the
duplicate rule hid it; the test now links to a file of another address,
and fails as it should. Built with `WARNS=6`: no warnings. `kyua test`:
102 of 102 passed. The 21 store tests pass under AddressSanitizer and
UndefinedBehaviorSanitizer with no reports; leaks were not checked.
Temporary directories only.

#### K132. The device store works in capability mode (2026-12-25, Tested)
Task B5, part B5d, as agreed. No change to `device_store.c` was needed.
Read in S1a: an adapter's directory descriptor needs `CAP_LOOKUP`,
`CAP_CREATE`, `CAP_WRITE`, `CAP_FTRUNCATE`, `CAP_READ` (which covers
`getdirentries`), `CAP_FSTAT`, `CAP_SEEK` (`rewinddir` calls `lseek`),
`CAP_FSYNC`, `CAP_RENAMEAT_SOURCE`, `CAP_RENAMEAT_TARGET` and
`CAP_UNLINKAT` (`share/man/man4/rights.4`); `fdopendir` calls `fcntl`
with `F_GETFD`, `F_SETFD` and `F_ISUNIONSTACK`, which need no rights
(`lib/libc/gen/fdopendir.c`, `opendir2.c`; `kern_fcntl()` in
`sys/kern/kern_descrip.c`). `CAP_RENAMEAT_SOURCE`, `CAP_RENAMEAT_TARGET`
and `CAP_UNLINKAT` each contain `CAP_LOOKUP` (`sys/sys/capsicum.h`).

Test 6 of store.md section 7: `sandbox` limits the descriptor to those
11 rights in a child, enters capability mode (`cap_getmode` says so, and
`open("/etc/passwd")` fails with ECAPMODE), then reads a directory with
a device, an unfinished file, a damaged file and two files of one
address, twice; saves a new device; replaces one; forgets one; and reads
again. Seen from outside afterwards, each change is there.
`sandbox_rights_needed` runs the same with each right left out in turn:
each of the 10 that can be left out on its own makes a step fail.
`CAP_LOOKUP` cannot, since the three rights above contain it; the test
checks that it is the only such right. Its first version left it out
and found that nothing failed, which is how this was noticed. Built
with `WARNS=6`: no warnings. `kyua test`: 104 of 104 passed. The 23
store tests pass under AddressSanitizer and UndefinedBehaviorSanitizer
with no reports, the sandbox tests among them; leaks were not checked.
Temporary directories only.

#### K133. The privileged interface, in process (2026-12-25, Tested; Read)
Task C1, as agreed. `priv.c` and `priv.h` in `bluetoothd`: the service,
`priv_command()`, has libcasper's `service_command_func_t` signature
(`lib/libcasper/libcasper/libcasper_service.h` in S1a), and libcasper's
`service_message()` gets `cmd` from the request without taking it out,
so the service accepts that one key (`service.c`). The calls the rest of
`bluetoothd` will use build the request and call the service in the same
process (docs/casper.md, section 7). Commands: `adapter_list`,
`adapter_attach`, `l2cap_connect` (`att`, `smp`), `bthid_open`, and
`l2cap_listen`, which always refuses; `adapter_detach` left out (D79).

Read in S1a and our tree:
- `SIOC_HCI_RAW_NODE_LIST_NAMES` returns only nodes of type `hci`
  (`ng_btsocket_hci_raw.c`); with K40's names they are `ubtNhci`, so
  `adapter_list` keeps names of that form and drops the `hci`.
- Binding or connecting a raw HCI socket does not look for the node
  (`ng_btsocket_hci_raw_bind()`, `_connect()`); `adapter_attach` asks
  `SIOC_HCI_RAW_NODE_GET_STATE`, and turns `ENOENT` into `ENXIO`
  (Judgement: the error a missing node gives was not read). Whether the
  L2CAP node is there too is not checked; a missing one shows later as
  `EHOSTUNREACH` (K43).
- **casper.md's 1 second for `adapter_list` cannot be kept:** the kernel
  waits up to `ng_btsocket_hci_raw_ioctl_timeout`, 5 seconds by default
  (`ng_btsocket_hci_raw.c`), and the service cannot shorten it.
- `SO_L2CAP_ENCRYPTED` is set from a 16-bit value (`encryption` in
  `ng_l2cap_cfg_opt_val_t`, `ng_l2cap.h`). Binding ignores the address
  type; `fbsd-ble`'s `hcsecd` sets it to `BDADDR_LE_PUBLIC` (S2,
  `hcsecd/le.c`), and so does `priv.c`. `/dev/bthid` is root's, mode
  0600 (`bthid.c`).

Judgement: every channel name not switched on, known or not, gives
`ENOTCAPABLE`, since casper.md says such a row is refused like an
unknown name; so do `att` or `smp` with a Classic peer, an `mtu` for
them, and `smp` waiting for encryption. A malformed `mtu` gives
`EINVAL`. Descriptors are non-blocking and close-on-exec.

Tests, `priv_test`: casper.md section 9, tests 1 to 3 (every key
missing, a number, a list; addresses of 5, 7 and all-zero bytes; bad
`peer-type` and `mtu`; unknown commands and keys; nine channel names not
switched on; 13 bad adapter names), each refused, with nothing returned
and the refusal logged; the calling side's own refusals; and test 4 for
`bthid_open` only, with a file in place of `/dev/bthid`: exactly read,
write, event and the four `bthid` ioctls. Twelve deliberate breaks each
caught. Three of them let a request reach `socket()` and `connect()` on
the loaded modules with source `01:02:03:04:05:06`, not the adapter's;
by K39 and K43 the kernel has no route for it and nothing is sent (Read,
not watched). Built with `WARNS=6`: no warnings. `kyua test`: 109 of 109
passed. Clean under AddressSanitizer and UndefinedBehaviorSanitizer;
leaks not checked. Tests 4 to 11 for the other commands need the
modules, `bthid` or the mouse, and wait for C8.

#### K134. casper.md: `adapter_list` waits as long as the kernel (2026-12-25, Read)
Changes docs/casper.md section 3, which said the kernel's reply to
`adapter_list` is awaited for at most 1 second. The wait is the kernel's,
`ng_btsocket_hci_raw_ioctl_timeout`, 5 seconds by default (K133); the
service cannot shorten it. Agreed with the owner.

#### K135. One adapter's control socket (2026-12-25, Tested; Read)
Task C2, as agreed, in one piece. `hci.c` and `hci.h` in `bluetoothd`.

Read in our tree (S1a's, with A9's changes):
- A raw HCI socket gets only Command Complete and Command Status unless
  its filter says otherwise (`ng_btsocket_hci_raw_attach()`); the filter
  is `SO_HCI_RAW_FILTER` at level `SOL_HCI_RAW`, one bit per packet type
  and per event code less one, and a socket created by root passes every
  event (`ng_btsocket_hci_raw_filter()`).
- Commands from a raw socket go into `ng_hci`'s command queue, which
  sends them as the adapter's credits allow (`ng_hci_raw_rcvdata()`);
  events reach raw sockets before `ng_hci` handles them (`ng_hci_mtap()`
  in `ng_hci_evnt.c`). The kernel's own commands are answered on the same
  socket. `ng_hci` gives up on a command after
  `net.bluetooth.hci.command_timeout`, 5 seconds by default
  (`common/ng_bluetooth.c`).
- `SIOC_HCI_RAW_NODE_GET_CON_LIST` fills `ng_hci_node_con_ep`, with
  `NG_HCI_LINK_LE_PUBLIC` 0x02 and `_LE_RANDOM` 0x03 for LE links and
  `NG_HCI_CON_OPEN` 3; `ng_hci_node_le_autoconnect_ep` is 16 bits
  (`ng_hci.h`).
- **FreeBSD's `rc.d/bluetooth` does not switch LE events on,** in 15.1 or
  `main`. The laptop's does, with `hccontrol le_enable enable`, which comes
  from S2 (`92528f6`); that command sets the event mask with the LE Meta
  bit and the LE event mask to all (`hccontrol/le.c`). So with D79's graph
  on a stock system no LE Connection Complete would arrive: `bluetoothd`
  must set both masks itself, at C3's `start`, with the constants looked
  up (Phase 1 step 2 notes that some in `ng_hci.h` are wrong).

Checked against Core v7.0, Vol 4 Part E: the HCI Command packet (5.4.1)
and Event packet (5.4.4: Event_Code, Parameter_Total_Length, up to 255
octets; events not supported are ignored); Disconnection Complete
(7.7.5, 0x05: Status, Connection_Handle, Reason; handles 0x0000 to
0x0EFF, 12 bits meaningful); Encryption Change v1 (7.7.8, 0x08: Status,
Connection_Handle, Encryption_Enabled; v2 0x59 and v3 0x5A are not read);
Command Complete (7.7.14, 0x0E: Num_HCI_Command_Packets, Command_Opcode,
Return_Parameters; opcode 0x0000 belongs to no command); Command Status
(7.7.15, 0x0F: Status, Num_HCI_Command_Packets, Command_Opcode);
Encryption Key Refresh Complete v1 (7.7.39, 0x30: Status,
Connection_Handle; v2 0x5B not read); LE Meta (7.7.65, 0x3E, subevent
first) and LE Connection Complete (7.7.65.1, 19 octets with the
subevent, fields as in K113); LE Clear Filter Accept List (7.8.15, OCF
0x0010, returns Status) and LE Add Device To Filter Accept List (7.8.16,
OCF 0x0011: Address_Type 0x00 public or 0x01 random, Address; returns
Status). Vol 1 Part F: 0x07 Memory Capacity Exceeded, 0x0C Command
Disallowed. The constants used are those of `ng_hci.h`, compared with
these. The auto-connect sequence is S2's (`hcsecd/le_accept.c`): setting
off, then read back, which returns once the node has done it; clear;
add each; setting on if any were added; Command Disallowed retried.

Judgement: a command not answered in 10 seconds fails, twice the
kernel's own wait, since ours may queue behind one of the kernel's;
events of fixed length must have exactly that length, and handles above
0x0EFF, or a Role or Peer_Address_Type above 1 in a successful LE
Connection Complete, count as damage; a device the adapter refuses is
skipped, and Memory Capacity Exceeded stops the adds; the list counts as
given only when every device was taken, so a later call tries again;
`EINVAL`, `ENOTTY` or `EOPNOTSUPP` from reading the setting means a
kernel without auto-connect (`ENOTSUP`); a newer list replaces one being
set, which ends with `ECANCELED` at its next step; results of
`hci_reconnect_set()` and a failed send are given by `hci_timer()`, so
none comes from inside the call. Commands are sent with `MSG_NOSIGNAL`
and their copy is wiped, since LE Enable Encryption carries a key.

Tests, `hci_test`, with a socket pair for the raw socket and stubs for
the filter, the ioctls and the clock: the filter's bits; every event
read, with flag bits in the handle ignored and 0x0EFF accepted; 22
damaged packets (empty, cut short, wrong type, lengths over and under,
longer than any packet, each fixed event one octet short and long, bad
handle, Role and address type) counted, with nothing handed on; 20,000
random packets; commands one at a time, others' answers ignored, a
Command Complete without return parameters, a late answer, the timeout,
a full queue, a failed send reported later, and `hci_free()` ending each
waiting command once; the auto-connect sequence byte for byte, sorted,
the same list sending nothing, a reset adapter, an empty list, Command
Disallowed retried and given up, no answer leaving it off, a refused
device, a full list, a refused Clear, a kernel without auto-connect, a
list replaced while running and while waiting to retry; and the
connection list. Two failures on the first run were mistakes in the test
(a stub's log not ended after a reset, and 0x0EFF taken for a bad
handle); fixed in the test. Sixteen deliberate breaks each caught. Built
with `WARNS=6`: no warnings. `kyua test`: 123 of 123 passed. Clean under
AddressSanitizer and UndefinedBehaviorSanitizer; leaks not checked.
Nothing touched the adapter.

#### K136. The LE engine's connections (2026-12-25, Tested; Read)
Task C3, as agreed, in one piece. `engine.h` (the calls and events of
docs/engine.md needed so far), `le.h` and `le.c`, and `hci_bdaddr()` in
`hci.c`. `le.c` keeps its own kqueue and gives the daemon one descriptor.

Checked against Core v7.0, Vol 4 Part E:
- Set Event Mask (7.3.1; OGF 0x03 for these commands, OCF 0x0001): the
  default is bits 0 to 44, `0x00001FFFFFFFFFFF`, as
  `NG_HCI_EVENT_MASK_DEFAULT`; LE Meta is bit 61, as
  `NG_HCI_EVENT_MASK_LE`; Encryption Change v1 is bit 7, Disconnection
  Complete bit 4, Encryption Key Refresh Complete bit 47 (not in the
  default, and not set: `ng_hci` does not handle that event). LE Set
  Event Mask v1 (7.8.1; OGF 0x08, OCF 0x0001; v2 is 0x00A4): the default
  is bits 0 to 4, `0x1F`, which `ng_hci.h` calls `NG_HCI_LE_EVENT_MASK_ALL`
  although it is not all. If LE Enhanced Connection Complete (bit 9) were
  set with LE Connection Complete, only the enhanced event would come
  (7.7.65.1), which `ng_hci` does not read: it is never set. `start` sets
  the default with LE Meta, and the LE default: what S2's `rc.d/bluetooth`
  sets through `hccontrol le_enable` (K135).
- LE Enable Encryption (7.8.24): v1 is OCF 0x0019 with Connection_Handle,
  Random_Number (8), Encrypted_Diversifier (2) and Long_Term_Key (16), the
  28 octets of `ng_hci_le_start_encryption_cp`; v2 (OCF 0x00AF) adds two
  parameters and is not used. Central only; Command Status, then the
  result.
- LE Set Scan Parameters (7.8.10, OCF 0x000B: LE_Scan_Type, interval and
  window 0x0004 to 0x4000 in 0.625 ms, Own_Address_Type,
  Scanning_Filter_Policy) and LE Set Scan Enable (7.8.11, OCF 0x000C:
  LE_Scan_Enable, Filter_Duplicates).
- LE Advertising Report (7.7.65.2): Num_Reports 0x01 to 0x19, then each
  field for all reports in turn; Event_Type 0x00 to 0x04 (0x00 and 0x01
  connectable, 0x04 a scan response), Address_Type 0x00 to 0x03,
  Data_Length 0x00 to 0x1F, RSSI.
- Vol 3 Part C, section 11: AD structures, a length octet that is not 0,
  the AD type, its data; a 0 length begins the padding. Assigned Numbers:
  AD types 0x08 Shortened Local Name, 0x09 Complete Local Name, 0x19
  Appearance.
- Vol 6 Part B, 5.1.3.1.3: a Peripheral whose host has no LTK answers
  with PIN or Key Missing (0x06), the Central's host is told, and the link
  goes on unencrypted; on a MIC failure the link ends and the host is told
  Connection Terminated due to MIC Failure (0x3D). Vol 1 Part F: 0x06,
  0x3D.

**Open:** the Core Specification Supplement, which defines the AD data of
names and of Appearance (2 octets), is not in `refs/`. `le.c` takes a name
as its bytes and Appearance only when exactly 2 octets, little-endian, as
other AD data is; to be checked when the Supplement is there. **Open:**
`hccontrol` reads several advertising reports as if each came whole,
which disagrees with 7.7.65.2; `le.c` follows 7.7.65.2 and checks the
total length exactly. With one report, the common case, both are the same
bytes.

Judgement: active scanning, so that scan responses with names come; a
window of 30 ms every 60 ms; duplicates filtered; reports dropped when
1024 events wait. A complete name is kept over a shortened one. A
refused key is `key_refused`, for both 0x06 and a disconnection with 0x3D
while encrypting, and the request ends with `EAUTH`. A link already open
and encrypted when it is taken over counts as secured without
re-encrypting, since a second LE Enable Encryption would end with a Key
Refresh event that is not asked for. Only Central-role links are used.
A device whose channels fail before any link ends its request with the
channel's error; the kernel's own timeout decides when that is.

Tests, `le_test`, with `hci.c` underneath: the test plays the adapter and
the kernel over a socket pair, priv.h's calls are stubs handing out
socket pairs, and the ioctls are stubs. The masks byte for byte, a
refused mask, no adapter and no address; connecting without and with a
key (each channel's options, LE Enable Encryption byte for byte, secured
with the key's strength); PIN or Key Missing and MIC Failure; a link that
fails or drops at each step (channels not opened, channel failing before
a link, dropped before Command Status, before Encryption Change, a
refused command, no answer); a device reconnecting by itself; links open
at start, one already encrypted, one not listed; scanning (the
parameters, reports with names, Appearance, two reports, AD running past
its end, eight damaged reports, scanning off, already off, refused, busy);
`le_free()` ending each request once, what was decided first; bad
arguments and too many connections; and no event inside a call. Six
failures on the way were mistakes in the tests (an event count not reset,
the first request's event not skipped, a command expected before the one
ahead of it was answered, a report's length octet one too large), fixed in
the tests. Of 17 deliberate breaks, 15 were caught at first; the two that
were not showed gaps in the scan test (the name order, and a report one
octet too long), which were filled, and then they were caught. Built with
`WARNS=6`: no warnings. `kyua test`: 134 of 134 passed. Clean under
AddressSanitizer and UndefinedBehaviorSanitizer; leaks not checked.
Nothing touched the adapter.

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

#### K138. Pairing through the engine (2026-12-25, Tested; Read)
Task C4, as agreed, in one piece. `le.c` pairs through B2's
`le_pairing.c` over the SMP channel C3 opens: `le_pair()`, `le_answer()`
and `le_cancel()`, and the events `needs_agreement`, `question`
(`show-code` only) and `keys` in `engine.h`. Every link gets a pairing
state, so that the SMP channel is always read. B2 changed only as agreed:
`le_pairing_now()` makes its clock public, with a hook for tests, so the
engine's timer and the test's clock are those of `le_pairing.c`. B2's
simulated Peripheral moved from `le_pairing_test.c` to `tests/smp_peer.c`
and `smp_peer.h`, keeping that file's notice; B2's 29 tests check what they
did (130 checks; one length check added in the peer).

Checked against Core v7.0, Vol 3 Part H: 2.4.6 (a Central may encrypt,
pair or reject a Security Request; one that cannot pair then answers
Pairing Failed with Pairing Not Supported; it ignores one while a Pairing
Request is unanswered or encryption is being set up); 3.6.7 (Security
Request: code 0x0B, AuthReq); 3.5.5 (Pairing Failed); 3.4 (the 30 s
timer); Table 3.7: 0x01 Passkey Entry Failed (the user input failed, for
example cancelled), 0x03 Authentication Requirements (cannot be met due to
IO capabilities), 0x05 Pairing Not Supported, 0x08 Unspecified Reason.
Vol 1 Part F: 0x1F Unspecified Error. Read in B2's code: Table 2.8 as in
K101, legacy Passkey Entry is unauthenticated; `le_pairing_reject()` stops
a pairing only while it waits for agreement, and with none running only
sends Pairing Failed.

Judgement:
- An unrequested Security Request is answered Pairing Not Supported when
  the device is not being secured with its key (agreed), and logged.
- The user's no is Pairing Failed 0x03 and `EPERM`; a passkey with no way
  to show it is 0x01 and `ENOTSUP`; a cancel is 0x08. Since B2 cannot
  stop a running pairing, the engine sends Pairing Failed itself and
  starts a fresh pairing state on the link.
- Pairing over a link already encrypted ends with `EALREADY`: encrypting
  again would end with an Encryption Key Refresh Complete event, which
  the event mask leaves out (K136). The link has to drop first. Pairing
  on a link still connecting or encrypting with its key is `EBUSY`.
- A failed pairing leaves the link up. A pairing that gave no LTK still
  sends `keys`, with `present` false; the daemon decides (C6). A key the
  device had is not used while pairing, and the ATT channel is opened
  waiting for encryption.
- For a failed encryption, `reason` is the controller's status.
- Events holding keys leave no copy behind: the queue wipes each slot it
  empties, and grows by copying and wiping, not by `realloc()`.

FreeBSD 15.1 source, `sys/kern/uipc_usrreq.c`, line 1126: a Unix-domain
`SOCK_SEQPACKET` record ends only where the sender passes `MSG_EOR`, so
two sends can be read as one; seen in a small program (65 and 2 octets
read as 67). The test stubs used such pairs for the channels and the
adapter. All now use `SOCK_DGRAM`, one send per message as on an L2CAP
channel. C2's and C3's tests pass unchanged with them.

Tests, `le_test`, the device played by `smp_peer.c` on the far end of the
SMP channel, the adapter and the user by the test: Just Works waiting for
the answer and then pairing; Passkey Entry, legacy and Secure Connections,
the code shown, a saved key not used; the keys event against what the
peer distributed; the user's no; a code that cannot be shown; Pairing
Failed from either side; the controller refusing encryption, and failing
it; the 30 s timer, with no SMP after it (3.4), also while waiting for
the user; the link dropping, and a cancel, at each of five steps (no
link, linked, waiting for the user, encrypting, waiting for keys), late
answers ignored, and the link pairing again after a cancel; one pairing at
a time, `EBUSY`, `EALREADY`, a link already there paired with no new
channels; Security Requests with and without a key; a PDU too long;
`le_free()` during pairing; no event inside a call. Mistakes on the way,
all in the tests: the merged PDUs above; legacy Passkey Entry expected to
be authenticated; a failed encryption expected with reason 0; sends after
the channel closed treated as errors. Of 20 deliberate breaks, 18 were
caught. One was an extra check before the link that could never matter,
since no pairing state exists before it: removed. The other, the engine's
own PDU length check, is not caught because `le_pairing.c` drops such a
PDU too: kept. Built with `WARNS=6`: no warnings. `kyua test`: 143 of 143
passed. `le_test` (20 cases) and `le_pairing_test` (29) clean under
AddressSanitizer and UndefinedBehaviorSanitizer; leaks not checked.
Nothing touched the adapter.

#### K139. HID over GATT through the engine (2026-12-25, Tested; Read)
Task C5, as agreed, in one piece. `le.c` gives each link a GATT client
(B3's `gatt.c`, with its GAP server) from the link on, and starts B4's
`hogp.c` once the link is secured: by a saved key, by pairing, or an
adopted link already encrypted. At the end of setup it announces each
usable HID Service (`ENGINE_HID_SERVICE`: the index as `hogp.h` counts it,
the Report Map unchanged, the PnP ID as the device gave it, HID
Information) and then `ENGINE_HID_READY`; then `ENGINE_HID_REPORT` for
each input report. `le_hid_send()` sends an output report to one service.
`le_set_name()` sets the name the GAP server gives (D84). B3's `att.c`
gained `att_now()` and a clock hook for tests, as agreed. The simulated
mouse moved from `hogp_test.c` to `tests/simmouse.c` and `simmouse.h`,
its functions renamed `simmouse()`, `simmouse_hid_service()` and
`simmouse_report()`; B4's 14 tests check what they did (113 checks).

Read: Core v7.0, Vol 3 Part F, 3.2.9 (an attribute value is at most 512
octets, so a Report Map or report fits `ENGINE_HID_MAX`), 3.3.3 (the
30 s transaction timer), 3.4.7.1 (Handle Value Notification, 0x1B);
Vol 3 Part C, 12.1 (Device Name, at most 248 octets); Assigned Numbers:
Appearance 0x0000 is Generic Unknown. FreeBSD 15.1's
`libexec/rc/rc.d/bluetooth`, line 271: an adapter's Classic name is
`` `uname -n` (${dev})`` unless `local_name` is set in its configuration
(`bluetooth.device.conf(5)`). The kernel gives the ATT channel an MTU of
`NG_L2CAP_MTU_DEFAULT` (`ng_l2cap_misc.c`); fbsd-ble's `le_session.c`
uses an ATT_MTU of 23, with the host name and Appearance 0x0000. `gatt.c`
serves the Device Name with no security requirement; a device connected
with a key, or being paired, can read it only once the link is encrypted,
since the kernel holds the ATT channel until then (C3, C4).

Judgement: ATT_MTU 23, as fbsd-ble has it, which works with the real
mouse. Services are announced only when setup is over, so a link that
drops first brings only `disconnected`. A setup that failed leaves the
link up and takes no output reports (`ENOTCONN`). Input reports are
dropped when 1024 events wait, as scan reports are. On a drop or at
`le_free()` the channels are closed before `hogp.c` and `gatt.c` are
freed, so nothing more is sent on a link that has gone; notifications are
therefore not turned off at the device, which enables them again at the
next connection anyway. `hid_ready`'s error: `ENOENT` for no usable HID
Service, `ETIMEDOUT`, otherwise `EIO`, with `reason` the ATT error code
when the device answered one.

Tests, `le_test`, with B3's simulated device answering on the far end of
the ATT channel and `simmouse.c`'s database: the mouse (the Report Map
and PnP ID byte for byte, an input report with its Report ID, an output
report reaching the right handle, nothing sent after the drop);
pairing, then HID; no HID on a link with no key; two services, with an
output report to the second; a service that cannot be used, not
announced, the other keeping index 1; no HID Service (`ENOENT`, then no
output); the ATT timer; the link dropping after each of the setup's
requests, with a report before the end not passed on; the GAP name by
default, as Classic names the adapter, and after `le_set_name()`; bad
arguments. All passed at once. Of 19 deliberate breaks, 13 were caught
at first. Four showed gaps (an unusable service announced, the channels
closed last, output ignoring the index, the ready state kept after an
error), which were filled; then they were caught. One was a flag that
kept frees from sending events, which they cannot do (`hogp_free()`
calls nothing back): removed. The engine's own ATT length check is not
caught because `att.c` drops such a PDU too: kept. Built with `WARNS=6`:
no warnings. `kyua test`: 149 of 149 passed. `le_test` (26 cases),
`hogp_test` (14) and `gatt_test` (24) clean under AddressSanitizer and
UndefinedBehaviorSanitizer; leaks not checked. Nothing touched the
adapter.

#### K140. The daemon for the first working mouse (2026-12-25, Tested; Read)
Task C6, in one piece (D86). New: `daemon.c` and `daemon.h` (known
devices, the reconnect list, pairing, forgetting, found devices, and the
interface task C7's client socket will call), `hid.c` and `hid.h` (one
`/dev/bthid` instance for each HID Service), and `bluetoothd.c`, the
program, with a `Makefile` that builds it. The plan named `device.c` and
`pairing.c`; their parts are in `daemon.c`, since both work on its one
table of devices and its engine requests. `le.c` gained `le_addr()`,
which gives the adapter's address that names the store's directory.

Read: docs/engine.md 5 to 7, docs/bthid.md 2, 4 and 6, docs/store.md 1
and 3, docs/client.md 4 to 7. Our `bthid.c`: a `name` and a `device-id`
are 1 to `BTHID_MAX_NAME` (79) bytes, and names are made printable by
the kernel before they are shown. `priv.c` opens `/dev/bthid`
non-blocking, with read, write, event and the four ioctls. FreeBSD
15.1's `libexec/rc/rc.d/bluetooth`: `bluetooth_read_conf()` reads
`/etc/defaults/bluetooth.device.conf`, then `/etc/bluetooth/<dev>.conf`,
skipping lines that start with `#`, and evaluates each `name=value` with
the shell, so the last setting wins; `hccontrol`'s
`bluetooth.device.conf` has `local_name` only as a comment. On FreeBSD
15.1 a datagram socket pair gives no end of file when one end is closed
(seen in a test, not looked up).

What it does. At start it reads the store, creating the adapter's
directory 0700 if missing, and sets the reconnect list once the engine
has started: known LE devices with a key and `reconnect` on whose key was
not refused, at most 32. One `le_reconnect_set()` with the whole list
stands for engine.md's empty list first, since `hci.c` turns auto-connect
off and clears the adapter's list before setting it (C2). A found device
gets a random ID, is told at most once a second, and is dropped when the
scan ends unless it is being paired. Pairing: one at a time (`EBUSY`);
agreement is given to the engine only if the client sent it, and
otherwise the reply is `ENEEDAUTH`, client.md's needs-confirmation; the
keys of that pairing's request are kept until its done, then saved, and
only then is success told; a save that fails is the pairing's error, and
the keys are wiped. A device that gave an identity address is saved
under it, in the record that already has it if there is one. A refused
key is kept, the device leaves the reconnect list until the daemon
restarts, and clients are warned. Forgetting deletes the file and the
input devices, and sets the list again. HID: once a known device's setup
is over on a secured link, each service gets an instance, named by the
device's alias or name with control characters replaced and cut whole at
79 bytes ("Bluetooth device" if there is none), with the device ID
`<record ID>-<index>`, and vendor numbers only from a PnP ID whose source
is the USB-IF (2); those are then saved with the device. On a drop the
link is set down and the instance kept; one that had not yet read READY
is closed. A device that returns with the same descriptor and vendor
numbers gets its link set up and the newest output report again;
otherwise its instance is made again. SET, GET and operations not known
are answered `EOPNOTSUPP`. The program runs one adapter as root in the
foreground, with `local_name` from those two files when it can be read
without a shell, and stops cleanly on SIGTERM or SIGINT.

Judgement: one newest output report kept for each instance, not one for
each Report ID. Names are made printable byte by byte, so text that is
not UTF-8 may pass to the kernel, which shows it printable. A
`local_name` with `$`, a backquote, a backslash, or a word the shell
would split is not used and is logged, and the engine's name stays. An
unknown device's open link is left alone, since the engine has no
disconnect yet; a forgotten device's link stays until it drops. A device
that uses only resolvable private addresses will not reconnect, since
the controller is given no resolving list. Classic-only records are not
loaded.

Tests, `daemon_test` (16 cases), with `fake_le.c` in place of `le.c` and
socket pairs as `/dev/bthid`: starting; scanning; pairing, with the file
looked for at the moment success is told; needs-confirmation; a save that
fails (skipped as root); busy, questions, cancelling and the engine's
refusals; a refused key; forgetting; a mouse's instance, reports and
output; sleep and return, with the same instance and the newest output
sent again, a changed descriptor of the same length, and a drop before
READY; the kernel's requests, a failed READY, a record whose length is
wrong and end of file; two services; refusals by the kernel; names; 20000
events and requests in random order; `local_name`. Three of my own
mistakes in tests were fixed before the first build, and one test was
wrong about end of file on a socket pair. Of 38 deliberate breaks, 35
were caught at first; three showed gaps (keys from another request,
a descriptor changed at the same length, a record whose length is
wrong), which were filled; then all were caught. UndefinedBehaviorSanitizer
found that `daemon_run()` did arithmetic on a null queue when nothing had
been queued: fixed. Built with `WARNS=6`, the tests and the program: no
warnings. `kyua test`: 165 of 165 passed. `daemon_test` clean under
AddressSanitizer and UndefinedBehaviorSanitizer; leaks not checked.
Nothing touched the adapter, `/dev/bthid` or `/var/db`.

#### K141. The client socket and btctl (2026-12-25, Tested; Read)
Task C7, in one piece (D88). New: `client.c` and `client.h`, the socket
of docs/client.md for the first working mouse, and `btctl` in
`usr.sbin/bluetooth/btctl`. `bluetoothd.c` opens `/var/run/bluetoothd.sock`
(`SOCK_SEQPACKET`, mode 0600, a stale one replaced) and removes it when
it stops. `daemon.c` gained `daemon_addr()` and gives a known device's
saved `kind`.

Read: FreeBSD 15.1's `sys/kern/uipc_usrreq.c`,
`uipc_sosend_stream_or_seqpacket()`, and `sys/kern/uipc_mbuf.c`,
`mc_uiotomc()` (line 2007): `M_EOR` is cleared from data copied in when
more of the message remains, so only the piece that ends a message is
marked, and a sender cut short sends the rest with `MSG_EOR` again (as
K46). `sys/contrib/libnv/bsd_nvpair.c:1392`: a string array of no
items is refused (`EINVAL`); `nvlist.c:1121`: `nvlist_unpack()` refuses a
message whose flags differ from those asked for (`EILSEQ`). Assigned
Numbers 2.6.2 and 2.6.3: the Human Interface Device category is 0x00F
(0x03C0 to 0x03FF), with Keyboard 0x03C1, Mouse 0x03C2, Joystick 0x03C3,
Gamepad 0x03C4 and Digitizer Tablet 0x03C5.

What it does. Requests: `hello`, `devices` (16 a reply, then `next`),
`watch`, `scan`, `pair`, `answer`, `forget` and `cancel`, with the keys
and levels of client.md section 5; every key is checked for its type,
unknown keys and nested lists are refused, `hello` comes first, and an
`id` in use is refused. Root has Control and anyone else View, decided in
one place when the client connects. Scans are shared: one `daemon_scan()`
at a time, set again when wishes change, and found devices go only to
clients whose scan the adapter is running. A client that goes away
cancels its pairing and its scan. Questions (`show-code`, the code as six
digits) are never dropped; other events wait in a queue of 256, then one
`lost` event gives the count. Messages are collected in pieces, at most
8192 bytes in (a client that sends more is closed) and 32768 out, sent
without waiting; no room is given for descriptors. Names are given with
invalid UTF-8, C0 and C1 control characters and DEL each replaced by
U+FFFD, cut whole at 248 bytes. `kind` is the saved one, else the
advertised Appearance as above (`hid` for another HID value), else
`unknown`. Error words follow section 8: `ENEEDAUTH` needs-confirmation,
`EBUSY` busy, `ETIMEDOUT` timed-out, `ECANCELED` cancelled, `ENOENT`
no-device, `EAUTH` and `EPERM` rejected, `ENOTCONN` unreachable, others
failed. `btctl` has `devices`, `scan [seconds]`, `pair device [-y]`,
`forget device` and `watch`; `pair` asks before agreeing when the reply
is needs-confirmation, and shows a code to type.

Judgement: `signal` is a dBm value as a number in two's complement,
since nvlist numbers are unsigned, and is left out when unknown.
`abilities` and `warnings` are left out when empty, since libnv refuses
empty string arrays. Cancelling a request that has ended replies `ok`.
`answer` is refused with `bad-request`, as no LE question needs an answer
before Phase 2b. Other characters that may mislead, such as direction
overrides, are not replaced.

Tests, `client_test` (11 cases), with the real daemon, `fake_le.c` and
clients whose user the test sets: client.md section 10, test 1 (a message
cut at every length, every byte changed, 2000 random messages, a nested
list, no id, an oversized message that closes that client only, while
another goes on), 2 (a request byte by byte, three at once, and replies
longer than the client's buffer), 3 (every request at both levels, and
the common rules), 5 (a client that never reads, 2000 found devices:
others are answered meanwhile, and found plus lost is 2000), 6, 7 (400
descriptors sent: none kept), 8 for show-code (needs-confirmation,
shown, cancelled, timed out, rejected), 9; and devices in parts, shared
scans, watching. Tests 4, 10 and 11 do not apply yet. One test of mine
was killed by SIGPIPE writing to the client the daemon had rightly
closed: fixed in the test. Of 33 deliberate breaks, 31 were caught at
first; one showed a gap (found devices for a scan asked for while the
adapter was stopping), which was filled, and one cannot be seen, since
without the 8192-byte check the full buffer gives a read of 0 bytes,
which closes the client too: the check is kept for its log line. Built
with `WARNS=6`, the tests, `bluetoothd` and `btctl`: no warnings. `kyua
test`: 176 of 176 passed. `client_test` clean under AddressSanitizer and
UndefinedBehaviorSanitizer; leaks not checked. `btctl` is built only, as
agreed. Nothing touched the adapter or `/var/run`.

#### K142. Before task C8: the plan for the first working mouse (2026-12-25, Plan)
Written before the test, as CLAUDE.md asks. Commit `0092e76`, whose
programs are those of `e8bc4d1`. The laptop runs `/boot/kernel.btupdate`
with the modules of task A9 (K121, K122), unchanged in code since (K123,
K124); fbsd-ble's `hcsecd` and `bthidd` run. `bthid.ko` is
`obj/modules/bthid.ko`, built from the source of task A7 (SHA-256 begins
`ccae5f2f12576e0b`); `bluetoothd` and `btctl` are under `obj/prog`.

Steps, each needing root and asked for at the time: load `bthid.ko`
(stage 2, docs/testing.md); stop `bthidd` and `hcsecd` for this boot
with `service ... onestop`, `rc.conf` untouched, so the Bluetooth mouse
stops and Classic devices may not connect meanwhile; run
`bluetoothd -d ubt0` as root, which makes `/var/db/bluetooth` and
`/var/run/bluetoothd.sock`; with the mouse in pairing mode, `btctl scan`,
the owner names the mouse, and `btctl pair`, which replaces its bond with
fbsd-ble; then the boxes of the milestone in docs/checklists.md. A fault
is fixed, committed and pushed before the next try. If the laptop
crashes, it restarts on `/boot/kernel` by itself, and the dump is in
`/var/crash` (docs/testing.md, section 3).

#### K143. C8, first tries: pairing stops in L2CAP; the fix (2026-12-25, Tested; Read)
The steps of K142 on `/boot/kernel.btupdate`: `bthid.ko` loaded
(`/dev/bthid`, `crw------- root wheel`, nothing in the log); fbsd-ble's
`bthidd` and `hcsecd` stopped with `onestop`; `bluetoothd -d ubt0`
started as root, logging `started on ubt0`, with
`/var/run/bluetoothd.sock` mode 0600 and `/var/db/bluetooth/<adapter>`
mode 0700. So the event masks, the empty reconnect list and the socket
work on the real adapter. `btctl scan 15` found 13 devices, among them
the owner's mouse ("KM BT5.0", kind `mouse` from its Appearance); one
name that was not valid UTF-8 came out as U+FFFD, as K141 means it to.
The IDs of found devices last only as long as their scan (client.md
section 4), so pairing ran beside a second scan.

Two tries of `btctl pair ... -y` both ended `timed-out` after 30 s: the
link came up, the SMP and ATT sockets opened, and the 7-octet Pairing
Request stayed in the SMP socket's send queue (`btsockstat`, Send-Q 7).
The second try ran with `net.bluetooth.l2cap.sockets.seq.debug_level`
and the `ubt0l2cap` node's debug level at 4, set back to 3 after. The
kernel log showed the two fixed channels opened by packets answered
inside L2CAP, then "0 ACL packets have been sent", and the Pairing
Request never sent.

Read, in our `ng_l2cap` (`ng_l2cap_ulpi.c`, `ng_l2cap_l2ca_con_req()`;
`ng_l2cap_llpi.c`, `ng_l2cap_lp_deliver()`; `ng_l2cap_cmds.c`,
`ng_l2cap_con_wakeup()`), and the same in FreeBSD 15.1 (`3eb35a58c777`),
there since its LE support (`fbc48c2bfb4b`, 2015-04-07; `3a601a238175`,
2015-10-27), so the fault is FreeBSD's, not fbsd-ble's: an LE fixed
channel is opened by a reply packet marked `M_PROTO2` that
`ng_l2cap_lp_deliver()` hands back to `ng_l2cap_lp_receive()` instead of
to HCI. Each call of `ng_l2cap_lp_deliver()` starts one queued command;
otherwise the next starts when HCI reports packets completed
(`ng_l2cap_main.c`, the connection queue sync). A packet answered inside
L2CAP brings no such report, so the command after it waits for some
other call. `bluetoothd` opens SMP and ATT together while the link is
being made: the link's confirmation started SMP's opening, writing the
Pairing Request started ATT's, and the Pairing Request itself then
waited, until the socket's own timer (`net.bluetooth.l2cap.rtx_timeout`,
60) would drop it (`ng_btsocket_l2cap_process_timeout()`). fbsd-ble's
programs never met this: `hcsecd` opened SMP on a link already up, and
`bthidd` opened ATT later.

Fix (D90): after a packet answered inside L2CAP, if nothing else waits
to be sent, `ng_l2cap_lp_deliver()` starts the next queued command
(`ng_l2cap_con_wakeup()`, which needs nothing waiting). Each command it
starts is sent, marked pending or removed, so the loop ends.
`tools/build-modules.sh`, from `0d9c45c` plus this change: all modules
built, no warnings. Only compiled and read so far. New `ng_l2cap.ko`:
SHA-256 begins `547a560c8d6b43e6`; A9's, in `/boot/kernel.btupdate`,
begins `93f56f6f3989b404`, kept as `obj/ng_l2cap.ko.a9`.

#### K144. Before booting the L2CAP fix (2026-12-25, Plan)
Written before the test, as CLAUDE.md asks. Each step asked for at the
time: stop `bluetoothd`; as root, copy the new `ng_l2cap.ko` into
`/boot/kernel.btupdate` and run `kldxref` there; restart, choosing
`kernel.btupdate` in the boot menu (docs/testing.md, section 4); stop
fbsd-ble's `bthidd` and `hcsecd` again, load `bthid.ko`, start
`bluetoothd`, and pair the mouse as in K143. If the laptop crashes or
hangs, restarting without choosing starts `/boot/kernel`, which this
does not touch; the way back for `kernel.btupdate` is copying
`obj/ng_l2cap.ko.a9` back.

#### K145. C8 after the L2CAP fix: the mouse paired and working (2026-12-25, Tested)
The steps of K144, with the owner's agreement at each one. The laptop
restarted on `/boot/kernel.btupdate` with the new `ng_l2cap.ko` (SHA-256
begins `547a560c8d6b43e6`; `kldstat -v` showed it loaded from there),
with nothing unusual in the log. fbsd-ble's `bthidd` and `hcsecd` were
stopped with `onestop`, `bthid.ko` was loaded (`/dev/bthid`,
`crw------- root wheel`), and `bluetoothd -d ubt0` was started as root,
logging `started on ubt0`. The programs are under the build tree in
`obj/prog/.../usr.sbin/bluetooth/`, not directly under `obj/prog` as
K142 says. `btctl` was run as root through `doas`, since the socket is
for root only (`srw------- root wheel`).

`btctl pair ... -y`, run beside a 60 s scan, answered `paired` at once.
Both fixed-channel sockets were `OPEN` with empty send queues
(`btsockstat`). The kernel attached `bthid0: <KM BT5.0>`, vendor 0x1235,
product 0xaa22, then `hidbus4` with `hms1` (8 buttons, XYWH), `hkbd2`,
`hcons1` and `hsctrl0`, all from the mouse's own report descriptor. The
owner confirmed that the pointer moves and that both buttons and the
wheel work. So the D90 fix lets SMP and ATT open together, and pairing,
HOGP and `/dev/bthid` work on the laptop. `bluetoothd` logged nothing
more. Milestone boxes met: found and paired with `btctl`; moves the
pointer with buttons and wheel through `/dev/bthid`; control socket for
root only. Next: the mouse's own sleep, as the owner times it.

#### K146. C8: the mouse's own sleep (2026-12-25, Tested)
Straight after K145, with the same `bluetoothd`. The owner left the mouse
untouched for 10 minutes, a length chosen just before the test. A script
run as an ordinary user recorded every 2 s the L2CAP sockets
(`btsockstat`) and any new kernel log lines. The mouse dropped the link
by itself about 9 minutes 16 seconds after recording began: both sockets
went away. After one click, both were `OPEN` again within one 2 s sample.
The owner felt about 2 seconds, and said nothing of it getting in the way.
No kernel log line came during the drop or the return. `devinfo` still
showed the same `bthid0`, `hidbus4` and `hms1`, `hkbd2`, `hcons1` and
`hsctrl0`. The daemon's log has one `bthid: created` for the mouse and
no second one. So the device outlives the link (D2, O2). Milestone boxes
met: back after its own sleep without a delay that gets in the way;
the same input device through that sleep.

#### K147. C8: back after restarting bluetoothd (2026-12-25, Tested)
After K146, with the owner's agreement. As root, the device store held
one `.device` file of 222 bytes, written at pairing, in a folder for the
adapter; both were mode 0600/0700, owned by root (names and sizes only
were read). `bluetoothd` was stopped with SIGTERM: it logged `stopped`,
removed its socket, and the mouse's two sockets closed. Closing
`/dev/bthid` detached `bthid0` and everything under it, so a HID device
does not outlive the daemon, only the link (allowed for now, D86).
Started again the same way, `bluetoothd` reconnected to the still-awake
mouse at once from the reconnect list, encrypted with the saved key,
and within a few seconds logged `bthid: created`; `bthid0`, `hidbus4`
and the same four children attached as at pairing. Nothing was paired
again. The owner confirmed the pointer and a click work. The first half
of the milestone box "comes back after a restart"; the laptop restart is
left for last, at the owner's choice.

#### K148. C8: forget left the link up; the fix (2026-12-25, Tested; Read)
After K147, with the owner's agreement. As root, `btctl forget` on the
mouse answered success: the device file was gone, `btctl devices`
listed nothing, and `bthid0` and its children detached. But the link
stayed up: more than 10 s later `hccontrol read_connection_list` still
showed it, and both fixed-channel sockets were `OPEN`. Read:
`daemon_forget()` does what docs/store.md section 6 said, files,
reconnect list and input device, and nothing about the link; and
docs/engine.md names a `disconnect` request that no task of track C
listed, so `le.c` had no way to let go of a link that was up. Also seen:
after `bluetoothd` restarted, `btctl devices` gave the mouse's kind as
`unknown`, since the kind comes from scans and is not stored; not a
milestone box, left for later.

Fix (D91): `le_disconnect(req, dev)` in `le.c` ends what waits on the
link with ECANCELED and closes its SMP and ATT channels; the kernel
then ends the link by itself, after `ng_l2cap`'s auto-disconnect
timeout (`discon_timo`, 5 s, `ng_l2cap_main.c`), as `le_cancel()`
already relies on. The request ends with 0, or ENOTCONN with no link;
no ENGINE_DISCONNECTED follows. `daemon_forget()` calls it after
removing the input device. docs/store.md section 6 now says so. Tests:
a new `le_test:disconnect` (no link; while connecting, the connect ends
first and the coming link is not adopted; a secured mouse with HID
ready, whose channels close and whose later events are nobody's; a
new connect after) and `daemon_test:forgetting` extended, with the
fake engine's `le_disconnect`. Two deliberate breaks, forget not
calling it and it not closing the channels, were each caught. One
mistake in my test was fixed (a send on a channel already closed);
one run failed on an object file older than its restored source, and
passed once rebuilt. Built with `WARNS=6`, the tests and `bluetoothd`:
no warnings. `kyua test`: 177 of 177 passed. Sanitizers not run. The
new `bluetoothd`: SHA-256 begins `017cbec13c6fcd19`. Not yet tried on
the laptop.

#### K149. C8: a reconnected link outlives its channels; K147 and K148 corrected (2026-12-25, Tested; Read)
With the owner's agreement, before trying K148's fix: the old
`bluetoothd` was stopped (SIGTERM, `stopped` logged) and its sockets
closed, but `hccontrol read_connection_list` still showed the LE link
to the mouse after more than 6 s, with no daemon running. Read, in
`ng_l2cap_misc.c` (`ng_l2cap_con_unref()`), the same in S1a: the
auto-disconnect timer is set only for a link that L2CAP itself asked
for (`NG_L2CAP_CON_OUTGOING`, set in `ng_l2cap_lp_con_req()`). A link
the controller makes from its auto-connect list, as after the mouse's
own sleep, comes to L2CAP as incoming and stays up until it is ended.

This corrects two entries. K148 says the kernel ends the link 5 s
after its channels close: true only of a link L2CAP made, such as the
one `btctl pair` makes. K147 says the new `bluetoothd` reconnected to
the mouse from the reconnect list with the saved key: the link there
had come back after the sleep of K146, so it most likely never went
down, and the new daemon took it over as an open link (`le.c` adopts
the links it finds at start; `le_test:open_links`). The restart half
of the milestone box "comes back after a restart" is therefore not yet
shown, and is tested again. Cleaning links up before a restart (D11)
is not built; until it is, a restart test ends the link first.

The idle link was ended by hand as root, `hccontrol disconnect` with
reason 0x13; the controller answered Connection Terminated by Local
Host (0x16) and the list was empty.

Looked up in S3 (Core v7.0): HCI_Disconnect, Vol 4 Part E, 7.1.6, OCF
0x0006 in the Link Control group, OGF 0x01 (7.1), parameters
Connection_Handle (2 octets) and Reason (1 octet), allowed reasons
0x05, 0x13 to 0x15, 0x1A, 0x29, 0x3B; Command Status, then
Disconnection Complete, whose Reason on the local host is 0x16. Vol 1
Part F, 2.19: 0x13 is Remote User Terminated Connection. FreeBSD's
`ng_hci.h` has the same values (`NG_HCI_OGF_LINK_CONTROL`,
`NG_HCI_OCF_DISCON`, `ng_hci_discon_cp`).

Fix (D92): `le_disconnect()` now sends HCI_Disconnect with reason 0x13
for a link that has a handle, then closes the channels; a link still
being made ends with its channels, as before. A Disconnect the
controller refuses is only logged. If the kernel's own timer also ends
a link L2CAP made, the second ending is refused and logged; harmless.
`le_test:disconnect` now checks the command, handle and reason, and
that none is sent while connecting. A deliberate break, no Disconnect
sent, was caught. Built with `WARNS=6`, the tests and `bluetoothd`: no
warnings. `kyua test`: 177 of 177 passed. Sanitizers not run. The new
`bluetoothd`: SHA-256 begins `b8c99edd8ce74b43`. Not yet tried on the
laptop.

#### K150. C8: forget on the laptop, a link L2CAP made (2026-12-25, Tested)
With the owner's agreement, the `bluetoothd` of K149 (`b8c99edd...`) on
ubt0, fbsd-ble's daemons still stopped. Two `btctl pair` tries timed out
after 30 s: both used addresses the mouse had advertised earlier, and
the mouse takes a new address each time it enters pairing mode (three
seen this session). With the mouse freshly in pairing mode, a new scan
found it at its new address and `btctl pair -y` answered `paired` in
about one second; `bthid0` and its children attached, and the owner
confirmed the pointer and buttons. So an ID from a scan is only useful
while the device still uses that address. During the tries, a Classic
link from some other device came and went; not ours.

`btctl forget` answered success; within 0.5 s the connection list was
empty and the mouse's sockets were gone; `bthid0` detached, `btctl
devices` listed nothing, and the daemon logged no warning. Over the next
90 s, links and sockets sampled every 2 s stayed at none while the owner
clicked and moved the mouse. This was a link made by L2CAP for pairing;
the reconnected case is next.

#### K151. C8: forget on the laptop, a reconnected link (2026-12-25, Tested)
Straight after K150, the same `bluetoothd`. With the mouse freshly in
pairing mode, a new scan found it at a fourth address, and `btctl pair
-y` answered `paired`. A script run as an ordinary user recorded every
2 s the open L2CAP sockets, the controller's links (`hccontrol
read_connection_list`) and new kernel log lines. The owner clicked once
too early, after 30 s, while the link of pairing was still up; then left
the mouse for about 10 minutes, a length chosen at the time. The link
dropped by itself about 10 minutes 20 seconds after recording began;
after one click it came back with a new handle, made by the controller
from the auto-connect list, and the owner felt about 2 seconds. The
daemon's log has one `bthid: created` for this pairing, so the input
device again outlived the sleep (K146).

With that link up, `btctl forget` answered success; within 0.5 s the
connection list was empty and the sockets gone; `bthid0` and its
children detached, the store held no file, `btctl devices` listed
nothing, and the daemon logged no warning. Over the next 98 s, while
the owner clicked and moved the mouse, no link, socket or kernel line
came. So D92 ends the link the kernel would have kept (K149). Milestone
box met: `btctl` can forget the mouse, and it then no longer connects.

#### K152. C8: back after restarting bluetoothd, the link ended first (2026-12-25, Tested)
The test K149 asked for, with the owner's agreement at each step. With
the mouse freshly in pairing mode, a new scan found it at a fifth
address; `btctl pair -y` answered `paired`, the device file was written
and `bthid0` attached. `bluetoothd` was stopped (SIGTERM, `stopped`
logged); its link was still listed, since L2CAP's 5 s timer had not run
out, and was ended as root with `hccontrol disconnect`, reason 0x13
(answer 0x16); the connection list was then empty. `bluetoothd` was
started again: no link, no sockets. After one click from the owner the
controller reconnected the mouse from the auto-connect list the new
daemon had set from the store, the link was encrypted with the saved
key (HID setup starts only on a secured link, `le.c`), the daemon
logged `bthid: created`, `hms1` attached, and the owner confirmed the
pointer after about 2 seconds. Nothing was paired again. This shows the
half of the milestone box "comes back after a restart" that K147 did
not; the laptop restart is still to come.

#### K153. C8: every privileged action through priv.c (2026-12-25, Read)
The milestone box "every privileged action goes through the one
internal interface", checked by reading `bluetoothd` at `d297bd8`. The
privileged actions of docs/casper.md section 3 that the milestone uses
are reached only through `priv.h`: `le.c` attaches the adapter with
`priv_adapter_attach()` and opens SMP and ATT with
`priv_l2cap_connect()` (its `ATTACH` and `L2CAP`, replaced only under
`LE_TESTING`), and `hid.c` opens `/dev/bthid` with `priv_bthid_open()`.
No other file calls `socket`, `open` or `ioctl` on Bluetooth or on
`/dev/bthid`. The ioctls made on the descriptors those calls return are
among those casper.md allows: on the HCI socket `GET_BDADDR`,
`GET_CON_LIST`, `GET_LE_AUTOCONNECT` and `SET_LE_AUTOCONNECT`, plus
socket options; on `/dev/bthid` `BTHID_GET_INFO`, `BTHID_CREATE`,
`BTHID_SET_LINK` and `BTHID_ANSWER`, the four of docs/bthid.md. What
`bluetoothd.c`, `daemon.c` and `device_store.c` open themselves, the
control socket and the store directory and its files, is the daemon's
own work in casper.md section 7, step 3. As D86 allows, `priv.c` runs
in the same process for now, so the interface is kept by the code's
structure, not yet enforced by a sandbox. Box met by reading.

#### K154. Before the laptop restart: the plan (2026-12-25, Plan)
Written before the test, as CLAUDE.md asks. Commit after this entry;
`bluetoothd` and `btctl` are those of `dd47d62` (`bluetoothd` SHA-256
begins `b8c99edd8ce74b43`), under `obj/prog/.../usr.sbin/bluetooth/`.
`/boot/kernel.btupdate` holds the `ng_l2cap.ko` of K144 (`547a560c...`);
`bthid.ko` is `obj/modules/bthid.ko`. The store holds the mouse's file
from K152.

Steps, each needing root and asked for at the time: the owner restarts
the laptop and chooses `kernel.btupdate` in the boot menu; fbsd-ble's
`hcsecd` and `bthidd` start from `rc.conf` as usual and are stopped
with `service ... onestop`; `bthid.ko` is loaded; `bluetoothd -d ubt0`
is started; the owner clicks the mouse, which should reconnect from the
stored key and work without being paired again. If the laptop hangs or
crashes, restarting without choosing starts `/boot/kernel`, which none
of this touches. The restart ends the working session; a new one
continues from here.

#### K155. C8: back after a laptop restart (2026-12-25, Tested)
The steps of K154, with the owner's agreement at each one. The laptop
restarted on `/boot/kernel.btupdate` (`kern.bootfile`), with the
`ng_l2cap.ko` of K144 (SHA-256 begins `547a560c8d6b43e6`) and
`kernel.btupdate` first in `kern.module_path`; `bluetoothd` was the build
of `dd47d62` (`b8c99edd8ce74b43`). The boot log held nothing about
Bluetooth beyond `ubt0` attaching. fbsd-ble's `bthidd` and `hcsecd`,
started from `rc.conf`, were stopped with `onestop`; `bthid.ko` was
loaded (`/dev/bthid`, `crw------- root wheel`); `bluetoothd -d ubt0` was
started as root and logged `started on ubt0`. The store held only the
mouse's file from K152. After one click from the owner, `bluetoothd`
logged `bthid: created ... "KM BT5.0"`, the kernel attached `bthid0`,
`hidbus4` and `hms1`, and the owner confirmed that the pointer moves.
Nothing was paired again. With K152, milestone box met: it comes back
after a restart without being paired again. Left: the adapted pairing,
GATT and HOGP tests, and use for a while without a fault.

#### K156. C8: the adapted tests, from a clean build (2026-12-25, Tested)
The milestone box "the adapted pairing, GATT and HOGP tests pass". At
`4585730`, whose `freebsd/` tree is unchanged since `dd47d62`, the
`bluetoothd` object tree was removed with `make cleandir` and
`bluetoothd` and `tests/` were built again as an ordinary user, as in
K95 (`-m` the S1a clone's `share/mk`, `SRCTOP` the `freebsd/` tree,
`MAKEOBJDIRPREFIX` under `obj/prog`, `WARNS=6`): no warnings. `tests/`
is built from its own directory; `bluetoothd`'s Makefile does not
descend into it. `kyua test`: 177 of 177 passed: `le_pairing_test` 29
and `le_crypto_test` 14 (pairing), `gatt_test` 24, `hogp_test` 14,
and `le_test` 27, `device_store_test` 23, `daemon_test` 16,
`hci_test` 14, `client_test` 11, `priv_test` 5. Sanitizers not run.
Box met.

The new `bluetoothd`'s SHA-256 begins `48384d61959cbe0b`, not the
`b8c99edd8ce74b43` of K154, from the same source. The earlier binary
was removed by `cleandir`, so the two cannot be compared; it came from
an incremental build (K148 mentions a stale object file), and why the
bytes differ is not known. The `bluetoothd` running on the laptop is
still the process K155 started, from the earlier binary.

#### K157. C8: clean builds are reproducible; the plan for a day of use (2026-12-25, Tested; Plan)
After K156, `bluetoothd` was built clean twice more in the same object
tree, once with `-j` and once without: all three binaries are
byte-identical (`48384d61959cbe0b`). So the `b8c99edd8ce74b43` of K154
did not come from a clean build of this source, most likely from an
incremental build with a stale object file (K148). It works, as K155
shows, but its contents cannot be named. `tests/` was built again
after the clean builds: 177 of 177 passed.

The plan, agreed with the owner, written before the change: the
running `bluetoothd` is stopped with SIGTERM; after L2CAP's timer the
connection list is read, and a link still up is ended with
`hccontrol disconnect` only if the owner agrees; the clean build
(`48384d61959cbe0b`, from `5b144ae`, source unchanged since
`dd47d62`) is started as root with `-d ubt0`, logging to a file
outside the repository. Once the owner confirms the pointer after a
click, the mouse is used for a day, for the milestone box "used for a
while without a fault". At the end, the `bluetoothd` log and `dmesg`
are read for faults and the owner says whether anything went wrong.

#### K158. C8: the day of use begins (2026-12-25, Tested)
The steps of K157, with the owner's agreement at each one. The
`bluetoothd` of K155 logged `stopped` after SIGTERM; 7 s later its link
was still `OPEN`, as in K152, and was ended as root with `hccontrol
disconnect`, reason 19 (0x13; `hccontrol` takes the reason in decimal,
not `0x13` as K152 writes it), answer 0x16. The connection list was
then empty. The clean build (`48384d61959cbe0b`) was started as root
with `-d ubt0` at 19:45 and logged `started on ubt0`. After one click
the mouse reconnected from the stored key, the daemon logged `bthid:
created ... "KM BT5.0"`, `hms1` attached, and the owner confirmed the
pointer. The day of use starts at 19:46 and is to end on 2026-12-26.

#### K159. Beyond C8: a BLE keyboard beside the mouse, the plan (2026-12-25, Plan)
At the owner's request, outside the milestone, which needs no second
device. A keyboard pairs by Passkey Entry with this daemon's
DisplayOnly IO capability (`le_pairing.c`, Core Vol 3 Part H Table
2.8): `btctl` shows the code, the owner types it on the keyboard. That
path, output reports (C5) and two HID devices at once have been tested
only against the fake peer, never on the laptop. The owner chose to
try it during the day of use of K158, which then counts the mouse and
the keyboard together, and accepts that the keyboard may have to be
paired again with another host afterwards. Steps, as root through
`doas`, through the running `bluetoothd` of K158 with nothing
restarted: `btctl scan` with the keyboard in pairing mode; beside it,
`btctl pair` with the keyboard's address; the owner types the code
and Enter; then types text and tries Caps Lock. If the laptop hangs or
crashes, restarting without choosing starts `/boot/kernel`.

#### K160. Beyond C8: the keyboard paired by Passkey Entry and typing (2026-12-25, Tested)
The steps of K159, with the owner's agreement. `btctl scan 60` listed
the keyboard by name, "Logi K580 Keyboard", kind `keyboard`, beside
three unnamed devices. `btctl pair` with its device ID (no `-y`)
printed a six-digit code; the owner typed it on the keyboard with
Enter, and `btctl` answered `paired`. `bluetoothd` logged `bthid:
created ... "Logi K580 Keyboard"`; the kernel attached `bthid1`
(vendor 0x046d, product 0xb35a), `hidbus5`, `hkbd3` (`kbd5`), `hcons2`
and `hsctrl1`, from the keyboard's own report descriptor, beside the
mouse's `bthid0`. The owner confirmed that typing works and that the
mouse still works alongside it. So Passkey Entry, with the code shown
by `btctl`, and two HID devices through one `bluetoothd` and
`/dev/bthid` work on the laptop. Not shown: output reports, since this
keyboard has no indicator lights; media keys were not tried. The
mouse's day of use (K158) continues with both devices.

#### K161. The keyboard's media keys; the tests under sanitizers (2026-12-25, Tested)
Adds to K160: the owner then tried the keyboard's media keys, and they
work (`hcons2`).

The 177 tests of K156, at `b7a3a6a` (source unchanged since
`dd47d62`), built as an ordinary user into a separate tree,
`MAKEOBJDIRPREFIX` `obj/san`, otherwise as in K156, with `CFLAGS` and
`LDFLAGS` from the environment: `-O1 -g -fsanitize=address,undefined
-fno-sanitize-recover=undefined -fno-omit-frame-pointer` (FreeBSD clang
19.1.7). All 29 compile commands carried the flags and all ten
programs link both runtimes; no warnings. `kyua test`: 177 of 177
passed, and no AddressSanitizer or UndefinedBehaviorSanitizer report
in the results. A scratch program built with the same flags showed
that both catch what they should here: a heap buffer overflow and a
signed integer overflow each stop it with a report. Leaks cannot be
checked on this system: `detect_leaks=1` gives "detect_leaks is not
supported on this platform", which is why earlier entries leave them
out. `bluetoothd` itself was not run under sanitizers.

#### K162. Tasks L1 and L2 (2026-12-25, Tested; Read)
After C8, a draft of tracks D and E was added to docs/tasks.md for the
owner to review; the owner agreed to L1 and L2 (D93).

L1: `bluetoothd`'s Makefile now includes `src.opts.mk` and sets
`HAS_TESTS=` and `SUBDIR.${MK_TESTS}= tests`, the pattern of FreeBSD's
`usr.sbin/certctl/Makefile` at releng/15.1 (`3eb35a58c777`, section 3).
From an empty object tree, one `make` in `bluetoothd/`, as in K156,
built `bluetoothd` and the ten test programs: no warnings; `kyua
test` 177 of 177 passed. The new `bluetoothd` is byte-identical to the
one of K157 (`48384d61959cbe0b`), so the day of use of K158 still
tests the same program.

L2: docs/client.md section 11 placed `show-code` in Phase 2b, but tasks
C4 and C7 built it (K-entries of C4 and C7) and it paired the keyboard
on the laptop (K160); `watch`, added by D88, was not listed either.
The first-milestone row now names both; `compare` and `enter-code`
stay in Phase 2b. Checked by reading `engine.h`, whose only question is
`ENGINE_Q_SHOW_CODE`, and `client.c`.

#### K163. Task D1: the LE event mask constants corrected (2026-12-25, Tested; Read)
The owner agreed to D1 (D94). S3 checked against its SHA-256 first.
Core, Vol 4 Part E, §7.8.1 (pages 2334 to 2336) gives the LE event mask
bits 0 to 66; K2 is confirmed: in `ng_hci.h` the fourteen constants from
`NG_HCI_LEEVMSK_CONNLESS_IQ_REP` (bit 20) to `..._BIGINFO_ADV_REP`
(bit 33) were four bits too low, and `NG_HCI_LEEVMSK_ALL` covered bits 0
to 29. They now take the specification's bits, `ALL` is
`0x00000003ffffffff`, the 34 bits named, and a comment cites the section
and says that bits 34 to 58 and 64 to 66 are defined there but not named
here. `DEFAULT`, bits 0 to 4, already matched ("the default is for just
bits 0 to 4 to be set"). `READ_REM_FEAT_REQ` keeps its name, though the
event is now called Read Remote Features Page 0 Complete; its bit is
right.

Checked mechanically: a scratch program, built against our header,
tests each of the 34 constants, in the order of the specification's
table, against `1 << bit`, and `ALL` against their OR; the table's
event names, extracted from the PDF, were printed beside the constants
and match row by row. All pass. Nothing in our tree or in the
releng/15.1 clone uses an `NG_HCI_LEEVMSK_` constant, so no behaviour
changes; the header is installed under `/usr/include`, so programs
outside base could. `tools/build-modules.sh` with the change: all
modules built, no warnings, every `.ko` byte-identical to the build
before it. `bluetoothd` and its tests, built clean: no warnings,
`kyua test` 177 of 177. `bluetoothd`'s SHA-256 changed, to
`f33ac74b1f1f9b16`; it differs from the build of K157 in 4 bytes, the
CRC in `.gnu_debuglink`, and with that section removed both are
identical: the header's line numbers moved, which changes the separate
debug file only. The running `bluetoothd` of K158 is unaffected.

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

#### K165. Task E1: bluetoothd.casper (2026-12-25, Tested)
The owner agreed to E1 as proposed (D97). `priv.c` registers
`priv_command()` as `bluetoothd.casper` with `CREATE_SERVICE(..., NULL,
..., 0)` when built `WITH_CASPER`. `priv_init()` calls `cap_init()` and
`cap_service_open()`, closes the first channel, as `syslogd` does (K164),
and sets `SO_NOSIGPIPE` on the channel. The `priv_*()` calls then send
their requests with `cap_xfer_nvlist()`; without Casper support, or
before `priv_init()`, they call `priv_command()` in the same process, as
before. Replies are checked for their keys before they are read. When a
transfer fails, `priv_alive()` turns false, the loss is logged once, and
every later call fails at once with `ENOTCONN`. `bluetoothd.c` calls
`priv_init()` right after `openlog()` and `priv_set_log()`, before
anything is opened, exits if it fails, logs at startup when built
without Casper, and leaves its loop with status 1 when the service has
gone (docs/casper.md, section 7). A dead service is noticed at the next
call, as section 7 says, not at once. The Makefile adds `-DWITH_CASPER`
and `casper` as `syslogd`'s does. The startup order of section 7 beyond
this, the groups, user and sandbox, is E2's.

Tests: priv.c is now built `WITH_CASPER` in every test program that uses
it. A command compiled only under `PRIV_TESTING`, `test_pid`, gives the
service's process ID, and `priv_test_xfer()` sends a request as it is.
Six new cases in `priv_test`: the calls go to another process
(`service_separate`); tests 1 to 3 through the service, eleven kinds of
bad request and four bad adapter names, plus libcasper's `limit_set`,
each refused with the right error, and the same service process still
answering after (`service_survives`); the `bthid_open` descriptor keeps
exactly its rights after passing (`service_bthid_rights`); test 6 both
ways: the service killed, so the next call fails with `ENOTCONN`, is
logged once, and later calls fail without trying (`service_killed`), and
a process that started the service exits, after which the service ends
within 5 s (`client_gone`); test 7: 200 calls, half refused, leave the
descriptor counts of both processes unchanged (`no_buildup`, with
`kinfo_getfile()`). The first run of `no_buildup` found one more
descriptor in the service: syslog's socket, opened at the first logged
refusal; one refusal before counting makes the counts equal. That the
service's own refusals are logged is not checked through the channel,
since they are logged in the other process.

Two deliberate breaks in `priv.c`: the service leaking a descriptor on
each `bthid_open` makes `no_buildup` fail; leaving out `SO_NOSIGPIPE`
makes `service_killed` end with SIGPIPE (exit 141; `kyua`: broken), and
`ktrace` showed the send failing with `EPIPE` and SIGPIPE delivered. A
first try of the second break reported a pass: `priv.c` had not been
rebuilt (K164), so the leaking build ran. `priv.c` was restored and
compared with its saved copy.

Built clean: no warnings; `kyua test` 183 of 183 passed. Under
AddressSanitizer and UndefinedBehaviorSanitizer, as K161: 183 of 183, no
reports. 231 lines added to the program, its header and both Makefiles,
295 to the tests, against the 150 and 150 estimated. The new `bluetoothd`: SHA-256
begins `ad8e7ff5b29f0705`. Not yet run on the laptop.

#### K166. E1 on the laptop: the mouse and keyboard through bluetoothd.casper (2026-12-25, Tested)
Under D96, with the owner's agreement. The `bluetoothd` of K158 was
stopped with SIGTERM at 20:28 and logged `stopped`; both input devices
were removed (`bthid0`, `bthid1` detached). 7 s later one link was
still `OPEN`, the mouse's; the keyboard's had already ended. It was
ended with `hccontrol disconnect`, reason 19, answer 0x16, and the list
was then empty. The E1 build (`ad8e7ff5b29f0705`, from `96f15a3`) was
started as root with `-d ubt0` at 20:28 and logged `started on ubt0`.
`ps` showed two processes, both root: `bluetoothd -d ubt0` and
`bluetoothd: bluetoothd.casper (bluetoothd)`, the second with `init` as
its parent. After a click the mouse reconnected from its stored key
(`bthid: created ... "KM BT5.0"`, `hms1`), and after a keypress the
keyboard did too, at 20:29 (`... "Logi K580 Keyboard"`, `hidbus5`):
the first time the keyboard came back from its saved key. The owner
confirmed the pointer and typing. So the L2CAP sockets and `/dev/bthid`
opened by the separate service work on the laptop. Not yet tried here:
the service dying while the daemon runs, which the tests cover (K165).
The day of use (K158, D96) continues on this build.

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

#### K168. Task E2a: logging through system.syslog (2026-12-25, Tested)
As agreed (D100). New `log.c` and `log.h`: `log_init()` opens
`system.syslog` from the Casper channel, sets `SO_NOSIGPIPE` on it for the
reason of K164, and calls `cap_openlog()`; `log_msg()` and `log_vmsg()`
send through it, or call `syslog(3)` when it was never opened, and keep
`errno` for their callers. The 55 `syslog()` calls in `bluetoothd.c`,
`client.c`, `daemon.c`, `hci.c`, `hid.c` and `le.c` became `log_msg()`;
`priv.c` keeps its own fallback to `syslog(3)` and stays independent of
`log.c`. `main()` now calls `cap_init()` once, in `start_casper()`, opens
`bluetoothd.casper` (`priv_init()` takes the channel) and
`system.syslog` from it, and closes it (docs/casper.md, section 7).
`openlog()` is still called first: without `LOG_NDELAY` it opens
nothing, and the services inherit the name and `LOG_PID`. The Makefile
adds `cap_syslog`; the test programs that use the changed files link
`log.c`, built there without `WITH_CASPER`, and `priv_test` opens its
own Casper channel. casper.md section 7 now names the log's service and
says that the "without Casper support" path is kept only for builds by
hand (K167).

Built clean: no warnings; `kyua test` 183 of 183 passed. `bluetoothd.c`,
`priv.c` and `log.c` also compile without `WITH_CASPER` with the same
warning flags (`-fsyntax-only`); the build option for that is gone
(K167). Messages themselves are not checked by a test, since they leave
the process. The new `bluetoothd`: SHA-256 begins `1918ac746d52e2c8`.
Not yet run on the laptop.

#### K169. E2a on the laptop; the pid in the log is the service's (2026-12-25, Tested)
Under D96, with the owner's agreement. The `bluetoothd` of K166 was
stopped at 20:58 (`stopped`, exit 0) and its `bluetoothd.casper` ended
with it; both input devices were removed. Two links were still `OPEN`,
the mouse's and the keyboard's, and were ended with `hccontrol
disconnect`, reason 19, answers 0x16. The E2a build
(`1918ac746d52e2c8`, from `28d8759`) was started as root with `-d ubt0`
at 20:59. `ps` showed three root processes: `bluetoothd`,
`bluetoothd: bluetoothd.casper (bluetoothd)` and `bluetoothd:
system.syslog (bluetoothd)`. `started on ubt0` and, after a click and a
keypress, both `bthid: created` lines reached the terminal copy (`-d`)
and `/var/log/daemon.log`, where this laptop's `syslog.conf` files
`daemon.info`. Both devices reconnected from their stored keys; the
owner confirmed the pointer and typing.

Not as before: every line carries the pid of the `system.syslog`
service (43255), not that of `bluetoothd` (43251), since `LOG_PID` is
applied by the process that calls `syslog(3)`, here the service. Read
from the result, not yet from the source. `rtsold` and `dhclient`, which
open the service the same way (K167), would show the same; not checked.

#### K170. The log's pid fixed, and on the laptop (2026-12-25, Read; Tested)
libc's `syslog(3)` stamps `getpid()` unless the name given to
`openlog()` ends in `[digits]` and `LOG_PID` is not set; then it uses
those digits (`lib/libc/gen/syslog.c:213-219`, `parse_tag()` at
`:472-495`). This confirms K169's reading. `log_init()` now passes the
name as `bluetoothd[<its own pid>]`, without `LOG_PID`, when it goes
through `system.syslog`. Built clean, 183 of 183 passed; committed as
`a72db9c`, `bluetoothd` SHA-256 begins `493b6b29bb0d05bc`.

Under D96, with the owner's agreement: the build of K169 was stopped at
21:02, its two links ended with `hccontrol disconnect` (answers 0x16),
and the new build started with `-d ubt0`. `started on ubt0` and the
`bthid: created` lines carry `bluetoothd`'s own pid (45810), on the
terminal copy and in `/var/log/daemon.log`; the services were 45813 and
45814. Both devices reconnected from their stored keys, and the owner
confirmed that both work. With K168 and K169, E2a's "Done when" is met:
the tests pass unchanged, and the log is as before, with `-d` too.

#### K171. bluetoothd in a sandbox: task E2b written and tested (2026-12-25, Read; Tested; Compiled)
`sandbox.c` and `sandbox.h` enter the sandbox in docs/casper.md section 7's
order, and `main()` now: looks up `_bluetooth`; opens the store, the
client socket and the settings files; warms up OpenSSL and caches the time
zone and message catalogs (`caph_cache_tzdata`, `caph_cache_catpages`);
drops to uid and gid 27 with only that group, groups first (K38), and
checks that root cannot be regained; limits each descriptor; enters
capability mode; only then reads settings, the store and the adapter. The
store's rights list moved into `device_store.h` (`DEVICE_STORE_RIGHTS`),
so the daemon and B5's test use the same one; the store gets them and
`CAP_MKDIRAT`.

Facts read on the way, in releng/15.1:
- `fdopen(3)` calls `fcntl(F_GETFL)` (`lib/libc/stdio/fdopen.c:67`), so a
  settings file read through stdio needs `CAP_FCNTL`, narrowed with
  `cap_fcntls_limit` to `CAP_FCNTL_GETFL` (rights(4)). Found by the test
  failing at that step without it.
- The HCI raw socket checks privilege once, when it is made
  (`ng_btsocket_hci_raw.c:936`, the tree's copy), and afterwards only its
  `PRIVILEGED` flag; the socket comes from `bluetoothd.casper`, as root,
  so the drop does not affect it. Read, not tested yet.
- Adapter, L2CAP and `/dev/bthid` descriptors all come from the service
  with limited rights since E1 (`priv.c`); `kqueue()` is allowed in
  capability mode.
- With the warm-up removed, pairing's cryptography still worked in
  capability mode, and `ktrace` showed no file opened by OpenSSL: on this
  system it needs none. The warm-up is kept, cheap, against a
  configuration that does; the tests do not show it is needed.

Tests, as an ordinary user: new `sandbox_test` (exact rights on each
descriptor; inside capability mode a client is accepted with its
credentials, a device saved, loaded and forgotten in a directory made
there, a settings file read, P-256, DHKey and AES-CMAC worked; a path, a
right not given, `..` and a new connection were refused; `drop`, as root
only) and casper.md test 5 in `priv_test` (`bthid_open` through the
service from inside capability mode, a direct open refused). Breaks:
without `CAP_MKDIRAT` the test fails at the store, without `CAP_ACCEPT`
at the client; the second also showed the parent kept the socket open and
the client hung until kyua's 300 s limit, fixed by closing it in the
parent. Clean build, no warnings, `bluetoothd` SHA-256 begins
`0fa7dc2f12fd79fa`: 186 of 187 passed, `drop` skipped for want of root.
Under ASan and UBSan with K161's flags (all 22 compiles, all 11 links):
the same. Not yet: `drop` as root, and the laptop.

#### K172. E2b on the laptop: bluetoothd as _bluetooth in capability mode (2026-12-25, Tested)
With the owner's agreement: `sandbox_test drop` passed as root (a child
became uid and gid 27 with only that group and could not regain root).
uid and gid 27 were free; `pw groupadd _bluetooth -g 27` and `pw useradd
_bluetooth -u 27 -g 27 -d /var/empty -s /usr/sbin/nologin` made them
(E3, D99, D100). Under D96: the build of K170 was stopped at 21:22, its two
links ended (answers 0x16), `/var/db/bluetooth` given to `_bluetooth`
(`chown -R`; modes stayed 0700 and 0600), and the build of K171
(`66e172d`, SHA-256 begins `0fa7dc2f12fd79fa`) started with `-d ubt0`.
`procstat` showed `bluetoothd` with real, effective and saved uid and
gid 27, groups 27 only, and flag C (capability mode); `bluetoothd.casper`
and `system.syslog` stayed root. At 21:23 the mouse and the keyboard
reconnected from their stored keys, read by `_bluetooth`, with nothing
paired again, and the owner confirmed that both work. This confirms K171's
reading that the drop does not affect the HCI socket. The way back is in
K171's plan: stop, `chown -R root:wheel /var/db/bluetooth`, the build of
`f41fa82`.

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

#### K174. fbsd-ble uninstalled from the laptop (2026-12-25, Tested; Read)
With the owner's agreement (D104), `fbsd-ble`'s `tools/local-install.sh
uninstall` (S2) put back the 17 files it had replaced: `hcsecd`,
`bthidd`, `bthidcontrol`, `hccontrol`, `/etc/rc.d/bluetooth`, `bthidd`
and `hcsecd`, `/etc/defaults/bluetooth.device.conf`, five manual pages,
and `ng_hci`, `ng_l2cap`, `ng_btsocket` and `ng_ubt` in `/boot/kernel`.
Its `status` then named all 17 as the system's. Beforehand the three saved
scripts were compared with releng/15.1: the same; afterwards
`/etc/rc.d/bluetooth` and `bluetooth.device.conf` are identical to
releng/15.1's. The running `bluetoothd` was not affected.

`fbsd-ble`'s `rc.d/bluetooth` differed from stock in one step, `hccontrol
le_enable enable` (the event masks with LE). `bluetoothd` sends both masks
itself (`le.c:497`, `le.c:1403`), so it should not need that step; read,
to be shown at the next start of the graph. From now on the laptop's graph
is built by the stock script, as D103 assumes.

The AX201 fix (S2 `71d5549`, K46) is in neither releng/15.1 nor `main`
(`eda7715`, `ng_ubt_intel.c` still refuses `fw_variant` other than 0x23).
`/boot/kernel/ng_ubt.ko` is now stock (SHA-256 begins `75ba994d1ddb4eed`),
so the normal kernel shows no `ubt0`; `kernel.btupdate` keeps `fbsd-ble`'s
(`f2d8852b7c7598a2`, K-entry of A9), untouched. `/usr/src` keeps the fix
(K60).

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

#### K178. Task E4a written and tested without the laptop (2026-12-25, Read; Tested; Compiled)
- `freebsd/libexec/rc/rc.d/bth`, our own: `PROVIDE: bth`, `REQUIRE:
  DAEMON`, `BEFORE: LOGIN`, `bth_enable`, `bth_adapter` (default `ubt0`),
  `bth_bluetoothd` (default `/usr/local/sbin/bluetoothd`, roadmap 3.7's
  prefix). Not `bth_program`: rc.subr would put it in place of the
  command (`rc.subr:1123`). `bluetoothd` runs under `daemon(8) -r -f -P
  /var/run/bth.pid`: `-r` restarts it a second after it ends, and on
  SIGTERM the supervisor passes the signal on and ends with it
  (daemon.8, lines 181 to 183 and 228 to 238). Before starting it refuses,
  naming each, while `hcsecd_enable` or `bthidd_enable` is set
  (`/etc/defaults/rc.conf` sets both to NO, lines 468 and 476, so
  `checkyesno` never sees them unset).
- `stack.c`: before anything else `bluetoothd` reads the process list
  (`kinfo_getallproc(3)`) and refuses while a process named exactly
  `hcsecd` or `bthidd` runs (casper.md 7, step 1; D105).
- `hci_free()` now turns the kernel's auto-connect off before closing,
  so a stopped `bluetoothd` leaves the adapter as base expects; until now
  it stayed on, which is why links came back after the stops of K152 and
  K158.

Tests: `hci_test:free_turns_off` and `stack_test` (exact names only; the
real list read as an ordinary user). Breaks: without the line in
`hci_free` and with a five-letter prefix match, each test failed. Clean
build, no warnings, `bluetoothd` SHA-256 begins `8715cedc00f02f2a`; 189 of
190 passed, the root-only `drop` skipped; the same under ASan and UBSan.
Run for real as an ordinary user: `sh bth onestart` refused with this
laptop's `rc.conf` ("the base Bluetooth stack is enabled (hcsecd
bthidd)"); `bluetoothd` refused while a copy of `sleep` named `hcsecd`
ran. Not yet: the laptop (installing `bth`, `rc.conf`, a start, a restart
by `daemon(8)`, auto-connect off after a stop).

#### K179. E4a on the laptop, and a mouse lost after a crash restart (2026-12-25, Tested)
With the owner's agreement: `bth` installed as `/usr/local/etc/rc.d/bth`;
`rc.conf`: `hcsecd_enable` and `bthidd_enable` from YES to NO,
`bth_bluetoothd` set to the build folder's `bluetoothd` (K178's build),
`bth_enable` left unset. The hand-started `bluetoothd` of K172 was stopped
at 22:11, its two links ended, and `service bth onestart` started
`daemon(8)` (root) with `bluetoothd` as `_bluetooth` and its two
services; both devices reconnected and the owner confirmed both work.

Restart: at 22:12:14 `bluetoothd` was killed with SIGKILL; `daemon(8)`
started a new one at 22:12:15 with new services. Both links had survived
(a crash leaves auto-connect on and links up) and both were taken over
(`adopt`, `le.c`). The keyboard's HID setup worked; the mouse's ended with
`HID setup failed: Input/output error`, an error the mouse itself sent
(`le.c:1150` turns an ATT code into `EIO`, and `daemon.c` logs only the
errno). The mouse stayed dead on its open link until that link was ended
by hand (handle 2048, 0x16) at 22:15; one click reconnected it through a
fresh connection and the owner confirmed the pointer works. So the
takeover of an open link, never shown for the mouse (K138), fails for it
at least sometimes; D11 (cleaning links up before a restart) is not
built. Not caused by E4a.

To find why, `le.c` now logs the device's code and the phase HID setup
ended in (`hogp_phase()`). Built clean, `bluetoothd` SHA-256 begins
`9dc822d747c81ffe`; 189 of 190 passed.

#### K180. Why the devices were lost after a crash restart (2026-12-25, Tested; Read)
With the logging of K179, at 22:16:01 `service bth onerestart` (a
graceful stop; the links stayed up) was followed by both devices taken
over and working; at 22:16:15 a SIGKILL of `bluetoothd` was followed by a
restart at 22:16:16 and both devices failing: `HID setup ended in
services: error -3`. -3 is `ATT_ERR_CLOSED` (`att.h:102`), set when
sending on the ATT channel fails (`att.c:178`): our own error, not the
device's. This corrects K179, which took it for a code the mouse sent;
`le.c`'s `hid_error()` turns every error but a few into `EIO`. Both links
were ended by hand (0x16); a click and a key reconnected both through
fresh connections, 22:16:58 and 22:17:05.

The cause, read in `le.c`, not yet confirmed by the `errno`: `adopt()`
asks for new SMP and ATT channels, which come back still connecting and
are watched for writing (`channel_ready()`); the kernel lists the link as
encrypted, so `linked()` calls `secured()` at once, and `hid_start()`
sends the first ATT request on a socket that may not be connected yet. On
a fresh link the encryption round trip delays HID setup past the
channel's connection. A race: lost by the mouse at 22:12, by neither at
22:16:01, by both at 22:16:16. Task L4 (D109).

#### K181. Task L4: HID setup waits for its ATT channel (2026-12-25, Tested; Compiled)
`le.c`: a link's `att_up` is set when `channel_ready()` finds its ATT
channel connected; `secured()` starts HID over GATT only if it is set,
and otherwise `channel_ready()` starts it when the channel connects. A
failed ATT send now logs its `errno` (`le: device N: ATT send failed`).
For tests, `le_send` stands in for `send()`.

New test `le_test:hid_waits_for_channel`: a secured link taken over
(`le_reconnect_set` with an open, encrypted link in the kernel's list),
its ATT channel faked as still connecting until `le.c` asks for its
socket error. Without the fix it failed as the laptop did (a send refused,
then `ENGINE_HID_READY` with an error); with it, nothing is sent early
and HID setup completes. Clean build, no warnings, `bluetoothd` SHA-256
begins `7ea7b571c678ac57`; 190 of 191 passed, `drop` skipped; the same
under ASan and UBSan. Not yet: the laptop.

#### K182. L4 on the laptop: devices come back by themselves after a crash (2026-12-25, Tested)
`service bth onerestart` at 22:22:16 onto K181's build (`7ea7b571`),
then `bluetoothd` killed with SIGKILL three times, at 22:22:22, 22:22:30
and 22:22:38, with both links open each time. Each time `daemon(8)`
started a new `bluetoothd` within a second, both links were taken over,
and both devices were set up again by themselves, one to three seconds
after the start, with no click; no `HID setup ended` or `ATT send failed`
line was logged. The owner confirmed the pointer and typing work after
the last one. With K181, L4's "Done when" is met. It also shows E4a's
restart on exit (K179).

#### K183. E4a's stop on the laptop: auto-connect off (2026-12-25, Tested)
`service bth onestop` at 22:23:29 stopped `bluetoothd` and `daemon(8)`;
the two links, still up (a stop does not end links), were ended by hand
(0x16). The owner then clicked the mouse and typed: neither reconnected,
and the connection list stayed empty, so the stopped `bluetoothd` had
left auto-connect off (K178's change to `hci_free()`). `service bth
onestart` at 22:24:06; a click and a key brought both back at 22:24:36
and 22:24:41, and the owner confirmed both work.

With K178, K179 and K182, E4a's "Done when" is met on the laptop: start
and stop through `bth` with both devices working; the refusal while the
base stack is in use (shown against this laptop's `rc.conf` and with a
stand-in `hcsecd` process, not with the real `hcsecd` running); a
restart after `bluetoothd` is killed, the devices coming back by
themselves since L4.

#### K184. Task E4b: bluetoothd follows the graph (2026-12-25, Tested; Compiled)
`bluetoothd.casper`: `adapter_attach` also returns `id`, the Netgraph ID
of `<adapter>hci`, read with `SIOC_HCI_RAW_NODE_LIST_NAMES` (the kernel
copies each HCI node's `struct nodeinfo`, `ng_btsocket_hci_raw.c`;
`id` is filled by `NGM_LISTNAMES`, `sys/netgraph/ng_base.c`; the field is
`struct nodeinfo.id` in `ng_message.h`). The ID is read before the
socket is bound, so a graph rebuilt in between shows as a changed ID at
the next check rather than being hidden. New command `adapter_id`, the
same `adapter` key and checks; `ENXIO` if there is no such node.

`daemon.c`:
- At start, no graph (`ENXIO`) is not an error: `bluetoothd` logs
  `waiting for ubt0` and keeps going, with no devices until it attaches.
- Every 5 seconds (`EVFILT_TIMER`, `daemon_check()`): the same ID, nothing
  done; a different ID (`ubt0 was set up again`) or none (`ubt0 has
  gone`): the engine is freed, its last events handled, a scan or a
  pairing in progress answered `ENXIO`, every connected device told
  disconnected and its input devices' link marked down, as when a device
  sleeps (`hid_link_down`); then an attach is tried at once, and every 5
  seconds after; `ubt0 is back` once it works. Each message is logged
  once. A service error other than `ENXIO` changes nothing and is asked
  again.
- The input devices are kept across the gap, not closed, so a device that
  comes back gets the same `hms`/`hkbd`; they are closed only if another
  adapter, with another address, appears as `ubt0`, whose devices come
  from its own directory in the store.
- While there is no adapter, scan and pair answer `ENXIO`; forget works
  on the store; the adapter's address is the last one's.
- `bluetoothd` keeps its own copy of the store's descriptor for later
  attaches (`dup()`; rights are kept).

Tests: `daemon_test` `adapter_waits`, `adapter_gone` (with a descriptor
count, unchanged after one gap and after 50 rebuilds), `adapter_rebuilt`
(the same name, a new ID; then another adapter's address); `priv_test`
argument checks for `adapter_id`. Two deliberate breaks (the ID not
compared; a scan not answered when the adapter goes) were each caught;
a first run of the second break used a stale build (two edits within
one second), and was run again. Clean build, no warnings, `bluetoothd`
SHA-256 begins `d214b40e21a4a1cd`; 193 of 194 passed, `drop` skipped;
the same under ASan and UBSan. Not yet: the laptop, and `adapter_id` as
root against a real graph.

#### K185. The node list needs a bound socket; daemon(8) did not restart (2026-12-25, Tested; Read)
On the laptop, `service bth onerestart` onto K184's build (22:34:21):
the old `bluetoothd` stopped and no new one logged a start. Run by hand
in the foreground (`-d`, as root, with the owner's agreement), it exited
at once: `bluetoothd: ubt0: No route to host`. The kernel answers no
ioctl on a raw HCI socket that has no node name, `LIST_NAMES` included:
`EHOSTUNREACH` (`ng_btsocket_hci_raw.c`, lines 1047 to 1051), and
binding does not look for the node. FreeBSD's `hccontrol` binds to
`ubt0hci` before listing nodes (`usr.sbin/bluetooth/hccontrol/hccontrol.c`,
`find_hci_nodes()`, lines 284 to 315). K184's `node_id()`, and the
`adapter_list` command since C2, did not bind; the tests run as an
ordinary user and cannot reach them. Fixed: `hci_nodes()` binds first,
to `<adapter>hci` for `adapter_id` and `adapter_attach`, and to `ubt0hci`
for `adapter_list`, as `hccontrol` does. Clean build, no warnings,
`bluetoothd` SHA-256 begins `4d69ad19cbcf4a29`; 193 of 194 passed.

Also seen, not explained: `daemon(8)` (pid 2970) did not start the
program again after it exited; its title still named the child (pid
4175), which no longer existed, and it waited in `kqread` for over a
minute. Under K179 and K182 it restarted `bluetoothd` after SIGKILL each
time. The difference here is an exit with status 1 within about a second
of starting; not yet looked into.

#### K186. E4b on the laptop, first try: attached before rc.d had finished (2026-12-25, Tested)
`service bth onestart` on K185's build (`4d69ad19`) at 22:39:05: both
devices came back by themselves. `service bluetooth restart ubt0` at
22:39:20 (with the owner's agreement; it resets the controller, and
printed `Reset failed, retrying.` once). At 22:39:25 `bluetoothd` logged
`ubt0 was set up again; attaching again`, then `ubt0 is back`, then
`reconnect list: Device not configured`: it had attached while
`rc.d/bluetooth` was still setting the adapter up, and the auto-connect
list was refused; the links were gone and the devices did not come back.

The node's state tells the two apart (`hccontrol read_node_state`, 0x3
once set up): `rc.d/bluetooth`'s last step, `hccontrol initialize`, sends
`NGM_HCI_NODE_INIT`, which sets `NG_HCI_UNIT_INITED`
(`sys/netgraph/bluetooth/hci/ng_hci_main.c`, lines 405 to 418;
`NG_HCI_UNIT_READY` is CONNECTED and INITED, `ng_hci.h` lines 581 to
583); before it, the script may still reset the controller. Fixed:
`adapter_attach` answers `ENXIO` until the node is READY, so `bluetoothd`
waits and tries again 5 seconds later. Clean build, no warnings,
`bluetoothd` SHA-256 begins `22717e26da9db230`; 193 of 194 passed.

Also seen: when the links went, the kernel detached both input devices
(`bthid0`, `bthid1`) instead of keeping them: `hid_link_down()` closes an
input device the kernel has not yet said READY for (`hid.c`, since C6).
Not from E4b; not yet looked into.

#### K187. E4b on the laptop: service bluetooth restart (2026-12-25, Tested)
`service bth onerestart` onto K186's build (`22717e26`) at 22:42:41; a
click and a key brought both devices back (22:43:02, 22:43:07), and the
owner confirmed both work. Then `service bluetooth restart ubt0` at
22:43:20 (with the owner's agreement; it resets the controller). At
22:43:21 `bluetoothd` logged `ubt0 was set up again; attaching again`;
the node was not yet READY, so it waited; at 22:43:26, `ubt0 is back`,
with the node's state 0x3 and no `reconnect list` error. The reset had
dropped both links. The owner clicked and typed: both came back without
pairing again, and both work. No `bthid: created` line was logged for
them and the kernel detached no input device: the same `hms` and `hkbd`
were used, as K184 intends (both had been READY this time; compare K186).

#### K188. E4b on the laptop: a USB reset of the adapter (2026-12-25, Tested)
`usbconfig -d ugen0.5 reset` at 22:46:26 (with the owner's agreement):
the kernel detached `ubt0` and attached it again in the same second;
`devd` built the graph again. At 22:46:31 `bluetoothd` (pid 10130, the
same process since 22:42:41) logged `ubt0 was set up again; attaching
again` and `ubt0 is back`. The owner clicked and typed: both devices came
back without pairing again, and both work. The detach and attach came
within one 5-second check, so the ID, not the name, is what showed the
change (D108).

With K184 to K187, E4b's "Done when" is met: the tests (a simulated
adapter that goes, returns and is rebuilt, nothing leaking), and on the
laptop `service bluetooth restart ubt0` and a USB reset, each leaving
both devices working without pairing again. Not shown on the laptop:
waiting at start with no graph (only in the tests), and a real suspend
and resume.

#### K189. daemon(8) did restart; a failing start was silent (2026-12-25, Tested; corrects K185)
K185 said `daemon(8)` did not start `bluetoothd` again after it exited.
That was wrong. The child its title named (pid 4175) was about 1,200
pids after `daemon(8)` itself (2970), so it had forked many times; each
`bluetoothd` failed within a fraction of a second, so samples found
`daemon(8)` in its one-second wait (`kqread`) with no child; and each
failure was printed to standard error, which `daemon(8)` passes to its
own standard output, `/dev/null` under `-f`
(`usr.sbin/daemon/daemon.c`, `do_output()`, `daemon_set_child_pipe()`).

Shown by reproducing, nothing Bluetooth involved: under `daemon -r -f
-P`, a script that exits 1, the real `bluetoothd` failing at once as an
ordinary user, and, as root with the owner's agreement, a stand-in that
exits 1, one that first becomes uid and gid 27, and one that also enters
capability mode: each was restarted every second, its title naming a
new pid each time, `children=0` in most samples. A process left holding
the output pipe delays a restart until it exits (`daemon(8)` reads to
EOF, `piperd`), but `bluetoothd`'s Casper processes have `/dev/null` as
their standard output and error.

The real fault: a start that keeps failing restarts every second without
a word in any log. `rc.d/bth` now runs `daemon -R 5 -S -s err -T
bluetoothd -f -P`: a restart 5 seconds after an exit, and what
`bluetoothd` prints sent to syslog at `err` with the tag `bluetoothd`.
Tried as an ordinary user with the real `bluetoothd` failing: starts at
0, 5, 10 and 15 seconds, and `bluetoothd: /var/db/bluetooth: Permission
denied` in `daemon.log` (syslogd folds identical repeats into its "last
message repeated" line). Not yet on the laptop's installed `bth`.

#### K190. K189's bth installed on the laptop (2026-12-25, Tested)
With the owner's agreement, `rc.d/bth` from `df1c1c1` installed as
`/usr/local/etc/rc.d/bth` (byte-identical, checked with `cmp`), then
`service bth onerestart` at 22:56:13: `daemon(8)` pid 17845, `bluetoothd`
17847. Both devices came back by themselves (22:56:13, 22:56:15), and
the owner confirmed both work. `daemon(8)` replaces its argument list
with its title, so `ps` does not show the new options; that they are in
use rests on the installed script.

#### K191. Why K186 lost the input devices: a zero address (2026-12-25, Tested; corrects K186)
K186 put the closing of both input devices down to `hid_link_down()`
closing one not yet READY. That was wrong: the kernel queues READY right
after the drivers attach (`sys/dev/hid/bthid.c`, lines 757 to 766), and
both had been made 20 seconds before. The store shows the cause: a
directory `/var/db/bluetooth/000000000000`, made at 22:39, empty. Having
attached before `rc.d/bluetooth` had finished, `bluetoothd` read the
adapter's address as zero; `load_devices()` took that for another
adapter, let go of every device (closing their input devices) and opened
an empty directory for it, so the auto-connect list was empty as well.

K186's fix already keeps this from happening: the node is READY only
once it has an address, since `NGM_HCI_NODE_INIT` is refused with
`ENXIO` while it is zero (`ng_hci_main.c`, lines 406 to 409). As a guard,
`attach()` now takes a zero address as no adapter yet (`ENXIO`; tried
again 5 seconds later). Test: `daemon_test:adapter_rebuilt` rebuilds the
graph with no address: the devices stay, no `000000000000` is made, and
it attaches once there is an address; with the guard removed, it failed.
Clean build, no warnings, `bluetoothd` SHA-256 begins `b131607501acf30d`;
193 of 194 passed, `drop` skipped; the same under ASan and UBSan. The
empty directory is still in the store; not on the laptop yet.

#### K192. K191 on the laptop; the empty directory removed (2026-12-25, Tested)
With the owner's agreement: `rmdir /var/db/bluetooth/000000000000`
(empty; the store now holds only the adapter's own directory), then
`service bth onerestart` at 22:59:29 onto K191's build (`b1316075`),
`bluetoothd` pid 21292. Both devices came back by themselves (22:59:29,
22:59:31), and the owner confirmed both work. Their input devices were
made again, as a stop of `bluetoothd` closes them (roadmap, 3.10).

#### K193. Tests no longer write to the system's log (2026-12-25, Tested; Compiled)
The tests' messages went to syslog, as `daemon_test[…]`, `priv_test[…]`
and `le_test[…]` lines in `/var/log/messages`. `log.c` now writes to
standard error until `log_init()` has been called, and `bluetoothd.c`
calls `log_init(NULL, …)` where it called `openlog()` (the same call
inside), so `bluetoothd` itself, with or without Casper, logs as before.
`priv.c`'s logger without `priv_set_log()` also writes to standard error;
`bluetoothd` always sets one before `cap_init()`. A clean build, no
warnings, `bluetoothd` SHA-256 begins `a2b006aaeb2fb0b0`; 193 of 194
passed, `drop` skipped, and no test line was added to `/var/log/messages`
or `daemon.log`; run directly, `daemon_test` prints `daemon_test: bthid:
created …` on standard error. The same under ASan and UBSan. Not yet
the running `bluetoothd`.

#### K194. Task E4c: base's stack on our kernel, and back (2026-12-25, Tested)
On `kernel.btupdate`, each step with the owner's agreement. 23:04:03:
`service bth onestop`, both links ended by hand (0x16). 23:04:17: base's
`hcsecd` (`service hcsecd onestart`, with `/etc/bluetooth/hcsecd.conf`)
and base's `bthidd` (`/usr/sbin/bthidd -c <scratch> -H <scratch> -p
<scratch>`), both the installed ones since K174. Both ran; `hccontrol
read_bd_addr` and `read_node_state` (0x3) worked; neither logged an
error. `bthidd` called its one device, a placeholder address from its
own `bthidd.conf.sample`, as it does a device it has not seen
(`new_device=1`, whatever `reconnect_initiate` says,
`usr.sbin/bluetooth/bthidd/client.c`), and gave up: `Host is down`.

The laptop's `/etc/bluetooth/bthidd.conf` was not used: it is in
`fbsd-ble`'s format, with `transport` and `address_type`, which base's
lexer does not know (`bthidd/lexer.l`).

23:04:39, with `hcsecd` running: `service bth onestart` (its own check
passes, `hcsecd_enable` being NO); `bluetoothd` exited with `hcsecd is
running: the base Bluetooth stack is in use; stop it first (service
hcsecd stop, service bthidd stop)`, which reached `daemon.log` through
`daemon(8)` (K189); `bth` was stopped again. This is the refusal K183
had shown only with a stand-in process.

23:04:49: `service hcsecd onestop`, `bthidd` ended by SIGTERM; 23:04:51
`service bth onestart`, `bluetoothd` 25802. A click and a key brought
both devices back (23:05:17, 23:05:23) without pairing again, and the
owner confirmed both work. E4c's "Done when" is met. No restart of the
laptop was needed either way.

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

#### K196. Task E5: the socket open to all, the group `bluetooth` (2026-12-26, Tested; not yet on the laptop)
`client.c`: the peer's whole `struct xucred` is read (`LOCAL_PEERCRED`),
and `level_of()` gives Control to uid 0 or to a client with the group's
number among its groups; a list of `XU_NGROUPS` (16) without it gives
View, and the log says that `newgrp bluetooth` puts it first (K12, K47).
`accept_all()` turns a View client away once 48 of the 64 places are
taken (`CLIENTS_CONTROL_KEPT`), with a log line. `clients_new()` takes
the group's number, or `CLIENT_NO_GROUP`. `bluetoothd.c` looks the group
up with `getgrnam()` before the sandbox, logs once if there is none,
and makes the socket 0666.

Tests (client.md section 10): `group_control` (test 3: a member gets
every Control request as root does, another user `not-permitted`),
`many_groups` (test 4: listed among 16, cut off, and the effective
group as after `newgrp`), `kept_for_control` (the 49th View client is
closed, Control clients come in to 64, then nobody), `no_group` (root
only); tests 5 and 7 ran unchanged. A first run failed one check of my
own test, which expected `cancel` of a running scan to be refused; the
scan's `cancelled` and the cancel's `ok`, as the root test has it, are
right, and the test was corrected. Two breaks: the group never counted
(`group_control` and `many_groups` failed, `kept_for_control` broken),
no places kept (`kept_for_control` failed). Clean build, no warnings,
`bluetoothd` SHA-256 begins `fc4f844595bd95f5`; 197 of 198 passed,
`drop` skipped; the same under ASan and UBSan. The socket's mode is
only read, in `listen_socket()`, until the laptop check.

#### K197. E5 on the laptop (2026-12-26, Tested)
With the owner's agreement: `pw groupadd bluetooth -g 28` (gid 28 was
free) and `pw groupmod bluetooth -m nathan`; then `service bth
onerestart` at 18:31 onto K196's build (`fc4f8445`), `bluetoothd` pid
46615 as `_bluetooth`. `/var/run/bluetoothd.sock` is `srw-rw-rw-
root:wheel`. `doas -u nathan` is not allowed by this laptop's
`doas.conf`, so a fresh login was made with `doas su nathan`, whose
`id -Gn` included `bluetooth`. Through `btctl`: that login listed the
devices and scanned (5 devices found in 3 seconds); the owner's
running shell, without the group until a new login, listed them and got
`not-permitted` for `scan`; `nobody` (`su -m nobody`) the same. Both
devices came back and the owner confirmed both work. E5's laptop check
is met; the log line for a cut-off group list and the kept places were
shown only by the tests.

#### K198. C8: the day of use, read and asked (2026-12-26, Tested)
From 19:46 on 2026-12-25 (K158) to 18:33 on 2026-12-26: `bluetoothd`'s
log (the file of K158 until E2a, then `/var/log/daemon.log`) and the
kernel's messages (`dmesg`, `/var/log/messages`) were read whole. No
panic, lock-order warning or kernel fault. Every error `bluetoothd`
logged came from the evening's deliberate tests, each already recorded:
the crash tests (K179, K180), the attach too early (K185, K186), the
failing starts under `daemon(8)` (K189) and the refusal beside `hcsecd`
(K194); the one kernel error, an HCI command timeout at 22:39:25
(OGF 0x3, OCF 0x3), was the reset that `service bluetooth restart` sent
in K186. From 23:05:23 to 18:31:05, about 19.5 hours of use with the
mouse and the keyboard, neither `bluetoothd` nor the kernel logged
anything about Bluetooth: no link dropped and no input device was made
again; the laptop did not suspend. The owner: "seemed fine". The
milestone box "It has been used for a while without a fault" is met.
Through the day the program changed (E1 to E5, L4) and was restarted
by design (D96), so the day tests the code as it grew, ending with
K196's build.

#### K199. The AX201 has LE buffers of its own (2026-12-26, Tested)
As root, read-only: `hccontrol -n ubt0hci le_read_buffer_size` gave an LE
ACL data packet length of 251 and 6 packets; `read_buffer_size` gave
ACL 1021 bytes and 4 packets, SCO 96 bytes and 6 packets; the node's own
view (`read_node_buffer_size`) holds only the Classic numbers, ACL 1021
and 4. So on this adapter the kernel counts LE data against 4 buffers
where it has 6, and L2CAP would cut an LE packet at 1021 bytes where the
controller takes 251. Core v7.0 Vol 4 Part E §7.8.2 (read from `refs/`):
the host shall fragment to `LE_ACL_Data_Packet_Length`; a length of 0
means no LE buffer, and the buffers of HCI_Read_Buffer_Size are shared;
the host shall issue the command before sending data to an LE
controller. Nothing sends it now: the stock `rc.d/bluetooth` sends only
`read_buffer_size` (line 148). HID packets are far below 251 bytes,
which is why nothing has gone wrong.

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

#### K201. Task D4: ATT and SMP need privilege, the code (2026-12-26, Compiled; Tested before the change)
`ng_btsocket_l2cap.c`: in `ng_btsocket_l2cap_connect()`, once the
address is known to be LE with the ATT or SMP channel, `priv_check(td,
PRIV_NETBLUETOOTH_RAW)` unless the new `sysctl`
`net.bluetooth.l2cap.sockets.seq.le_fixed_privileged` (default 1) is 0;
the check comes before the routing and before
`ng_btsocket_l2cap_fixed_in_use()`. `<sys/priv.h>` is included, as in
`ng_btsocket_hci_raw.c`. Read: `listen()` needs a PSM
(`ng_btsocket_l2cap_listen()`, `EADDRNOTAVAIL` without one) and fixed
channels have none, and incoming fixed-channel data goes to the socket
that connected (`ng_btsocket_l2cap_pcb_by_cid()`), so `connect()` is
the only way in. `bluetoothd`'s channels are connected by
`bluetoothd.casper`, as root (`priv.c`, `cmd_l2cap_connect()`).
`tools/build-modules.sh`: all built, no warnings; only `ng_btsocket.ko`
differs from `/boot/kernel.btupdate` (`97f4680ce08dba86`). (`bthid.ko`
is not in `kernel.btupdate`, and its `ubtbcmfw.ko` is the stock one.)

Before the change, on the running kernel, with a test program in the
scratchpad (`connect()` on a non-blocking socket, closed at once): as
the owner's user, ATT and SMP to the connected mouse both gave
`EADDRINUSE`. So an ordinary user passes every check and is stopped
only because `bluetoothd` holds the channels; while a device reconnects,
before `bluetoothd` has its channels, the user could take them, and
`bluetoothd` would then get `EADDRINUSE` itself.

#### K202. D4 on the laptop: the plan (2026-12-26, Plan)
Agreed with the owner, written before the restart. As root: the
installed `ng_btsocket.ko` is kept as
`/boot/kernel.btupdate/ng_btsocket.ko.k174`; K201's
(`97f4680ce08dba86`, from `0f96034`) is installed in its place; the
laptop restarts and the owner chooses `kernel.btupdate`. After it:
`kern.bootfile` is checked, `bthid.ko` is loaded from the build
directory (source unchanged since `7f7501f`), `service bth onestart`,
and the owner brings both devices back. Then the scratchpad program of
K201 against the connected mouse: as the owner's user `EPERM`; as root
`EADDRINUSE`; with `le_fixed_privileged=0` the user `EADDRINUSE`; the
`sysctl` set back to 1. Way back: the default kernel, then the `.k174`
copy put back.

#### K203. D4 on the laptop: the results (2026-12-26, Tested)
As K202. `kern.bootfile` was `/boot/kernel.btupdate/kernel`, the
installed `ng_btsocket.ko` was `97f4680ce08dba86`, and the `sysctl` read
1. `bthid.ko` from `obj/modules` (build of `88e9be0`) was loaded and
`service bth onestart` started `bluetoothd` on `ubt0`; the owner
brought both devices back, and `btctl devices` showed both paired and
connected. K201's program against the mouse, ATT (4) and SMP (6):
as the owner's user, `EPERM` for both; as root, `EADDRINUSE` for both;
with `le_fixed_privileged=0`, the owner's user `EADDRINUSE` for both;
the `sysctl` set back to 1 and read back as 1. Afterwards `btctl
devices` still showed both devices connected, and `dmesg` had nothing
new from Bluetooth. (`service bth onestatus` as the owner's user says
"not running", because `/var/run/bth.pid` is root's; `pgrep` showed
`bluetoothd`.)

#### K204. Task D3: the remaining SSP events, the code (2026-12-26, Read; Compiled)
Core v7.0 (S3, checksum checked), Vol 4 Part E §7.7.40 to §7.7.49: the
Secure Simple Pairing events are IO Capability Request 0x31, IO
Capability Response 0x32 (BD_ADDR 6, IO_Capability 1, OOB_Data_Present
1, Authentication_Requirements 1 octets), User Confirmation Request
0x33, User Passkey Request 0x34 (BD_ADDR 6), Remote OOB Data Request
0x35 (BD_ADDR 6), Simple Pairing Complete 0x36, User Passkey
Notification 0x3B (BD_ADDR 6, Passkey 4) and Keypress Notification 0x3C
(BD_ADDR 6, Notification_Type 1). `ng_hci.h` already had 0x31, 0x33 and
0x36, and their structures match the specification; `ng_hci_evnt.c`
accepted only 0x31 and 0x36, so 0x33 was dropped with `EINVAL` (K3).
`main` at `eda7715` and `releng/15.1` are the same. The change: the
five missing constants and their parameter structures in `ng_hci.h`, in
the existing style, and all six events added to the list in
`ng_hci_process_event()` that is freed without further processing. Raw
sockets still get them first (K37). Not included, and left as they are:
Encryption Key Refresh Complete (0x30, §7.7.39; constant there, not
accepted) and Remote Host Supported Features Notification (0x3D,
§7.7.50), which are not SSP events in §7.7's sense. Every SSP event
needs its event mask bit, which the host sets (`ng_hci` does not).
`tools/build-modules.sh`: all built, no warnings; of the installed
modules only `ng_hci.ko` differs (`21ffee35ed683963`; `ubtbcmfw.ko`
always differs, K201). Not run: no program sends SSP yet (K200).

#### K205. Task D2a: the LE buffer, the code (2026-12-26, Read; Compiled; Tested without a radio)
Core v7.0 Vol 4 Part E §7.8.2 (S3), read again: v1, OCF 0x0002, returns
Status (1), LE_ACL_Data_Packet_Length (2) and
Total_Num_LE_ACL_Data_Packets (1); a length of 0 or a count of 0 means
no LE buffer, the Read Buffer Size buffers being shared; lengths 0x0001
to 0x001A are reserved; the host divides the buffers between handles,
and issues the command before sending LE data. `ng_hci.h`'s
`ng_hci_le_read_buffer_size_rp` matches.

`ng_hci`: the buffer record (`ng_hci_var.h`) gains `le_size`, `le_pkts`
and `le_free`, with macros like the ACL ones; `le_pkts` 0 means none,
which is how a node starts. `ng_hci_con_buff()` (`ng_hci_misc.c`) names
the buffer a link's data goes to: SCO, the LE buffer for an LE link when
there is one, otherwise ACL. Sending (`ng_hci_send_data()`, now an ACL,
an LE and a SCO pass, `send_data_packets()` choosing links by buffer),
Number Of Completed Packets and freeing a link all go through it. When
LE Read Buffer Size completes with status 0 (`process_le_params()`; it
was accepted and dropped, K1), `ng_hci_buff_le_set()` takes the values
whenever they come, unlike Read Buffer Size, which is ignored once the
node is up: a reserved length or a count of 0 is taken as no LE buffer,
with a warning unless both are 0. LE links already open have their
in-flight packets given back to the buffer they were counted in and
taken from the new one, never below 0; then waiting data is sent. Reset
and `ng_hci_unit_clean()` free the LE buffer as they do the others. A
new node message `get_le_buffer` (`NGM_HCI_NODE_GET_LE_BUFFER`, 122,
free in `main` at `eda7715`, whose numbers end at 119) answers
`le_size`, `le_pkts` and `le_free`, with a parse type for `ngctl`.
Packet size checks still use the ACL size: that is D2b.

`bluetoothd` (`le.c`): after the LE event mask, a new start step
`X_LE_BUFFER` sends LE Read Buffer Size; the kernel reads the answer.
A refusal is logged and the start still succeeds, LE data then sharing
the ACL buffer as before. `le_test`'s `start_masks` checks the command,
its empty parameters, and a refused one; the shared start helper sends
it too.

`tools/build-modules.sh`: no warnings; of the installed modules only
`ng_hci.ko` differs (`e146c03668cf43e0`). `bluetoothd` and its tests
built as in K156: no warnings; `kyua test` 197 of 198, `drop` skipped
as in K197. `bluetoothd` SHA-256 begins `f10b8cb4ba66dcb4`. Not yet run
on the laptop.

#### K206. Task D2b: LE packets cut to the LE buffer, the code (2026-12-26, Read; Compiled)
§7.8.2 (K205): the host fragments LE data to LE_ACL_Data_Packet_Length.
`ng_hci_node_up_ep`'s unused `reserved` field becomes `le_pkt_size`,
so the message keeps its size and an old `ng_l2cap` ignores it.
`ng_hci_node_is_up()` puts the LE size there on the ACL hook (0 without
an LE buffer) and 0 on the SCO hook, and `ng_hci_buff_le_set()` sends
`NODE_UP` again, since LE Read Buffer Size comes after the node is up; a
second `NODE_UP` only refreshes the sockets' route entry
(`ng_btsocket_l2cap.c`, `NGM_L2CAP_NODE_HOOK_INFO`). `ng_l2cap` keeps it
(`le_pkt_size`) and `ng_l2cap_lp_send()` cuts packets on LE links to
it, or to `pkt_size` when it is 0. `ng_hci_acl_rcvdata()` first checks
against the larger of the two sizes, then, once the link is known,
against that link's own buffer. Other users of `ng_hci_node_up_ep`:
`ng_btsocket_sco.c`, on the SCO hook only, which does not read the
field. A packet already cut at the ACL size when the LE size arrives
would be refused by the new check; HID packets never come near 251
bytes. The L2CAP signalling MTU is unchanged. `tools/build-modules.sh`:
no warnings; `ng_hci.ko` `121857363f834d8a`, `ng_l2cap.ko`
`a9b848c4548d018c` differ from those installed, the rest do not.
Checked by reading, as the task says: no HID packet reaches the cut.

#### K207. D2a and D2b on the laptop: the plan (2026-12-26, Plan)
Agreed with the owner, written before the restart. As root: the
installed `ng_hci.ko` and `ng_l2cap.ko` are kept in
`/boot/kernel.btupdate` as `.before-d2` copies; those of K206
(`121857363f834d8a`, `a9b848c4548d018c`, from `a9ade89`) are installed
in their place; the laptop restarts and the owner chooses
`kernel.btupdate`. After it: `kern.bootfile` is checked, `bthid.ko` is
loaded from `obj/modules`, `ngctl msg ubt0hci: get_le_buffer` is read
(expected all 0), `service bth onestart` runs K205's `bluetoothd`
(`f10b8cb4ba66dcb4`), and `get_le_buffer` is read again (expected size
251, 6 packets, 6 free). The owner brings both devices back and uses
them while `get_le_buffer` and `get_buff_info` are sampled, for a length
chosen then: LE free between 0 and 6 and back to 6, ACL free staying at
4, both devices working, nothing new about buffers in `dmesg`. The
stronger test discussed (exact idle counts, sleep and wake with
`get_stat`, restarting `bth` with links open) was offered and not
wanted; the bounds alone cannot fail, by construction. Way back: the
default kernel, then the `.before-d2` copies put back.

#### K208. D2a and D2b on the laptop: the results (2026-12-26, Tested)
As K207. `kern.bootfile` was `/boot/kernel.btupdate/kernel`; the
installed `ng_hci.ko` and `ng_l2cap.ko` were `121857363f834d8a` and
`a9b848c4548d018c`, the `.before-d2` copies beside them. `bthid.ko`
from `obj/modules` (`ccae5f2f12576e0b`) was loaded, and `ngctl msg
ubt0hci: get_le_buffer` answered `{}` (all fields 0). `service bth
onestart` started `bluetoothd` from `obj/prog` (`f10b8cb4ba66dcb4`) on
`ubt0`; `get_le_buffer` then read `le_size=251 le_pkts=6 le_free=6`, and
`get_buff_info` `acl_size=1021 acl_pkts=4 acl_free=4`. Sampling, as
root, both messages about every half second for 2 minutes, chosen by
the owner: 229 readings, none failed; the sizes and totals never
changed; LE free was 6 in 227 readings and 5 in 2, both in the first
10 seconds, and 6 at the end; ACL free was 4 throughout. The owner
connected both devices just after the sampling began, not before as
planned: `dmesg` shows `bthid0` (Logi K580) and `bthid1` (KM BT5.0)
attaching during it, so the two dips belong to the connections being
set up (the counts are of packets sent to the adapter, which input
reports never use). Both devices worked, confirmed by the owner, and
`dmesg` had nothing new about buffers, only the attachments and, from
the boot, "newer than the linker.hints file" for the copied modules.
No second run, with the links already open, was wanted.

#### K209. D2a and D2b on the laptop: a deeper test, the plan (2026-12-26, Plan)
Asked for by the owner after K208, and agreed, written before it runs.
K208 could not fail by construction: `NG_HCI_BUFF_LE_FREE` caps the
free count at the total. What can fail is a packet never given back
(LE free below 6 at rest), the move of in-flight packets when LE Read
Buffer Size completes with LE links open (`ng_hci_buff_le_set()`), and
the second `NODE_UP` after it. `bluetoothd` sends the command at every
start, and a link the adapter made from its auto-connect list stays up
when `bluetoothd` ends (comment in `le.c`), so restarting `bth` reaches
that code. Same kernel, modules and `bluetoothd` as K208; as root:
1. At rest: `get_le_buffer`, `get_buff_info`, `get_stat` and `hccontrol
   read_connection_list` (per-link Pending; `ngctl` has no parse type for
   `get_con_list`). Expected LE free 6, Pending 0, ACL free 4.
2. The owner toggles Caps Lock and Num Lock quickly, each toggle an output
   report to the keyboard, while the counts are sampled every 0.2 s.
   Expected LE free dipping and back to exactly 6, Pending 0, ACL free 4,
   `acl_sent` rising by about one per toggle.
3. `ngctl msg ubt0hci: set_debug 4` (from 3), so `dmesg` shows
   `ng_hci_buff_le_set()`'s "LE pending=" line; `service bth onerestart`
   with both links open; debug set back to 3. Expected size 251, 6
   packets, 6 free, no warning; whether the links stayed or dropped is
   recorded. Both devices checked by the owner, and step 2 repeated.
4. The owner switches the keyboard off: its link gone, LE free 6, ACL
   free 4; on again: it reconnects and works.
Lengths chosen just before each step. Sleep and wake is a separate
question, after these. Device addresses from `hccontrol` are not
recorded. Way back as K207.

#### K210. D2a and D2b on the laptop: the deeper test, the results (2026-12-26, Tested)
As K209, on K208's boot, `bluetoothd` as there. A small script sampled,
as root, `get_le_buffer`, `get_buff_info`, `get_stat` (`acl_sent`) and
`hccontrol read_connection_list` (Pending and Queue per handle); each
reading is four commands, so free plus Pending is not exact while
packets move, and only readings at rest are compared. Stock `hccontrol`
prints every link that is not ACL as "SCO" (`node.c`), which is what it
showed for the two LE links; the kernel's reply carries the LE type.
1. At rest: LE free 6, both links Pending 0 and Queue 0, ACL free 4,
   `acl_sent` 97.
2. 30 s, chosen by the owner, Caps Lock and Num Lock toggled quickly:
   130 readings; LE free took every value from 6 to 0 (0 once), never
   below; ACL free 4 throughout; `acl_sent` 157 to 789; both links had
   packets pending, since the KM BT5.0 has a keyboard too and the light
   change goes to every keyboard; Queue always 0. At rest after: 6, Pending
   0. `dmesg` unchanged.
3. `set_debug 4`; `service bth onerestart` (`bluetoothd` pid 6776 to
   15493); `set_debug 3`, read back as 3. Both links kept their handles,
   2048 and 2049. `dmesg`: `ng_hci_buff_le_set: ubt0hci - LE buffer
   size=251, pkts=6, free=6, LE pending=0`, the two `bthid` devices
   detached and attached again, and no warning among about 690 new lines.
   The new `bluetoothd` sent about 80 packets at once, LE free dipping to
   4 and back; at rest 251, 6, 6, Pending 0, ACL free 4. The owner
   confirmed both devices working. Step 2 again, 20 s: 86 readings, LE
   free 6 to 2 and back, ACL free 4, `acl_sent` 1098 to 1446, same two
   links, at rest 6 and Pending 0, `dmesg` unchanged.
4. 30 s: the owner toggled Caps Lock, then switched the K580 off and on.
   127 readings; LE free 6 to 3, ACL free 4 throughout. Handle 2048
   went at 19:43:41 with LE free 6 and Pending 0 on both links (no packet
   sent for about 4 s before); a new link, 2050, came at 19:43:43. At rest
   6, Pending 0, ACL free 4. `dmesg` unchanged, as `docs/bthid.md`
   section 6 says: the input device stays while the link is down. The
   owner confirmed the K580 working.
Not shown: packets moved by `ng_hci_buff_le_set()`, or given back when
a link ends, while some are in flight; both ran with none (LE pending=0;
Pending 0 at the drop), and that moment cannot be arranged from outside.
Sleep and wake was not wanted.

#### K211. Task D3 read again (2026-12-26, Read)
Core v7.0 (S3, SHA-256 checked again), Vol 4 Part E §7.7.40 to
§7.7.49, read from the file: event codes 0x31, 0x32, 0x33, 0x34, 0x35,
0x36, 0x3B, 0x3C; parameters IO Capability Response 6 + 1 + 1 + 1
octets, User Confirmation Request 6 + 4, User Passkey Request 6, Remote
OOB Data Request 6, Simple Pairing Complete 1 + 6, User Passkey
Notification 6 + 4, Keypress Notification 6 + 1. `eeadf9b`'s constants
and structures in `ng_hci.h`, and the ones already there, match; 0x30
(§7.7.39) and 0x3D (§7.7.50, BD_ADDR and 8 octets of host features)
are rightly left out (K204). None of the new names is defined
elsewhere in this repository or in `main`'s `hccontrol`,
`libbluetooth`, `iwmbtfw` or `rtlbtfw`. What the change shows: before
it, `ng_hci_process_event()` freed the six events in its `default:`
case and returned `EINVAL`, unlogged, and `ubt_fwd_mbuf_up()`
(`ng_ubt.c`) counts any error from `ng_hci` with `UBT_STAT_IERROR`, read
by `ngctl msg ubt0: get_stat`; that count, still during SSP, is the
measure for showing it on hardware. Stock `hccontrol` cannot set the
event mask or Simple Pairing Mode or answer the SSP requests, so the
test waits for a program that can, as the task says. The
`ng_hci.ko.before-d2` copy (2026-12-25) predates `eeadf9b`, for a
comparison. The D3 code is in the running `ng_hci.ko`
(`121857363f834d8a`) through K208 and K210, with no SSP event sent.

#### K212. Task E5 read against its Done when; K197 corrected (2026-12-26, Read)
client.md sections 3, 5, 9 and 10 against `client.c` and
`tests/client_test.c`. Test 3: the request table in `client.c` has the
eight requests written so far, at section 5's levels (`hello`,
`devices`, `watch` View; `scan`, `pair`, `answer`, `forget`, `cancel`
Control); `levels` tries all eight as a View client and as root,
`group_control` every Control request as a member of the group and two
as another user; the rest of section 5 answers `unknown-op` and is E6's.
Test 4: `many_groups`. Tests 5 and 7: `slow_client` and `descriptors`.
Section 9: 64 clients with 16 kept, `kept_for_control`; 16 unfinished
requests and 256 waiting events per client (`CLIENT_REQUESTS_MAX`,
`CLIENT_EVENTS_MAX`) were there before E5. The running `bluetoothd`
(`f10b8cb4ba66dcb4`, K205: 197 of 198, `drop` skipped) includes E5; after
the restart of K207 the owner's login has the group, and the socket is
still `srw-rw-rw-`. Corrects K197: the log lines for a cut-off group
list and for the kept places were not shown by the tests, which check
only the level and the refusal; they are read, not tested. Noted, not
changed: a View client is refused once 48 places are taken by anyone,
the stricter of the two readings of D113; and a user in exactly 16
groups, none of them `bluetooth`, gets the `newgrp` log line too, as
section 3 accepts without the group database.

#### K213. What task E6 still has to do (2026-12-26, Read)
client.md section 11 puts in Phase 2a all that is not the first mouse's
or Phase 2b's or 3's. Already in `client.c`: `hello`, `devices`,
`watch`, `scan`, `pair` with `agreed` and `needs-confirmation`, `answer`,
`forget`, `cancel`; the events `found`, `question` (`show-code`),
`device` with `key-refused`, and `lost`; the errors `busy` and
`timed-out`. E6's Done when, client.md tests 1, 2, 6 and 9, are already
`damaged`, `pieces`, `client_gone` and `names` in `client_test.c`, from
the milestone. Missing: `connect`, `disconnect`, `device-set`, and
`alias` in device lists; `adapters`, `adapter-set`, `refresh`, and the
`adapter` event; `abilities` and the warnings `keyboard-without-code` and
`abilities-changed`. The engine has `le_connect()`, `le_disconnect()`
and `le_reconnect_set()`; the device store has `alias` and `reconnect`;
pairing again keeps a known record, `reconnect` with it, and a new one
starts with `reconnect` 1 (`save_paired()`). No HID report descriptor is
read anywhere in `bluetoothd` (D86). `btctl` has `devices`, `scan`,
`pair`, `forget` and `watch`, and takes a device by ID only. The
adapter's name comes from `local_name` in the configuration files
(`daemon_conf_name()`).

#### K214. Task E6a: devices, the code (2026-12-26, Compiled; Tested without a radio)
As D121. `daemon.c`: a known device gains `held` (kept away, in memory
only) and `drop` (its link to end); `reconnect()` leaves held devices
out, and `drop_held()` ends their links only once `le_reconnect_set()`
has finished, failed or could not start; a list replaced before it was
set (`ECANCELED`) leaves that to the newer one. Updating the list takes
several commands, so an earlier `HCI_Disconnect` could let the adapter
take the device straight back from the old list. `daemon_connect()`:
known devices only, otherwise `ENOENT`; clears `held`; `ok` at once if
connected and secured; `EBUSY` while that device is being paired;
otherwise `le_connect()` with the saved key, whose request ends once the
link is encrypted (`linked()`, `on_encryption()` in `le.c`). Its end:
0 or `EALREADY` is `ok`; `EAUTH` rejected; `ECANCELED`, `ENXIO`, `EIO`
and the memory errors as they are; anything else, such as the channel's
error after the kernel's connect timeout
(`bluetooth_hci_connect_timeout_value`, 60 s, `ng_bluetooth.c`), is
`ENOTCONN`, unreachable. A device whose key had been refused and that
accepts it again is cleared and listed again. `daemon_disconnect()`
cancels a waiting connect to that device, marks it, rebuilds the list,
and replies at once. `daemon_device_set()` saves `alias` and
`reconnect` through `device_store_save()` and rebuilds the list only if
`reconnect` changed. `daemon_cancel()` also finds a connect. The device
given to clients now carries `alias` beside its own `name`, which until
now the alias replaced (`info()`); input devices are still named by the
alias, and an input device that stays across sleep keeps the name it was
made with (`hid_attach()`), so a new alias reaches it when `bluetoothd`
next starts; settings.md says so. The kernel lets a direct connection go
before the background one (`ng_hci_le_initiate()`, `ng_hci_ulpi.c`).

`client.c`: `connect`, `disconnect` and `device-set` in the request
table at Control, with their keys; `device-set` with neither key is
`bad-request`; the alias is cleaned with `client_clean_name()` before it
is saved; `alias` in device lists and events when set; the three in
`features`; `cancel` and a client going away also end a connect.
`btctl`: `connect` (waits, `^C` ends it), `disconnect`, `set DEVICE
reconnect on|off`, `set DEVICE alias TEXT`; `forget` and these take an
ID, or a name or alias that only one known device has (`match.c`), and
list the IDs otherwise; `devices` shows the alias and "(reconnect
off)". `pair` still takes the ID a scan shows. client.md section 5 and
settings.md brought in line.

Tests: `daemon_test` `connecting`, `disconnecting`, `device_settings`;
`client_test` `device_requests`, and the new requests in `levels`,
`group_control` and `damaged`; `btctl/tests/match_test`, 3 cases.
`fake_le.c` records `le_connect()`. Nine breaks, each made alone and
undone: the held device listed, the link ended before the list is set,
the connect errors not mapped, a connect not cancelled when its client
goes, the alias saved uncleaned, a changed `reconnect` not listed, a
refused key not cleared, a replaced list ending the link early, and
connect not kept to known devices; each failed at least one of the new
tests. One more in `match.c`, two matches taken as one, failed two of
its three. Clean build from an empty object tree (`obj/e6a`, built as in
K156 with `btctl` and both test directories), no warnings: 201 of 202
passed, `drop` skipped as before, and 3 of 3; the same under ASan and
UBSan (`obj/e6a-san`, flags as K161, both runtimes linked in all five
programs), no report. `bluetoothd` SHA-256 begins `06e984e14adec698`,
`btctl` `e6937085a3e7b4cc`. The new `btctl` against the running
`bluetoothd` (`f10b8cb4`), read-only: `devices` listed both devices; a
name no device has was refused before any request was sent. Not yet run
on the laptop.

#### K215. E6a on the laptop: the plan (2026-12-26, Plan)
Agreed with the owner, written before it runs. Only `bluetoothd`
restarts; no module changes. As the owner's user: the running
`bluetoothd` (`f10b8cb4`) is copied to `obj/prog-before-e6a/`; the
committed source (`32ba191`) is built into `obj/prog`, where
`bth_bluetoothd` in `/etc/rc.conf` points, and compared with K214's
`06e984e1`. As root: `service bth onerestart`. Then, `btctl` from
`obj/prog` run as the owner's user, the owner typing on the K580 and
watching the KM BT5.0 mouse: (a) `disconnect`: the mouse stops and stays
away when moved, for a length chosen then; (b) `connect`: `connected`,
and it works; (c) `set ... reconnect off`: it keeps working, `devices`
shows "(reconnect off)"; (d) switched off and on, it does not come back;
(e) `set ... reconnect on`: it comes back by itself and works; (f)
optionally an alias set, listed and removed. No addresses recorded. Way
back: the saved `bluetoothd` copied back, and `bth` restarted.

#### K216. E6a on the laptop: `disconnect` left the device shown connected; fixed (2026-12-26, Tested; Compiled)
As K215. `32ba191` was built into `obj/prog`: `bluetoothd`
`06e984e14adec698` and `btctl` `e6937085a3e7b4cc`, as K214; the
running ones were saved in `obj/prog-before-e6a/` (`f10b8cb4`). `service
bth onerestart` at 20:25 (`bluetoothd` pid 15493 to 37086); both devices
stayed connected, both input devices attached again, and the owner
confirmed both working. Step (a), 15 s chosen by the owner: `btctl
disconnect "KM BT5.0"` at 20:26:40 answered as it should, and
`hccontrol read_connection_list` then held only the K580's link (2050;
the mouse's, 2049, had gone), but `btctl devices` showed the mouse
"connected" every 3 s throughout. Cause: `le_disconnect()` ends the
request with `ENGINE_DONE` and frees the connection itself, so its
Disconnection Complete finds none and no `ENGINE_DISCONNECTED` follows
(its own comment says so). Until E6a only `forget` used it, and there
the device is freed anyway. `daemon_test` had sent an
`ENGINE_DISCONNECTED` that `le.c` never sends, so it could not see this.
Left so, `connect` would have answered `ok` at once without connecting,
and the input device would have kept its link up. Fix: `done()` takes a
disconnect that ends with 0 or `ENOTCONN` as the link down
(`link_down()`, shared with `ENGINE_DISCONNECTED`): the input device's
link set down, clients told; the disconnect request now carries the
device's number. `disconnecting` corrected to do as `le.c` does, with
the input device made ready first so that its link change is seen, and
now also checks that `connect` asks the engine again. With the fix taken
out, `disconnecting` fails. Build, no warnings: 201 of 202, `drop`
skipped; the same under ASan and UBSan, no report.

#### K217. E6a on the laptop: the results (2026-12-26, Tested)
K216's fix (`27114f6`) built into `obj/prog`: `bluetoothd`
`4871307a7abe92ed`, as in the test build. The owner confirmed that in
K216's step (a) the mouse stopped and stayed stopped. `service bth
onerestart` at 20:30 (pid 37086 to 41471): the K580 stayed connected;
the mouse, kept away until then, came back after a click, and the owner
confirmed it working. `btctl` from `obj/prog`, as the owner's user;
links read with `hccontrol read_connection_list`, devices with `btctl
devices`, about every second or two:
- (a) 10 s: `disconnect "KM BT5.0"` at 20:31:02; the mouse's link (2048)
  gone by the first reading, the mouse shown not connected throughout,
  the K580's link (2050) untouched; the owner: the mouse stopped.
- (b) `connect "KM BT5.0"` at 20:31:35 answered `connected` within the
  second; link 2048 back; the owner: it works.
- (c) `set "KM BT5.0" reconnect off` at 20:32:07: `ok`, the link stayed,
  `devices` showed "(reconnect off)", the saved records `reconnect no`
  and `reconnect yes`.
- (d) A first try, 8 s, saw the link stay up throughout, the mouse not
  switched off in time or its loss not yet noticed by the adapter. Again:
  the owner switched it off; at 20:33:50 its link had gone and it was
  shown not connected; switched on and clicked, 10 s chosen by the owner:
  no link but 2050, shown not connected throughout.
- (e) 15 s: `set "KM BT5.0" reconnect on` at 20:34:45; within a second the
  mouse was connected again by itself (link 2049) and stayed so; both
  records `reconnect yes`; the owner: it works.
- (f) `set "KM BT5.0" alias "Test mouse"`: `devices` showed it beside the
  name; `set "Test mouse" reconnect on` found the device by its alias;
  `set "Test mouse" alias ""` removed it, after which that name was
  refused ("no known device is called"); both links stayed up, and no
  record holds an alias.
No warning was seen; addresses not recorded. The laptop stays on this
`bluetoothd`; the earlier one is kept in `obj/prog-before-e6a/`.

#### K218. K216 and K217: `bluetoothd`'s log read (2026-12-26, Tested; corrects K216)
K217's "no warning was seen" was written before the log was read; read
since, in `/var/log/daemon.log`, where `bluetoothd`'s lines go: from
20:24 to the end of K217 only `stopped`, `started on ubt0` and `bthid:
created` for each device at each restart, no warning or error;
`/var/log/messages` had only the kernel's `bthid` lines. The first
restart of K216 was at 20:24:11, not 20:25; the second at 20:30:11.

#### K219. Task E6b: adapters, the code (2026-12-26, Compiled; Tested without a radio)
As D123. `device_store.c`: the `adapter` file, `bluetooth-adapter 0`, an
optional `name` written as a device's, `end`; parsed as strictly; saved
with the device files' temporary file, flush and rename, and read with
their checks (`O_NOFOLLOW`, owner, mode), a damaged one renamed
`adapter.damaged`, an unfinished `adapter.tmp` deleted, a newer
version's left alone. To share them, the first-line check (`header()`),
the writing (`save_text()`), the reading (`read_ours()`) and the
renaming (`put_aside()`) were taken out of the device code, which the
existing tests still pass. A missing file is told by `openat()` failing
with `ENOENT`, not by `faccessat()`, whose right rights(4) does not
name. `daemon.c`: `powered`, true at start; off cancels a waiting pair
and connects, whose `ECANCELED` becomes `ENETDOWN`, marks every
connected device to be dropped and sets an empty reconnect list, the
links ended once it is set (`drop_held()`, as K216's disconnect); while
off `reconnect()` gives an empty list, also when the adapter returns,
`scan` on, `connect` and `pair` get `ENETDOWN`, `scan` off is allowed.
The name given: the saved one, else `local_name`, else the engine's own,
read with a new `le_name()` at attach; `adapter-set name` saves it and
calls `le_set_name()`, which `le.c` uses for links made after
(`gatt_new()` at connect). `refresh` runs `daemon_check()` unless one
ran in the same second of the daemon's clock. `DAEMON_ADAPTER` events
when the adapter comes (from `daemon_check()`, not at start), goes, and
changes; a rebuilt graph gives a removal and then the adapter again.
`client.c`: `adapters`, `adapter-set` (no `default` key, so
`bad-request`; the name cleaned with `client_clean_name()`), `refresh`
(reason `adapters` or `resume`), in `features`; `adapter` events to
watchers. Error words: `ENXIO` is now `no-adapter` and `ENETDOWN`
`powered-off`, as client.md section 8 has them; `ENXIO` was `failed`
before, for scan, pair and connect without an adapter. Two gaps since
E4b closed: a running scan never ended when the adapter went, and a
scan asked for while there was no adapter was never answered (only
logged); now both end, with `no-adapter`, and powered off ends scans
with `powered-off`. `btctl adapters`, `adapter powered on|off` (it says
that keyboards and mice stop, and that `rc.conf` keeps Bluetooth off),
`adapter name TEXT`, `refresh [resume]`; `watch` shows adapter events.
client.md section 5, settings.md (a section on the adapter) and
store.md (the file) brought in line.

Tests: `daemon_test` `adapter_name`, `powered`, `refreshing`, and
`adapter_waits` now sees the adapter come; `client_test`
`adapter_requests`, the new requests in `levels` and `group_control`,
ten broken ones in `damaged`; `device_store_test` `adapter_text`,
`adapter_files`, and the adapter file in `sandbox`, so that
`sandbox_rights_needed` covers it: no right was added. Two of my test
expectations had wrong byte counts and were corrected; the code was
right. Seventeen breaks, each made alone and undone, each failing at
least one new test: the list kept while off; links ended before the
empty list; a connect ended by off not `powered-off`; scan allowed
while off; off lost when the adapter returns; `local_name` winning over
the saved name; a cleared name not given to the engine; refresh not
limited; a newer file replaced; scans not ended by off; the name saved
uncleaned; `default` accepted; a scan without adapter left waiting;
scans not ended when the adapter goes; a damaged file not put aside;
`adapter.tmp` kept; a repeated `name` line accepted. Two of them first
failed to build as written and were rewritten. Sources compared whole
afterwards: unchanged. Clean build from an empty tree (`obj/e6b`), no
warnings: 207 of 208, `drop` skipped as before, and `btctl`'s 3 of 3;
the same under ASan and UBSan (`obj/e6b-san`, both runtimes linked in
all five programs), no report. `bluetoothd` SHA-256 begins
`cff8ba0f4094907a`, `btctl` `479cf3652e6e2a11`. The new `btctl` against
the running E6a `bluetoothd`, read-only: `adapters` was answered
`unknown-op`, `devices` listed both devices. `btctl`'s new commands are
otherwise compiled only. Not yet run on the laptop.

#### K220. E6b on the laptop: the plan (2026-12-26, Plan)
Agreed with the owner, written before it runs. Only `bluetoothd`
restarts; no module changes. As the owner's user: the running
`bluetoothd` (`4871307a`) and `btctl` copied to `obj/prog-before-e6b/`;
`7ebd55c` built into `obj/prog` and compared with K219's `cff8ba0f`. As
root: `service bth onerestart`; the owner checks both devices. Then,
`btctl` from `obj/prog` as the owner's user: (a) `adapters`: address,
`ubt0`, powered on, the name; (b) `adapter name "Test laptop"`, seen in
`adapters` and in the adapter file (read as root), then `adapter name
""`, the file without a name line; (c) `adapter powered off`: both
devices stop and their links leave `hccontrol read_connection_list`,
watched for a length chosen then; (d) `adapter powered on`: both come
back by themselves; (e) `refresh`: "refresh (adapters)" in
`daemon.log`, nothing else. No addresses recorded. Way back: the saved
`bluetoothd` copied back, and `bth` restarted.

#### K221. E6b on the laptop: the results (2026-12-26, Tested)
As K220. The running `bluetoothd` (`4871307a`) and `btctl` saved in
`obj/prog-before-e6b/`; `7ebd55c` built into `obj/prog`, `bluetoothd`
`cff8ba0f4094907a` and `btctl` `479cf3652e6e2a11`, as K219. `service
bth onerestart` at 21:10:36 (pid 41471 to 63201): both devices stayed
connected, both input devices made again; the owner confirmed both
working. `btctl` from `obj/prog`, as the owner's user:
- (a) `adapters`: `ubt0`, powered on, "loq-nathan (ubt0)", the engine's
  own name, there being no `local_name`.
- (b) `adapter name "Test laptop"`: shown by `adapters`; the file
  `adapter` held `bluetooth-adapter 0`, `name Test%20laptop`, `end`,
  owner `_bluetooth`, mode 0600. `adapter name ""`: the engine's name
  again, the file without a name line. Both links stayed.
- (c) 10 s chosen by the owner: `adapter powered off` at 21:13:39
  printed its warning; by the first reading, 2 s later, no link was
  left (2048 and 2050 gone), both devices shown not connected, the
  adapter powered off, so to the end. The owner: both stopped.
- (d) 15 s: `adapter powered on` at 21:14:05; one device connected again
  by 21:14:06 (2048), the other by 21:14:09 (2049), both by
  themselves, and stayed so. The owner: both work.
- (e) `refresh` at 21:14:35: `ok`; links and adapter unchanged.
`daemon.log` since the restart: `stopped`, `started on ubt0`, `bthid:
created` for each device, `ubt0 powered off`, `ubt0 powered on`,
`refresh (adapters)`, and nothing else; `/var/log/messages` only the
kernel's `bthid` lines at the restart. Not shown: which device's link
was which, a name seen by a device, and the adapter going and coming
back (E4b's tests). Addresses not recorded. The laptop stays on this
`bluetoothd`.

#### K222. E6b: `powered` renamed `on`, as the adapter keeps its power (2026-12-26, Compiled; Tested without a radio)
The owner asked whether "powered off" is right if the LE radio cannot be
powered down. Core v7.0's list of HCI commands (`refs/`, the contents of
Vol 4 Part E, section 7) has commands about transmit power levels only
(7.3.35, 7.3.61, 7.3.62, 7.3.74, 7.8.6, 7.8.74, 7.8.117, 7.8.118,
7.8.121), none that takes the controller's power away: so E6b's off
leaves the adapter powered and unused, and "powered" said more than
happens. Below HCI, read only: `usbconfig(8)` has `power_off`, "Turn
the device off", and `power_on`, without saying whether an internal
port's power is cut; `devctl(8)` `disable` detaches the driver and
`suspend` "may include placing the device in a reduced power state";
`ubt0` is `ugen0.5`, Intel 8087:0026, on internal USB port 14. Vendor
ACPI drivers in `/boot/kernel` (`acpi_asus`, `acpi_hp`, `acpi_ibm`,
`acpi_sony`, `acpi_toshiba`, `acpi_fujitsu`, `acpi_panasonic`): by
their names none is for this Lenovo, not read. How other systems'
airplane modes work was
answered from general knowledge only, not looked up.

Renamed: the request key and the adapter's field `powered` became `on`;
the error word `powered-off` became `adapter-off`; in the daemon
`powered` became `on` and `power_off()` `turn_off()`, logged "ubt0
turned off" and "turned on"; `btctl adapter powered on|off` became
`btctl adapter on|off`, `adapters` shows "on" or "off", and its warning
says that no device is connected. Behaviour unchanged. client.md,
settings.md and store.md say that the adapter keeps its power; the
roadmap's "Revisit later" gains really powering it down. Tests renamed
with it (`daemon_test` `powered` is now `adapter_off`). Clean build, no
warnings: 207 of 208, `drop` skipped, and `btctl`'s 3 of 3; the same
under ASan and UBSan, no report; K219's seventeen breaks, made again on
the renamed code, each caught; sources compared whole afterwards.
`bluetoothd` SHA-256 begins `66dc5aaed757f4c5`, `btctl`
`b8de4f8578604165`. The laptop still runs K221's build; the renamed
commands are not yet run there.

#### K223. E6b renamed, on the laptop: the plan (2026-12-26, Plan)
Agreed with the owner, written before it runs. Only `bluetoothd`
restarts. As the owner's user: `d7aee98` built into `obj/prog` and
compared with K222's `66dc5aae`; K221's build stays in
`obj/prog-before-e6b/` as the way back (`4871307a`, E6a), and K221's
own (`cff8ba0f`) can be built again from `7ebd55c`. As root: `service
bth onerestart`; the owner checks both devices. Then: `btctl adapters`
shows "on"; `btctl adapter off`: its warning, both links gone, the
owner sees both devices stop, a length chosen then; `btctl adapter on`:
both back by themselves; `daemon.log` shows "ubt0 turned off" and
"turned on". No addresses recorded.

#### K224. E6b renamed, on the laptop: the results (2026-12-26, Tested)
As K223. `d7aee98` built into `obj/prog`: `bluetoothd`
`66dc5aaed757f4c5`, `btctl` `b8de4f8578604165`, as K222. `service bth
onerestart` at 21:26:41 (pid 63201 to 76878); both devices connected,
the owner confirmed both working. `btctl adapters`: `ubt0  on`, the
engine's name. 10 s chosen by the owner: `btctl adapter off` at
21:27:12 printed the new warning; by the first reading, 2 s later, no
link was left, both devices shown not connected, the adapter `off`, so
to the end; the owner: both stopped. 10 s: `btctl adapter on` at
21:27:40; one device connected again by 21:27:41 (2048), the other by
21:27:44 (2049), by themselves, and stayed so. `daemon.log`: `stopped`,
`started on ubt0`, `bthid: created` for each device, `ubt0 turned off`,
`ubt0 turned on`, nothing else. Addresses not recorded. The laptop
stays on this `bluetoothd`.

#### K225. E7: damaged radio data at every step, the tests (2026-12-26, Tested without a radio)
As D125, in `le_test`, through `le.c`, `hci.c`, `gatt.c`, `hogp.c` and
`le_pairing.c`, with `simdev.c`, `simmouse.c` and `smp_peer.c` as the
device. One PDU or event in each case is damaged at step k, counted
from an undamaged run: cut to each shorter length (for HCI also with
the length octet made to match), each octet flipped (masks 0xff and
0x01), 8 or 16 seeded random ones of the same length, padded to the
largest size and one over (ATT 517 and 518, Part F 3.2.9 as `att.h`
has it; SMP 65 and 66, Part H Table 3.2; HCI 258 and 259), an error in
its place (ATT_ERROR_RSP, looked up: opcode 0x01, Request Opcode In
Error, Attribute Handle In Error, Error Code, Vol 3 Part F 3.4.1.1,
codes 0x01, 0x05, 0x0E, 0x0F, 0x12, 0x80, 0xFF and the reserved 0x00;
Pairing Failed with 0x05, 0x08 and two reserved), octet 0 changed to
each code, lost, sent twice, or random octets sent first.
`damaged_att`: each of the device's answers in a HID setup.
`damaged_smp`: each of the device's SMP PDUs in Just Works and Passkey
Entry, Secure Connections and legacy; the simulated controller fails
the encryption with PIN or Key Missing (0x06, Vol 1 Part F 2.6) if the
key is not the device's. `damaged_hci`: LE Connection Complete, Command
Status, Encryption Change and Disconnection Complete, and the first
three again with the link kept up. `damaged_reports`: Handle Value
Notifications and Indications (0x1B, 0x1D) of 0 to 597 octets on the
report handles, handles 0, 1, 0xFFFE, 0xFFFF, and PDUs too short to
hold a handle. In `daemon_test`, `hid_report_lengths`: reports of every
length from 0 to 512 reach the input device whole (0: nothing), and a
length beyond the data, another service or device write nothing.

The rules each case checks: no crash, and under ASan and UBSan no
report; once the timers have run out, what was waiting has ended by
itself (a HID setup is ready or failed, or the link has gone; a pairing
has ended; a connect has ended once there was a link); every request
ends exactly once over the whole case, including `le_free()`; keys only
from a pairing that then succeeded; every event about the device;
reports of 1 to 512 octets; no descriptor left open in `le.c`; and the
same engine then disconnects the device, connects it again, secures it
and sets HID up fully. The first version checked only the last of
these, and a lost ATT answer or a stalled pairing went unseen, the
disconnect ending them; the rule "ended by itself" was added, and with
it the link-kept cases, which found K226.

Damage tests found one gap in other tests: the length checks of
characteristic and descriptor lists in `gatt.c` were caught by no test.
`gatt_test`'s `bad_responses` gains a list whose last entry is one
octet short, for Find Information (0x05), Read By Type (0x09) and Read
By Group Type (0x11) Responses (Part F 3.4.3.2, 3.4.4.2, 3.4.4.10,
looked up). Eleven deliberate breaks, made one at a time under ASan
and UBSan, each caught: a report larger than the event (`damaged_reports`),
the daemon trusting a report's length (`hid_report_lengths`), no ATT
timeout (`damaged_att` and four older), no pairing timeout
(`damaged_smp` and three older), no deadline for Encryption Change
(`damaged_hci`, `encryption_lost`), the two `gatt.c` list checks
(`bad_responses`); the length checks of LE Connection Complete,
Disconnection Complete, Encryption Change and of SMP PDUs only by the
older `hci_test` `damaged_events` and `le_pairing_test` `bad_length`:
without them a short PDU is read past its end, inside `le.c`'s fixed
buffers, where neither ASan nor the end-to-end rules can see it, and
the engine still goes on. Sources compared whole afterwards. Clean
build, no warnings: 213 of 214, `drop` skipped, `btctl` 3 of 3; the
same under ASan and UBSan; the five damage tests take about 5 s, 9 s
with the sanitizers. `bluetoothd` SHA-256 begins `b1346b1a5e154c25`,
`btctl` `b8de4f8578604165`. Not run on the laptop: D125 has no laptop
step.

#### K226. E7: a lost Encryption Change held a connect for ever (2026-12-26, Tested without a radio)
Found by K225's link-kept cases: after Command Status for LE Enable
Encryption, an Encryption Change that is lost, cut, or flipped in its
status or handle left the connect waiting with no end while the link
stayed up (41 cases). Looked up: the controller considers a link lost
when a Link Layer procedure has no answer for 40 s, and tells the host
(Vol 6 Part B, 5.2). So `le.c` now waits `LE_ENC_TIMEOUT`, 45 s, for
Encryption Change, then ends the connect with ETIMEDOUT and the link
with HCI_Disconnect, Remote User Terminated (Vol 4 Part E 7.1.6); its
Disconnection Complete is handled as usual. The HCI_Disconnect code
moved from `le_disconnect()` into `hang_up()`, used by both; a failed
command already leaves the encrypting state, so the deadline cannot
fire twice. Following D125: no new policy, the link ended only where a
request would otherwise never end. engine.md rule 3 says every wait has
a limit. New test `encryption_lost`: nothing at 44 s, then ETIMEDOUT,
the HCI_Disconnect for the handle with 0x13, a late Encryption Change
ignored, and an encryption that came in time not given up later. With
the deadline taken out, `encryption_lost` and `damaged_hci` fail.

#### K227. E8 on the laptop: the plan (2026-12-26, Plan)
As D127, written before it runs. Step 0: as the owner's user, the
running build (`66dc5aae`, K224) copied to `obj/prog-before-e7/`, and
`74e0549` built into `obj/prog`, compared with K225's `b1346b1a`; as
root, `service bth onerestart`. Way back: the saved build copied back
and `bth` restarted. Steps 1 to 5 as D127, each length chosen just
before it. Root commands, each asked for: `procstat`, `hccontrol` and
`l2control` reading only, `service bth onerestart`, `btctl` as
`nobody`. If pairing again fails, the mouse is paired again before
going on; the keyboard is not forgotten. No addresses recorded.

#### K228. E8 on the laptop: the results (2026-12-26, Tested)
As K227. Step 0: the build of K224 (`66dc5aae`) kept in
`obj/prog-before-e7/`; `74e0549` built into `obj/prog`, `bluetoothd`
`b1346b1a5e154c25`, `btctl` `b8de4f8578604165`, as K225; `service bth
onerestart` at 21:57:54 (pid 76878 to 3408); both devices back from
their keys, the owner confirmed both working. (1) `procstat -s`:
`bluetoothd` real, effective and saved uid and gid 27, groups 27 only,
flag C; `bluetoothd.casper` uid 0; its `system.syslog` service root.
(2) casper.md test 4, `procstat -C -f`: the adapter's socket read,
write, event, get and set socket options, ioctl; the four channels
read, write, event, get socket options, get socket and peer name;
both `/dev/bthid` descriptors read, write, event, ioctl (recv and send
shown too, the same rights by other names): as casper.md section 3
lists them. The store, the client socket (accept, read, write, get
socket options, event) and standard input, output and error narrowed
as `sandbox.c` does. Seen, not a fault: the four kqueues and the two
sockets to the Casper services keep every right; casper.md does not
list them, a kqueue only watches descriptors held already, and
libcasper's channels are left so, as in `dhclient`. The ioctl lists
are not shown by `procstat` (`priv_test` checks them, K165). (3)
casper.md test 9: `hccontrol read_bd_addr`, `read_connection_list`,
`read_local_version_information` and `l2control read_channel_list`
(the four ATT and SMP channels) answered while `bluetoothd` held the
adapter. (4) casper.md test 10: the keyboard switched off, its link
gone at 22:00:54; `btctl connect` to it from 22:01:00 waited; five
`btctl devices` during 15 s answered in under 0.01 s each and the owner
saw the mouse move smoothly; the keyboard switched on, the connect
answered `connected` at 22:01:32, with no new input device. (5a)
`btctl` as `nobody` (`chroot -u nobody -g nobody -G nobody /`, since
`doas` here runs commands as root only; a first try without `-G` kept
root's groups wheel and operator and is not counted): `devices`
listed both, `forget` answered `not-permitted`, nothing changed.
(5b) `btctl forget` the mouse at 22:04:11: gone from the list, its link
and `bthid0` gone within 3 s; moved and clicked for 15 s, nothing came
back. (5c) `btctl scan 20`, then `btctl pair <id> -y`: `no-device`, as
found devices end with their scan (`scan_ended()`, client.md section
4; K150 paired beside a second scan). With the mouse in pairing mode
again, `btctl scan 30` in the background found it within a second and
`btctl pair -y` answered `paired` at 22:08:33; `bthid0` with `hms1`, 8
buttons and wheel; the owner confirmed pointer, buttons, wheel and
keyboard. The owner noted that a device's pairing mode lasts longer
than a short scan and its address changes only when pairing mode is
started again, so a scan's ID is usually still good after the scan:
planned as E9. (5d) Left alone from 22:16; 3 minutes chosen first was
too short (K151 saw about 10 minutes, not read beforehand); up to 10
more: the link dropped at 22:25:51; one click, back on a new link in
about 2 s as the owner felt, still `bthid0` and `hms1`, the only
`created` for the mouse that of 22:08:34. (5e) `service bth onerestart`
at 22:31:09 (pid 3408 to 12270): both links kept and taken over, both
input devices made again, nothing paired again, the new process uid
27 in capability mode; the owner confirmed both working.
(5f) The owner used the laptop with both devices for 30 minutes, a
length chosen then, from 22:32:19 to 23:02:19: `daemon.log` has nothing
from `bluetoothd` after the restart's four lines, the kernel log
nothing after the two input devices attached, the same process
(12270) still served both, and the owner saw no fault. The milestone's
other boxes: every privileged action goes through `bluetoothd.casper`,
as capability mode leaves no other way (1); the adapted tests pass
(K225). No addresses recorded. The laptop stays on this `bluetoothd`.

#### K229. E9 written and tested (2026-12-26, Tested)
As D129. `daemon.c`: a found device gets `found_until` when its scan ends,
`DAEMON_FOUND_KEEP` (60) seconds on, and 0 again when a scan reports it;
`expired()` says it is gone once that time has come, unless it is being
paired; `by_id()` gives NULL for it, and `daemon_check()` frees it first
thing, as the rest of that function returns early when the adapter is
fine. A device re-found by its address after its time but before the
check takes it up again with its old ID, its address being the same
device's. `btctl`: `pair device [-y] [-t seconds]`; an ID, or a known
device's name or alias, as for the other commands; any other name is
scanned for (30 s, `-t` 1 to 600), with `PAIR_SETTLE_MS` 2000 after the
first match, refused with the IDs listed when two or more share it, and
paired while the scan runs; `no-device` for an ID says to scan again or
pair by name. The found list is `match_list_put()` in `match.c`: one entry
for each ID, a name taken from the first report that has one, an empty one
never replacing it. client.md section 4 and settings.md ("Pairing a
device") changed; settings.md says to forget a device before pairing it
again, as a known name names its old record and a device often takes a new
address in pairing mode, which `pair` by a known name does not handle.
Tests: `scanning` extended (pair at 59 s; a pairing past the minute; gone
at 61 s, looked up both before and after the check; re-found by a later
scan keeps its ID past the minute while scanned; freed by the check, so
found again it gets a new ID), new `found_kept_while_pairing`, and
`match_test`'s `found_list` and `found_list_grows`. Build, no warnings:
214 of 215, `drop` skipped, and `btctl` 5 of 5; the same under ASan and
UBSan, no reports. Ten breaks, each caught: the scan's end freeing at
once, devices kept for ever, pairing not protecting a device (caught only
by `found_kept_while_pairing`; a failed pairing's reply looks the same
either way), a re-found device's time not stopped, lookups not checking
the time, the check not freeing, the time ending a second late, the list
not keeping one entry for each ID, an empty name replacing one, and an
unknown signal replacing a known one. Three breaks first reported `passed`
from stale binaries, the source and the last build falling in the same
second; rerun a second apart. `btctl pair NAME`'s scan and the choice in
it are compiled only, for the laptop. `bluetoothd` `9c41576b644b950c`, `btctl` `9cffef5e7429167c`.

#### K230. E9 on the laptop: the plan (2026-12-26, Plan)
As D129, on the laptop. Only `bluetoothd` restarts; no kernel module
changes. (0) As the user: the running build (`b1346b1a`) saved to
`obj/prog-before-e9`, `71c0369` built into `obj/prog`, its hash checked
against K229's. As root: `service bth onerestart`; the owner checks both
devices. (a) The mouse forgotten; the owner puts it in pairing mode;
`btctl scan` for a length chosen then; after the scan has ended, within
the minute, `btctl pair <id> -y`; the owner checks the mouse. (b) The
mouse forgotten again; pairing mode; `btctl pair "KM BT5.0" -y`; the
owner checks the mouse. Risk: between a forget and its pairing the mouse
does not work; the keyboard is not touched. Way back: the saved build
copied back and `bth` restarted. No addresses recorded.

#### K231. E9 on the laptop: the results (2026-12-26, Tested)
As K230. (0) `b1346b1a` saved to `obj/prog-before-e9`; `obj/prog` built
from `71c0369`, `bluetoothd` `9c41576b`, as K229; `bth` restarted at
23:18:04 (pid 12270 became 34708), both devices back, both input devices
made again, nothing in the log but the start. (a) The mouse forgotten at
23:21:18, its link gone; in pairing mode; `btctl scan 15` from 23:21:44
to 23:21:59 found it once; `btctl pair <id> -y` at 23:22:02, after the
scan had ended, answered `paired` within a second (before E9 it gave
`no-device`, K228); input device made at 23:22:04; the owner confirmed
the mouse working. (b) Forgotten again at 23:22:51; in pairing mode;
`btctl pair "KM BT5.0" -y` at 23:23:07 scanned, saw the mouse at once,
waited its 2 s and answered `paired` at 23:23:11; input device made at
23:23:12; the owner confirmed it working. Seen, not from E9: `btctl`
prints a found device's name as broadcast, and one nearby device's name
held a byte the terminal could not show; a name with terminal control
codes would reach the terminal as it is, in `scan`, `pair` and `devices`,
as since `btctl scan` was written. No addresses recorded. The laptop
stays on this `bluetoothd`.

#### K232. K231 corrected: names reach clients cleaned (2026-12-27, Read)
K231 said a found device's name reaches the terminal "as it is". It does
not: `client.c` passes every name and alias it sends through
`client_clean_name()`, which replaces invalid UTF-8, C0, DEL and C1 with
U+FFFD, as client.md section 4 says; the byte the terminal could not show
was that U+FFFD. What is not cleaned the same way: `hid.c`'s
`make_name()` replaces only C0 and DEL with `?` before a name goes to
`/dev/bthid` and to the "bthid: created" log line, and the kernel copies
that name into `hw.name` unchecked (`bthid.c`, `bthid_attach()`), which
the drivers below `bthid` and evdev use; only the `bthid` description
goes through `bthid_printable()`. `dmesg` shows kernel messages through
`strvisx()` (`/usr/src/sbin/dmesg/dmesg.c`); the console does not.

#### K233. E10 written (2026-12-27, Tested without the kernel; the module compiled only)
As D131. `bthid.c`, `bthid_attach()`: `hw.name` now comes through
`bthid_printable()` (0x20 to 0x7e, anything else `?`), as the `bthid`
description already did. `hid.c`, `make_name()`: the same rule, in place
of replacing only C0 and DEL; the step that kept UTF-8 characters whole at
the cut is gone, as no byte above 0x7e is kept. `daemon_test`
`hid_names`: the 80-byte name now gives 79 bytes ending in `?`, and a new
name with ESC, BEL, DEL, C1 in UTF-8, the byte 0xff and an accent gives a
`?` for each byte. `bthid_fake`: new `test_names()` sends such a name
straight to `/dev/bthid` and checks the `bthid` description, the tree down
to `hms`, the evdev name, and that `hms`'s description begins with the
clean name and is all printable. bthid.md: the `name` key and section
7's logging. Two slips of mine, fixed before the build passed: `??!` in
the expected string is a C trigraph (a warning from `build-modules.sh`),
and `\xa9C` read as one hex escape (an error); both split. Userland
built with no warnings: 214 of 215, `drop` skipped; the same under ASan
and UBSan, no reports. One break, the old rule back in `make_name()`,
caught by both new checks. `tools/build-modules.sh` at this commit's
source: no warnings; of the modules only `bthid.ko` differs from
`obj/modules-before-e10` (the loaded `ccae5f2f`, saved there); the
kernel change and `test_names()` are compiled only, for the laptop.
`bthid.ko` `861e3fc912348188`, `bthid_fake` `b111aff9991ebb31`, `bluetoothd` `c839022355c830c0`.

#### K234. E10 on the laptop: the plan (2026-12-27, Planned)
Written down before it runs, as docs/testing.md asks. Only `bthid.ko` is
reloaded; nothing in `/boot` or `/etc` changes, and the running
`bluetoothd` (E9's build) stays as it is. (1) With the old module still
loaded (`ccae5f2f12576e0b`), `obj/tests/bthid_fake` is run as root: the
older checks should pass and `test_names` should fail. (2) `service bth
onestop`. (3) `kldunload bthid`, `kldload obj/modules/bthid.ko`
(`861e3fc912348188`, built from `fce290b`), checked with `kldstat`.
(4) `bthid_fake` again: everything should pass. (5) `service bth
onestart`; the owner checks both devices, and `dmesg` shows their names.
Way back: stop `bth`, unload, load `obj/modules-before-e10/bthid.ko`,
start `bth`. A crash is possible; everything is committed and pushed. No
addresses recorded.

#### K235. E10 on the laptop: the results (2026-12-27, Tested)
As K234. (1) With the old module, `bthid_fake` as root: 168 checks
passed, and the two new name checks failed as they should (`hms2:
<Bad\^[[31m\^G\^?...` in `dmesg`, which shows controls through
`strvisx()`). The gamepad check also failed once: `hgame.ko` was loaded but
did not attach; it passed in both later runs and has nothing to do with
names. (2) to (4) `bth` stopped, `bthid` unloaded and the new module
(`861e3fc912348188`) loaded, as `kldstat` showed. `bthid_fake` then
failed one check: a slip in the new test, not the kernel. `hms` adds
" Mouse" to a name that does not contain "mouse" (`hidbus_set_desc()`,
`sys/dev/hid/hidbus.c:526-531` in releng/15.1), and the test looked for
the name without it. The test's name now ends in "mouse", as the other
fake devices' names do; the module rebuilt byte-identical, the test
program is `cdf62e1911f21116`. Run again: 177 checks passed, none failed;
`bthid1: <Bad?[31m???????! mouse>` and `hms2:` the same, the input
device's name the same and all printable. (5) `bth` started; the mouse
came back at once, the keyboard after a key press, as `<KM BT5.0 Mouse>`
and `<Logi K580 Keyboard>` as before. The owner confirmed both working;
the log holds no warnings. The running `bluetoothd` is still E9's build:
E10's `hid.c` change is tested in `daemon_test` only. No addresses
recorded.

#### K236. Phase 2b audited against what exists (2026-12-27, Read)
Each box of docs/checklists.md's Phase 2b read against PROVENANCE.md and
the code; nothing run. Shown on the laptop: a keyboard paired with a
6-digit code (K160, which also answers D70's passkey bit order); a mouse
and a keyboard at once, each sleeping and waking on its own (K151, K160,
K210, K228). In part: reconnecting by kind and `btctl set reconnect`
(D40, E6a; shown only with input devices, never across a restart); one
device slow beside the mouse (K228 step 4; reading by a program needs the
`gatt-` requests); `bth` exists (D103) but only ever ran with `onestart`;
the IRK is received and saved but unused (K141: no resolving list);
`hogp.c` notices a Battery Service but never reads it; settings.md exists,
no manual pages (`MAN=` empty). Not built or not shown: releasing held
keys (D86), suspend and resume (K176: a resume is a USB detach and
attach, which E4b handles; never tried), the GATT cache (planned in
store.md, nothing writes it), a non-HID device through `btctl`, the
keyboard at the login prompt, a USB adapter pulled out (needs a second
one), client.md tests 8, 10 and 11. The kernel changes were also read for
compatibility with the base stack (roadmap 3.7, item 4): none removes or
changes an interface base uses; on hardware it was last shown in K94,
before A9; the check stays with Phase 3 step 4, by the owner's choice.

#### K237. F1 written (2026-12-27, Read; the script checked with `sh -n` only)
Looked up: devd.conf(5): "If two statements match the same event, only
the action of the statement with highest priority will be executed", so a
second rule for `ubt` attach cannot run after base's
(`/etc/devd/bluetooth.conf`, priority 100); it would replace it or never
run (D134). `rc.subr` (15.1, `/etc/rc.subr`): `required_modules` loads
each module after `start_precmd` with `load_kld`, which checks
`kldstat -q -m` first and stops the start if `kldload` fails
(`check_required_after()`, lines 2660-2683); `kldstat -m bthid` finds the
module, from `MODULE_VERSION(bthid, 1)`. The `quiet` prefix leaves a
disabled service's command silent and successful (lines 1331-1343).
Read, for roadmap 3.10's start after a restart: `le_reconnect_set()`
replaces the kernel's list in one step and takes over open links to
listed devices (`adopt()`), encrypting them; it does not turn
auto-connect off first, and leaves an unknown device's link alone (as
K141). No restart so far (K210, K228) showed a fault from this, so no code
changes. Written: `rc.d/bth` gains `required_modules="bthid"`, the
command `refresh` (runs `${bth_btctl} refresh` when `bth` runs, else
nothing) and `bth_btctl` (`/usr/local/bin/btctl` by default);
settings.md gains "Starting at boot": the switch both ways, the kernel to
choose, the paths, and the optional `devd` rule with its cost. Tried as
the user: `sh -n` passes; `onerefresh` does nothing, since the pid file is
root's. Not yet run as root or on the laptop.

#### K238. The install script (2026-12-27, Tried as the user: `-n` only)
`tools/install-bth.sh` installs from `obj/`: `bluetoothd` to
`/usr/local/sbin`, `btctl` to `/usr/local/bin`, `rc.d/bth` to
`/usr/local/etc/rc.d`, `bthid.ko` to `/boot/kernel.btupdate` (each
`PREFIX`, `KERNDIR`), `root:wheel`, mode 555; a file that is the same is
left alone; one that differs is first kept in `/var/backups/bth/`
(mode 700, the copies 400), replacing the copy from the time before;
`kldxref` runs when the module changed. Not kept beside the script:
`rc.subr`'s `find_local_scripts_new()` (line 2591) runs every executable
file with `# PROVIDE:` in a local `rc.d`, so a saved `bth` would start
too. It refuses without root unless `-n`, which prints the steps.
settings.md gains how to install and remove. `a4a1e8e` was built into
`obj/prog` with no warnings: `bluetoothd` `c839022355c830c0` (E10's, as
`obj/e10`), `btctl` `9cffef5e7429167c`; E9's `bluetoothd` kept in
`obj/prog-before-f1/`. The dry run: both programs new, the script
replacing `16214a5bb5e188ed` with `c2b47556f08e809e`, `bthid.ko`
(`861e3fc912348188`) new, then `kldxref`.

#### K239. F1 on the laptop: the plan (2026-12-27, Planned)
Each root step asked first. (1) `tools/install-bth.sh` as root, then
`sysrc -x bth_bluetoothd`, so `bth` uses `/usr/local`. (2) `service bth
onerestart`, then `service bth onerefresh`: the log shows "refresh"; the
owner checks both devices. Later, asked apart, since it ends the
session: (3) `sysrc bth_enable=YES`, a reboot into `kernel.btupdate`
chosen in the boot menu; `bth` started by itself, `bthid` loaded from
`/boot/kernel.btupdate`, both devices back, the keyboard typing at a text
login prompt. (4) Optional: the normal kernel, where `bth` stops at
"Unable to load kernel module bthid". Way back: `sysrc bth_enable=NO`,
`/var/backups/bth/bth` put back, the installed programs and
`/boot/kernel.btupdate/bthid.ko` removed with `kldxref`, and
`bth_bluetoothd` set to `obj/prog-before-f1/bluetoothd`. No addresses
recorded.

#### K240. F1 on the laptop, steps 1 and 2: the results (2026-12-27, Tested)
As K239. (1) At 09:54:29 `tools/install-bth.sh` as root installed the
four files as its dry run said; the old script is in
`/var/backups/bth/bth`; `sysrc -x bth_bluetoothd` left no `bth_` line but
none needed. (2) `service bth onerestart` at 09:54:34: `daemon(8)` runs
`/usr/local/sbin/bluetoothd` as `_bluetooth`, with `bluetoothd.casper`
and `system.syslog` as root; both devices reconnected by themselves
(09:54:35, 09:54:37), the keyboard this time without a key press.
`service bth onerefresh` answered and `daemon.log` shows `refresh
(adapters)` at 09:54:43. The owner confirmed both working. Next: step 3,
`bth_enable=YES` and a reboot into `kernel.btupdate`. No addresses
recorded.

#### K241. F1 on the laptop, step 3: the results (2026-12-27, Tested)
As K239. `bth_enable=YES` (with `hcsecd` and `bthidd` off), a reboot,
`kernel.btupdate` chosen in the boot menu: `kern.bootfile` is
`/boot/kernel.btupdate/kernel`. `bth` started by itself: `daemon(8)` at
09:56:54 runs `/usr/local/sbin/bluetoothd ubt0` as `_bluetooth`, "started
on ubt0" in `daemon.log`, and `/var/run/bth.pid` exists. `bthid.ko` was
loaded from `/boot/kernel.btupdate`; neither `loader.conf` nor `rc.conf`
names it, so `required_modules` loaded it. Both devices came back by
themselves: the keyboard at 09:57:06 (`hkbd2: <Logi K580 Keyboard>`),
the mouse at 09:57:33 (`hms1: <KM BT5.0 Mouse>`). The owner reports the
keyboard connected at the text login prompt during boot and the mouse
working at the graphical login. No warnings from `bluetoothd`; the
kernel's other warnings in the log are the laptop's ACPI ones, as before.
Not yet done: settings.md followed word for word, and the optional step 4
(the normal kernel). No addresses recorded.

#### K242. F1: the keyboard typed; settings.md "Starting at boot" checked (2026-12-27, Tested)
Adds to K241: the owner typed with the Bluetooth keyboard at a text
console's login prompt after the boot. settings.md's "Starting at boot"
was read against `rc.d/bth`, `tools/install-bth.sh` and the 15.1 files.
Corrected: (1) it said `bluetooth_enable="YES"` stays either way, but
nothing reads it: `/etc/rc.d/bluetooth` (S1a,
`libexec/rc/rc.d/bluetooth`) has `rcvar=` empty and the keyword
`nostart`, `devd` runs it for each adapter (`/etc/devd/bluetooth.conf`),
and `/etc/defaults/rc.conf` has no such variable. (2) It said "from a
built copy" without saying how to build: it now gives
`tools/build-modules.sh` and a `make` for `bluetoothd` and `btctl` with
`MAKEOBJDIRPREFIX` under `obj/prog`. That command, run as the user into
a scratch folder, built both byte-identical to those installed
(`c839022355c830c0`, `9cffef5e7429167c`); it prints the old message
about `newvers.sh`, which is harmless. (3) Removing now also clears
`bth_bluetoothd` and `bth_btctl` and mentions `/var/backups/bth`.
"To use this one" was run word for word as root at 10:05: `sysrc`
changed nothing (NO, NO, YES already), `service hcsecd onestop` and
`service bthidd onestop` answered "not running?", `service bth start`
answered "already running? (pid=5615)", and `bluetoothd` kept running.
The rest is read only: the message on the normal kernel is rc.subr's
"Unable to load kernel module bthid" (`/etc/rc.subr:2450`), still to be
seen in step 4; "To go back", removing, and the optional `devd` rule are
not run. No addresses recorded.

#### K243. F1 on the laptop, step 4: the plan (2026-12-27, Planned)
As K239 (4), chosen by the owner. Written down before the reboot,
everything committed and pushed. `bth_enable=YES` stays. The owner
restarts and lets the normal kernel start by itself (docs/testing.md).
`bthid.ko` is in neither `/boot/kernel` nor `/boot/modules`. Expected:
`kern.bootfile` is `/boot/kernel/kernel`; `bth` does not start, and
`/var/log/messages` holds rc.subr's `warn()` line "Unable to load kernel
module bthid", sent through `logger` (`/etc/rc.subr`); no `bluetoothd`;
the rest of the boot is normal. No `ubt0` either, since only
`kernel.btupdate`'s `ng_ubt` has the AX201 fix, so no Bluetooth devices.
The way back is another restart with `kernel.btupdate` chosen in the boot
menu. Nothing is changed in `/boot` or `/etc`.

#### K244. F1 on the laptop, step 4: the results (2026-12-27, Tested; one surprise)
The owner restarted at 10:07; the normal kernel started by itself at
10:08 (`kern.bootfile` `/boot/kernel/kernel`). As K243 expected,
`/var/log/messages` holds, from `root` through `logger`,
"/etc/rc: WARNING: Unable to load kernel module bthid", followed by
"/etc/rc: WARNING: failed precmd routine for bth", which rc.subr adds
when a `precmd` fails (not foreseen in K243, but its own doing). No
`bluetoothd`; `bth_enable` is still `YES`. The boot is otherwise as
the one before it: the same warnings in the kernel message buffer,
104 then 106, the difference being those two lines.

Not as expected: `ubt0` attached (`8087:0026`), and `ng_ubt.ko` is
loaded from `/boot/kernel`, whose SHA-256 still begins
`75ba994d1ddb4eed`, the stock module (K174). K174's "the normal kernel
shows no `ubt0`" was read from the source, never seen. The stock
`ubt_intel_probe()` (`releng/15.1`, `ng_ubt_intel.c` lines 240 to 251)
attaches an 8260-family device only when Intel Read Version reports
`fw_variant` 0x23, operational firmware; the code's own comment (lines
33 to 37) says that firmware is loaded by `iwmbtfw`. The owner's view:
it is left over from earlier, since this was a warm restart from
`kernel.btupdate`, after a day of `fbsd-ble` and our stack, and the
adapter keeps its firmware while the power stays on. Not checked: a
start from power off would show whether the stock driver refuses it
then. No HCI command was sent to the adapter.

The `ng_hci` debug lines at the top of `dmesg` are from earlier boots,
before the first `---<<BOOT>>---` in the buffer, not from this one.
Read only; nothing changed. No addresses recorded.

#### K245. A wrong phrase in K244 (2026-12-27)
K244's "after a day of `fbsd-ble`" is wrong: `fbsd-ble` was uninstalled
on 2026-12-25 (K174). The boot before was `kernel.btupdate`, whose
`ng_ubt.ko` is `fbsd-ble`'s build with the AX201 fix (`f2d8852b7c7598a2`,
K174, K195), and our stack ran on it. The rest of K244 stands. Step 4 of
K239 is done, as the owner judged.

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

#### K247. F2 on the laptop: the plan (2026-12-27, Planned)
As D137, part 3; K246 found nothing to fix first. Written down,
committed and pushed before anything starts; the owner is at the
laptop. Each root step is asked first. Nothing in `/boot` or `/etc`
changes. No addresses recorded.

(0) The laptop is on the normal kernel since K244. The owner restarts and
chooses `kernel.btupdate` in the boot menu (D50); this ends the session.
Checked afterwards: `kern.bootfile`, `bluetoothd` running under `bth`,
both devices working.

Before each suspend, read as the user: `date`, `kern.boottime`,
`bluetoothd`'s pid, the input devices under each `bthid` (`devinfo`),
the end of `daemon.log`. The suspend: `acpiconf -s 3` as root; the owner
wakes it with the power button and says whether the keyboard types and
the mouse moves. After it, the same readings, and from
`/var/log/messages` and `daemon.log` since the suspend: rc.resume's
"resumed at" line, `ubt0` leaving and returning (with `iwmbtfw` if the
firmware had to be loaded again, `/etc/devd/iwmbtfw.conf`), what
`bluetoothd` logged, and when each device came back.

Expected (K176, K246): `ubt0` leaves and returns; `bluetoothd` keeps its
pid and logs either "set up again; attaching again" or "has gone",
then "is back"; both devices come back without pairing again; the
same `hkbd` and `hms` units under the same `bthid` (O2); no warnings
from `bluetoothd`. `kern.boottime` moving forward by about the time asleep
means `CLOCK_MONOTONIC` did not count it (K246 (2)); unmoved, it did.

(1) Both devices connected; one suspend. (2) The owner switches the
mouse off before the suspend: after waking the keyboard returns and the
mouse shows not connected; switched on, it comes back with the same
`hms` unit. (3) Several suspends in a row, the number chosen just
before, the owner checking both devices after each. The results are
written down after each step; anything unexpected stops the test there.

If it does not wake: hold the power button. The next boot is the normal
kernel, where `bth` stops harmlessly (K244); `kernel.btupdate` is chosen
again from the boot menu.

#### K248. F2 on the laptop, step 1: the results (2026-12-27, Tested; a kernel fault, Read)
Step (0) of K247: the owner restarted at 10:24 onto `kernel.btupdate`
(`kern.bootfile` `/boot/kernel.btupdate/kernel`); `bluetoothd` started on
`ubt0` at 10:25:25 under `bth`. Both devices connected when woken
(10:26:48 the mouse, "KM BT5.0", `bthid0`; 10:26:54 the keyboard, "Logi
K580 Keyboard", `bthid1`); the owner said the keyboard typed and the
mouse moved.

Before the suspend, 10:27:00: `kern.boottime` 1798329296.375558;
`bluetoothd` pid 5604; under `bthid0`, `hidbus4` with `hms1`, `hkbd2`,
`hcons1`, `hsctrl0`; under `bthid1`, `hidbus5` with `hkbd3`, `hcons2`,
`hsctrl1`; `daemon.log` held only "started on ubt0" and the two
"bthid: created" lines.

Step (1). `acpiconf -s 3` at 10:27:54 (rc.suspend's "suspend at
10:27:54"); the owner woke it with the power button; rc.resume's
"resumed at 10:28:15". At 10:28:15 the USB bus detached `ubt0` and
the laptop's other USB devices, and attached them again; `ubt0` at
10:28:17, `ubt0hci` up by 10:28:29 (three `ng_hci_drv_rcvdata` "could
not forward HCI ACL data packet" lines, state 0x1 then 0x5, before
`bluetoothd` had attached). No `iwmbtfw` lines: the adapter kept its
firmware. `bluetoothd` kept pid 5604 and logged, at 10:28:15, "le:
device 2: ATT send failed: Broken pipe" and the same for device 1, and
then nothing: no "set up again" or "has gone", no "is back", up to
10:31. It sat in `kqread` with 0.04 s of CPU time in all. Neither device
worked, the owner said. The input devices stayed under the same
`bthid`s. `kern.boottime` after waking: 1798329306.194079, 9.82 s later,
across about 21 s asleep by the log; this settles neither way K246 (2)'s
question, and `ntpd` was restarted at 10:28:29. As K247 says, the test
stopped here.

The cause, read in S1a: the 5-second check (`daemon.c:709`) is a
periodic `EVFILT_TIMER`, and the kernel parks one that expires while its
process is stopped. In `filt_timerexpire_l()` (`kern_event.c:869` to
881), if `P_SHOULDSTOP(p)`, the timer goes on `p->p_kqtim_stop` and its
callout is not set again; only `kqtimer_proc_continue()` sets it again,
called from `tdsendsignal()` for `SIGCONT` (`kern_sig.c:2577`) and from
`ptrace` (`sys_process.c:883`). `stop_all_proc()` stops each process
with `thread_single(p, SINGLE_ALLPROC)` (`kern_proc.c:3589`), which
sets `P_STOPPED_SINGLE`, part of `P_STOPPED` and so of `P_SHOULDSTOP`
(`sys/proc.h:852`, 853); `resume_all_proc()` ends it with
`thread_single_end()` (3628) and never calls `kqtimer_proc_continue()`.
So a check falling due between the two, here very likely while the USB
devices were resuming, stops the timer until `bluetoothd` is sent
`SIGCONT`. K246 (1) and (2) missed this: K31's `stop_all_proc()` was
read, but not what it does to timers. The one-shot timer in `le.c:319`
is not parked: `filt_timerexpire_l()` activates an `EV_ONESHOT` timer
before the stopped check (`kern_event.c:843`).

S1 already has the fix: commit `d36369e0f0f5`, "kern: restart process
timers in resume_all_proc()", 2026-12-15, by Roger Pau Monné, reviewed
by kib, PR 301530, "MFC after: 1 week", an ancestor of S1's commit. It
calls `itimer_proc_continue()` and `kqtimer_proc_continue()` in
`resume_all_proc()` (`kern_proc.c:3629` to 3635 in S1). Its message
names the same fault, seen with `ntpd` after a Xen migration. It is not
in S1a; 15.1 users have the fault until it is merged and released.

Confirmed, on the owner's word, at 10:31:09: `kill -CONT 5604` as root.
`bluetoothd` logged at once "ubt0 was set up again; attaching again"
and "ubt0 is back", the parked check being overdue; the same pid, the
same input devices under the same `bthid`s; the owner said both devices
worked again. No addresses recorded.

#### K249. The workaround in `/etc/rc.resume` (2026-12-27, Read; checked with `diff` and `sh -n` only)
As D138, at 10:37, as root with the owner's permission: one line added to
`/etc/rc.resume`, after its `logger` line, "/bin/pkill -CONT -x
bluetoothd", with a comment naming 15.1, PR 301530 and its removal on
16. Owner, group and mode unchanged (`root`, `wheel`, 755); the original
kept outside the repository. `pkill -x bluetoothd` matches the daemon and
its two `bluetoothd.casper` processes, which share the name; to a
running process `SIGCONT` only restarts parked timers (K248). `devd`
runs `rc.resume` on waking (`/etc/devd.conf` line 98), after
`resume_all_proc()`, so no timer can be parked again after it. Checked
by `diff` and `sh -n`; not yet run by a resume.

#### K250. F2 on the laptop, step 1 again: the results (2026-12-27, Tested)
With K249's line in `/etc/rc.resume`. Before, 10:38:12: `kern.boottime`
1798329305.364037 (0.83 s earlier than at 10:31, probably `ntpd`);
`bluetoothd` pid 5604; the same input devices under each `bthid` as in
K248; the owner said both devices worked.

`acpiconf -s 3` at 10:38:35; woken by the power button; "resumed at
10:39:00". At 10:39:00 `ubt0` detached and `bluetoothd` logged the two
"ATT send failed: Broken pipe" lines of K248. 10:39:02, "ubt0 has gone;
waiting for it", and `ubt0` attached again in the same second; no
`iwmbtfw` lines. 10:39:14, the three `ng_hci_drv_rcvdata` lines of K248
(state 0x1, then 0x5): `ubt0hci` was there, 12 s after the attach, as in
K248 (10:28:17 to 10:28:29); that time is `rc.d/bluetooth`'s, not
measured further. 10:39:17, "ubt0 is back", at the next check. After:
pid 5604, the same `hidbus` and input devices under the same `bthid`s
(O2), no other lines from `bluetoothd`; `kern.boottime`
1798329323.225844, 17.86 s later, across about 25 s asleep by the log.
The owner said both devices worked again, without pairing, and took
"over 10 seconds" to come back.

Not shown: that the line was needed this time. `rc.resume` does not log
the `pkill`, and the check may not have fallen due while processes were
stopped. A suspend after which `bluetoothd` logs neither "has gone" nor
"set up again" would show the line failing.

From "resumed at" to "is back", 17 s: 2 s until `ubt0` returned, 12 s
until its graph was ready, 3 s until the check. Only the last is
`bluetoothd`'s, at most 5 s (D107); settings.md's optional `devd` rule
(D134) would remove it, not the rest. No addresses recorded.

#### K251. F2 on the laptop, step 2: the results (2026-12-27, Tested)
The owner switched the mouse off. Before, 10:41:32: `kern.boottime`
1798329322.279163; pid 5604; `btctl devices`, run as the user, showed
"KM BT5.0" "paired" and "Logi K580 Keyboard" "paired, connected"; the
mouse's `bthid0` kept `hms1`, `hkbd2`, `hcons1`, `hsctrl0` while it was
off (O2), `bthid1` its devices as in K248.

`acpiconf -s 3` at 10:41:48; "suspend at 10:41:49", "resumed at
10:42:07". 10:42:07, `ubt0` detached; one "le: device 2: ATT send
failed: Broken pipe", the keyboard's only, the mouse having no link.
10:42:09 `ubt0` attached; 10:42:11 "ubt0 has gone; waiting for it";
10:42:21 one `ng_hci_drv_rcvdata` line (state 0x1), 12 s after the
attach, as in K250; 10:42:26 "ubt0 is back", 19 s after "resumed at".
`kern.boottime` after: 1798329332.153659, 9.87 s later, across about
18 s asleep. The owner switched the mouse on after waking; at 10:42:40
`btctl devices` showed both "paired, connected"; pid 5604, the same
input devices under the same `bthid`s, `hms1` among them. The owner
said both worked, without pairing. Not seen: the mouse shown not
connected after waking, as K247 expected, since it was switched on
before the readings; it was so shown before the suspend.

The 12 s in `rc.d/bluetooth` left for now, by the owner; noted in
docs/tasks.md, section 7. No addresses recorded.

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

#### K253. F3a, part 2: the code and its tests (2026-12-27, Tested; part of it Read)
Read, adding to K252 (4): `hid_set_data()` (`data.c:82` to 118) runs its
loop to `end = (hpos + hsize) / 8 - offs` inclusive, so for a field that
ends on a byte boundary it reads and writes back the byte after the
field, past the report if the field is its last; and for a byte-aligned
32-bit field `end` is 4 and `mask >> (i*8)` shifts a 32-bit value by 32,
undefined in C, which on amd64 shifts by 0 and clears that next byte.
`hid_get_data()` reads the same extra byte (66, 67). So the new code
uses `libusbhid` only to parse, and sets bits itself.

`bluetoothd/hid_release.c` and `.h`, new. `hid_release_check()` refuses
a map (D141): with a Report Count above 255 anywhere, found by walking
the items as `parse.c` reads them (268 to 309, including its reading of
a long item's size as two bytes); with more than 63 report IDs; with a
Report ID above 255; with an input field before the first Report ID
when IDs are used; with an input item of negative size or count, of
more than 8192 bits, or a non-constant one over 32 bits. It lists the
input report IDs. `hid_release_report()` copies the last report and,
for each non-constant input field of its ID that the report reaches:
arrays, relative values and one-bit values to 0; a value with a null
state to its logical maximum plus one, or else its minimum minus one,
if it fits the field, signed as `hid_get_data()` takes it (`data.c:74`),
otherwise unchanged; any other absolute value unchanged; bits least
significant first, the order of `data.c:63` to 70. It says whether the
result differs from the last, so that a report holding nothing is not
written (bthid.md section 6). `hid_start_parse()`'s unchecked
`malloc()` (K252 (2)) cannot be checked from outside; it is a crash only
when memory runs out.

`hid.c`: each instance checks its map when made, logs once "held keys
will not be released" if refused, and keeps the last input report of
each input report ID; `hid_link_down()` writes the release reports of a
READY instance whose link is up, then sets the link down. Both
Makefiles add `hid_release.c` and `usbhid`.

Tests: `hid_release_test`, new, 9 cases: a mouse with padding, a
keyboard with report ID 1 (modifiers, a constant byte kept, a key
array), a gamepad (hat to 8, the stick kept, bthid.md test 8), null
states (1 to 8; 0 to 15, none free; signed -7 to 7, to -8), two report
IDs, a short report, the refusals (Report Count 256 refused and 255
taken; sizes 33 and -1; ID 256; a mixed map; 63 IDs taken, 64 refused),
a long item, and 20,000 rounds of random and damaged maps and reports
with a guard byte after each report. `daemon_test`, 2 new cases: the
release reports waiting in the fake `/dev/bthid` when the link is set
down, one for each report ID that held something, none on the next drop;
and a refused map, whose device works and gets nothing on a drop. Built
as K156, no warnings: `kyua test` 225 of 226, `sandbox_test:drop`
skipped as before (needs root). The same under ASan and UBSan as K161,
46 compile commands with the flags, `obj/san`: 225 of 226, no sanitizer
report. `bluetoothd` SHA-256 begins `e3d4aefac4fcd385`. Not run on the
laptop; the owner's devices' Report Maps are not yet in the tests.

#### K254. F3a, part 3: the owner's Report Maps (2026-12-27, Tested)
As root with the owner's permission: `kldload hidraw` (the stock module
of `kernel.btupdate`); `hidraw4` and `hidraw5` had `hidbus4` and
`hidbus5` as parents, under `bthid0` and `bthid1`; a scratch program
outside the repository read each map with `HIDIOCGRDESCSIZE` and
`HIDIOCGRDESC` (`sys/dev/hid/hidraw.h:87`, 88; `hidraw.c:824` to 845);
`kldunload hidraw`; the input devices unchanged. "KM BT5.0", 189 bytes:
report ID 1 a mouse (8 buttons, X and Y of 16 bits, -2047 to 2047,
relative, a wheel and a Consumer pan, relative), 2 a keyboard (with a
constant byte and LED output), 3 a 16-bit consumer key array, 4 three
system keys and 5 bits of padding; as T1. Logitech K580, 141 bytes:
report ID 1 a keyboard without a constant byte, 3 two 16-bit consumer
keys and 4 a 2-bit system key, both arrays with flags 0x60 (Null State
and No Preferred, `hid.h:190`, 191), and 0x11, usage page 0xFF43, a
19-byte input array and a 19-byte output array. No addresses or keys.

Both maps added to `hid_release_test` as `KM_MOUSE` and `K580`, with a
case each, and to its random rounds. Every report ID of each is let go
and padding kept; the K580's vendor report, being an array, is set to 0.
Built as K156, no warnings; `hid_release_test` 11 of 11.

#### K255. F3a, part 4: vendor pages left alone (2026-12-27, Tested)
As D142. `hid_release_report()` skips a field whose usage page, from its
usage's top 16 bits (`parse.c:435`) or, without a usage, the current
page, is 0xFF00 or above. FreeBSD's source names pages from 0xFF00
"Vendor Defined": `HUP_VENDOR_00` 0xff00 and `HUP_VENDOR_01` 0xff01
(`sys/dev/hid/hid.h:62`, 63), and descriptors in `ps4dshock.c` (lines
102, 428, 437 and 445: 0xFF00, 0xFF02, 0xFF05, 0xFF80). That every page
up to 0xFFFF is the vendor's is not stated there: Judgement, the
USB-IF's documents not being used (D140). bthid.md section 6's table
gains the row. The K580 case now expects nothing written for report
0x11. Built as K156, no warnings: `kyua test` 227 of 228,
`sandbox_test:drop` skipped; under ASan and UBSan as K161, the same, no
sanitizer report. `bluetoothd` SHA-256 begins `856b636ac5a527b6`.

#### K256. F3a on the laptop: the plan (2026-12-27, Plan)
Written down, committed and pushed before anything starts; the owner is
at the laptop, on `kernel.btupdate` with both devices connected. Each
root step is asked first. No addresses recorded.

Built with settings.md's command for `bluetoothd` and `btctl`, as the
user, from `8731ea6`: `bluetoothd` SHA-256 begins `dc17827e3375ccab`,
`btctl` unchanged (`9cffef5e7429167c`). settings.md's relative
`-m ../freebsd-src-15.1/share/mk` failed here with `make -C`, which
changes directory first ("cannot open .../share/mk/sys.mk"); an absolute
path worked. Not yet corrected in settings.md.

(0) As root: `tools/install-bth.sh`, which replaces only `bluetoothd`
and keeps the old one in `/var/backups/bth/`; then `service bth
restart`. Checked: `bluetoothd` running under `bth`, both devices back,
and no "held keys will not be released" in `daemon.log`. (1) The owner
holds a letter key in a text field and, still holding it, switches the
K580 off: the key must stop repeating once the link has dropped; the
time it takes is noted. Switched on, it types. (2) The owner holds the
left mouse button in a drag, such as selecting text, and switches the
mouse off while holding it: the drag must end. Switched on, it moves.
Anything unexpected stops the test there. Way back: the copy in
`/var/backups/bth/bluetoothd` installed again and `bth` restarted.

#### K257. F3a on the laptop: the results (2026-12-27, Tested)
As K256. (0) As root with the owner's permission, `tools/install-bth.sh`
replaced only `bluetoothd` (now `dc17827e3375ccab`, the old copy in
`/var/backups/bth/`) and `service bth restart` stopped pid 5604 and
started 26680 at 11:35:20. The keyboard was back at 11:35:23 (`bthid0`:
`hkbd2`, `hcons1`, `hsctrl0`), the mouse once moved at 11:35:51
(`bthid1`: `hms1`, `hkbd3`, `hcons2`, `hsctrl1`), and `daemon.log` held
no "held keys will not be released": both Report Maps passed the check,
as in K254. The owner said both worked.

(1) The owner held a letter key in a text field and switched the K580
off while holding it: the key stopped repeating "about 2 seconds" later,
by the owner; `btctl devices` then showed it "paired", not connected,
and its input devices stayed. Switched on, it typed. (2) The owner held
the left mouse button in a drag and switched the mouse off: the drag
ended "about 2 seconds" later. Switched on, it moved. `bluetoothd`
logged nothing in either step: drops are not logged at this level.

The 2 seconds are taken to be the time until the link dropped, which
was not measured. Not tried: the same with the `bluetoothd` from before,
so that a key kept repeating without F3a rests on D86's reading, not on
a test here. No addresses recorded.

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

#### K259. F3b, part 2: the code and its tests (2026-12-27, Tested with the fake engine)
As D144, with K258's correction that `keyboard-without-code` goes by a
`show-code` question during the pairing, not by the key's flag.
`hid_abilities.c` (new) reads each top-level Application collection
with `libusbhid` (a collection item is returned whatever kinds are
asked for, its level counted and the last usage its own: `parse.c:344`
to 350). An Application collection is type 1 (`usr.bin/usbhidctl/usbhid.c:227`;
`sys/dev/hid/hid.c:929` tests it the same way); usage pages and usages
are `sys/dev/hid/hid.h`'s. `daemon.c`: the union over a device's
services is saved in `abilities` and told in a `device` event when it
differs from what was saved, with `abilities-changed` only when a saved,
non-empty set gains a word; `save_paired()` saves the advertised kind,
from the word `client.c` already used (now `daemon_kind_word()`); a
`show-code` question marks the pairing, and a pairing of a device saved
as `keyboard` without one is replied to with `keyboard-without-code`.
`client.c`: `abilities` as a list of strings in device lists and
`device` events, left out when empty, since libnv refuses an empty list
(`nvpair_create_string_array()`, `sys/contrib/libnv/bsd_nvpair.c:1392`),
and not in `found` events; the two new warnings. `btctl devices` shows
`[abilities]`; `btctl pair` prints the warning. client.md sections 6
and 7 reworded.

Found under AddressSanitizer: `daemon_test:any_order` sends services
whose `map_len` exceeds the map's 512 bytes, which `hid.c:339` refuses
but the first version passed to `hid_abilities()`; the same check is now
made first. Tests: `hid_release_test:abilities` (hand-built maps, the
owner's two maps from K254, the text both ways and cut short);
`daemon_test:hid_abilities` (first time, the same, one lost, one gained,
a mouse's map, a vendor map) and `daemon_test:pair_kind` (keyboard with
and without a code, mouse, nothing advertised, a non-HID Appearance);
`client_test:devices` and `client_test:pair_warnings` for the encoding.
231 of 232 pass, plain and under ASan and UBSan with no reports,
`sandbox_test:drop` skipped as always. `btctl` only compiled.

#### K260. F3b on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K259's build (`tools/install-bth.sh -n`
lists `bluetoothd` and `btctl`; `rc.d/bth` and `bthid.ko` unchanged).
Each root step asked first. (0) Install, restart `bth`, both devices
woken. (1) `btctl devices`: the mouse shows
`[pointer,keyboard,system-keys,consumer-keys]`, the K580
`[keyboard,system-keys,consumer-keys]`; no warning in `daemon.log`. Both
still show kind `unknown`: they were paired before K259, and the kind is
saved only at pairing. (2) The owner chose to pair the K580 again:
`btctl forget`, then `btctl pair`, typing the code shown. Expected: no
`keyboard-without-code`, and its kind `keyboard` if it advertises that
Appearance; then a restart of `bth`, after which kind and abilities are
still shown. Its record in `/var/db/bluetooth` is rewritten and it gets
a new `bthid`.

#### K261. F3b on the laptop: the results (2026-12-27, Tested)
As K260. (0) As root, `tools/install-bth.sh` installed `bluetoothd`
(`d625f09a0208a6a5`) and `btctl` (`5eef29d335a412eb`), and `bth` was
restarted at 12:00:35; the K580 reconnected at 12:00:38 and the mouse,
once moved, at 12:00:55. (1) `btctl devices`: the mouse
`[pointer,keyboard,system-keys,consumer-keys]`, the K580
`[keyboard,system-keys,consumer-keys]`, as K254's Report Maps give; both
kind `unknown`; no warning in `daemon.log`. (2) `btctl forget` removed
the K580; in pairing mode, `btctl pair "Logi K580 Keyboard"` found it
advertising kind `keyboard`, showed a code, which the owner typed on it,
and printed `paired` at 12:02:29 with no `keyboard-without-code`; its
new `bthid` was created at 12:02:30, it typed, and `btctl devices`
showed it as `keyboard` with its abilities. `bth` restarted again at
12:03:00: both reconnected by themselves within 3 s, with no warnings,
the K580 still `keyboard` and both with their abilities; the owner said
both worked. Not seen on hardware: `keyboard-without-code` given, and
`abilities-changed`, which neither device can cause; those rest on K259's
tests. The mouse, not paired again, stays `unknown`.

#### K262. settings.md's build command fixed (2026-12-27, Tested)
K256 found that the relative `-m ../freebsd-src-15.1/share/mk` fails
with `make -C`, which changes directory before reading it. settings.md
now gives `-m $PWD/../freebsd-src-15.1/share/mk`, with a line saying
why. Run exactly as written, from the repository, it built `bluetoothd`
and `btctl` without error, and `tools/install-bth.sh -n` then reported
everything "already installed", so the binaries match K261's.

#### K263. F4a: the code and its test (2026-12-27, Tested with the fake engine)
As D146. The engine sends `ENGINE_CONNECTED` at a link's LE Connection
Complete (`linked()`, `le.c:696`), `ENGINE_SECURED` once it is encrypted
(`secured()`, `le.c:681`), which starts HOGP, and `ENGINE_HID_READY` when
HOGP has read every service (`h_ready()`, `le.c:1286`). `daemon.c` notes
the time of the first two on a millisecond `CLOCK_MONOTONIC` clock and,
at the third, for a saved, secured device whose setup succeeded, logs
once for each link at `info`: "<device ID>: usable N ms after its link
came up: encrypted in N ms, HID services read in N ms". The device ID,
not its name, which comes from the device. Not timed: the device waking,
and its link being made. Test `daemon_test:ready_time`, on a test clock,
with the log captured: the line's three numbers, a second link timed
afresh with a repeated `ENGINE_SECURED` counting once, and a failed setup
not timed. 232 of 233 pass, plain and under ASan and UBSan with no
reports, `sandbox_test:drop` skipped as always.

#### K264. F4a on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K263's build (`tools/install-bth.sh -n`:
only `bluetoothd` changes). Each root step asked first. (0) Install and
restart `bth`: one reading for each device as it reconnects. (1) Each
device switched off, then on after a few seconds, and woken with a key or
a click, three times each, the number chosen by the owner. The times are
read from `daemon.log`.

#### K265. F4a on the laptop: the results (2026-12-27, Tested)
As K264. (0) As root, `tools/install-bth.sh` installed `bluetoothd`
(`5f2ac46495e8e27e`) and `bth` was restarted at 12:13:32. Both links
stayed up across the restart, already encrypted, and were taken over as
they were (`le.c:700`), so encryption shows 0 ms and the readings are
HID discovery alone: the mouse 841 ms, the K580 2095 ms. (1) Each device
switched off and on three times, 12:16:12 to 12:17:15. Mouse: usable
after 1520, 1274 and 1295 ms; encrypted in 300, 292 and 317 ms; HID
services read in 1220, 982 and 978 ms. K580: usable after 2432, 2418 and
2418 ms; encrypted in 321, 327 and 325 ms; HID services read in 2111,
2091 and 2093 ms. So reading the HID services is 75 to 87 percent of the
time from link to usable. Not measured: the time from switching on to
the link, and why the K580 takes twice as long as the mouse.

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

#### K267. F4b, part 1: the cache in `hogp.c` (2026-12-27, Tested with the simulated device)
As D147. `gatt.c`: `gatt_read_uuid()`, Read Using Characteristic UUID
(Core Vol 3 Part G 4.8.2: a Read By Type Request over the range; the
first pair of the response, Part F 3.4.4.2, Table 3.16 and 3.17), for
the Database Hash, which Part G 7.3 says to read only that way; and
`gatt_forget()`, which drops a subscription writing nothing, since after
Service Changed the old handles may mean something else (Part G 2.5.2).
`hogp.c`: also discovers the GATT service (0x1801, Assigned Numbers), its
Service Changed (0x2A05) with its CCC, and the Database Hash (0x2B2A),
which it reads; turns on Service Changed indications, a refusal not
ending setup. A Service Changed indication makes it forget what it
found and discover the device again, at once after setup or at the end
of the current phase during it, then call `ready()` again.
`hogp_cache()` writes, after a discovery, the hash, the Service Changed
handles, the PnP ID, each HID service's HID Information and Report Map,
and each usable report's handles, ID and type, in our own versioned
format with FNV-1 of the rest at its end (`sys/fnv_hash.h`, public
domain, Peter Wemm). `hogp_start_cached()` refuses anything that is not
one whole cache, leaving nothing behind; otherwise it reads the hash if
there was one, discovers instead if it differs, and turns on every
Input Report's notifications as D147 says. Tests: `gatt_test:read_uuid`
(found, not found, bad ranges, malformed responses), `gatt_test:forget`;
`hogp_test:cache_used` (5 requests, all writes, and reports as from a
discovered device), `cache_hash` (6 requests with the same hash; a
different one discovered, its new cache then used), `service_changed`
(after setup, and during a start from the cache), `cache_damaged` (cut
at every length, every byte changed, 2000 random caches; refused, the
device can still be discovered; no cache before setup or into a buffer
too small). The tests' simulated device first had to answer what
`hogp_free()` sent before the next connection began. 238 of 239 pass,
plain and under ASan and UBSan with no reports. Not yet used by the
engine or the daemon.

#### K268. F4b, part 2: the cache in the engine (2026-12-27, Tested with the simulated device)
As D147. The cache does not travel in events, which are copied whole
into the engine's queue: `le.c` keeps one cache for each paired device
(at most `HCI_RECONNECT_MAX`), `le_cache_set()` gives or takes one, and
`ENGINE_CACHE` says one changed, the daemon then fetching it with
`le_cache_get()` (engine.md section 4 reworded). At "secured", a paired
device's cache is used if `hogp_start_cached()` accepts it; one it
refuses is dropped and told. After a setup that worked, a discovery's
cache is kept and told; a setup from a cache the daemon gave, not yet
checked in this run of the engine, is checked by `hogp_verify()` (new in
`hogp.c`): every Report Map and Report Reference read again and compared
(store.md section 5, K54), a difference making HOGP discover the device
again and call `ready()` again. The engine is made anew each time the
adapter attaches, so the check also follows each resume. For the check
the cache also holds each Report Map's and Report Reference's handle;
nothing had been saved in the format before. Unpaired devices get no
cache (D146). Tests: `hogp_test:cache_verify` (unchanged; another map;
another Report ID; not after a discovery, nor twice at once);
`le_test:hid_cache` (made and told after discovery; next connection 5
requests, all writes; a cache given by the daemon checked once with
reads, then trusted; one that is not a cache dropped, told, discovered,
made again the same; taken away; bad arguments) and
`le_test:hid_cache_unpaired`. `le_test`'s event helpers pass over
`ENGINE_CACHE` unless asked for it. 241 of 242 pass, plain and under
ASan and UBSan with no reports. The daemon does not yet save or give
caches.

#### K269. F4b, part 3: the cache in the daemon and the store (2026-12-27, Tested with the fake engine)
As D147, on K268. `device_store.c`: `device_store_cache_save()` (as a
device file is saved, through `<id>.cache.tmp`),
`device_store_cache_load()` (read only as store.md section 4 says; empty
or longer than the buffer deleted as damaged and logged) and
`device_store_cache_delete()`; a load also deletes an unfinished
`.cache.tmp`, and forget deletes it too. The limit stays store.md's 65536
bytes; the engine's own is 8192. `daemon.c`: each new engine, at every
attach, is given the caches of the paired devices; `ENGINE_CACHE` saves
the engine's copy, or deletes the file when the engine has none; forget
also drops the engine's copy; pairing again deletes the file and the
engine's copies, as D147 says. store.md section 5 says this, and that
the "known but not paired" row is not made. Found by the new test, not
shipped: `read_ours()` leaves `errno` as it was when it refuses a file, so
a refused cache after an earlier `ENOENT` read as "none"; the cache load
now tells the two apart by whether it logged. Tests:
`device_store_test:cache_files`, `daemon_test:gatt_cache` (given at
start for paired devices only; damaged deleted; open to others left and
not used; saved and deleted on `ENGINE_CACHE`; forget; paired again).
243 of 244 pass, plain and under ASan and UBSan with no reports. Not yet
run on the laptop.

#### K270. F4b on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K269's build. (0) As root,
`tools/install-bth.sh` and `service bth restart`: both links taken over,
read fully once, their caches saved. (1) Three wakes for each device, as
K264: "HID services read in" expected well under F4a's 1 s and 2.1 s
(K265). (2) `service bth restart` again: the caches given from the files
and checked once; both quick, no warnings. (3) As root, the K580's
`.cache` deleted and `bth` restarted: read fully once, the file made
again. Anything unexpected stops the test.

#### K271. F4b on the laptop: the results (2026-12-27, Tested)
As K270. (0) As root, `tools/install-bth.sh` (bluetoothd
`a2f03a2fccf77a8c`) and `service bth restart` at 12:40:38: both links
taken over and read fully, mouse 754 ms, K580 2500 ms; both caches saved
(289 and 251 bytes, owner `_bluetooth`, mode 0600, seen as root with
`ls`). (1) Three wakes each, "usable after" (encrypted, HID): K580 929,
899, 897 ms (about 0.34 s, 0.56 s), against 2.42 s in K265; mouse 758,
734, 795 ms (about 0.31 s, 0.43 to 0.50 s), against 1.27 to 1.52 s. The
HID part left is the notification writes D147 kept. Both worked after
each wake, the owner says. (2) `service bth restart` at 12:43:40: from
the files, links taken over, mouse 307 ms, K580 757 ms; each input device
made once and both files unchanged, so the background check found nothing
different. It logs nothing when nothing differs, so that it ran is
inferred, not seen. (3) As root, the K580's `.cache` deleted and `bth`
restarted at 12:46:06: the K580 read fully, 2413 ms, and its cache saved
again (251 bytes); the mouse from its file, 209 ms. No warnings at any
step; both work, the owner says. Not seen on hardware: Service Changed, a
different hash or a changed Report Map, none of which these devices can
show; those rest on K267 to K269's tests.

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

#### K273. F5b: the controller resolves (2026-12-27, Tested with the simulated adapter)
As D150. `engine_device` and `hci_device` carry the IRK; `daemon.c`'s
`to_engine()` gives a known device's saved one; `le.c` passes it to
`hci_reconnect_set()` and wipes its copy. `hci.c`: in the reconnect-list
sequence, after auto-connect is turned off and before the accept list,
address resolution off (OCF 0x002D), the resolving list cleared (0x0029),
each device with an IRK and an identity address (public, or random with
the two most significant bits set) added with an all-zero local IRK
(0x0027) and set to device privacy mode (0x004E, 0x01), resolution on
(0x002D) if any was added, logged at `info` with the count (all K272).
An unchanged list is not written; a list with no such device empties the
resolving list once, then leaves it alone. Differences from D150, both
judgement: the list size is not read, a Memory Capacity Exceeded answer
(as for the accept list) ending the additions, logged once; and the list
is taken as off and empty until a device with an IRK needs it, so an
adapter whose devices have none gets no new commands, and what an
earlier run left (only devices with IRKs, in device privacy mode) is
cleared before the list is written. Refusals: resolution not offered (a
refused "off"), or device privacy mode refused (the list cleared, since
an entry in network privacy mode would refuse the device's identity
address), are logged and not tried again while the engine runs; a
refused entry is skipped. `le.c` tells `hci.c` when a scan runs
(`hci_scanning()`); a resolving-list command answered Command Disallowed
during a scan waits for the scan to end without giving up; a list
replaced meanwhile ends at once. Scan reports of type 0x02 or 0x03 are
given as type 0 or 1 (7.7.65.2, looked up). Tests: `hci_test`
`resolving_list`, `resolving_refused`, `resolving_scanning`; `le_test`
`reconnect_resolving` and `scan` (resolved types); `daemon_test`
`irk_passed`. 248 of 249 pass, plain and under ASan and UBSan with no
reports. Not yet run on the laptop.

#### K274. F5b on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K273's build. (0) As root,
`tools/install-bth.sh` and `service bth restart`: "address resolution on
for 1 device" expected (the K580), both devices back by themselves. (1)
One wake for each device; the K580, random static with an IRK, accepted
by its identity address in device privacy mode. (2) `service bth
restart` again: the list unchanged, not written, both back. If the K580
does not reconnect, the previous `bluetoothd` from `/var/backups/bth/` is
put back, the owner asked first. Anything unexpected stops the test.

#### K275. F5b on the laptop: the results (2026-12-27, Tested)
As K274. (0) As root, `tools/install-bth.sh` (bluetoothd
`266d6a78aedd64dc`) and `service bth restart` at 13:04:08: "address
resolution on for 1 device" (the K580); both links taken over, mouse
91 ms, K580 698 ms, no warnings. (1) A first round of wakes left no
disconnection or connection in the log, so the links never dropped and
it tested nothing; done again with each device off for about 5 s: mouse
usable 728 ms after its link came up (encryption 291 ms), K580 895 ms
(336 ms), both working, the owner says. So the K580, random static with
an IRK, was accepted by its identity address with resolution on: device
privacy mode working on the AX201. A restart for step 2, sent with the
reading of step 1 before the owner was asked, was stopped and did not
run. (2) `service bth restart` at 13:06:22, asked first: K274 expected no
new line, wrongly; a new engine does not know what the adapter holds and
writes the list again, as K273's code does: "address resolution on for 1
device" again; mouse 146 ms, K580 591 ms; both work, the owner says. Not
seen on hardware: a device that changes its private address, as neither
device does (D149); that rests on K273's simulated tests.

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

#### K277. G2a: the Classic engine's set-up and scan, the code (2026-12-27, Tested with the simulated adapter)
As D153. Looked up in `refs/Core_v7.0.pdf`, Vol 4 Part E: 7.1.1 Inquiry
(OCF 0x0001; LAP, Inquiry_Length 0x01 to 0x30 × 1.28 s, Num_Responses 0
unlimited); 7.1.2 Inquiry Cancel (0x0002); 7.1.19 Remote Name Request
(0x0019; BD_ADDR, Page_Scan_Repetition_Mode, Reserved, Clock_Offset with
bit 15 the valid flag); 7.3.50 Write Inquiry Mode (OGF 0x03, OCF 0x0045;
0x02 RSSI or extended); 7.7.1 Inquiry Complete (0x01); 7.7.7 Remote Name
Request Complete (0x07; Status, BD_ADDR, Remote_Name 248 octets); 7.7.33
Inquiry Result with RSSI (0x22; each parameter for all responses in
turn); 7.7.38 Extended Inquiry Result (0x2F; Num_Responses always 1,
BD_ADDR, PSRM, Reserved, Class_Of_Device 3, Clock_Offset 2, RSSI, 240
octets of EIR); Vol 3 Part C section 8, EIR data: the same length, type,
data structures as advertising data, zeros after. Assigned Numbers: GIAC
0x9E8B33; Class of Device 2.8 (Major Device Class bits 12 to 8, Minor
bits 7 to 2; Audio/Video minors, Peripheral minors). Read in S1a:
`ng_hci_main.c:1080-1096` queues every raw socket's commands in one queue
of 12 and sends the next as the adapter has room, so two engines on two
sockets cannot overrun it. Written: `classic.c` and `classic.h`, a second
engine with its own raw socket (`priv_adapter_attach`, the same call as
`le.c`), its own kqueue and the same events: at start Write Simple
Pairing Mode on, then Write Inquiry Mode 0x02, ending the start request
(EIO and a warning if refused, scanning then refused with ENOTSUP); a
scan is GIAC inquiries of 10.24 s one after another until turned off;
each response is `found` with `classic`, the class and the RSSI; a name
from the EIR data, or else, after the inquiry, one Remote Name Request
for each device in that scan (at most 16 waiting), told as a second
`found`; off cancels the inquiry. Results of wrong length or count are
dropped whole. `ad.c` takes `le.c`'s AD parser, unchanged, for both.
`hci.c`: an `event` hook and `hci_listen()` for further event codes;
NULL members of `hci_ops` are skipped; `hci_free()` turns the kernel's
auto-connect off only if that socket set a reconnect list, so the Classic
engine's end leaves LE's alone. `le.c`: the event mask adds bits 46 and
48 to 53 (K276). The daemon: starts the Classic engine after LE's
(without it, or if its set-up fails, LE goes on alone, with one warning);
a scan asks both, LE's end answering the client, the Classic engine's
failures only logged; found devices keep their class and whether they
were seen by inquiry or advertising, one device for one public address;
pairing a device seen only by inquiry is refused with ENOTSUP until G2b;
Classic-only records are loaded, never given to the LE engine. Clients:
devices gain `transport` (`le`, `classic`) and `class`; a Classic `kind`
comes from the class (`headset`, `speaker`, `headphones`, `audio`,
`computer`, `phone`, or the peripheral words); `btctl` marks Classic
devices. client.md section 7 and engine.md sections 1 and 4 say so.
Noticed for G2b: `paired` counts only an LE key. Tests: `classic_test`
(11, with 2,000 random events and 20,000 random EIR blocks),
`daemon_test` (6), `client_test` (1 new, 1 extended), `le_test`'s mask;
266 of 267 pass, plain and under ASan and UBSan with no reports,
`sandbox_test:drop` skipped as always. An earlier full run counted test
programs the install build had not rebuilt; the counts above come after
`make clean` in the tests directory.

#### K278. G2a on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K277's build. (0) As root,
`tools/install-bth.sh` (only `bluetoothd` and `btctl` change, the old
ones kept in `/var/backups/bth/`), then `service bth restart`; expected:
no Classic warning in `daemon.log`, both HID devices back by themselves.
From then on the adapter has Simple Pairing Mode on, which a Host may not
turn off again (7.3.59): it lasts until the adapter is reset or loses
power. (1) The UE BOOM 2 in pairing mode, `btctl scan` as the user for 20
seconds; expected: the speaker listed as Classic, kind `headset` (its
class, K276), with its name if it gives one; the mouse and keyboard
working during the inquiry. (2) Both HID devices type and move. Device
addresses are not recorded.

#### K279. G2a on the laptop, step 0: Simple Pairing Mode refused; base read; the set-up changed (2026-12-27, Tested; Read)
As K278. (0) As root, `tools/install-bth.sh`, then at 13:35:09
`service bth restart`: the new `bluetoothd` (pid 72990) started, address
resolution on for 1 device, both HID devices back by themselves (mouse
73 ms, K580 881 ms) with no warnings; but the AX201 answered Write Simple
Pairing Mode with status 0x0C, Command Disallowed (the kernel logged it
too: OGF 0x3, OCF 0x56), and the Classic engine stopped, as written, with
one warning. Core 7.3.59 names no case for refusing it; whether the mode
was already on, or links being up forbade it, is not known. The test
stopped there, as K278 says. Read in S1 and S1a, 15.1 and `main`: no
program in base writes or reads Simple Pairing Mode; `hccontrol` has
only the commands' names in its list of supported commands
(`util.c:2611-2612`); `rc.d/bluetooth` and the kernel do not touch it.
Base's Classic pairing is legacy PIN pairing by `hcsecd` (BSD-2-Clause,
Maksim Yevmenkin), which listens for PIN Code Request, Link Key Request
and Link Key Notification only (`hcsecd.c:125-127`) and answers them
from `hcsecd.conf` and its key file. Also seen: 15.1's `ng_hci.h`
gives the SSP event mask constants one bit high
(`NG_HCI_EVMSK_IO_CAPABILITY_REQ` 0x0002000000000000, where Core 7.3.1
puts bit 48, 0x0001000000000000); `main`'s are right; this tree does not
use them. Changed, as base, with the owner's agreement: `classic.c` no
longer writes Simple Pairing Mode; it reads it (7.3.58, OCF 0x0055;
Status, Simple_Pairing_Mode 0x00 or 0x01) and logs "on" or "off", or
that it was not read, and goes on either way; only a refused Write
Inquiry Mode stops the engine. K278's note that the mode stays on no
longer applies. How G2b pairs, SSP as D153 says or legacy PIN as base
does, is left until the laptop shows the mode. Tests: `classic_test`
13 (`setup_ssp_on`, `setup_ssp_odd` new; the set-up and refusal tests
changed); 268 of 269 pass, plain and under ASan and UBSan with no
reports, `sandbox_test:drop` skipped as always.

#### K280. G2a on the laptop: the results (2026-12-27, Tested)
As K278, with K279's build. (0) As root, `tools/install-bth.sh` (only
`bluetoothd`), then at 13:41:31 `service bth restart`: the new
`bluetoothd` (pid 75650) logged "Secure Simple Pairing is off in the
adapter", so K279's refused write was not for the mode being on; the
inquiry mode was accepted (no Classic warning, no failed command in
the kernel's log); address resolution on for 1 device; both HID devices
back by themselves (mouse 352 ms, K580 697 ms). (1) The UE BOOM 2 in
pairing mode, `btctl scan 20` as the user at 13:42:15: listed as
`headset`, "UE BOOM 2", Classic; also two other Classic devices nearby
by their classes ("Smart TV" `speaker`, "TV" `audio`) and LE
advertisers; some devices listed twice, each `found` being printed (at
most once a second for each). Whether the speaker's name came from its
inquiry data or a later name request is not known. No failed command,
no new log line. (2) The owner: mouse and keyboard work, during the
scan and after. Addresses were hidden and are not recorded.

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

#### K282. G2b1: Simple Pairing Mode written before LE reconnects, the code (2026-12-27, Tested with the simulated adapter)
As D155. `classic.c`: after Read Simple Pairing Mode (7.3.58), a mode
read as off is written on (7.3.59, OCF 0x0056, Simple_Pairing_Mode
0x01) and "Secure Simple Pairing turned on" is logged; a refusal is
logged as a warning ("PIN pairing only until it is reset") and the
set-up goes on to the inquiry mode; a mode read as on, or not read, is
not written. The daemon: when LE's start ends while the Classic set-up
is still under way, the reconnect list waits for it, and is set when the
Classic start ends, whether it succeeded or failed (not when cancelled);
without a Classic engine it is set at once, as before. The fake engine
ends its Classic start at once unless a test holds it. Tests:
`classic_test` 14 (`setup_ssp_refused` new, the others with the write),
`daemon_test:reconnect_after_classic` (waiting, after a failed set-up,
and without the engine); 270 of 271 pass, plain and under ASan and UBSan
with no reports, `sandbox_test:drop` skipped as always.

#### K283. G2b1 on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K282's build, each root step asked first.
(0) `tools/install-bth.sh` (only `bluetoothd`), then `service bth
restart`; the HID links survive it, so the write is expected to be
refused as in K279, with the warning, and both devices back. (1)
`service bluetooth restart ubt0`: base's script shuts the graph down and
builds it again, resetting the adapter (K281); every link drops;
`bluetoothd` is to see the new graph, let go and attach again (D108),
and with no links up the write is expected to be accepted: "Secure
Simple Pairing turned on"; both HID devices to come back by themselves,
with base's set-up taking about 12 s (K250). (2) The owner: mouse and
keyboard work. If `bluetoothd` does not attach again, `service bth
restart` brings it back.

#### K284. G2b1 on the laptop: page scan, not links, blocks the write (2026-12-27, Tested)
As K283, each root step asked. (0) `tools/install-bth.sh`, `service bth
restart` at 14:09:03 (pid 82209): the write refused (0x0C), logged with
K282's warning, the set-up going on; the K580 back at once, the mouse
later. (1) `service bluetooth restart ubt0` at 14:09:47: `bluetoothd`
logged "ubt0 was set up again; attaching again" and "ubt0 is back" at
14:09:48 and the write was refused again, with no link up (the mouse
reconnected at 14:10:07, the K580 at 14:10:10, both by themselves, as
fresh links: encrypted in 286 and 352 ms). So K281's guess, links being
up, was wrong. Read in S1a: base's `rc.d/bluetooth` defaults to
`bluetooth_device_connectable="1"` and `discoverable="0"` (lines
263-272) and, after its reset, sends `write_scan_enable 2`, page scan on
(lines 151-167), before `bluetoothd` has the adapter; the laptop has no
`/etc/bluetooth/ubt0.conf`. GAP asks for the mode "prior to entering
Connectable Mode", which page scan is. Test: `hccontrol read_scan_enable`
gave 0x2; `write_scan_enable 0` (then 0x00); `service bth restart` at
14:12:09 (pid 83346): "Secure Simple Pairing turned on", with both LE
links up through the restart; both HID devices back; no failed command.
Then `write_scan_enable 2` (0x2 again). So the AX201 refuses Write
Simple Pairing Mode while page scan is on, and accepts it with page scan
off whatever the LE links. The mode stays on until the adapter is next
reset.

#### K285. G2b1: scanning off around the write, the code (2026-12-27, Tested with the simulated adapter)
After K284. `classic.c`, when Simple Pairing Mode is read as off: Read
Scan Enable (Vol 4 Part E 7.3.17, OCF 0x0019, returning Status and
Scan_Enable 0x00 to 0x03, read in `refs/Core_v7.0.pdf`); if it is not
0x00, Write Scan Enable 0x00 (7.3.18, OCF 0x001A); then Write Simple
Pairing Mode on; then Write Scan Enable back to the value read, whether
the mode write took or not. A Scan_Enable not read, or a reserved value,
means the mode write is tried as it is and nothing is put back; scanning
not turned off means nothing is put back; a put-back refused is logged
as a warning ("not connectable over Classic until the adapter is
reset"). Not handled: `bluetoothd` stopping between turning scanning off
and putting it back would leave it off until the next adapter reset.
The set-up is now one table of steps (`setup_done`, `next_step`). Tests:
`classic_test` 18 (`setup_scan_off`, `setup_scan_unread`,
`setup_scan_stays` and `setup_scan_not_back` new; the others with
Scan_Enable 0x02 as base leaves it); 274 of 275 pass, plain and under
ASan and UBSan with no reports, `sandbox_test:drop` skipped as always.
On the laptop, each root step asked: `tools/install-bth.sh` (only
`bluetoothd`), then `service bluetooth restart ubt0`; expected "Secure
Simple Pairing turned on", and `hccontrol read_scan_enable` 0x2
afterwards; both HID devices back by themselves.

#### K286. G2b1 on the laptop: the mode written after an adapter reset (2026-12-27, Tested)
As K285, each root step asked except one. `tools/install-bth.sh`
(`bluetoothd` 778a2cad8fae68e6, as built); `service bth restart` at
14:16:31 (pid 85675): "Secure Simple Pairing is on in the adapter" (on
since K284), no write; both HID devices back. `service bluetooth restart
ubt0` at 14:16:45: base's script warned "Reset failed, retrying" once,
the cause not known; `bluetoothd` logged "ubt0 was set up again;
attaching again" at 14:16:46 and "ubt0 is back" at 14:16:51, then
"Secure Simple Pairing turned on"; no failed command in the kernel log.
`hccontrol read_scan_enable` then gave 0x2, page scan back as base left
it; that read was run as root in the same command as the reset, without
being asked for separately. The mouse (14:17:40) and the K580 (14:17:43)
came back as fresh links, encrypted in 315 and 319 ms, both working (the
owner). So K285 turns the mode on after a reset with base's page scan
on, and puts the scan back.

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

#### K288. G2b2a: Classic pairing, the code (2026-12-27, Tested with the simulated adapter)
As D157. Read in `refs/Core_v7.0.pdf`, Vol 4 Part E: Disconnect (7.1.6,
OCF 0x0006, Connection_Handle and Reason, 0x13 allowed); Link Key Request
Reply and Negative Reply (7.1.10, 7.1.11, OCF 0x000B with BD_ADDR and a
16-octet Link_Key, 0x000C); PIN Code Request Negative Reply (7.1.13,
0x000E); Authentication Requested (7.1.15, 0x0011, Connection_Handle);
IO Capability Request Reply (7.1.29, 0x002B: BD_ADDR, IO_Capability 0x01
DisplayYesNo, OOB_Data_Present 0x00, Authentication_Requirements 0x02
"MITM Protection Not Required – Dedicated Bonding"); User Confirmation
Request Reply and Negative Reply (7.1.30, 7.1.31, 0x002C, 0x002D); User
Passkey Request Negative Reply (7.1.33, 0x002F); Remote OOB Data Request
Negative Reply (7.1.35, 0x0033); IO Capability Request Negative Reply
(7.1.36, 0x0034, BD_ADDR and Reason); events Connection Complete (7.7.3,
0x03: Status, handle, BD_ADDR, Link_Type, Encryption_Enabled),
Disconnection Complete (7.7.5), Authentication Complete (7.7.6, 0x06:
Status, handle), PIN Code Request 0x16, Link Key Request 0x17, Link Key
Notification 0x18 (BD_ADDR, Link_Key, Key_Type: 0x00 Combination, 0x03
Debug, 0x04 and 0x07 unauthenticated from P-192 and P-256, 0x05 and 0x08
authenticated, 0x06 Changed), IO Capability Request 0x31, IO Capability
Response 0x32, User Confirmation Request 0x33 (BD_ADDR, Numeric_Value),
User Passkey Request 0x34, Remote OOB Data Request 0x35, Simple Pairing
Complete 0x36 (Status, BD_ADDR); error codes (Vol 1 Part F) 0x05
Authentication Failure, 0x0B Connection Already Exists, 0x13 Remote User
Terminated Connection, 0x18 Pairing Not Allowed. Create Connection's
Packet_Type 0xCC18 sets DM1, DH1, DM3, DH3, DM5 and DH5 and leaves EDR
allowed (7.1.5's table). `classic.c`: `classic_pair()` pauses the inquiry
and name requests (Inquiry Cancel if one runs), then Create Connection
with the clock data of the last inquiry that found the device (R1 and no
clock otherwise), role switch allowed; on Connection Complete,
Authentication Requested; Link Key Request from the device being paired
declined, so it pairs afresh, and from any other device answered from the
keys `classic_keys()` gave, or declined; IO Capability Request answered
as above only in the pairing, otherwise declined with 0x18; User
Confirmation Request becomes ENGINE_NEEDS_AGREEMENT, 25 s to answer
(within the LMP response timeout, K287), a later one or one outside the
pairing declined; PIN, passkey and OOB requests declined, the pairing
then ENOTSUP with a log line; Link Key Notification becomes ENGINE_KEYS
(`has_link`, `link`, `link_type`), a debug key not given and the pairing
EAUTH; Authentication Complete with success and a key ends it with 0,
otherwise with the first failure seen or EAUTH; then Disconnect with
0x13, and the done on Disconnection Complete, or 5 s later. A pairing
lasts at most 60 s from the link. Cancelled while connecting, the link is
closed if it comes. The daemon: a device found by inquiry or saved as
Classic only is paired through `classic.c`, which takes the daemon's
device number for its events; agreement, cancel and the keys event as
for LE; the record saved with the transport Classic, the public address,
the link key and `authenticated` (0x05, 0x08) and `sc` (0x07, 0x08), the
kind from the Class of Device; `paired` counts a link key; the link keys
given to the engine at its start, after a pairing and after `forget`. A
PIN request ends as `failed` with the reason in the log, so client.md
does not change. docs/engine.md: the keys row and the link keys. Tests:
`classic_test` 27 (`pair_ok`, `pair_scan_paused`, `pair_user_no`,
`pair_unsupported`, `pair_debug_key`, `pair_timeouts`, `pair_errors`,
`pair_cancel`, `pair_damaged` new); `daemon_test` `classic_pair_saved`,
`classic_pair_agreement`, `classic_pair_cancel_forget` new, `classic_scan`
now expecting the Classic engine; 286 of 287 pass, plain and under ASan
and UBSan with no reports, `sandbox_test:drop` skipped as always. Not
done: a Link Key Notification outside a pairing (a changed key) is not
saved; the link key stays in `hci.c`'s command queue copy until
overwritten.

#### K289. G2b2a on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K288's build, each root step asked first.
(0) `tools/install-bth.sh` (only `bluetoothd`), `service bth restart`:
expected the mode on already (K286), both HID devices back. (1) The owner
puts the UE BOOM 2 in pairing mode; `btctl pair "UE BOOM 2"` as the
user; `btctl` asks for agreement after the first attempt is declined
(D157's risk: the speaker may leave pairing mode, then `-y`); expected
"paired". (2) `btctl devices`: the speaker paired, Classic, kind
`headset`. (3) `service bth restart`; the speaker still listed and
paired; HID devices working throughout (the owner).

#### K290. G2b2a on the laptop, and a first try at sound (2026-12-27, Tested)
As K289, each root step asked. (0) `tools/install-bth.sh`
(`bluetoothd` c40f0f71e656a972), `service bth restart` at 14:37:49:
"Secure Simple Pairing is on in the adapter", both HID devices back. (1)
The speaker in pairing mode; `btctl pair "UE BOOM 2" -y -t 30` at
14:38:25: found in the scan as `headset UE BOOM 2 (classic)`, "paired"
at 14:38:30; `bluetoothd` logged nothing (a success is not logged); the
kernel logged, when the link was closed, `role_change: ... ACL connection
does not exist` and `ng_l2cap_lp_discon_ind: ... unexpected
LP_DisconnectInd event. Connection does not exist`, the kernel tracking
a link L2CAP never asked for (K287). (2) `btctl devices`: `headset paired
UE BOOM 2 (classic)`; the HID devices stayed connected, working (the
owner). (3) `service bth restart` at 14:40:18: still listed as paired.
Agreement was given with `-y`, so `btctl`'s question was not seen.

Then, at the owner's request, sound, ahead of G3's planning. Read in S1a:
base's `virtual_oss` loads `/usr/local/lib/virtual_oss/voss_<name>.so`
for `/dev/bluetooth/` (`usr.sbin/virtual_oss/virtual_oss/main.c:1650-1689`),
base builds only the `null` and `oss` backends (`lib/virtual_oss/Makefile`,
15.1 and `main`), and the package `virtual_oss_bluetooth` (port
`audio/virtual_oss_bluetooth`, BSD2CLAUSE, installed 2026-12-13) supplies
`voss_bt.so`; the files of `lib/virtual_oss/bt/` are BSD-2-Clause (Hans
Petter Selasky, Nathanial Sloss, Itronix, Google LLC). A device name is
at most 26 characters (`int.h:61`, VMAX_STRING 27), so the manual page's
`-P /dev/bluetooth/xx:xx:xx:xx:xx:xx` (32) is refused, "Device name too
long"; `bt.c:382-385` also takes a name from `/etc/bluetooth/hosts`,
which on the laptop names the speaker `ueboom2`. As root, the owner
agreeing: `virtual_oss -B -C 2 -c 2 -r 48000 -b 16 -s 4ms -R /dev/null -P
/dev/bluetooth/ueboom2 -d dsp.bt` at 14:44:30 made `/dev/dsp.bt` (mode
0666, `main.c:1621`). A 3 s tone written with Python's `ossaudiodev`
blocked: the speaker was off (`hccontrol read_connection_list`:
W4_CONN_COMPLETE); switched on, a link opened about every 7 s, stayed up
about 3 s and dropped (polled each second, 14:47:18-35). `sdpcontrol -a
ueboom2 search 110B`, as the user: Audio Sink, L2CAP PSM 25, AVDTP 1.3,
A2DP 1.3. `virtual_oss` stopped with `kill`. An L2CAP connection to PSM
25 as the user (Python) failed after 2.1 s with EACCES, which
`ng_btsocket_l2cap.c` `result2errno` gives for the HCI errors 0x05, 0x06,
0x18, 0x21, 0x24, 0x25 and 0x26, not for an L2CAP security block: the
link's authentication or encryption failed. `bluetoothd` logged nothing
about it.

#### K291. G2b2a: Link Key Requests and failed authentications logged (2026-12-27, Tested with the simulated adapter)
After K290, the owner agreeing. `classic.c`, outside a pairing: a Link
Key Request is logged at `info` as "a paired device asked for its link
key: given" or "an unknown device asked for a link key: declined", and an
Authentication Complete with a failure as "authentication of a link
failed (status ...)", without the address or the key. Test:
`classic_test:pair_logged`, standard error redirected to a file; 287 of
288 pass, plain and under ASan and UBSan with no reports. On the laptop,
each root step asked: install and restart `bth`, then the PSM 25 test
again.

#### K292. G2b2a: the PSM 25 test with K291, and declined pairing requests logged (2026-12-27, Tested; Tested with the simulated adapter)
As K291, each root step asked: `tools/install-bth.sh`, `service bth
restart` at 14:55:23 (pid 98936); both HID devices back. The PSM 25 test
as the user at 14:55:29: EACCES after 5.3 s, and `bluetoothd` logged
neither a Link Key Request nor a failed authentication: the speaker did
not ask for the saved key. Not confirmed: that it asked to pair afresh
(an IO Capability Request, which G2b2a declines outside a pairing with
0x18, Pairing Not Allowed, one of the codes that give EACCES, K290).
`classic.c` now also logs at `info`, outside a pairing, "a paired device"
or "an unknown device" (by the keys `classic_keys()` gave) "asked to
pair", "asked for a PIN", "a passkey" or "out-of-band data", and "a
confirmation outside a pairing", each "declined", without the address.
`classic_test:pair_logged` extended; 287 of 288 pass, plain and under
ASan and UBSan with no reports. On the laptop, each root step asked:
install, restart `bth`, the PSM 25 test again.

#### K293. G2b2a: the speaker drops the link; links to paired devices secured (2026-12-27, Tested; Tested with the simulated adapter)
After K292, the speaker on, as the user: the PSM 25 test at 15:01:23
gave EHOSTDOWN (the speaker off again: Page Timeout, 0x04, in
`result2errno`); switched on, at 15:08:25 EACCES after 4.9 s, and
`bluetoothd` logged no request of any kind. Then, the owner agreeing, a
read-only monitor as root for 20 s during one more test (15:09:55): a
program in the scratch folder, not in the repository, on a raw HCI
socket on `ubt0hci` with every event let through (`SOL_HCI_RAW`,
`SO_HCI_RAW_FILTER`, `struct ng_btsocket_hci_raw_filter`,
`ng_btsocket.h`), printing only event codes, statuses and handles. It
showed Command Status for Create Connection (0x0405), a Role Change,
Connection Complete (status 0, handle 256, ACL, encryption off), Max
Slots Change, and 2.1 s later Disconnection Complete, reason 0x05,
Authentication Failure; no Link Key Request, IO Capability Request, PIN
or confirmation between. The kernel does not authenticate a Classic
L2CAP channel itself: `SO_L2CAP_ENCRYPTED` acts only on ATT and SMP
channels (`ng_btsocket_l2cap.c:478-485`, 728-742), and `virtual_oss`
asks for neither (K276). Not confirmed: that the speaker, holding a
bond, drops a link the other side has not authenticated and encrypted.

So, the owner agreeing, `classic.c` now secures each ACL link to a
device with a saved link key that it did not open for a pairing: at its
Connection Complete, Authentication Requested (7.1.15), answered from
the saved keys at the Link Key Request, then at Authentication Complete
Set Connection Encryption (7.1.16, OCF 0x0013, Connection_Handle and
Encryption_Enable 0x01, looked up), and at Encryption Change (7.7.8,
decoded by `hci.c`) "a link to a paired device encrypted" at `info`, or
"... not authenticated" or "not encrypted (status ...)" at `notice`; up
to 4 links at once; a link dropped on the way is forgotten. Links to
unknown devices, LE links and failed connections are left alone. Tests
`classic_test:secure_ok`, `secure_none`, `secure_failed`,
`secure_not_pairing`; 291 of 292 pass, plain and under ASan and UBSan
with no reports. On the laptop, each root step asked: install, restart
`bth`, the PSM 25 test with the monitor.

#### K294. G2b2a on the laptop: links secured, and a tone on the speaker (2026-12-27, Tested)
As K293, each root step asked. `tools/install-bth.sh`, `service bth
restart` at 15:16:39 (pid 6286); both HID devices back. The monitor of
K293 as root for 20 s during the PSM 25 test as the user (15:16:46):
Connection Complete (handle 256, encryption off), Authentication
Requested (0x0411) sent by `bluetoothd`, Link Key Request answered with
Link Key Request Reply (0x040b), Authentication Complete status 0, Set
Connection Encryption (0x0413), Encryption Change status 0, on; "PSM 25
opened after 1.7 s"; the link closed 3.6 s later, reason 0x13, after the
test let go. Logged: "a paired device asked for its link key: given", "a
link to a paired device encrypted". So the speaker drops a link the side
that connected has not authenticated and encrypted (K293's guess), and
answers the saved key from the SSP pairing (K290). Then as root
`virtual_oss -B -C 2 -c 2 -r 48000 -b 16 -s 4ms -R /dev/null -P
/dev/bluetooth/ueboom2 -d dsp.bt` at 15:18:42 (the hosts name of K290);
the link secured at 15:18:44, as logged; a 3 s 440 Hz tone written to
`/dev/dsp.bt` as the user with Python's `ossaudiodev`, 15:18:45-48; the
owner heard it. `virtual_oss` stopped with `kill`. Unmodified base
`virtual_oss` with the `virtual_oss_bluetooth` package's backend.

#### K295. G3 on the laptop: music, LE at the same time, and a drop-out (2026-12-27, Tested)
As D159, each root step asked; `bluetoothd` of K293 (pid 6286). (1) As
root, `virtual_oss` as in K294 at 15:26:05 (pid 8454); the speaker's link
secured at 15:26:08 ("given", "encrypted"). The owner had no music, so a
generated tune was played to `/dev/dsp.bt` as the user: a Python script
in the scratch folder, not in the repository, writing four chords (C, A
minor, F, G) as arpeggios over a bass line, an 8 s loop repeated, the
length chosen by the owner. The owner: it played fine with no stutters,
and the K580 and the mouse kept working throughout. Afterwards one
speaker link, open and encrypted (`hccontrol read_connection_list`), no
`bluetoothd` warning, no Bluetooth message from the kernel. (2) The tune
again; the speaker switched off during play and on again: the owner
heard it stop and come back by itself. `bluetoothd` secured the new link
at 15:39:27-28, as the first; `virtual_oss` was not restarted; no
warning. (3) `virtual_oss` stopped with `kill`; `/dev/dsp.bt` gone. The
speaker stands in for headphones in the checklist boxes.

#### K296. G4a: the speaker opens AVCTP to us (2026-12-27, Tested)
As D161, each root step asked, the speaker on. A second read-only
monitor in the scratch folder, not in the repository, on a raw HCI
socket on `ubt0hci`: every event and ACL packet let through, the
direction from `SO_HCI_RAW_DIRECTION` (`ng_btsocket.h`; incoming and
outgoing ACL are both copied to raw sockets, `ng_hci_main.c:817`,
`ng_hci_evnt.c:335`); it prints connection events and the L2CAP
signalling (Core Vol 3 Part A 4.2, 4.3: L2CAP_CONNECTION_REQ code 0x02,
PSM and Source CID; L2CAP_CONNECTION_RSP code 0x03, Destination CID,
Source CID, Result, Status; Result 0x0002 "PSM not supported"; the
signalling channel CID 0x0001; the ACL header, Vol 4 Part E 5.4.2,
Packet_Boundary_Flag 0b01 a continuing fragment), without addresses.
AVCTP's PSM is 0x0017 (Assigned Numbers). (1) With `virtual_oss` as in
K294 at 15:50:34: SDP and two AVDTP channels (PSM 0x0019) opened by us;
the speaker opened an SDP channel to us (answered by base `sdpd`); 2.3 s
after the audio channels, at 15:50:41.0 and 41.6, it asked twice for
PSM 0x0017, refused by the kernel with 0x0002, each followed by a short
SDP channel to us; then no signalling at all until 15:52:04, while the
owner pressed volume down twice and up three times. (2) Listening on a
Classic L2CAP PSM needs no privilege: only LE fixed channels are checked
(`ng_btsocket_l2cap.c:2201-2203`); so a Python listener on PSM 0x0017 as
the user, the scratch folder, printing each message's bytes. With
`virtual_oss` again at 15:53:50: the speaker's AVCTP channel accepted at
15:53:53.041, one 34-byte message at 53.043 beginning `10 11 0e 01 48 00
00 19 58 20`, not answered; then nothing until 15:55:29, the channel
open. Not yet decoded; not known whether buttons were pressed in that
time. `virtual_oss` stopped with `kill` each time.

#### K297. G4a: what the speaker sends over AVCTP (2026-12-27, Tested)
As K296, with S17 to S20. The first message of K296, decoded: AVCTP
single packet, transaction label 1, command, PID 0x110E (AVCTP 6.1.1;
Assigned Numbers: A/V Remote Control); AV/C ctype 0x1 STATUS, subunit
type 0x9 Panel, ID 0, opcode 0x00 VENDOR-DEPENDENT (AV/C General 7.1,
Table 7.1, Table 7.4, Table 7.11); company ID 0x001958 (AVRCP 6.3.1);
PDU 0x20 GetElementAttributes, packet type 0, parameter length 21,
identifier 0 (PLAYING), 3 attributes, IDs 1, 2, 3 (AVRCP 6.6.1): the
speaker, as Controller, asks us, as Target, for the playing track's
metadata. Then a probe as the user, the scratch folder, on PSM 0x0017,
answering each command with its frame echoed, the C/R bit set and the
response code in place of ctype (AVCTP 6.1.1; AV/C General 8.3, Table
7.2): PASS THROUGH (opcode 0x7C, AV/C General Table 7.11) ACCEPTED 0x9,
anything else NOT IMPLEMENTED 0x8. With `virtual_oss` at 16:05:54, each
root step asked: the channel at 16:05:57.535, the same request at .538,
answered NOT IMPLEMENTED at .539. The owner pressed volume up twice and
down twice: four messages from the speaker, 16:06:09-16:06:19, each `92
11 0e 0d 48 00 00 19 58 31 00 00 02 0d XX`: transaction label 9,
**response**, code 0xD CHANGED, Panel, VENDOR-DEPENDENT, PDU 0x31
RegisterNotification (AVRCP Table 4.5), event 0x0d EVENT_VOLUME_CHANGED
("changed locally on the TG", AVRCP Appendix), absolute volume 0x2f,
0x33, 0x2f, 0x2b (0x0 is 0%, 0x7F 100%, bit 7 reserved, AVRCP 6.13.1):
steps of 4. We never sent a RegisterNotification, so these responses
were unasked. No PASS THROUGH; no message closed the channel; the probe
stopped at 16:07:33, `virtual_oss` stopped with `kill`.

#### K298. G2b2b: PIN pairing and switchable SSP, the code (2026-12-27, Tested with the simulated adapter only)
As D165. Core v7.0 Vol 4 Part E 7.1.12 (PIN Code Request Reply, OCF
0x000D: BD_ADDR, PIN_Code_Length 0x01 to 0x10, PIN_Code 16 octets),
7.1.13 (its Negative Reply) and 7.7.22 (PIN Code Request event) looked
up. `classic.c`: a PIN Code Request during our pairing becomes the
question ENGINE_Q_ENTER_PIN (25 s, as the confirmation); `classic_pin()`
sends the PIN, zero-padded to 16 octets and wiped from the stack after,
or the Negative Reply on no PIN, on time running out or on a cancel. The
pending question's Negative Reply is now kept per question, so that the
confirmation's and the PIN's are not mixed up. A PIN Code Request outside
our pairing is declined and logged, as K292. `classic_ssp()` set off: the
mode is read and not written, logged "left off, as set", or if the
adapter has it on already, "on in the adapter until it is reset". The
daemon gives the saved setting to each new Classic engine, passes the
question only to a client that said `can-enter`, and otherwise refuses
the PIN at once, logged; `daemon_pin()` routes the answer. The adapter
file gains `ssp off`, written only then, with format version 1; version
0 is written otherwise, so that an older `bluetoothd` keeps reading it,
and a version 1 file without the line is read as on. Saving the adapter's
name now keeps the setting. The client protocol gains the `enter-pin`
question, `answer` with `code` (1 to 16 octets) or `accept` false, the
`ssp` key of `adapter-set`, given alone, and `ssp` in adapters. `btctl`:
`pair ... --pin PIN`, a typed PIN when the device asks and `--pin` was
not given (an empty line refuses), `adapter ssp on|off`, and
"(Secure Simple Pairing off)" in `btctl adapters`; it now always says
`can-enter`. Tests: 3 Classic tests (a PIN of 4 and of 16 characters, 17
refused; refused, timed out, cancelled; the setting off with the mode off
and on), 1 store test, 2 daemon tests (question and answer, a client
without `can-enter`; the setting saved, kept with the name, and given
after a restart), and client checks of the question, the answer's
checks and `ssp`; three older tests that used version 1 as "a newer
version" now use 2. 297 of 298 pass, plain and under ASan and UBSan with
no reports (`sandbox_test:drop` skipped as always); `btctl` only
compiled. Not yet run on the laptop. Not handled: the packed message that
carries the PIN to `bluetoothd` is freed without being wiped.

#### K299. G2b2b on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K298's build, each root step asked first:
(0) `tools/install-bth.sh` (`bluetoothd` and `btctl`), then `service bth
restart`; (1) `btctl adapter ssp off`, which saves the setting in the
adapter file under `/var/db/bluetooth`; (2) `service bluetooth restart
ubt0`, an adapter reset as K286, after which "left off, as set" is
expected and the HID devices come back by themselves; (3) the speaker
forgotten with `btctl forget`, put in pairing mode by the owner, and
paired with `btctl pair "UE BOOM 2" --pin 0000 -y`: a PIN Code Request is
expected, then a combination key (type 0x00); (4) a tone through
`virtual_oss`, as K294, to show the PIN key secures later links; (5)
`btctl adapter ssp on`, another adapter reset, the speaker forgotten and
paired again by Secure Simple Pairing with `-y`, as K290, so that it is
left as it was.

#### K300. G2b2b on the laptop: the results (2026-12-27, Tested)
As K299. (0) Installed and `bth` restarted: "Secure Simple Pairing is on
in the adapter", both HID devices back. (1) `btctl adapter ssp off`:
saved, logged, and `btctl adapters` showed "(Secure Simple Pairing off)".
(2) `service bluetooth restart ubt0`: `bluetoothd` attached again 4 s
later, "Secure Simple Pairing left off, as set: PIN pairing"; both HID
devices came back. (3) The speaker forgotten; in pairing mode it asked
for a PIN before our pairing started, declined as "an unknown device
asked for a PIN outside a pairing" (K292). `btctl pair "UE BOOM 2" --pin
0000 -y`: "paired" in about 9 s, shown as paired Classic. Its record, read
as root with the key hidden: `key link ... authenticated no sc no`; the
adapter file `bluetooth-adapter 1`, `ssp off`, `end`. The store keeps no
key type, so the record does not tell a PIN key from an older SSP key;
the PIN path follows from the adapter's mode being off, which leaves
only legacy pairing, but no PIN Code Request was seen directly.
(4) `virtual_oss` as K294: "a paired device asked for its link key:
given", "a link to a paired device encrypted", and the tone, heard by the
owner. (5) `btctl adapter ssp on`; an adapter reset (base's first reset
failed and the retry worked, as K286; back in 10 s): "Secure Simple
Pairing turned on"; the speaker forgotten and paired again by SSP with
`-y` in about 15 s; both HID devices connected throughout or back after
each reset. Found: `btctl adapter ssp`'s message named only a restart of
`bluetoothd`, though an adapter reset starts the Classic engine too;
corrected, compiled only.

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

#### K302. F6a: the battery level, the code (2026-12-27, Tested with the simulated device only)
As D167, with S21, S22 and K301. `hogp.c`: in the first Battery Service,
the Battery Level characteristic (0x2A19) is noted with its properties,
and its CCC descriptor found if it can notify. At every setup, from the
cache too, it is read if readable and its notifications are turned on if
offered, beside the Service Changed watch and with the same rule: a
refusal does not fail setup. A value is passed on only if it is one octet
of 0 to 100 (GSS 3.30); others are ignored. `hogp_free()` turns the
notifications off at the device as it does the reports'. The cache
carries the two handles and the properties, as version 2; a version 1
cache is refused, and the layout read again, as store.md section 5 says.
`le.c` gives ENGINE_BATTERY (dev, level in `code`); the daemon keeps the
level per device only while it is connected, tells a `device` event when
it changes, and drops it at disconnection; it is never saved. The client
protocol gives `battery`, and `btctl` shows `battery N%` in `devices` and
`watch`. The simulated mouse, from `fbsd-ble` (task B4), refuses reads of
its Battery Level with ATT error 0x0a, "as on the mouse"; that is not
known of the owner's mouse, and a device that refuses the read shows a
level only once it notifies one. Tests: 4 HOGP tests (read and notified,
the reserved values and other lengths ignored, turned off at the end; a
refused read; a value over 100, and a level that cannot notify; from the
cache, and version 1 refused), 1 daemon test, a client check, and four
request counts raised by the battery's read and CCC write. 302 of 303
pass, plain and under ASan and UBSan with no reports (`sandbox_test:drop`
skipped as always); `btctl` only compiled. Not yet run on the laptop.
Not handled: more than one Battery Service (BAS 3.1.2.1).

#### K303. F6a on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K302's build, each root step asked first: (0)
`tools/install-bth.sh` (`bluetoothd` and `btctl`), then `service bth
restart`; both devices' caches are version 1, so each reads its layout
again once. (1) `btctl devices`, which should show a battery level for
the mouse and the K580 once they are connected; if one refuses the read,
its level shows only once it notifies one. (2) If time allows,
`btctl watch` for a change.

#### K304. F6a on the laptop: the results (2026-12-27, Tested)
As K303. (0) Installed and `bth` restarted: both devices read their
layouts in full once (801 ms and 2480 ms), their caches being version 1.
(1) `btctl devices`: the K580 showed `battery 90%`, which the owner judged
plausible; the mouse showed none. (2) A fourth read-only monitor, as
root for 60 s, printing ATT operations, handles, error codes and lengths,
and values only of one octet, never a notification's: when the mouse
reconnected, its Battery Level read (handle 0x0030) was answered with an
Error Response, code 0x0A, Attribute Not Found (Core Vol 3 Part F
3.4.1.1), though the device declares that characteristic readable; the
write of 0x0001 to its CCC (0x0031) was accepted, so its level shows once
it notifies one. This is what the simulated mouse from `fbsd-ble` does
(K302), so that detail is now confirmed on this mouse.

#### K305. F6b1: connect, list, read (2026-12-27, Tested on simulated devices)
As D169. Looked up: Core Vol 3 Part F 3.4.4.5 and 3.4.4.6 (Read Blob,
opcodes 0x0C and 0x0D, Value Offset from zero; Invalid Offset 0x07 and
Attribute Not Long 0x0B), Part G 4.8.3 (Read Long Characteristic Value:
Read, then Read Blob until a part is shorter than ATT_MTU - 1), Part G
3.3.1.1 (the property bits 0x01 to 0x80, 0x40 "previously used"), Part F
3.4.1.1 (the error codes 0x05, 0x0C, 0x0F given as `needs-pairing`), and
the names `btctl` shows in S6, 3.4, 3.7 and 3.8. `gatt.c` already read long
values with Read Blob; nothing was added there. `le.c`: on the first
`gatt-list` of a connection, once its ATT channel is up, the primary
services, each one's characteristics, and the descriptors between each
value and the next declaration or the service's end (Part G 4.4.1, 4.6.1,
4.7.1), up to 512 attributes, with a generation that changes with each
discovery; everything inside a HID Service (0x1812) is marked, and a read
of it refused. Reads go through the existing ATT queue; a list or read
waiting when the link drops ends with ENOTCONN (`gatt_free()` tells
nobody). `daemon.c`: `connect` takes a device found advertising, without a
key or a record, kept while linked and for `DAEMON_FOUND_KEEP` after;
`disconnect` ends such a link at once. `client.c`: `gatt-list` and
`gatt-read`, in the features list. `btctl gatt list|read`. Tests: le_test
gatt_list_read, gatt_not_connected, gatt_list_dropped; daemon_test
gatt_found; client_test gatt_requests; the old checks that a found device
could not connect (D121) changed. 307 of 308 pass, plain and under ASan and
UBSan with no reports; `sandbox_test:drop` skipped as always. `btctl` only
compiled. Not handled: secondary and included services; a layout with more
than 512 attributes is cut short.

#### K306. F6b1 on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, with K305's build; each root step asked. (0) As root,
`tools/install-bth.sh`, then `service bth restart`. (1) On the owner's
Android phone, nRF Connect's GATT server with a service holding a readable
characteristic of a value the owner sets, advertising. (2) `btctl scan`,
`btctl connect` with the phone's ID, `btctl gatt list` and `gatt read` of
that characteristic, compared with what the owner set. (3) On the K580,
`gatt read` of its Battery Level against `btctl devices`, and a read
inside its HID Service, which should be refused with `not-allowed`.

#### K307. F6b1 on the laptop: the results so far (2026-12-27, Tested in part)
As K306. (0) Installed and `bth` restarted. (3) On the K580: `btctl gatt
list` gave its whole layout, GAP, GATT, Device Information, Battery, the
HID Service and everything in it marked closed, and a Logitech service of
a 128-bit UUID; `gatt read` of the Battery Level gave 0x5A, 90, as `btctl
devices`; of the Manufacturer Name String, "Logitech"; inside the HID
Service, `not-allowed`. A one-octet value shown as text ("Z") misleads.
(1, 2) The owner's Android phone, advertising from nRF Connect with
"Legacy" set and then only its name in the data, never appeared with a
name in five scans; our parser reads AD types 0x08 and 0x09 and the
daemon keeps a scan response's name. Not confirmed why: the phone may
send extended advertisements, which `bluetoothd`'s legacy scan (Vol 4 Part
E 7.8.10) cannot see, or may not have been advertising. The phone part
waits for extended scanning (D170).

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

#### K309. F6c1: the kernel and bluetoothd (2026-12-27, Tested on simulated devices; the kernel compiled and read)
As D171, with Core (S1) Vol 4 Part E 3.1.1, 7.8.1, 7.8.12, 7.8.13, 7.8.66 and
7.7.65.1 and 7.7.65.10, looked up for this. The kernel (`ng_hci`):
`NGM_HCI_NODE_GET_LE_EXTENDED` and `SET_LE_EXTENDED` (123, 124), with raw
socket ioctls, the set privileged and, like auto-connect's, not answered;
refused with `EBUSY` while an initiation is pending (the owner's choice,
this session), cleared by a reset. When on, `ng_hci_le_send_create()`
sends LE Extended Create Connection [v1] (OCF 0x0043; 7.8.66: Initiating_PHYs
0x01, LE 1M only, so one of each arrayed parameter) with the legacy
command's values. Its refusal is handled as the legacy one's, reading
either layout; LE Create Connection Cancel serves both (7.8.13), and a
queued command of either kind counts as queued. LE Enhanced Connection
Complete [v1] (subevent 0x0A, 31 octets with the code) is handled with
LE Connection Complete's body, split for both: Peer_Address_Type 0x02
and 0x03 (resolved, given as the identity) taken as public and random,
the private addresses not used. `tools/build-modules.sh`: built, no
warnings. Not run yet. bluetoothd: `hci_le_extended()` turns the setting
off and reads it back; `EINVAL` or `ENOTTY` mean a kernel without it;
`le_new` then adds bit 9 of the LE event mask (7.8.1) only on a kernel
with it, and logs which; `hci.c` decodes subevent 0x0A as 0x01, damaged
if not 31 octets, or, on success, Role over 1 or Peer_Address_Type over 3;
priv.c allows the two ioctls. Tests: hci_test enhanced_event and
le_extended_probe, le_test start_masks_enhanced; 310 of 311 pass, plain
and under ASan and UBSan with no reports (sandbox_test:drop skipped as
always). Not handled: LE Enhanced Connection Complete v2 (0x29), not
unmasked.

#### K310. F6c1 on the laptop: the plan (2026-12-27)
Running `kernel.btupdate`. Each root step asked. (1) Copy the running
`ng_hci.ko` and `ng_btsocket.ko` in `/boot/kernel.btupdate` to `.prev`
beside them, then put K309's two in place; install bluetoothd. (2)
Restart into `kernel.btupdate` from the boot menu. If it fails, the
normal kernel starts by itself (testing.md section 4), and the `.prev`
files are put back from it. (3) The log says the kernel reads LE
Enhanced Connection Complete; the mouse and K580 reconnect; the speaker
plays; the K580 paired again; a suspend and resume. (4) With `bth`
stopped and the adapter reset, a program of the session's, as root and
not in the repository, sets the event masks with LE Meta and bit 9,
turns extended connections on, and opens an ATT channel to the K580
read from its record (address not printed), with a read-only monitor
showing the commands' opcodes; then the adapter is reset and `bth`
started again.

#### K311. F6c1 on the laptop: the results (2026-12-27, Tested)
As K310, each root step asked. (1) Installed: the two modules match
K309's build by SHA-256, with the `.prev` copies beside them; bluetoothd
likewise. (2) Started on `kernel.btupdate` at 18:24; bluetoothd logged
"le: the kernel reads LE Enhanced Connection Complete". (3) Once woken,
the mouse was usable 798 ms after its link came up and the K580 1016 ms
after it. The log does not name the event; by 7.7.65.10, with both
unmasked only the enhanced one is sent, so it was used, but that was not
seen on the wire. The speaker: `virtual_oss` as settings.md, the link
key given and the link encrypted, the generated tune of K295 played 56 s
(one minute chosen by the owner): fine, no stutters, by the owner. The
K580 forgotten and paired again: the first try found it, then failed
with `unreachable` within about 20 s, with no link and no log line, its
cause not known (bluetoothd answers `unreachable` for any connect error it
does not name, so the log does not say); the second connected and showed
a code, which was not typed in time (`timed-out`); the third paired, kind
`keyboard`, with a new `bthid`. At that pairing the kernel warned that LE
Set Address Resolution Enable (7.8.44, OCF 0x002D) failed with Command
Disallowed (0x0C), which 7.8.44 requires while scanning or a create
connection is pending, as during `btctl pair`; bluetoothd waited and
retried as designed and logged resolution on 2 s later. A suspend and
resume: the adapter came back after 15 s, as at two resumes this morning
on the earlier build, then the mouse after 757 ms and the K580 after
1003 ms; both worked, by the owner. (4) `bth` stopped, the adapter reset
(first try), and a program of the session, not in the repository, run as
root for 30 s (chosen by the owner): Set Event Mask with bluetoothd's value
and LE Set Event Mask 0x21F both succeeded; the setting set on read 1; on
opening an ATT channel to the K580 the kernel sent LE Extended Create
Connection (0x2043, 26 octets, as 7.8.66 v1 with one PHY), answered by a
Command Status of 0x00 and, 0.88 s later, LE Enhanced Connection Complete
with status 0x00, role Central and peer address type 1, and the socket was
connected; then an LE Connection Update completed; the setting set off
read 0; the link was gone afterwards; no kernel message. The program
closed the socket after 5.9 s rather than the intended 2, a flaw in it, not
in the kernel. Then the adapter reset (base's first reset failed and its
retry worked, as K286) and `bth` started; both devices back within about
1 s of their links, by the owner. Not explained, new with this build:
`ng_btsocket_l2cap_data_input: No connected socket found ... state=5` at
each of the K580's three reconnects (18:26, 18:36, 18:42), not at its
pairing nor at any of its four reconnects earlier the same day on the
previous build. State 5 is `NG_BTSOCKET_L2CAP_W4_ENC_CHANGE`
(`ng_btsocket_l2cap.h`): a packet came for a socket still waiting for
encryption and was dropped. The K580 worked each time.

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

#### K313. F6c2: extended scanning in bluetoothd (2026-12-27, Tested on simulated devices)
As D173, from K312. `le.c`: on a kernel with F6c1's setting, the LE start
sequence goes on after LE Read Buffer Size with LE Read Local Supported
Features Page 0 (OCF 0x0003); with bit 12 (octet 1, bit 4), LE Set
Extended Scan Parameters (OCF 0x0041; own address public, no filter, LE
1M, active, 0x0060 and 0x0030, as the legacy scan) is the test. Accepted:
the kernel's setting is set on with the new `hci_le_extended_set()` and
read back, and the engine scans with it and LE Set Extended Scan Enable
(OCF 0x0042; Enable, Filter_Duplicates 1, Duration and Period 0; Enable 0
to stop); if the kernel did not take the setting, scanning stays extended,
as the adapter now refuses legacy commands, and a warning says connecting
fails until a reset. Refused with 0x0C, or any other failure on the way:
legacy, as before. One info line says which, with the reason. The LE event
mask gains bit 12 with bit 9. `hci.c`: subevent 0x0D decoded, arrayed by
Num_Reports (1 to 10, 24 fixed octets each, data up to 229), the whole
event refused and counted as damaged if any length is wrong; each report
whose data status is complete and whose address type is 0x00 to 0x03
(0x02 and 0x03 taken as 0 and 1) goes to a new `ext_adv` callback, put
last in `hci_ops`; `le.c` turns it into a found device as the legacy one
(connectable from Event_Type bit 0). Tests: `hci_test` ext_adv_report and
le_extended_set; `le_test` ext_mode_chosen, ext_mode_legacy,
ext_scan_reports, start_masks_enhanced changed for the features step;
315 of 316 pass, plain and under ASan and UBSan with no reports
(sandbox_test:drop skipped as always). Deliberate faults, one at a time:
the RSSI read from the wrong field, incomplete reports kept, a refused
test taken as extended, a missing feature bit ignored and duplicates not
filtered were each caught; a refused test logged without its own reason
was not, as it still chooses legacy. bluetoothd's SHA-256 begins
f4ce4ed733a60041. Not done: data split over reports (F6c2b).

#### K314. F6c2 on the laptop: the plan (2026-12-27)
On `kernel.btupdate`, no kernel change. Each root step asked. (1) `service
bth stop`; `tools/install-bth.sh` (only bluetoothd changes, the old one
kept in `/var/backups/bth`); `service bluetooth restart ubt0`, so that no
legacy command has been sent; `service bth start`. The log should say
"le: extended scanning and connections". (2) The mouse and the K580
reconnect, through the kernel's extended background connection; the
speaker plays; `btctl scan` lists devices. (3) F6b1's phone steps:
nRF Connect advertising a readable value; found by name; `btctl
connect`, `gatt list`, `gatt read`. Way back: the old bluetoothd from
`/var/backups/bth`, an adapter reset and `service bth start`.

#### K315. F6c2 on the laptop: the results (2026-12-27, Tested)
As K314, each root step asked. (1) `bth` stopped, bluetoothd installed
(f4ce4ed733a60041, the old one in `/var/backups/bth`), the adapter reset
(base's first reset failed and its retry worked, as K286), `bth` started
at 19:05:07: "le: extended scanning and connections". (2) The mouse usable
789 ms after its link came up and the K580 976 ms after, through the
kernel's extended background connection; the K580's `state=5` message of
K311 again. The speaker: `virtual_oss` as before, the tune 24 s (30 s
chosen by the owner, whole loops): fine, no stutters, by the owner.
`btctl scan` found about 7 LE advertisers in 30 s, fewer than the dozen of
the afternoon's legacy scans. A read-only tap of the session's (as root,
not in the repository, sending nothing, no addresses printed) showed
every LE Extended Advertising Report well formed, one report each,
complete, all legacy PDUs (Event_Type 0x0010, 0x0012, 0x0013, 0x001A,
0x001B; Table 7.1): the decoder dropped nothing, so the smaller count is
the surroundings' or the adapter's, not known which. (3) The owner's phone
in nRF Connect, advertising without "Legacy": not found, and the tap saw
no extended PDU; its primary PHY was LE Coded, which a scan on LE 1M alone
(D173) cannot see. Set to LE 1M, it was found by name at once; `btctl
connect`, `gatt list` (GATT, GAP, two Heart Rate services, a 128-bit
service, User Data) and `gatt read` of Body Sensor Location (0x2A38) in
both Heart Rate services gave 0x01, Chest (GSS 3.38.1, Table 3.63), the
value the owner set; Heart Rate Measurement, notify only, refused with
Read Not Permitted (0x02, Core Vol 3 Part F); disconnected. The tap again:
one report of Event_Type 0x0001 (connectable, not legacy, complete),
random, 17 octets of data, the size of flags and the phone's name, while
the scan listed the phone: an extended PDU read by F6c2. With this,
F6b1's phone steps are done. Not done: scanning on LE Coded.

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

#### K318. F6b2a: GATT writes, the code (2026-12-27, Tested on simulated devices)
As D177, from K317. `le.c`: `le_gatt_write()` checks as `le_gatt_read()`
does (connected, the generation, the handle in the layout and not a
service, the HID Service closed), then the attribute: a characteristic
needs Write (0x08) for a Write Request and Write Without Response (0x04)
for a Write Command (Part G 3.3.1.1); a descriptor only with a request
(Part G 4.12.3) and never a Client Characteristic Configuration (0x2902);
else EPERM. More than ATT_MTU-3 octets is EMSGSIZE (Part F 3.4.5.1 and
3.4.5.3). A request shares F6b1's eight waiting slots with reads and ends
when the device answers, its ATT error as EIO with the code; a command ends
at once. `daemon.c` gives EMSGSIZE as EINVAL (`bad-request`) and answers a
waiting write with ENXIO when the adapter goes. `client.c`: `gatt-write`
at Control, with five keys (the table's limit raised from four); a value
over 512 octets is `bad-request`; `hello` lists the feature. `btctl gatt
write DEVICE HANDLE HEX [--no-response]`. Found on the way, read in
FreeBSD's source (`sys/contrib/libnv/bsd_nvpair.c`: `nvpair_create_binary`
refuses size 0, and unpacking refuses a binary of size 0): libnv carries no
empty binary, so F6b1's reply to a read of an empty value could not be
packed and was never sent, leaving the client waiting; now an empty value
goes without the `value` key, in a `gatt-read` reply and in `gatt-write`,
and `btctl` reads it so (client.md corrected). Tests: `le_test`
`gatt_write` (the simulated mouse plus a service with a value taking both
writes, a writable descriptor, a read-only value and one the device refuses:
both kinds written and seen on the device, empty, 20 octets and 21 refused
at ATT_MTU 23, the descriptor, every property case, the device's 0x03, each
CCC, a HID value, a service, a declaration, another generation, the link
dropping with a write waiting); `gatt_not_connected` extended; `daemon_test`
`gatt_found` extended and `gatt_write_adapter_gone`; `client_test`
`gatt_requests` extended (an empty read, writes, an empty write, every
error word, 513 octets, a missing key) and `levels` (`gatt-write` was
expected unknown; now `not-permitted` for View). Built as K156, no
warnings: `kyua test` 317 of 318, `sandbox_test:drop` skipped as before;
the same under ASan and UBSan as K161, no sanitizer report. Sixteen
deliberate faults, one at a time: all caught, the adapter one only after
`gatt_write_adapter_gone` was added, and the stale one once written so that
it compiled. `btctl`'s argument errors checked by hand. `bluetoothd`
SHA-256 begins `84196ded6ea6d4f5`, `btctl` `eee334851d5be387`. Not run on
the laptop.

#### K319. F6b2a on the laptop: the plan (2026-12-27)
Each root step asked first, after this is committed and pushed. (0) Stop
`bth`, install with `tools/install-bth.sh` (`bluetoothd` and `btctl`
change), reset the adapter with `service bluetooth restart ubt0`, start
`bth`; the log should again say extended mode. (1) The mouse and the K580
reconnect. (2) The phone in nRF Connect, advertising on LE 1M, its GATT
server with a characteristic that takes both kinds of write: `btctl scan`,
`connect`, `gatt list`; `gatt write` with a response, and the owner
compares what nRF Connect shows; the same with `--no-response`; a write to
a read-only value and to a CCC refused with `not-allowed`; `disconnect`.
Nothing is written to the mouse or the K580. Way back: the previous
binaries are in `/var/backups/bth`.

#### K320. F6b2a on the laptop: the results (2026-12-27, Tested)
As K319, each root step asked. (0) Installed (`bluetoothd` `84196ded6ea6d4f5`,
`btctl` `eee334851d5be387`); the first adapter reset failed and the retry
worked, as K286; `bth` started in extended mode, address resolution on for
1 device. (1) The mouse usable in 793 ms, the K580 in 1391 ms (encrypted in
649 ms, against about 330 ms earlier today: noted, not explained; F6b2a does
not touch that path); the K580's `state=5` message as K316. (2) The owner's
phone in nRF Connect, advertising on LE 1M, found by name in the second
scan; `connect`, `gatt list` (its custom characteristic with write and
write-without-response at 0x0096). `btctl gatt write` with a response of
a1b2c3: accepted, and nRF Connect showed A1-B2-C3, as the owner saw; with
`--no-response`, d4: nRF Connect showed D4. Refused by `bluetoothd`, nothing
sent: a read-only value (0x008B), a value with only Write written without a
response (0x008D), a CCC (0x0089) and a descriptor without a response
(0x0093), each `not-allowed`; 21 octets, `bad-request`, the ATT_MTU with
the phone being 23. `disconnect`; no warning logged.

#### K321. Two small fixes from a code review: A2 and A3 (2026-12-27, Tested on simulated devices)
From a read-only code review the owner supplied, kept outside the
repository, items A2 and A3, each confirmed by reading first; agreed by the
owner in the session as small fixes (D179). A2: `daemon_new()` set `dirfd`
and `storefd` to -1 but left `kq` at 0 from `calloc`, so a failure before
`kqueue()` (an adapter name too long for its 16 octets) made
`daemon_free()` close descriptor 0; `bluetoothd.c` checks the length first,
so it could not happen there. Now `kq` starts at -1 too. New `daemon_test`
case `new_fails_early`: it failed without the fix (descriptor 0 closed) and
passes with it. A3: `classic.c`'s `queue()` freed the old event array
without wiping it, though Classic events can carry link keys; now it is
wiped with `explicit_bzero` first, as `le.c` does (rule 6). Checked by
reading only: a test cannot look at freed memory. Built as K156, no
warnings: 318 of 319, `sandbox_test:drop` skipped; the same under ASan and
UBSan as K161, no report. Not installed on the laptop; neither path runs in
normal use.

### Decisions

The reasons, and what was not chosen, are in ROADMAP.md. This table records
what each decision rests on. The project owner made D1 to D20 on 2026-12-22.
D21 onwards were settled while writing the specifications the owner asked
for, and are proposals until the owner or a test changes them.

| Id | Decision | Roadmap | Rests on |
| --- | --- | --- | --- |
| D1 | `bluetoothd` is sandboxed, with a private Casper service | 3.6, O1 | K6, K13 |
| D2 | Input devices outlive the connection | 3.3, O2 | K15, T5; `bthidd` closes its virtual devices with each session (`usr.sbin/bluetooth/bthidd/session.c`) |
| D3 | Kernel requests by `read(2)`, answers by ioctl | 3.3, O3 | K9, K14 |
| D4 | Side by side for testing, a replacement later; `sdpd` stays | 3.7, O4 | K8, K10 |
| D5 | Pairing and control need root or the `bluetooth` group | 3.2, O5 | K12, K17 |
| D6 | Opening ATT or SMP directly needs privilege | 3.1, O6 | K7 |
| D7 | LE engine first | 4, O7 | T1, T4; tested code in S2 |
| D8 | Adapter drivers and firmware are out of scope | 1 | Owner's scope |
| D9 | The design leaves room for BLE devices other than HID | 3.8 | K19 |
| D10 | Backwards compatibility; PIN pairing kept | 3.9 | S1, S10 |
| D11 | Fast restart, with links cleaned up first | 3.10 | K16 |
| D12 | Pairing rules shared by `btctl` and any GUI | 3.11 | K17 |
| D13 | A bond belongs to one adapter | 3.12 | S1 (`ubtN` is a unit number, not an identity) |
| D14 | Bluetooth input is not available before `bluetoothd` runs | 3.5 | K22 |
| D15 | Audio is music and media buttons; silent on disconnect | 3.4 | K21 |
| D16 | One working LE mouse before the full daemon | 4 | Judgement: it tests the new parts early |
| D17 | Develop and test on 15.1, written against `main` | 3.7 | K20 |
| D18 | libnv for the format, own bounded socket I/O | 3.2 | K11 |
| D19 | Facts from `fbsd-ble` are confirmed and recorded at their original source | Rule 5 | Owner's rule. K4, K15, K16, K17, K20, K23 and the licence check (K26) were re-sourced under it the same day. |
| D20 | Direct LE scanning stays open to ordinary users for now; to be revisited | 3.2, 4 | K25 |
| D21 | The `/dev/bthidbus` interface, version 0, as written in `docs/bthidbus.md`; its limits not taken from K28, K29 or K32 are first guesses | 3.3 | K10, K14, K28 to K33 |
| D22 | One `/dev/bthidbus` descriptor per HID Service, not per peripheral | 3.3 | K32 |
| D23 | Output reports still reach `bluetoothd` while the link is down | 3.3 | Judgement: LED state may change meanwhile |
| D24 | Vendor, product and version are passed to the kernel only when the vendor number is a USB one | 3.3 | K34 |
| D25 | `blued` is a reference only; its lessons became rules for the Casper service | 3.6 | K35 to K39 |
| D26 | The `bluetoothd.casper` commands, version 0, as written in `docs/casper.md` | 3.6 | K4, K6, K35, K36, K38 to K45 |
| D27 | The client protocol, version 0, as written in `docs/client.md`; its limits are first guesses | 3.2, 3.11 | K11, K12, K17, K19, K36, K46 to K49 |
| D28 | The HID Service is closed to GATT clients, root included; root uses `hidraw`. Confirmed by the owner | 3.2 | K50; its reports reveal what is typed |
| D29 | The driver, its module and its device file are all named `bthid`, matching `usbhid`. Earlier entries say `bthidbus`; `docs/bthidbus.md` is now `docs/bthid.md`. Confirmed by the owner | 3.3 | `usbhid` and `iichid` are the parents of `hidbus` (`sys/dev/hid/hidbus.c:961-962`); neither name was in use in FreeBSD's kernel, manual pages or Bluetooth tools |
| D30 | Names: `btctl`; user `_bluetooth`; startup script `bth` until the stack replaces base; "device store" for the bond store, since known devices need no bond; `bthid_open` for `hid_open`; no file named `smp`. Chosen by the owner | 3.6, 3.7, 3.13 | `libexec/rc/rc.d/bluetooth` exists in base; `sys/sys/smp.h` means multiprocessing; users such as `_dhcp` (`etc/master.passwd`) |
| D31 | Naming rule for files and functions; `bt_engine_ops` becomes `engine_ops`. Confirmed by the owner | 3.13 | K51 |
| D32 | **Backup replaced by D53; rehearsal method by D50.** The laptop testing routine in `docs/testing.md`: three stages, a rehearsal and backup first, and a return to `fbsd-ble`, not stock. Planned at the owner's request; the details are proposals | 3.7 | K52; the laptop uses UFS (owner) and runs `fbsd-ble` |
| D33 | A phase is finished when its list in `docs/checklists.md` is ticked, each tick backed by a recorded test. Asked for by the owner; the items, times and counts are proposals | 4 | The roadmap's own phases and the test lists of D21, D26 and D27 |
| D34 | Phase 2 is split: 2a makes the daemon safe, 2b completes LE. Phase 2b asks for three full days of use; two weeks are optional there and required at the end of Phase 3. The split and the shorter test confirmed by the owner | 4 | The one-time boot of D32, and Classic devices waiting for Phase 3 (D7) |
| D35 | Test lengths and repeat counts are left open until the code runs, and are chosen just before each test. Replaces the times and counts of D33 and D34. Decided by the owner | 4 | How long a test needs is not known yet |
| D36 | What is kept, changed, rewritten or dropped from `fbsd-ble`, as in `docs/reuse.md`, copied unchanged first and then altered. Asked for by the owner; the details are proposals | 4 | K53, K16, K19, K27, K34 |
| D37 | The daemon decides and an engine does, as in `docs/engine.md`; a refused key is never deleted by itself. Asked for by the owner; the details are proposals | 3.2 | K19, K53; the split itself is from S8 |
| D38 | Saved devices as in `docs/store.md`: text, one file each, owned by `_bluetooth` and not root, the cache apart, and the HID descriptor checked again in the background. Asked for by the owner; the details are proposals | 3.2, 3.12 | K18, K34, K54, K55 |
| D39 | When a device refuses its saved key, the key is kept and the device waits for the user; clients are told and can offer "Pair again". Confirmed by the owner | 3.2, 3.11 | D37 |
| D40 | Only input devices reconnect by themselves at first; the user can change it for any device, and how is documented for users (`docs/settings.md`, later `btctl(1)`). Decided by the owner | 3.8 | K19 |
| D41 | Classic was checked against the design at the owner's request. Corrected: `encrypted` in the Casper command, event routing, the Classic encryption rule, and how a device with both transports is saved | 3.2, 4 | K56, K57 |
| D42 | The first tasks and working rules in `docs/tasks.md`. Asked for by the owner; the order and details are proposals | 4 | D21, D32, D33, D36 |
| D43 | Coding moves to a session on the FreeBSD laptop; `CLAUDE.md` carries the rules there, and anything touching the running system is asked first. The move was decided by the owner; the details are proposals | 4 | D32, D42 |
| D44 | The original risk list was checked against the plan. Added: a device with both transports connects over one at a time, and tests for a slow device and an unplugged adapter. The check was asked for by the owner; the rule is a proposal | 4 | S13 |
| D45 | All documents were read against each other before moving to the laptop, at the owner's request. Corrected: the allowed ioctls, saved abilities, which phase some tests and the battery level belong to, and when the rehearsal is needed. Open questions are now listed in one place | All | K58, K27, K56 |
| D46 | `LICENSE` holds the BSD-2-Clause text, copied word for word from the first licence in FreeBSD's `COPYRIGHT` file, with the copyright line "2026 fbsd-bt-update contributors" for now. The holder's name was chosen by the owner and may change | 1 | Rule 1; S1, `COPYRIGHT`, lines 7 to 26, compared on 2026-12-23 with a copy fetched by commit ID from FreeBSD's GitHub mirror |
| D47 | Files of the FreeBSD source tree itself (S1, S1a) that carry no licence notice may be used: their origin is clear and FreeBSD's `COPYRIGHT` covers them, which is the "clear origin" of rule 3. This does not reach other repositories, even forks of FreeBSD: `freebsd-bthid` stays excluded (K9, X3). Decided by the owner | 3.7 | K59; S1, `COPYRIGHT` |
| D48 | Task 2: FreeBSD's Netgraph Bluetooth source is imported unchanged under `freebsd/`, with its module Makefiles and the manual pages `ng_hci.4` and `ng_btsocket.4`, so that every file we later change first appears as FreeBSD has it. Taken with `git archive` at S1 and checked file by file by git object ID: all 58 equal. `ng_ubt` comes along but is not changed (`docs/reuse.md`). The scope was decided by the owner | 4 | K59, D47 |
| D49 | Modules are built by `tools/build-modules.sh` against a clean checkout of the commit the running kernel names, by default `../freebsd-src-15.1`, and not against `/usr/src`; the script stops if the commit differs or the checkout has changes. It adapts `fbsd-ble`'s link-tree method (S2, `tools/local-install.sh`) and keeps its notice (rule 10). It lives in `tools/`, outside `freebsd/`, since it is not part of FreeBSD. The base was chosen by the owner; the rest is a proposal | 3.7 | K60, K61, K62 |
| D50 | Test kernels are chosen by hand in the boot menu for one boot, not set with `nextboot`. Nothing is written to `/boot`, so the next restart starts the normal kernel, and nothing depends on the loader's unchecked rewrite of `/boot/nextboot.conf`. The cost is that someone must be at the laptop for each test boot, which is always so: the owner does not work on it remotely. Decided by the owner | 3.7 | K52, K64 |
| D51 | The `/dev/bthid` ioctls are in group `'B'`, for Bluetooth, numbered from 32: `BTHID_GET_INFO` 32, then `CREATE` 33, `SET_LINK` 34, `ANSWER` 35. No header uses `'B'` with those numbers, and no other driver's `'B'` ioctls can reach `bthid`. Fixed only from version 1 of the interface; until then it may change. The letter chosen by the owner, the numbers a proposal | 3.3 | K65 |
| D52 | Task A2, the empty `bthid`: `/dev/bthid` `root:wheel 0600`, one instance per open, `BTHID_GET_INFO` only. `read` and `write` give `EINVAL` (state New), unknown ioctls `ENOTTY`. `FIONBIO` is accepted, as `bluetoothd` uses non-blocking mode; `FIOASYNC` is accepted off and refused on, since `bthid` sends no SIGIO. `max_record` is 16 + 1024, the header and the largest report. Unloading gives `EBUSY` while an instance is open, from both `MOD_QUIESCE` and `MOD_UNLOAD`. The test program is plain C in `freebsd/tests/sys/hid/` for now. `tools/build-modules.sh` now grafts single files and builds test programs, and its check for writes into `freebsd/` compares with a mark made at the start, so files not yet committed are allowed. Proposals | 3.3 | K66, K67; `docs/bthid.md` |
| D53 | No backup to another disk is required before kernel tests. The owner accepts that a fault damaging files on UFS has no earlier system to return to. This replaces the backup step of D32 and `docs/testing.md`. Decided by the owner | 3.7 | D32 |
| D54 | Each `bthid` device sits directly under `root`, as `nvmf` places devices made by an ioctl: `root -> bthidN -> hidbus`. Not a separate `bthidbus` parent, which would still need `root` or `nexus` above it, and not `nexus`, whose children are fixed and which differs by architecture. Only one precedent in base, so FreeBSD's reviewers may ask for another; the change would touch only the `DRIVER_MODULE` and `device_add_child` lines. Decided by the owner | 3.3 | K70 |
| D55 | Only the last close of `/dev/bthid` removes its device. `bthid`'s detach refuses with `EBUSY` otherwise, so `devctl detach` and `devctl delete` fail, and the "Gone" state is removed from `docs/bthid.md`. If deleting a device ever fails, its instance is kept and stays counted, so the module cannot be unloaded beneath it. A proposal | 3.3 | K70 |
| D56 | Task A3: `BTHID_CREATE` checks everything before attaching and keeps the instance New on failure. Attaching runs on a task queue of its own for each instance, so one slow device does not hold up another and close can wait for it safely; READY is read with `read(2)`, blocking or `EAGAIN`. The limit of devices is `hw.bthid.max_devices`, default 32, with the count in `hw.bthid.devices`. The `/dev/bthid` module loads after the drivers, so it is unloaded first and can refuse while an instance is open. `write(2)` stays `EINVAL` until A4; `poll` and `kqueue` come with A5. The test program `bthid_fake` uses `HID_MOUSE_BOOTPROTO_DESCR()`. Proposals | 3.3 | K70, K71; `docs/bthid.md` |
| D57 | Task A4: `write(2)` carries one input report as bthid.md says. The limit is the `rdsize` last given to `hidbus` (its `isize`, capped at 1024), or before that the descriptor's own; whether report IDs are used comes from the same place. The report is copied in first, then delivered with `bthid`'s input lock held, as `hvhid` does. Without a running driver it is dropped and the call succeeds. Output, so keyboard LEDs, fails with `ENXIO` until A5. `bthid_fake` reads its devices' events back from evdev, grabbed so that nothing reaches the desktop, and uses only Shift on the keyboard; `-v` leaves the mouse ungrabbed and moves the pointer round a 50-pixel square. Proposals, the grab and `-v` agreed by the owner | 3.3 | K73, K74 |
| D58 | Task A5: the `write` method of `hid_if.m` queues an `OUTPUT` record and never waits, taking memory without sleeping (`ENOMEM` if there is none), since its callers may hold locks. `ENOBUFS` past 64 records, `ENXIO` once closing has begun. One queue in order, with `READY` placed in it when attaching ends, in a place of its own: so `OUTPUT` from a driver that attaches may come before `READY`. A record is taken off the queue before it is copied out, and put back in front if the copy fails. `poll` reports readable when a record waits, and readable with `POLLHUP` when `read` would give `ENXIO`; `kqueue` gives the next record's size in `kn_data`, or `EV_EOF`. A New instance is not readable. `report_id` of `OUTPUT` is the first byte if the descriptor's output reports use IDs. `bthid_fake` changes the LEDs through the keyboard's own evdev device, so no key is pressed; `-c` also waits for a real Caps Lock. Proposals, agreed by the owner | 3.3 | K76, K77 |
| D59 | The time to answer is a setting, `hw.bthid.timeout_ms`, 100 to 60000 ms, default 5000 as `usbhid`. `BTHID_GET_INFO` reports its value. A question keeps the value it had when queued. To be set from measurements of real devices later (bthid.md, open question 4). Decided by the owner | 3.3 | K29, K79 |
| D60 | Task A6: `set_report` and `get_report` queue a `SET` or `GET` record and wait. An answer to a question not yet read gets `ESRCH`; waiting one's turn is not timed (both agreed by the owner). A `GET` answer's length becomes `actlen`. The asking thread owns the question; `read` copies a record into its own buffer before letting go of the lock, and puts a question back only if it is still open. Closing ends an open question and those waiting their turn with `ENXIO`, then waits until every asking thread has left before freeing the instance. `bthid_fake`'s touchpad descriptor is written from FreeBSD's sources only (K79). Proposals, the two points agreed by the owner | 3.3 | K79, K80 |
| D61 | Task A7: `BTHID_SET_LINK` (`'B'` 34, a u32 of 0 or 1); the link starts connected. While it is down, and from `bthid`'s suspend until its drivers have resumed, `SET` and `GET` fail at once with `ENOTCONN`, including the open question and those waiting their turn; input and `OUTPUT` go on. `bthid` passes suspend and resume to `hidbus`. Suspend is tested with `devctl` only, not a laptop suspend; `hgame.ko` is loaded for the gamepad part of the release test (both agreed by the owner). `bthid_fake`'s gamepad descriptor is written from FreeBSD's sources only (K79, K82) | 3.3 | K82, K83 |
| D62 | Task A8 is split: A8a on the normal kernel, A8b on `GENERIC-DEBUG` (docs/tasks.md). `hidraw.ko` is loaded during A8a, for questions from another program and the over-long report while `hidraw` reads. A8b: `GENERIC-DEBUG` built as an ordinary user from the clean `releng/15.1` clone (S1a, the running kernel's commit), with `bthid.ko` built against it; installed in `/boot/kernel.btdebug`; booted single-user from the boot menu, since `i915kms` from packages may not work with it; the owner runs one script at the console, which saves its log to `/var/tmp`. Deliberately broken descriptors are left out of A8 (bthid.md, open question 5). Decided by the owner | 3.3 | K33, K52, K85 |
| D63 | Task A8b is done (K90). `/boot/kernel.btdebug` is kept for later tests on the kernel with extra checks. `tools/a8b-console.sh` now runs `git` with `-c safe.directory` for that one command, so its log names the commit when run as root, and shows git's error instead of an empty line if it still fails. Decided by the owner | 3.7 | K89, K90, D62 |
| D64 | For A1 and A9, `hcsecd` and `bthidd` keep running on the test boot, unlike `docs/testing.md`, section 6, step 5: `hcsecd` answers the Classic speaker's key requests, and A9 is tested with `fbsd-ble`'s programs. Decided by the owner | 3.7 | K92 |
| D65 | An entry added in error may be removed, not only corrected, with the owner's permission each time (rule 8). First used for two entries about the development laptop's sound setup, which is not part of the project (removed in `d5f842f`). Decided by the owner | — | — |
| D66 | Task A1 is done (K93, K94): `ubt0` attached, the speaker played, and LE auto-connect was missing, as expected. Not expected, and kept in mind for A9: a cancelled LE connection stayed pending, and a scan failed meanwhile (K93). Decided by the owner | 3.7 | K93, K94 |
| D67 | `le_crypto` keeps private keys between 1 and r÷2 (Vol 2, Part H, Section 7.6), in `generate` and in `import`, although the section is in the BR/EDR part and LE's Section 2.3.5.6.1 refers to it for a, b and p: this meets the rule however it is read, at the cost of about two tries per key. A change to code `docs/reuse.md` marks Keep. Not chosen: leaving it, with the rule judged BR/EDR only. Decided by the owner | 3.11 | K97, K98 |
| D68 | Task B1 is done (K95 to K98): `le_crypto.c`, `le_crypto.h` and their 14 tests are in `freebsd/usr.sbin/bluetooth/bluetoothd/`, every sample value is the Core specification's, and all tests pass on 15.1. Starting OpenSSL before a sandbox closes (`docs/reuse.md`) is left for the daemon. Decided by the owner | 3.11 | K95, K96, K97, K98 |
| D69 | `le_pairing`: `LE_PAIRING_DIST_LINK_KEY` corrected to 0x08; received reserved Pairing Failed reasons reported as 0x08; reasons 0x0C to 0x10 defined. The passkey bit order is left as `fbsd-ble` has it, recorded as open until a real keyboard pairs. Decided by the owner | 3.11 | K101, K102 |
| D70 | Task B2 is done (K99 to K103): `le_pairing` builds, matches the specification except for the passkey bit order, which stays open until a real keyboard pairs, and stops before Just Works until the user agrees. Tested only against the simulated device. Decided by the owner | 3.11 | K99, K100, K101, K102, K103 |
| D71 | B3 keeps `fbsd-ble`'s `gatt.c` whole while renaming, then splits out `att.c` as its own step: the ATT layer there must work differently inside, not merely move, and the 18 old tests unchanged check it. Decided by the owner | 3.13 | K104, K105 |
| D72 | `gatt.c` turns notifications and indications on and off at the device, sharing the CCC between subscribers, rather than leaving it to the daemon: one place, tested, used by both the HID code and GATT watchers (client.md section 5). Decided by the owner | 3.9, 3.13 | K108 |
| D73 | Task B3 is done (K104 to K108): `att.c` split out of `gatt.c`, both checked against the specification, with several receivers, CCC sharing, a limit of 32 waiting procedures and a Service Changed watch. Tested only against the simulated device. Also a correction: D72's Roadmap column should read 3.2 and 3.8 (the ATT queue and event routing, and the generic GATT interface), not 3.9 and 3.13. Decided by the owner | 3.2, 3.8, 3.13 | K104, K105, K106, K107, K108 |
| D74 | The kernel's default LE connection timing is 30 ms to 50 ms (0x0018 to 0x0028), latency 0, as GAP recommends (K110), with a 4 s supervision timeout (Judgement: a device switched off is noticed in 4 s, and 80 missed events at 50 ms ride out interference; it is more than the specification's lower bound and HOGP's). Replaces S2's mouse timing and S1's 32 s timeout. Devices that ask for other timing get it (K27); per-device timing comes later (engine.md section 6). Decided by the owner | 3.1 | K19, K27, K110 |
| D75 | In task A9, S2's auto-connect commits go in as one unchanged commit with their manual pages, though over 300 lines, since splitting them would make a state that never existed and has known faults; the Peripheral-role fix (K112) follows as its own commit; K113 is fixed later in A9, beside K57. Decided by the owner | 3.1 | K111, K112, K113 |
| D76 | Task A9 is done (K109 to K122): `fbsd-ble`'s kernel changes, D74's timing and the fixes for K57 and K113 are in, and on them the mouse reconnected by itself, after boot and after being switched off, with `fbsd-ble`'s `hcsecd` and `bthidd`. The speaker was not checked on this boot. Still to fix: the five comments that name S2's numbers (K121). Decided by the owner | 3.1, 3.7 | K109, K110, K111, K112, K113, K114, K115, K116, K117, K118, K119, K120, K121, K122 |
| D77 | Task B4 is done (K125 to K128): `hogp.c` uses every HID Service, each known by its index with its own Report Map and reports, passes plain reports, and leaves out a service that cannot be used. `two_hid_services` expects both services to work. Tested only against the simulated device. Feature reports and answers, the vendor-number rule and the fixed limits (reuse.md, section 3) are left for later tasks. Decided by the owner | 3.2, 3.13 | K125, K126, K127, K128 |
| D78 | Task B5 is done (K129 to K132): `device_store.c` writes and reads device files strictly, saves them safely, forgets them, reads an adapter's directory as store.md section 4 says, and works in capability mode with 11 rights; tests 1 to 6 of store.md section 7 pass, without the cache rows. Test 3 stops a process and test 4 uses a file size limit: a real power cut and a real full disk were not made. The cache, the `adapter` file and import are left for their phases (store.md section 8). With B5 the first tasks of docs/tasks.md are all done. Decided by the owner | 3.2, 3.6 | K129, K130, K131, K132 |
| D79 | Track C of docs/tasks.md, C1 to C8, is the plan for the first working mouse. For that milestone `bluetoothd` uses the adapter graph that `/etc/rc.d/bluetooth` builds, as `hcsecd` and `bthidd` do; building it through `libnetgraph` stays in Phase 2a. Decided by the owner | 3.6, 3.7 | D78 |
| D80 | Task C1 is done (K133): `priv.c` passes tests 1 to 3 of docs/casper.md section 9. The other commands' tests with real sockets wait for C8. Decided by the owner | 3.6 | K133 |
| D81 | Task C2 is done (K135): `hci.c` passes its tests with event bytes over a socket pair, damaged ones among them. Setting the event masks so that LE events arrive on a stock system (K135) belongs to C3's `start`. Decided by the owner | 3.2 | K135 |
| D82 | Task C3 is done (K136, K137): the LE engine's connections pass their tests, with a link that drops at each step and a refused key. The tests use the real `hci.c` with the test playing the adapter, in place of a fake `hci.c`, as agreed. Decided by the owner | 3.2 | K136, K137 |
| D83 | Task C4 is done (K138): pairing works through the engine with the test device, cancelled and dropped at each step. Pairing over a link already encrypted ends with `EALREADY` for now (K138) | 3.2 | K138 |
| D84 | The name the LE GATT server gives devices is the one FreeBSD gives an adapter for Classic: the host name and the adapter, such as `host (ubt0)` (`/etc/rc.d/bluetooth`), and it can be configured: `le_set_name()` now, and the daemon reading `local_name` from the adapter's configuration as `rc.d/bluetooth` does, in C6. Decided by the owner | 3.2 | K139 |
| D85 | Task C5 is done (K139): the simulated mouse's reports arrive as events, and a drop during setup ends cleanly. Decided by the owner | 3.2 | K139 |
| D86 | Task C6 is built in one piece, as planned (K140). Releasing what is held when a device sleeps (bthid.md, section 6) waits for a later task, with a HID descriptor parser; SET and GET are answered EOPNOTSUPP until feature reports; start-up sets the reconnect list once; device names come from scans; for the first working mouse the daemon runs as root with its privileged part in the same process. Decided by the owner | 3.2 | K140 |
| D87 | Task C6 is done (K140): tests with a fake engine giving events in any order, and a fake `/dev/bthid`, pass. Decided by the owner | 3.2 | K140 |
| D88 | Task C7 is built in one piece, as planned (K141): `watch` is added to the requests of the first working mouse; root has Control and anyone else View until the group check; cancelling an ended request replies `ok`; empty `abilities` and `warnings` are left out; `btctl` is only built until C8. Decided by the owner | 3.2 | K141 |
| D89 | Task C7 is done (K141): the tests of client.md section 10 that apply pass, damaged messages among them. Decided by the owner | 3.2 | K141 |
| D90 | Fix FreeBSD's `ng_l2cap` so that a packet answered inside L2CAP (the opening of an LE fixed channel) starts the next queued command, instead of working round it in `bluetoothd` by opening SMP and ATT one after the other. Decided by the owner | 3.2 | K143 |
| D91 | `forget` also lets go of the device's link, through a new engine request, `le_disconnect`, as docs/engine.md's `disconnect`. Decided by the owner | 3.2 | K148 |
| D92 | `le_disconnect` ends a link that is up with HCI_Disconnect, reason Remote User Terminated Connection, since the kernel ends by itself only links it made. Decided by the owner | 3.2 | K149 |
| D93 | Of the draft tracks D and E in docs/tasks.md, tasks L1 (`bluetoothd`'s Makefile builds `tests/`) and L2 (client.md section 11 brought in line with what exists) are agreed; the rest stays a draft for review. Decided by the owner | 3.2 | K162 |
| D94 | Task D1 of the draft track D (the LE event mask constants in `ng_hci.h`) is agreed; the rest of tracks D and E stays a draft. Decided by the owner | 3.1 | K2, K163 |
| D95 | Task D1 is done (K163): the LE event mask constants in `ng_hci.h` match Core, Vol 4 Part E, §7.8.1, checked constant by constant; nothing uses them, so nothing changes on the laptop. The Phase 1b box "the event constants match the specification" is ticked. Decided by the owner | 3.1 | K2, K163 |
| D96 | The day of use of K158 goes on across restarts of `bluetoothd`, including newer builds, while other work continues: what is judged is how the mouse and keyboard behave in use. Each restart, with the build's SHA-256 and the time, is recorded, and each stop or start is still asked first. A kernel restart is not part of this. Decided by the owner | 3.2 | K158 |
| D97 | Task E1 of the draft track E is agreed as proposed: `priv.c` registered as `bluetoothd.casper`, the calls going over its channel, the in-process path kept for builds without Casper, a lost service making `bluetoothd` exit; tests 1 to 3, 6 and 7 of casper.md section 9, and a laptop check through D96. The rest of tracks D and E stays a draft. Decided by the owner | 3.6 | K164, K165 |
| D98 | Task E1 is done (K164 to K166): `priv.c` runs as `bluetoothd.casper`, tests 1 to 3, 6 and 7 of docs/casper.md section 9 pass through the channel, and the mouse and keyboard work through it on the laptop. Both processes are still root until E2. Decided by the owner | 3.6 | K165, K166 |
| D99 | Users and groups that `bluetoothd` needs, such as `_bluetooth`, are made with the command-line tools (`pw(8)`), never by patching `etc/master.passwd` or `etc/group`; FreeBSD's `etc/` files are not imported for them. Task E3 of the draft is changed to match. Decided by the owner | 3.6 | |
| D100 | Tasks E2a (logging through the `system.syslog` Casper service, as `rtsold` and `dhclient` do) and E2b (the startup order of docs/casper.md section 7, dropping to `_bluetooth` and entering capability mode) are agreed, with E3 as D99 changed it; `_bluetooth` takes user and group number 27, free in base, in the ports lists and on the laptop; the people's group `bluetooth` and its number wait for E5. Decided by the owner, on the assistant's suggestions | 3.6 | D99 |
| D101 | Task E2a is done (K167 to K170): `bluetoothd` logs through `system.syslog`, the tests pass unchanged, and on the laptop the log is as before, `-d` and the pid included. Decided by the owner | 3.6 | K168, K169, K170 |
| D102 | Tasks E2b and E3 are done (K171, K172): `bluetoothd` runs as `_bluetooth` (uid and gid 27, made with `pw`) in capability mode, and the mouse and keyboard work under it. Decided by the owner | 3.6 | K171, K172 |
| D103 | `/etc/rc.d/bluetooth` keeps building and taking down the adapter's graph and sending its HCI set-up, as in stock FreeBSD; `bluetoothd` uses the finished graph, attaches again when it reappears, and sends only its own LE set-up. Building it through `libnetgraph` (`adapter_attach` building, `adapter_detach`) is dropped: the races it was meant to avoid were never seen, and it would add code to the root service. Corrects the roadmap's summary ("Netgraph graph lifecycle"), 3.5 and Phase 2a step 1, and casper.md section 3; keeps D79's arrangement. Decided by the owner | 3.5, 3.6 | K40, D79 |
| D104 | The goal is to switch between FreeBSD's base Bluetooth stack and this one as seamlessly as possible. `fbsd-ble` was a proof of concept and middle step: it is never installed at the same time as this stack, and nothing is designed for living beside it; the laptop's current `fbsd-ble` install is only the test bed's state. Corrects roadmap 3.7's `devd` row (no rule of our own, after D103). Decided by the owner | 3.7, O4 | D103 |
| D105 | `hcsecd` does not run beside `bluetoothd`: Classic devices such as the speaker wait for Phase 3, when `bluetoothd` handles both. `bth` refuses while base's `hcsecd` or `bthidd` runs or is enabled (E4a). Decided by the owner | 3.7, O4 | D104 |
| D106 | E4a and E4b agreed as in docs/tasks.md; E4c added (base's `hcsecd` and `bthidd` on our kernel). The AX201 fix (S2 `71d5549`) is kept in this project as its own driver patch, task L3, since it belongs to neither stack; corrects docs/reuse.md's "drop". How E4b notices the adapter going is still being discussed. Decided by the owner | 3.7 | K46, K173, K174 |
| D107 | E4b notices its adapter going and coming back by checking every 5 seconds (option A); listening to `devd` may be added later if the delay matters. Decided by the owner | 3.5 | K173, K176 |
| D108 | E4b tells a rebuilt graph from the old one by Netgraph's node ID: `adapter_attach` also returns the ID of `ubtNhci`, and a new read-only service command, `adapter_id`, returns its current ID or `ENXIO`; compared every 5 seconds. Not chosen: reading back the auto-connect setting, ambiguous whenever it is meant to be off. Decided by the owner | 3.6 | K176, D107 |
| D109 | Task L4: HID setup on a link waits until its ATT channel has connected, fixing the devices lost after a crash restart (K180); done before E4a's stop test. Decided by the owner | 3.10 | K180 |
| D110 | Tasks E4a and L4 are done (K178, K179, K181 to K183): `bluetoothd` starts and stops through `bth`, refuses beside the base stack, leaves auto-connect off when stopped, is restarted by `daemon(8)`, and its devices come back by themselves after a crash. Decided by the owner | 3.5, 3.10 | K178 to K183 |
| D111 | Task E4b is done (K184 to K188): `bluetoothd` waits for its adapter's graph, notices within 5 seconds when it goes or is built again, waits until `rc.d/bluetooth` has finished, and attaches again; both devices come back without pairing again. Decided by the owner | 3.5, 3.7 | K184 to K188 |
| D112 | Tasks E4c and L3 are done (K194, K195): base's `hcsecd` and `bthidd` run on our kernel and the switch back needs no restart; the AX201 fix is kept as its own patch to `ng_ubt_intel.c`, and builds the `ng_ubt.ko` in use. Decided by the owner | 3.7 | K194, K195 |
| D113 | Task E5 as written out: the client socket 0666; Control for root and members of the group `bluetooth`, gid 28, made with `pw` (D99, D100), its number looked up before the sandbox, root only without it; a full list of 16 groups without it gives View, logged; 16 of the 64 places kept for Control. Agreed by the owner | client.md 2, 3, 9; casper.md 7 | K12, K47 |
| D114 | Task C8, and with it the first working mouse, is done: every box of the milestone is met (K149, K150, K151, K152, K153, K155, K156, K198), and the boxes are ticked in docs/checklists.md. Decided by the owner | checklists.md | K198 |
| D115 | Phase 1b as rewritten, without a fake controller: D4 first (ATT and SMP need `PRIV_NETBLUETOOTH_RAW` on connect, a `sysctl` turns the check off, its own patch; tested on the laptop); then D3 (the remaining SSP events accepted quietly; checked by reading, shown on hardware in Phase 3); then D2a (`ng_hci` keeps the LE buffer and counts LE links against it, or the shared one if the length is 0; `get_le_buffer` for `ngctl`; `bluetoothd` sends LE Read Buffer Size on attach) and D2b (`NODE_UP` carries the LE size and L2CAP cuts LE packets to it; checked by reading). Each kernel change: commit, push, restart onto `kernel.btupdate`. Agreed by the owner | 3.1, checklists.md Phase 1b | K1, K3, K7, K8, K37, K199, K200 |
| D116 | Task D4 is done (K201 to K203): connecting to ATT or SMP needs `PRIV_NETBLUETOOTH_RAW`, and the `sysctl` `net.bluetooth.l2cap.sockets.seq.le_fixed_privileged` at 0 turns the check off; on the laptop an ordinary user got `EPERM`, root and the user with the `sysctl` at 0 got past the check, and both devices still work under `bluetoothd`, confirmed by the owner. The Phase 1b box is ticked in docs/checklists.md. Decided by the owner | 3.1, checklists.md Phase 1b | K201, K202, K203 |
| D117 | Task D2 (D2a and D2b) is done (K205 to K210): `ng_hci` counts LE links against the LE buffer that LE Read Buffer Size reports, `bluetoothd` sends the command at start, and L2CAP cuts LE packets to the LE size (checked by reading). On the laptop the counts started at 251 × 6, went from 6 to 0 and back under use, came back to 6 with nothing pending at rest, left the ACL count at 4, and stayed right through a restart of `bth` with links open and a keyboard switched off and on; both devices worked, confirmed by the owner. Packets moved or given back while in flight were not shown (K210). The Phase 1b box is ticked in docs/checklists.md. Decided by the owner | 3.1, checklists.md Phase 1b | K205, K206, K207, K208, K209, K210 |
| D118 | Task D3 is done for Phase 1b, by reading (K204, K211): `ng_hci` accepts all eight SSP events of Core §7.7.40 to §7.7.49 quietly. Showing it on hardware waits for Phase 3, as the task says, with a phone (and a Classic keyboard for the passkey notifications) and `ng_ubt`'s input error count as the measure; a box for it is added to Phase 3 in docs/checklists.md. With D116 and D117, every Phase 1b box is ticked. Decided by the owner | 3.1, checklists.md Phase 1b and 3 | K204, K211 |
| D119 | Task E5 is done (K196, K197, K212): the client socket is open to all, Control for root and members of the group `bluetooth`, View otherwise, decided once from `LOCAL_PEERCRED`; 16 of the 64 places kept for Control; tests 3, 4, 5 and 7 of client.md section 10 pass, and on the laptop a member got Control and others View. No Phase 2a box is ticked by it alone: the client tests box needs tests 1 to 7 and 9, the milestone box waits for E8. Decided by the owner | client.md 3, 9, 10 | K196, K197, K212 |
| D120 | Task E6 split, after reading client.md sections 5 to 8 and 11 against `client.c`, `daemon.h`, `engine.h` and `btctl.c` (K213): E6a devices (`connect`, `disconnect`, `device-set`, `alias`, and `btctl` for them); E6b adapters (`adapters`, `adapter` events, `refresh`, `adapter-set`, and `btctl`), its four open questions decided before it is planned; E6c abilities and their two warnings, out of Phase 2a, since they need a HID descriptor parser, planned with D86's release of held keys. E6's old Done when, tests 1, 2, 6 and 9, already passes from the milestone, so each part has its own. E6a is planned first. Agreed by the owner | client.md 5 to 8, 10, 11; settings.md | K213, D86 |
| D121 | Task E6a as planned: `connect` for known devices with `le_connect()` and the saved key, replying once the link is encrypted (`ok` if already connected, `unreachable`, `rejected`, `no-device`); `disconnect` marks the device kept away in memory, rebuilds the reconnect list without it, then ends the link, and always replies `ok`; a restart clears the mark; `device-set` needs `alias` or `reconnect`, saves `reconnect` and rebuilds the list without ending a link, cleans the alias as names are and saves it, an empty one removing it; `alias` in device lists and events; `connect`, `disconnect`, `device-set` in `features`. `btctl connect`, `disconnect`, `set DEVICE reconnect on|off`, `set DEVICE alias TEXT`, a device named by ID, name or alias (also for `forget`), two matches refused with their IDs, `btctl devices` showing the alias. settings.md and client.md section 5 brought in line. Tests: `levels`, key checks and `damaged` in `client_test`; `daemon_test` for each rule of settings.md; a small test of `btctl`'s name matching; clean build, ASan and UBSan. On the laptop, after commit, push and a written plan, and with the owner's agreement to restart `bth`: disconnect, connect, reconnect off and on, no addresses recorded. `connect` without pairing, for a device only found, moves to Phase 2b with the GATT requests (client.md section 11): it is of no use before them; in E6a such a device gets `no-device`. The kernel already lets a direct connection go ahead of the background one (`ng_hci_le_initiate()`). Agreed by the owner | client.md 5, 11; settings.md | K213, D120 |
| D122 | Task E6a is done (K214 to K218): `connect`, `disconnect` and `device-set` with `alias` and `reconnect`, and `btctl connect`, `disconnect` and `set`, a device named by ID, name or alias. Tests: client.md test 3 covers the three requests at both levels, `daemon_test` each rule of settings.md, test 1 damaged versions of them, `match_test` btctl's naming; ten deliberate breaks caught. On the laptop, disconnect, connect, reconnect off and on, and an alias all as planned, after the fix of K216 for a disconnect shown as still connected. No Phase 2a box is ticked by it alone: the client tests box waits for E6b. Decided by the owner | client.md 5; settings.md | K214, K215, K216, K217, K218 |
| D123 | Task E6b as planned, with the owner's answers to D120's questions. `powered` off lasts until `bluetoothd` restarts, kept in memory; a permanent off is `bth_enable` (later `bluetooth_enable`) in `rc.conf`, which needs root, and stops the daemon. `adapter-set name` is saved in `/var/db/bluetooth/<address>/adapter`, as store.md section 1 planned, and wins over `local_name`; cleared, `local_name`, then "host (ubt0)". `adapter-set` takes no `default` until Phase 3; listings keep `default`, true for the one adapter. `refresh` and `btctl refresh` only: a `devd` rule, or the rc.d `resume` keyword as `/etc/rc.d/ntpd` uses through `/etc/rc.resume`, is chosen in Phase 2b with the rc.d work; nothing in `/etc` changes. Plan: `adapters` (View; none while the adapter is missing); `adapter` events when it appears, goes (address and `removed`) and its name or `powered` changes; `refresh` (Control) runs the adapter check at once, at most once a second, the reason only logged; `adapter-set` (Control): another address or no adapter `no-adapter`, `default` or no key `bad-request`; the name cleaned as an alias, at most 248 bytes, used by new links' GATT servers, open links and the Classic name set by `rc.d/bluetooth` unchanged; `powered` false: scans and waiting connects and pairings end `powered-off`, the reconnect list emptied, every link ended, new `scan`, `connect` and `pair` refused `powered-off`, and off stays off when the adapter returns; true sets the list again. The adapter file: `bluetooth-adapter 0`, `name`, format and safe writing as device files, a damaged one ignored and logged. `btctl adapters`, `adapter powered on|off` (warning that Bluetooth keyboards and mice stop), `adapter name TEXT`, `refresh [resume]`; `watch` shows adapter events. Documents: client.md 5 and 11, settings.md, store.md. Tests: client.md tests 3 and 1 for the new requests, `daemon_test` for each rule, the store's tests for the adapter file, breaks, clean build, ASan and UBSan. On the laptop, with its own plan: `adapters`, a name set and cleared, powered off and on, `refresh`; the adapter going and returning stays with E4b's tests. Decided by the owner | client.md 5, 11; settings.md; store.md 1 | D120, D103, D104, D107 |
| D124 | Task E6b is done (K219 to K222): `adapters`, `adapter` events, `adapter-set` with `name` and `on`, `refresh`, and `btctl adapters`, `adapter on|off`, `adapter name`, `refresh`. Off is named for what it does: the adapter keeps its power, which HCI cannot take away, and is left unused; `powered` became `on` and `powered-off` `adapter-off`, corrected from D123. Really powering it down is in the roadmap's "Revisit later", to be planned, after a first try of `usbconfig power_off` on the laptop. With E6a, client.md tests 1 to 7 and 9 pass for the requests section 11 gives Phase 2a: that Phase 2a box is ticked. The renamed commands were tested without a radio; the behaviour, before the rename, on the laptop (K221). Decided by the owner | client.md 5, 8; settings.md; store.md 2 | K219, K220, K221, K222, D123 |
| D125 | Task E7 as planned: damaged radio data at every step, in `le_test` through the whole engine (`le.c`, `hci.c`, `gatt.c`, `hogp.c`, `le_pairing.c`) with the simulated device: (1) each ATT response of a full HID setup cut to each shorter length, each byte flipped, random, oversized, an error, or missing (the ATT timeout); (2) each SMP PDU from the device, Just Works and passkey, cut, flipped, random, oversized, the wrong code, sent twice; (3) the HCI events of connecting and encrypting cut, flipped, random; (4) HID notifications of length 0, 1, the largest, one over, unknown handles, before ready, and in `daemon_test` reports of every length to the fake `/dev/bthid`; (5) seeded random rounds at each step, a few seconds in all. Each case: no crash under ASan and UBSan, every request ends exactly once, keys only from a pairing that succeeded, no descriptor left, and the same engine then sets up an undamaged device fully. No new policy for damaged data: where the code ends the link now it still does; a request that never ends is fixed by ending that link with an error; each fix with a K entry and a test that fails without it. Kernel parsing (`ng_hci`, `ng_l2cap`, `bthid`) is out, a later task of its own. Done when all pass in a clean build and under ASan and UBSan, and deliberate breaks are caught; no laptop step. Written all at once, as the owner asked. Decided by the owner | engine.md 4 (rule 5), 8; client.md 10 | D120 |
| D126 | Task E7 is done (K225, K226): damaged ATT, SMP and HCI data at every step and HID reports of every shape, through the whole engine, with the simulated device; the rules include that what waits ends by itself; one hang found and fixed, Encryption Change now waited for 45 s; a gap in `gatt_test` closed; eleven deliberate breaks caught, four of them only by older unit tests, as K225 says. The Phase 2a box on damaged radio data is ticked. Kernel parsing stays a later task (D125). The fix is not yet on the laptop: E8 brings it. Decided by the owner | engine.md 2 (rule 3), 8 | K225, K226, D125 |
| D127 | Task E8 as planned, on the laptop, each root step asked first: (0) E7's build (`74e0549`) into `obj/prog`, the running one kept in `obj/prog-before-e7/`, `bth` restarted; (1) `procstat`: `bluetoothd` uid and gid 27, that group only, capability mode, the root service and syslog service root; (2) casper.md test 4 whole: `procstat -C` rights of each descriptor against casper.md's list; (3) test 9: `hccontrol read_bd_addr` and `read_connection_list`, `l2control read_channel_list`, reading only; (4) test 10: the keyboard off, `btctl connect` to it waits while the mouse keeps moving and `btctl devices` answers at once, the keyboard on ends the connect; (5) the milestone again: `nobody` may list but not forget; the mouse forgotten stays away; paired again with `btctl scan` and `pair -y`, pointer, buttons, wheel and keyboard checked; after its sleep a click brings it back with the same input device; back after a restart without pairing; a time of use chosen by the owner, the log without warnings. Privileged actions through one interface follow from capability mode; the adapted tests are E7's run. Risk: a failed pairing leaves the mouse forgotten until one succeeds. Done when 1 to 5 pass; then the three open Phase 2a boxes. No addresses recorded. Decided by the owner | casper.md 9; checklists, milestone and Phase 2a | K172, K187, D126 |
| D128 | Task E8 is done (K227, K228): on the laptop, `bluetoothd` as `_bluetooth` in capability mode with the descriptor rights of casper.md, base's tools beside it, a connect to an absent device not holding anything up, `nobody` refused, the mouse forgotten, paired again, back from its sleep with the same input device and after a restart, and 30 minutes of use without a fault. The three open Phase 2a boxes are ticked (casper.md test 11 waits for a second adapter): Phase 2a is complete. Seen, not faults: the kqueues and Casper channels keep every right; found devices end with their scan, which E9 changes. Decided by the owner | casper.md 9; checklists, Phase 2a | K227, K228, D127 |
| D129 | Task E9, after E8, from what K228 showed: `btctl pair` after a finished scan answered `no-device`, as found devices ended with their scan. The owner noted that a device's pairing mode lasts longer than a short scan, and its address changes only when pairing mode starts again, so a scan's ID is usually still good after it. Part 1: `bluetoothd` keeps found devices 60 s after their scan ends (a length chosen by the owner; no specification sets it), freed by the 5-second check and when looked up, a device seen by a new scan kept while it runs; the limit of 64 and a device being paired stay as they are; client.md section 4 changed to match. Part 2: `btctl pair NAME [-y] [-t seconds]`, for a name or alias no known device has, scans, 30 s by default, waits 2 s after the first match, refuses and lists them when two or more share the name, pairs while the scan runs, then ends it; a known name or an ID as before; an expired ID gets a message saying to scan again or pair by name. settings.md gains "Pairing a device". Tests: `daemon_test` (pair works at 59 s, ENOENT at 61 s, a new scan keeps the ID), the choice in `match.c` with cases in `match_test`; clean build and sanitizers, deliberate breaks. On the laptop: the mouse forgotten; scan, then pair by ID within the minute; forgotten again; `btctl pair "KM BT5.0" -y` in one command. Decided by the owner | client.md 4; settings.md | K228, D128 |
| D130 | Task E9 is done (K229, K231): found devices kept 60 s after their scan, and `btctl pair NAME`, both shown on the laptop, with the tests passing and ten breaks caught. Pairing a known device again by its name is left to `btctl forget` first, as settings.md says. Decided by the owner | client.md 4; settings.md | K229, K230, K231, D129 |
| D131 | Task E10, from K232: names given to the kernel are printable ASCII. `bthid.c` passes `hw.name` through `bthid_printable()` (0x20 to 0x7e, anything else `?`), as the description already is, so the kernel holds to bthid.md's rule even against a taken-over `bluetoothd`; `hid.c`'s `make_name()` uses the same rule, so the log line and the kernel agree. Names sent to clients keep their UTF-8, cleaned as before. ASCII chosen by the owner over keeping valid UTF-8 in the kernel: simpler, accents shown as `?`. Tests: `hid_test` names with C0, DEL, C1 in UTF-8, invalid UTF-8 and accented letters; the `bthid` test program sends a name with escape codes and checks the `%desc` of `bthid` and the driver below it. bthid.md updated. On the laptop, with its own plan: `bth` stopped, `bthid.ko` reloaded, the test run, `bth` started, both devices checked. Decided by the owner | bthid.md; client.md 4 | K232 |
| D132 | Task E10 done, by the owner's decision: the kernel and `bluetoothd` both give the kernel printable ASCII names, the tests catch the old behaviour, and the laptop check passed (K233, K235). E10's `bluetoothd` goes onto the laptop at the next `bth` restart. |
| D133 | Phase 2b as track F, in the order of K236: F1 starting at boot, F2 suspend and resume, F3 a HID descriptor parser (held keys, E6c), F4 the GATT cache, F5 private address resolution, F6 GATT reads (battery, a non-HID device), F7 manual pages, F8 the remaining client tests. F1 as planned: the switch stays `bth_enable` with `hcsecd` and `bthidd` off and the refusal; `bth` loads `bthid` through `required_modules`, `bthid.ko` in `/boot/kernel.btupdate`; `service bth refresh`; a `devd` rule in `/usr/local/etc/devd/bth.conf` (D123's), checked against devd.conf(5) first; the start after a restart confirmed by reading; settings.md "Starting at boot"; roadmap 3.7's "No `devd` rule of our own" corrected. `kernel.btupdate` stays a boot-menu choice. Laptop steps each asked first. The base-stack compatibility check stays in Phase 3. Decided by the owner | 3.7, 3.10 | K236, D123 |
| D134 | F1 has no `devd` rule of its own, since `devd` runs only the highest-priority matching rule (K237) and ours would replace base's: `bluetoothd`'s 5-second check stays, and settings.md shows sysadmins an optional rule that repeats base's actions and adds `service bth quietrefresh`, with its cost. Roadmap 3.7's "No `devd` rule of our own is needed" stands. Decided by the owner | 3.7 | K237, D123, D133 |
| D135 | F1 installs into `/usr/local` rather than running from `/home`, since `bth` will start at boot: `tools/install-bth.sh` installs the programs, the script and `bthid.ko`, keeping the previous copies in `/var/backups/bth/`; `bth_bluetoothd` is removed from `rc.conf`, so the script's defaults apply. Each new build is installed by a root step, asked each time. Decided by the owner | 3.7 | K238, D133 |
| D136 | Task F1 is done, by the owner's decision (K240 to K245): `tools/install-bth.sh` installed into `/usr/local`, `service bth refresh` answered, and a restart into `kernel.btupdate` started `bth` by itself, loading `bthid`, with both devices back and the keyboard typing at a text login prompt; settings.md's "To use this one" was run word for word, the rest of "Starting at boot" checked by reading. On the normal kernel `bth` stops at "Unable to load kernel module bthid". CLAUDE.md's "the normal kernel shows no `ubt0`" corrected: after a warm restart the stock `ng_ubt` attached it, probably because the adapter kept its firmware (K244); a start from power off is unchecked. Decided by the owner | 3.7, 3.10 | K240, K241, K242, K244, K245, D133, D134, D135 |
| D137 | Task F2 as planned in docs/tasks.md: readings first (ACPI suspend reaching `bthid` under `root`; `bluetoothd`'s clock and `kqueue` timers across S3, looked up; links and waiting requests when the adapter is gone on waking, against E4b), any fault fixed with tests before the laptop; then on the laptop, each root step asked first, `acpiconf -s 3` with both devices connected, with the mouse asleep or off, and several in a row. Noticing a resume at once: option (a), nothing new, E4b's 5-second check; not chosen for now, (b) the `resume` keyword in `rc.d/bth` so that `/etc/rc.resume` runs `btctl refresh resume` (`libexec/rc/rc.resume`, `sbin/devd/devd.conf` lines 95 to 99), which probably runs before `ubt0` returns (K176); taken up only if the test shows a delay that gets in the way. Roadmap 3.7's `service bluetooth resume` noted as the later replacement's. Decided by the owner | 3.7, 3.10 | K31, K82, K84, K176, K188, D123, D133 |
| D138 | The kernel fault of K248, parked periodic timers after `resume_all_proc()`, is worked around only while testing on 15.1: it is fixed in `CURRENT` (`d36369e0f0f5`), which the code is written against, and 16.0 will have it. The workaround is one line in the laptop's `/etc/rc.resume` sending `SIGCONT` to `bluetoothd` (K249), outside the repository and removed when the laptop moves to 16 (docs/testing.md, section 1). Not chosen: a one-shot check timer in `bluetoothd`, a 15.1 workaround in code meant for `CURRENT`; upstream's fix in `kernel.btupdate`, a kernel rebuild and restart for the same result. Roadmap 3.7's list of 15.1 differences gains it. Step (1) of K247 is repeated, then (2) and (3). Decided by the owner | 3.7 | K246, K247, K248, K249, D137 |
| D139 | Task F2 is done, by the owner's decision (K246, K248 to K251): after `acpiconf -s 3` and the power button, `ubt0` left and returned, `bluetoothd` logged it going and back with the same pid, and both devices came back without pairing, with the same input devices, `hms1` kept while the mouse was off; 17 s and 19 s from "resumed at" to "is back", 12 s of it `rc.d/bluetooth`'s. Two suspends in a row with D138's workaround are enough for "several", by the owner; long runs stay with Phase 3, step 3. Not shown: that the `rc.resume` line rescued a parked timer in either run. No code changed, so no tests. The 12 s noted in docs/tasks.md, section 7, for after F2. The checklist box "Both survive laptop suspend and resume" ticked. Decided by the owner | 3.7 | K246, K248, K249, K250, K251, D137, D138 |
| D140 | Task F3 split into F3a, held keys released when a device drops out (D86, bthid.md section 6), planned in full in docs/tasks.md, and F3b, E6c's abilities, planned after it. The Report Map is read with base's `libusbhid`, not a parser of our own: BSD-2-Clause in every file, written by Lennart Augustsson for NetBSD in 1999 to 2001 and imported into FreeBSD on 2000-06-11 (`9e2046dfecbb`), maintained in FreeBSD since; base's `bthidd` links it; the kernel's `sys/dev/hid/hid.c` comes from the same NetBSD code. Read in S1, not yet checked in detail (F3a's reading). HID constants are cited from `sys/dev/hid/hid.h`; the USB-IF's HID specification and Usage Tables are not added. `keyboard-without-code` goes by the advertised `kind`, since ordinary mice declare a keyboard in their Report Map (K17). The tests may hold the owner's two devices' Report Maps, which carry no addresses or keys. Decided by the owner | client.md 6; bthid.md 6 | K17, K236, D86, D120, D133 |
| D141 | A Report Map that `libusbhid` cannot lay out (K252 (3) and (2): a variable item of more than 255 fields, more than 63 report IDs) releases nothing: the device works as before and `bluetoothd` logs one warning. Found by counting report IDs and by a walk of the item headers of our own for any Report Count above 255. Not chosen: patching `libusbhid` as the kernel was (`7d5c3cf5c4aa`), which would make `bluetoothd` on 15.1 depend on a changed base library; ignoring it. Releasing at wrong positions could move a stick or touch point, which bthid.md section 6 forbids. Decided by the owner | bthid.md 6 | K252, K253, D140 |
| D142 | Release reports leave fields on a vendor's usage page, 0xFF00 to 0xFFFF, unchanged, so a report holding only vendor fields is never written: their meaning is not known, and an all-zero message made up by `bluetoothd` could mislead a program reading `hidraw`. Seen on the K580, report ID 0x11, page 0xFF43, an array by its flags (K254). Not chosen: bthid.md's table read literally, arrays to 0 whatever their page. bthid.md section 6 gains the row. Decided by the owner | bthid.md 6 | K254, K255, D141 |
| D143 | Task F3a is done, by the owner's decision (K252 to K257): `libusbhid` read; `hid_release.c` and its use in `hid.c`, with D141's refusals and D142's vendor pages; 227 of 228 tests, plain and under ASan and UBSan, among them the owner's two Report Maps; on the laptop a held key stopped repeating, and a drag ended, about 2 s after each device was switched off, and both came back with the same input devices. Not shown: the time until the link dropped, and the old `bluetoothd` doing the same. The checklist box "No key stays held down when a keyboard drops out while typing" ticked. settings.md's relative `-m` path (K256) left for a later fix. F3b is planned next. Decided by the owner | bthid.md 6 | K252, K253, K254, K255, K256, K257, D140, D141, D142 |
| D144 | Task F3b planned in full in docs/tasks.md. The `pair` reply goes out when the keys are saved (`le.c:976`), before HID setup reads the Report Map, so it carries only `warnings`, and the abilities follow in a `device` event: option (b); not chosen, (a) holding the reply until HID setup ends. client.md section 6 is reworded to match. Names: `pointer`, `keyboard`, `gamepad`, `system-keys`, `consumer-keys`, and `touch` and `pen` for digitizers. `keyboard-without-code` goes by the advertised kind (D140) and an unauthenticated key. The advertised kind is saved at pairing too, outside E6c, since nothing writes store.md's `kind` line and both devices show `unknown` after a restart. Decided by the owner | client.md 6, 7; store.md 2 | K17, K254, D120, D140 |
| D145 | Task F3b done, and with it F3. Its "Done when" judged met by the owner: the reading in K258; the code and tests in K259, 231 of 232 passing plain and under ASan and UBSan; on the laptop (K261) both devices show the abilities their Report Maps give, and the K580, paired again, shows kind `keyboard` after a restart of `bth`. Caveats: `keyboard-without-code` given and `abilities-changed` are tested only with the fake engine, since neither device can cause them; the mouse was not paired again and stays `unknown`; `btctl`'s new output was checked by eye only. Decided by the owner | docs/tasks.md (F3b) | K258 to K261, D144 |
| D146 | F4 split. F4a first: measure how long a paired device takes from link to usable, split into encryption and reading its HID services, with one `info` log line that stays. F4b, the GATT cache, is planned in full only if those times show it worth its file format and change detection, and covers paired devices only, since only those are reconnected; store.md section 5's row for known devices that are not paired waits until something needs it. Decided by the owner | store.md 5; engine.md 4 | K54, K236, D133 |
| D147 | F4a's times (K265: reading the HID services is 75 to 87 percent of the wait, about 1 s for the mouse and 2.1 s for the K580) judged worth a cache; F4b planned in full in docs/tasks.md as proposed. Notifications are always turned on again on a cached connection, although a bond keeps them (K266), since `bluetoothd` turns them off when it stops. The Report Map is checked once per start of `bluetoothd`, in the background, as store.md section 5 says; not chosen, on every connection, for the device's battery. Decided by the owner | store.md 4 to 6; engine.md 4 | K54, K265, K266, D146 |
| D148 | Task F4b done, and with it F4, by the owner's decision on K267 to K271: the tests pass (243 of 244, plain and under ASan and UBSan); on the laptop the K580 usable about 0.9 s after a wake instead of 2.42 s, the mouse 0.73 to 0.80 s instead of 1.27 to 1.52 s; a deleted cache rebuilt. Caveats: Service Changed, a different Database Hash and a changed Report Map tested only with the simulated device; the background check logs nothing when nothing differs, so that it ran after a restart is inferred | Phase 2b, 2; store.md 5 | K267–K271, D146, D147 |
| D149 | F5 split: F5a finds out (the specification, `ng_hci` and `ng_l2cap`, the AX201's supported commands, the saved devices' address types) and proposes (A) controller resolution or (B) resolution in `bluetoothd`; F5b writes it. Neither of the owner's devices uses private addresses, so F5b is tested with simulated devices only, by the owner's choice | Phase 2b; checklists.md, private address box | K140, K236 |
| D150 | F5b: controller-based resolution, (A), as K272 found the AX201 supports it and the kernel needs no change: the resolving list written inside the reconnect-list sequence, every entry in device privacy mode, our own address staying public; planned in full in docs/tasks.md | Phase 2b; checklists.md, private address box | K272, D149 |
| D151 | Task F5b done, and with it F5, by the owner's decision on K273 to K275: the tests pass (248 of 249, plain and under ASan and UBSan); on the laptop resolution on for the K580, which reconnected after a wake and a restart in device privacy mode, and the mouse unaffected; the checklist's private address box ticked on simulated tests, as D149 allowed. Caveats: a changing private address never seen on hardware; the list size not read, and the list taken as empty until a device with an IRK needs it (K273) | Phase 2b; checklists.md, private address box | K272–K275, D149, D150 |
| D152 | Phase 3 begins before Phase 2b's F6 to F8, which wait, by the owner's choice: a Classic speaker (UE BOOM 2, unpaired) is the first device. Track G: G1 finds out (no code), G2 the smallest Classic engine (inquiry, Just Works SSP, link keys saved and answered), G3 unmodified `virtual_oss` plays to it (roadmap 3.4, "Music First"). The letter C was taken by the first tasks. Also: the checklist box for waking without reading the GATT layout, met by K271, ticked now; it was missed at D148 | Phase 3, 1 and 2; 3.4 | D118, D133, D148 |
| D153 | G2 split: G2a, `classic.c` as a second engine with its own raw HCI socket, the adapter set up for SSP and extended inquiry, and a Classic scan; G2b, Just Works SSP pairing with the owner's agreement and link keys saved and answered. Planned in full in docs/tasks.md | Phase 3, 1; 3.13 | K276, D152 |
| D154 | G2a done, by the owner's decision: the tests pass (268 of 269, plain and sanitized) and the laptop test passed (K280). Changed from D153 on the way, as base: Simple Pairing Mode only read, not written (K279); it is off on the AX201, and why the write was refused is not known. Not known: whether the speaker's name came from its inquiry data. G2b's pairing method, legacy PIN as base or SSP as D153, is open | Phase 3, 1; 3.13 | K277 to K280, D153 |
| D155 | G2b split, by the owner's choice to get SSP working first: G2b1, Simple Pairing Mode written on by `bluetoothd` at each attach, after reading it, before LE's reconnect list, tested on the laptop after `service bluetooth restart ubt0`; G2b2, SSP Just Works pairing with legacy PIN pairing as the fallback (the PIN given to `btctl pair`, no default), planned in full after G2b1. Changes D153's G2b | Phase 3, 1; 3.13 | K279, K281, D153 |
| D156 | G2b1 done, by the owner's decision: tests pass (K285); on the laptop the adapter refused the mode while page scan was on (K284) and took it after a reset with scanning turned off around the write, page scan put back to 0x2, both HID devices working (K286). Caveats: scanning off around the write was added after K284, with the owner's agreement; `bluetoothd` stopping mid-sequence would leave page scan off until the next reset; why base's first reset failed in K286 is not known | Phase 3, 1; 3.13 | K284 to K286, D155 |
| D157 | G2b2 split, by the owner: G2b2a, SSP Just Works pairing and link keys, agreement as for LE, a PIN request declined with a clear error; G2b2b, the PIN fallback through client.md's `enter-pin` question and `answer`, not a PIN on the command line, planned after G2b2a | Phase 3, 1; 3.13 | K287, D155 |
| D158 | G2b2a done, by the owner: the speaker paired by SSP Just Works and still listed after a restart (K290); added on the way, each agreed: Link Key Requests and failed authentications logged (K291), declined pairing requests logged (K292), and each link to a paired Classic device authenticated and encrypted, since the speaker drops a link that is not (K293); a stored key answered and a tone played through unmodified `virtual_oss` (K294). Caveats: agreement given with `-y`, so `btctl`'s question not seen on hardware; two kernel warnings when the pairing link closed, unexplained (K290); `virtual_oss` needs an `/etc/bluetooth/hosts` name, its device names being at most 26 characters (K290). G2b2b waits until a device needs a PIN | Phase 3, 1; 3.13 | K290 to K294, D157 |
| D159 | G3 planned, by the owner: sound through unmodified `virtual_oss` as a laptop test with no code planned: music while the K580 and mouse are used, then the speaker switched off and on during play; a "Playing sound" section in docs/settings.md; done when both pass, the log has no warnings and the section is written, ticking three Phase 3 checklist boxes | Phase 3, 2; checklists.md, Phase 3 | K294, D158 |
| D160 | G3 done, by the owner: unmodified `virtual_oss` played music to the UE BOOM 2 without stutters while the K580 and mouse were used, and the sound stopped and came back by itself when the speaker was switched off and on, with no warnings (K295); "Playing sound" in settings.md. Three Phase 3 checklist boxes ticked. Caveats: a generated tune, not a recording; the speaker standing in for headphones; each step run once | Phase 3, 2; checklists.md, Phase 3 | K294, K295, D159 |
| D161 | The AVRCP task split, by the owner: G4a finds out (the specifications, what the UE BOOM 2 sends when its buttons are pressed, seen with a read-only monitor of L2CAP channel requests) and plans G4b, the code. Specifications AVRCP v1.6.3 and AVCTP V14 supplied by the owner (S17, S18) | Phase 3, 2; 3.4 | S17, S18 |
| D162 | Admitted as sources, by the owner: documents of other bodies that a Bluetooth SIG specification names as normative references and the SIG hosts, here the 1394 Trade Association's AV/C General Specification 4.1 and AV/C Panel Subunit Specification 1.1, named by AVRCP v1.6.3 (S19, S20). Used as the SIG's specifications are: formats and constants looked up and cited by section, no text copied, the files kept out of git (rule 12). Rule 1 extended | Rules 1, 12 | S17, S19, S20 |
| D163 | G4a done, by the owner: the UE BOOM 2 opens AVCTP to us after the audio starts, asks for track metadata (answered NOT IMPLEMENTED), and reports its own volume changes (EVENT_VOLUME_CHANGED); it sends no PASS THROUGH and seems to have no play or pause button (K296, K297). G4b put off, by the owner, until a device that sends PASS THROUGH is available; its design is kept in its row. Volume following goes with the `virtual_oss` handoff | Phase 3, 2; 3.4 | K296, K297, D161 |
| D164 | `virtual_oss` is not changed, by the owner. The audio handoff of roadmap 3.4 (the media socket passed to `virtual_oss` by `SCM_RIGHTS`) needed such a change, so it is dropped, and with it volume following through AVRCP. `virtual_oss` runs unmodified and opens its own connections, as in G3 (K295) | Phase 3, 2; 3.4; 3.6 | D160, D163 |
| D165 | G2b2b planned, by the owner: PIN pairing through the `enter-pin` question, with `btctl pair --pin` as well as a terminal question; and Secure Simple Pairing made switchable per adapter (`btctl adapter ssp off`, saved), so that the speaker can test PIN pairing on the laptop | Phase 3, 1; client.md 6; store.md 2 | D157, K281 |
| D166 | G2b2b is done, by the owner's judgement: PIN pairing (`btctl pair --pin`, or a typed PIN) and Secure Simple Pairing switchable per adapter (`btctl adapter ssp on\|off`, saved, used at the next start of the Classic engine) shown on the laptop with the UE BOOM 2 (K300). Caveats: the PIN Code Request was not seen directly, since the store keeps no key type; `btctl`'s typed PIN was not tried on hardware; the packed message carrying a PIN is freed unwiped; base's first adapter reset failed again, as K286 | Phase 3, 1 | K298 to K300 |
| D167 | F6 split: F6a the battery level, planned in docs/tasks.md and agreed; F6b the generic `gatt-` requests, a draft. The mouse and the K580 both have a Battery Service (their caches, read as root: K301) | Phase 2b; client.md 4 | D133 |
| D168 | F6a is done, by the owner's judgement: the battery level is read and notified, and `btctl` shows it (K302 to K304). The K580 showed 90%; the mouse refuses the read with Attribute Not Found (0x0A) though it declares it readable, and accepted notifications, so it shows a level only once it notifies one, which was not waited for. Not handled: more than one Battery Service | Phase 2b | K302 to K304 |
| D169 | F6b split: F6b1 connect, list and read, planned in docs/tasks.md and agreed; F6b2 write, watch and `gatt-changed`, a draft. The owner's Android phone with nRF Connect is the non-HID device. A `connect` without pairing makes no record, correcting client.md, since a phone's private address cannot be found again by one | Phase 2b, 4; client.md 4 | D121, D167 |
| D170 | Extended advertising split from F6b1's phone test: F6c1, the kernel connecting with LE Extended Create Connection and handling LE Enhanced Connection Complete; F6c2, bluetoothd scanning with the extended commands. F6c1 first, since the two kinds of command cannot be mixed (Vol 4 Part E 3.1.1). F6b1's phone steps wait for F6c2 | Phase 2b, 4 | K307, K308 |
| D171 | F6c1 planned in docs/tasks.md and agreed: the kernel handles LE Enhanced Connection Complete and, when a new node message says so, connects with LE Extended Create Connection; bluetoothd probes for it with the message, unmasks the enhanced event, and leaves extended connections off until F6c2 | Phase 2b, 4 | K308, D170 |
| D172 | F6c1 is done, by the owner's judgement: the tests pass (310 of 311, plain and sanitized, K309) and the laptop steps passed (K311): the kernel connected to the K580 with LE Extended Create Connection and read LE Enhanced Connection Complete; the mouse and K580 reconnected after the restart, a suspend and a restart of `bth`; the speaker played; the K580 paired again. Caveats: the enhanced event in everyday reconnects rests on 7.7.65.10, not seen on the wire; the first pairing try's `unreachable` is unexplained; `No connected socket found ... state=5` at each of the K580's reconnects on this build is unexplained; the mouse lagged and missed clicks at times after the last reconnect, which the owner thinks may be a low battery, unchecked (the mouse answers a read of its Battery Level with ATT error 0x0A, Attribute Not Found) | Phase 2b, 4 | K309, K310, K311, D171 |
| D173 | F6c2 planned in docs/tasks.md and agreed: bluetoothd chooses extended or legacy once, at the end of its LE start sequence, by LE feature bit 12, the kernel's setting and LE Set Extended Scan Parameters as the test, and then scans with the extended commands and decodes LE Extended Advertising Reports; reports split over several events are dropped, their reassembly left to F6c2b, a draft, to keep the task near 300 lines | Phase 2b, 4 | K308, K312, D170, D172 |
| D174 | F6c2 is done, by the owner's judgement: the tests pass (315 of 316, plain and sanitized, K313) and the laptop steps passed (K315): bluetoothd chose extended mode on the AX201, both devices reconnected through the kernel's extended background connection, the speaker played, and the owner's phone was found by name through an extended advertisement and its value read correctly. Caveats: scanning is on LE 1M only, so advertising on LE Coded is not seen; scans found fewer devices than the earlier legacy ones, not because of the decoder, cause unknown; data split over reports waits for F6c2b, a draft; the K580's `state=5` message (D172) still unexplained | Phase 2b, 4 | K312, K313, K314, K315, D173 |
| D175 | F6b1 is done, by the owner's judgement: its tests passed (K305), the K580's Battery Level read and a read in its HID Service refused (K307), and the owner's phone connected, listed and its value read correctly (K315), once F6c2 could see its extended advertising | Phase 2b, 4 | K305, K306, K307, K315, D169, D170 |
| D176 | The K580's `state=5` message is explained (K316) and nothing is changed, by the owner's choice: it is the K580's Battery Level notification sent before encryption, which the kernel rightly drops, since F6a turned those notifications on; it does not come from F6c1 as D172 and D174 left open. Not chosen: logging it at a lower level in the kernel, a kernel change for a log line | Phase 2b | K311, K315, K316, D172, D174 |
| D177 | F6b2 split, by the owner, as it came to about 1000 lines: F6b2a `gatt-write`, planned in docs/tasks.md and agreed; F6b2b `gatt-watch` with `value` events, and F6b2c `gatt-changed`, drafts, each tested on the phone before the next. Writes are limited to ATT_MTU-3 octets for now, correcting client.md's 512 for them; watches end with the link | Phase 2b, 4; client.md 5 | K317, D169, D175 |
| D178 | Task F6b2a done, by the owner's decision on K318 to K320: the tests pass (317 of 318, plain and under ASan and UBSan, sixteen deliberate faults caught); on the laptop the phone showed both writes as sent, and every refused write was refused without reaching it. Caveats: the K580's one slower reconnect (K320), not explained; the empty-value fix of F6b1 tested only on simulated devices; long writes not done, so a value is limited to ATT_MTU-3 (20 octets with the phone) | Phase 2b; client.md 5 | K318–K320, D177 |
| D179 | Small fixes skip docs/tasks.md, by the owner: a fix of a few lines, self-contained, adding no feature or interface, is agreed in the session and recorded in PROVENANCE.md in the same commit, with no task row. Larger work still goes through docs/tasks.md; kernel changes still follow docs/testing.md. Prompted by a code review's list of small bugs | CLAUDE.md | D78 |
| D180 | (Corrected by D181.) PROVENANCE.md split, by the owner: it records sources and their licences, code taken or adapted from elsewhere, and the origin of facts, as first intended; test results, laptop runs and project decisions go to a new `docs/log.md`, existing ones moved there word for word with their numbers (task P1). Rule 8 (entries are not rewritten) applies to PROVENANCE.md only; docs/log.md is an ordinary log. An entry holding any source fact stays whole; facts seen on hardware move with their test record and are cited by it. Rule 8 traced: in the first commit (`e483818`), from the owner's planning documents (S13) or that session, not from `fbsd-ble`; changed once by D65 | docs/tasks.md (P1); rules 7 and 8 | S13, D65, D179 |
| D181 | Corrects D180 on mixed entries, by the owner, after the counts: an entry is sorted by its main subject. It stays in PROVENANCE.md if it is mainly a reading of a source (labelled Read, Reported or Observed) or about a licence or code taken or adapted from elsewhere; a test or laptop report moves whole to docs/log.md even if it cites a source on the side, its citations kept there word for word. Estimated: about 149 K and 22 D entries stay, PROVENANCE.md from about 500 KB to about 200 KB, against about 310 KB had any source fact kept an entry. A full check of where facts came from may then need docs/log.md as well | docs/tasks.md (P1) | D180 |

The engine split and unified bond record come from S8, the bridge layering
from S7, and many of the design's safeguards, such as one descriptor per
device, the ATT queue and holding HID reports until their IDs are known,
from S13.
