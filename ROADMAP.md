# Unified FreeBSD Bluetooth Stack Upgrade — Architecture & Roadmap

This is the project's one roadmap, updated in place. Section 5 lists the design decisions (O1 to O7), all settled. Statements about FreeBSD were checked by reading `main` at `eda7715f4ff0`, not by running it.

## 1. Executive Summary

This document defines a unified architecture for an alternative FreeBSD Bluetooth stack, installed alongside the base system's without replacing it. Rather than relying on fragmented single-purpose daemons (`hcsecd`, `bthidd`, `sdpd`) or external desktop frameworks (such as D-Bus or GLib), this design combines three complementary components, built only on what FreeBSD's base system provides:

1. **Kernel Protocol Foundation (from `fbsd-ble`, plus new work):** Extends FreeBSD's existing Netgraph Bluetooth modules (`ng_hci`, `ng_l2cap`, `ng_btsocket`) and uses `ng_ubt` as it is. `fbsd-ble` supplies LE auto-connect and LE connection-parameter forwarding. LE flow control and full Secure Simple Pairing (SSP) event handling are not in `fbsd-ble` and are new work. SMP itself runs in userland.
2. **Userland Coordinator Daemon (`bluetoothd`):** A lightweight, privilege-separated C daemon built strictly on FreeBSD base libraries (`libnv`, `kqueue`, `libnetgraph`, `libcrypto`, `libcasper`/Capsicum) that owns HCI state on the graph that `rc.d/bluetooth` builds, Classic/LE protocol engines, pairing key persistence, GATT/ATT multiplexing, and client IPC.
3. **Kernel HID Input Bridge (`bthid`, new code):** A cloning character device (`/dev/bthid`) that takes a HID descriptor and reports from `bluetoothd` and presents both Classic HID and BLE HID-over-GATT (HOGP) to FreeBSD's native `hidbus(4)` drivers (`hkbd`, `hms`, `hgame`) and `evdev`. Each device is `bthidN` under `root`, with `hidbus` below it, as FreeBSD's `nvmf` places devices made by an ioctl (PROVENANCE D54). `freebsd-bthid`'s `bthidbus` -> `bthid` -> `hidbus` layering was considered and not used.

**Scope assumption.** The Bluetooth adapter is already recognised by FreeBSD and available through `ng_ubt(4)` as `ubtN`. Adapter drivers, firmware loading and support for new adapters are outside this project.

### 1.1 What Comes From Where

| Source | Used for | How |
| --- | --- | --- |
| FreeBSD base | Netgraph stack, `hidbus(4)`, `usbhid`/`iichid` as transport models, `lib/virtual_oss/bt` | Extended in place |
| `fbsd-ble` | Kernel LE changes; SMP, GATT and HOGP code | Code, moved into `bluetoothd`. Its design of extending `hcsecd` and `bthidd` is **not** carried over. It has no Classic SSP. |
| `freebsd-bthid` | The bridge layering, considered and not used (D54) | Its driver files have no licence header, so its code is excluded unless the author adds one (K69). |
| NextBSD | Engine split, unified bond record, AVRCP scope, kernel gaps it documented | Reference only. It borrows heavily from macOS (IOKit, CoreFoundation, Mach/MIG, SCPreferences), so its IPC, storage and HID delivery do not carry over. |
| `blued` | Shape of a sandboxed Classic daemon: Casper services that hand back sockets, and the SSP sequence | Reference only, no code. Reviewed; its lessons are in 3.6 |

---

## 2. System Architecture Overview

```text
+-----------------------------------------------------------------------------+
|                    UNPRIVILEGED USERLAND CLIENTS & AUDIO                    |
|  [ CLI Tools (btctl) ]   [ GUI Frontends ]   [ BLE Apps ]   [ virtual_oss ] |
+------------+---------------------+----------------+----------------+--------+
             |                     |                |
             +---------------------+----------------+
             | SOCK_SEQPACKET Unix Socket (/var/run/bluetoothd.sock)
             | libnv IPC + LOCAL_PEERCRED
             v
+-----------------------------------------------------------------------------+
|                     USERLAND COORDINATOR DAEMON (bluetoothd)                |
|                                                                             |
|  +---------------------------+  +----------------------------------------+  |
|  | Policy & State Layer      |  | Protocol Engines (engine_ops)          |  |
|  | - Unified Device Store    |  | - Classic Engine (Inquiry, Link Keys,  |  |
|  |   (Link Key, LTK, IRK)    |  |   SSP Numeric Comp / Passkey, AVRCP)   |  |
|  | - Interactive Pair Agent  |  | - LE Engine (GAP, SMP, ATT Mux CID 4,  |  |
|  | - ACPI Suspend Recovery   |  |   GATT Cache, SO_L2CAP_ENCRYPTED)      |  |
|  +-------------+-------------+  +-------------------+--------------------+  |
+----------------|------------------------------------|-----------------------+
                 | Per-Device Cloning FD              | PF_BLUETOOTH Sockets
                 | /dev/bthid (libnv + HID msgs)      | & libnetgraph Control
                 v                                    v
+-----------------------------------+  +--------------------------------------+
| KERNEL INPUT BRIDGE               |  | NETGRAPH BLUETOOTH CORE              |
| (bthid, new)                      |  |                                      |
| - /dev/bthid (DEVFS_CDEVPRIV)     |  | - ng_btsocket (LE, SO_L2CAP_ENCRYPT.)|
| - bthid Transport Driver          |  | - ng_l2cap (LE Flow Ctrl / Params)   |
| - hidbus(4) -> hkbd, hms, hgame   |  | - ng_hci (SSP / LE Security Events)  |
| - Standard /dev/input/event*      |  | - ng_ubt (USB Radio, unchanged)      |
+-----------------------------------+  +--------------------------------------+
                 ^                                    ^
                 |       Orchestrates & Signals       |
+-----------------------------------------------------------------------------+
|                        SYSTEM INTEGRATION & LIFECYCLE                       |
|  /etc/rc.d/bluetooth (service bluetooth start / stop / restart)             |
|  /etc/devd/bluetooth.conf (ubtX hotplug events + ACPI Suspend/Resume)       |
|  Capsicum Sandbox + bluetoothd.casper Service & /var/db/bluetooth Key Store |
+-----------------------------------------------------------------------------+
```

`virtual_oss` does not go through `bluetoothd`: it opens its own L2CAP
sockets to a paired device, and `bluetoothd` only pairs the device and
secures its links (3.4, D164). AVRCP in the Classic engine is not built
yet (section 4, Phase 3 step 2).

---

## 3. Core Architectural Components & Design Decisions

### 3.1 Kernel Protocol Foundation
* **Backward-Compatible Netgraph Extensions:** Retains existing `ng_hci`, `ng_l2cap`, and `ng_btsocket` interfaces and adds to them.
* **LE Flow Control (new work):** The kernel ignores the result of `LE_Read_Buffer_Size` and counts LE packets against the Classic ACL buffers. `ng_hci` and `ng_l2cap` need a separate LE pool, falling back to the shared one when the controller reports a length of zero (Core v7.0, Vol 4 Part E, §7.8.2).
* **SSP Events (new work):** `ng_hci` recognises only two of the SSP events and rejects the replies to the rest. A daemon on a raw HCI socket sees them all regardless, so this is mostly correctness and log noise; the pairing logic belongs in `bluetoothd`.
* **LE Event Mask Constants (bug fix):** In `ng_hci.h`, the constants from `NG_HCI_LEEVMSK_CONNLESS_IQ_REP` up are four bits too low (§7.8.1). Nothing in the tree uses them yet.
* **Encryption Race Prevention (`SO_L2CAP_ENCRYPTED`):** Already in stock FreeBSD, for LE only (K56). `bluetoothd` opens ATT (`CID 0x0004`) to a bonded device with it set, so no GATT traffic passes before the link is encrypted. The option only *waits* for encryption; something else has to start it (next item).
* **Reconnecting a Sleeping Peripheral:** A waking mouse or keyboard advertises; the controller's auto-connect accepts it and we are the Central. `bluetoothd` must then **start** encryption with `LE_Enable_Encryption` and the stored LTK. `LE_Long_Term_Key_Request` is generated only when the local device is the Peripheral (Vol 4 Part E, §7.7.65.5), so answering it matters only if FreeBSD later acts as a peripheral.
* **Adapter-Driven Reconnect:** From `fbsd-ble`, where it worked on hardware (AX201 and a BLE mouse, connected about a second after a click). The kernel keeps one LE connection request pending against the controller's accept list, so sleeping devices reconnect without scanning. `bluetoothd` decides which devices are on the list.
* **LE Connection-Parameter Updates:** From `fbsd-ble`. Forwards peripheral connection-parameter update requests (interval, latency, supervision timeout) to the controller to prevent high-polling-rate mice from stalling or disconnecting.
* **Connection Parameters Are Per Device:** `fbsd-ble` made the kernel open every LE connection with timing meant for a mouse (7.5-15 ms interval, 2 s timeout), which would drain a battery sensor that does not ask for something slower. The kernel default becomes moderate, and `bluetoothd` sets the timing for each device after connecting ([docs/engine.md](docs/engine.md), section 6).
* **Fixed-Channel Access (O6, decided):** Today only *raw* Bluetooth sockets are privilege-checked, so any local user could connect to a device's SMP or ATT channel, bypassing the rules in 3.2 or taking the channel before `bluetoothd` does. `ng_btsocket_l2cap.c` will require `PRIV_NETBLUETOOTH_RAW` to connect to either channel, with a `sysctl` to turn the check off. Other channels stay open to everyone. It is a separate patch, and `bluetoothd` does not depend on it: `bluetoothd.casper` opens these channels as root either way.

### 3.2 Userland Coordinator Daemon (`bluetoothd`)
* **Modular Engine Split (`engine_ops`):** Separates daemon policy (device registry, auto-reconnect, IPC, persistence) from transport-specific protocol engines. Policy code never sees whether a device is Classic or LE: both engines share one typed address (address + public/random), one pairing-prompt shape and one device record. The engines are modules in one process, because they share a controller, a raw HCI socket and a key store. The split is in [docs/engine.md](docs/engine.md).
  * **Classic Engine:** Manages Inquiry scans (`GIAC` + `Remote_Name_Request`), Link Key storage, interactive SSP (Numeric Comparison, Passkey Entry, Just Works), legacy PIN pairing for older devices, and a minimal AVRCP Target (`PSM 0x0017`) for headset Play/Pause/Volume buttons.
  * **LE Engine:** Manages GAP scanning/connections, SMP pairing/bonding, ATT transaction queuing (`CID 0x0004`), GATT service/characteristic caching, and GATT Battery Service (`0x180F`) polling/notifications. It uses the kernel's fixed-channel L2CAP sockets (CID 4 and 6), not raw ACL hooks, so Classic traffic is unaffected.
* **ATT Transaction Queue & Event Routing:** Serializes ATT requests from all users of a connection. Notifications (`0x1B`) and indications (`0x1D`) skip the queue and go to whoever subscribed to that handle: the HID code is one subscriber, BLE apps are others. Indications are always confirmed. HID reports are held back until every Report characteristic has been matched to its report ID and type (Report Reference, `0x2908`), or restored from the cache; this affects HID handles only. A slow client loses its own events and never delays anyone else.
* **GATT Cache:** Saved beside the device's record, so a waking device needs no discovery; `fbsd-ble` repeated it on every reconnect. It is dropped when the device reports Service Changed or its Database Hash differs (Vol 3 Part C, §10.3.2). For a device that is known but not bonded, it may be reused only after checking the Database Hash (Vol 3 Part G, attribute caching).
* **Unified Dual-Mode Device Store (`/var/db/bluetooth`):** One record per logical device on each adapter (3.12), found by identity address, with Resolvable Private Addresses resolved through the stored IRK. It holds the link key, LTK, EDIV, Rand, IRK and CSRK, and for each key its size, whether it was authenticated (MITM) and whether Secure Connections made it. Those last three are required, not optional: Cross-Transport Key Derivation (CTKD) must not replace a key with a weaker one (Vol 3 Part C, §14.1). Files belong to `_bluetooth`, are closed to everyone else, and are replaced atomically. The format is in [docs/store.md](docs/store.md). **Keys are optional:** many sensors never pair, so a record can describe a known device without any, with its own settings such as whether to reconnect automatically.
* **Base-Only IPC (`libnv` + `SOCK_SEQPACKET`):** Exposes `/var/run/bluetoothd.sock`. Clients connect without D-Bus. The messages are in [docs/client.md](docs/client.md).
  * **One message is one record.** The daemon does not call `nvlist_send()`/`nvlist_recv()`: they block until the peer finishes, set no record boundary, and allocate whatever size the peer's header claims, so one bad client could stall every device. It uses `nvlist_pack()` and `sendmsg(MSG_EOR)`, and a bounded non-blocking `recvmsg()` with `nvlist_unpack()`. A record can still be sent or received in pieces on FreeBSD (K46), so both sides carry on until `MSG_EOR`.
  * **Descriptors travel as `SCM_RIGHTS`** in that same message, since `nvlist_pack()` refuses an nvlist holding descriptors.
  * **Credentials** come from `LOCAL_PEERCRED` once, at accept, in place of `LOCAL_CREDS` control messages.
* **Who May Do What (O5, decided):** Any local user may connect to the socket and view status. Everything else needs root or membership of a new `bluetooth` group. `bluetoothd` checks this for each request; what is not listed as open is refused.

  | Action | Any local user | Root or `bluetooth` group |
  | --- | --- | --- |
  | View adapters, paired devices, battery level | Yes | Yes |
  | Connect or disconnect a paired device | No | Yes |
  | Scan, pair, forget; act as pairing agent | No | Yes |
  | Turn the adapter on or off | No | Yes |
  | Use GATT from BLE apps | No, at first | Yes |

  **Scanning is not a security barrier.** The table covers scans through `bluetoothd`. FreeBSD already lets any local user scan for LE devices over a raw HCI socket, and that stays open for now. It shows only devices that announce themselves, but it can disturb `bluetoothd`'s own scan, which must notice and recover. It stays open for good (D621): installing this stack should change as little as possible of how the base stack and its tools behave.

  Pairing keys are never sent to any client, and the GATT interface refuses the HID Service to everyone, since watching a keyboard's reports would reveal what is typed. The peer credentials carry at most 16 groups; the client specification says what happens for users in more.
* **Interactive Pairing Agent:** The client that starts a pairing is its agent: `bluetoothd` sends it the questions, and it shows them to the user. See 3.11.
* **Privilege Separation (O1, decided):** `bluetoothd` runs in capability mode as its own unprivileged user, `_bluetooth` (not to be confused with the group `bluetooth`, which is for people). Privileged operations go through a small private Casper service, `bluetoothd.casper`, the pattern `syslogd` and `rtsold` use in base. See 3.6.

### 3.3 Kernel Input Bridge (`bthid`)
The exact interface is specified in [docs/bthid.md](docs/bthid.md). An LE peripheral with several HID Services uses one descriptor for each, because their report IDs may overlap.

* **Cloning Character Device (`/dev/bthid`):** Uses `DEVFS_CDEVPRIV` so each `open("/dev/bthid")` allocates an isolated file descriptor per input device, eliminating multi-device packet framing ambiguity.
* **Transport-Agnostic `libnv` Configuration:** Instead of passing raw L2CAP sockets into the kernel, `bluetoothd` passes device metadata (name, a stable device ID, VID/PID, raw HID Report Descriptor) in a size-limited packed nvlist via a `BTHID_CREATE` `ioctl`. The bus type is always Bluetooth.
* **Asynchronous Attach:** Some HID drivers issue `GET_REPORT` while attaching. If `BTHID_CREATE` waited for attach, `bluetoothd` would be waiting for itself to answer. The ioctl therefore returns at once and attach runs on a kernel thread; `bluetoothd` learns the outcome by reading the FD.
* **Bidirectional Non-Blocking I/O:**
  * **Input Reports:** `bluetoothd` strips Classic (`0xA1`) or BLE ATT (`0x1B` + handle) framing, prepends the resolved HID Report ID for BLE reports that have one, and writes one raw HID report per `write(2)`.
  * **Kernel Requests (O3, decided):** Output, set-report and get-report requests must be told apart, and the last two need an answer. Each `read(2)` returns one request with a small fixed header (operation, report type, report ID, sequence number, length). `bluetoothd` answers set/get requests with an ioctl carrying the sequence number and either the data or an error. `write(2)` carries input reports only, so it needs no header.
  * **Late Answers:** The kernel gives up on a request after a bounded time. It accepts an answer only if that sequence number is still waiting; anything else is refused and never matched to a newer request.
  * **Bursts:** `bluetoothd` forwards all waiting reports each time it wakes, not one at a time.
  * **Bounded Queue:** `hid_write` never waits. It places the report in a bounded ring read via `kqueue` (`EVFILT_READ`).
  * **Clean Teardown:** Closing the per-device FD (or daemon exit) wakes any waiting request, waits for a pending attach to finish, then calls `device_delete_child()` to detach `bthidX` and its child drivers.
* **Device Lifetime (O2, decided):** The input device outlives the Bluetooth link. It is created when a paired device first connects, and stays while the device sleeps, is out of range, or the adapter is gone; a USB adapter detaches and re-attaches on every suspend. It is removed when the device is unpaired, when `bluetoothd` stops, or when its report descriptor turns out to have changed, in which case it is created again.
  * **Link State:** An ioctl tells the driver whether the peripheral is connected. While it is not, the driver fails set/get requests at once. Output reports still reach `bluetoothd`, which keeps the newest LED state and drops the rest.
  * **Held Keys and Buttons:** On disconnect, `bluetoothd` writes input reports that release everything held. They are based on the last report received, so that absolute axes such as a gamepad stick do not jump.
  * **State After Reconnect:** Keyboard LEDs may have changed meanwhile, so the current output state is sent again.
  * `btctl` shows whether a device is really connected, since its input device no longer does.

### 3.4 Non-HID Profiles & Audio Routing
* **Scope:** Music playback (A2DP) and media buttons (AVRCP). Headset microphones and calls (HFP) are a future goal: they need voice transfers, which `ng_ubt(4)` lists as broken, and `ng_ubt` is used as it is (1).
* **Music Through Unmodified `virtual_oss`:** `virtual_oss` plays to paired headphones over its own connections, and needs only the Classic engine's pairing and its securing of links to paired devices (G3, K293). `virtual_oss` is not changed (D164).
* **Codecs:** Those `virtual_oss` already has (SBC, AAC). None that need a special licence.
* **No Audio Handoff (D164):** a handoff, `bluetoothd` keeping the AVDTP signalling channel and passing only the media socket to `virtual_oss` via `SCM_RIGHTS`, was planned here. It needed a `virtual_oss` change, since its Bluetooth backend does its own SDP query and opens both channels, so it is dropped. Volume following through AVRCP, which went with it, is not planned.
* **On Disconnect, Stay Silent:** Sound does not move to the system speaker when headphones or a speaker disconnect. It resumes when they return, since `virtual_oss` keeps retrying the same device; the user can choose another output by hand. To be revisited once sound works (section 4, Revisit Later).
* **AVRCP Target:** `PASSTHROUGH` and `SetAbsoluteVolume` only; anything else is answered "not implemented" so headsets do not drop the stream.
* **Direct `PF_BLUETOOTH` Compatibility:** Serial (`rfcomm_sppd`), OBEX, and PAN tools continue operating directly over `ng_btsocket` while benefiting from `bluetoothd`'s pairing and controller lifecycle management.

### 3.5 System Integration (`rc.d` & `devd`)
This is the final form, once the new stack has replaced the old. For the arrangement during testing, see 3.7.

* **Single Service Entry Point (`/etc/rc.d/bluetooth`):** `service bluetooth start` loads required kernel modules (`ng_ubt`, `ng_hci`, `ng_l2cap`, `ng_btsocket`, `bthid`), launches `bluetoothd`, and registers existing adapters.
* **Early Boot (accepted limit):** Bluetooth input works only once `bluetoothd` runs, so not in the boot loader, at a disk encryption prompt or in single-user mode; the manual page says so. `bluetoothd` starts before the login prompt (`BEFORE: LOGIN`, as `bthidd` does today). Starting Bluetooth before the disk is unlocked was not chosen, because the pairing keys would have to be stored unencrypted.
* **The Graph Stays With `rc.d/bluetooth` (D103):** as in stock FreeBSD, the script builds and takes down the `ubtXhci` / `ubtXl2cap` graph and sends its HCI set-up commands. `bluetoothd` opens the finished graph through `bluetoothd.casper`, notices when an adapter's graph appears or goes (hotplug, resume) and attaches again, and sends only its own LE set-up. An earlier plan had `bluetoothd` build the graph through `libnetgraph` to avoid shell-script races; no such race was ever seen, and it would have put more code in the root service.
* **Hotplug & ACPI Suspend/Resume (`/etc/devd/bluetooth.conf`):**
  * `ubt[0-9]+` attach/detach events notify `bluetoothd` over its control socket. They do not start or stop the service.
  * `ACPI` `Suspend` resume notifications invoke `service bluetooth resume`, prompting `bluetoothd` to re-initialise the controller, reload its resolving and accept lists, and resume passive auto-connect scanning. LTKs stay in the host and are supplied when encryption starts. That would need `bluetoothd` to own `rc.d/bluetooth`; side by side, `bluetoothd`'s 5-second check of its adapter's node ID (task E4b) does that work, and `rc.d/bth` has no `resume` keyword (D137).
* **Coexistence With the Base Stack (O4, decided):** Side by side, as an alternative. See 3.7.

### 3.6 Privilege Separation Model

The exact commands, arguments and errors are in [docs/casper.md](docs/casper.md).

**Why a service is needed.** Capability mode refuses `connect(2)`, `bind(2)` and sends to a named address, and Bluetooth sockets do not implement `connectat(2)`. A sandboxed `bluetoothd` therefore cannot open Bluetooth connections or send Netgraph control messages itself.

**Who does what**

| `bluetoothd` (sandboxed, unprivileged user) | `bluetoothd.casper` (privileged) |
| --- | --- |
| All parsing: HCI events, SMP, ATT/GATT, SDP, AVDTP/AVRCP, HID descriptors, client messages | Open the raw HCI socket for an adapter |
| Policy, engines, pairing agent, device store | Connect or listen on L2CAP, on allowed channels only |
| All traffic on descriptors already open | Netgraph adapter setup and teardown |
| | Open `/dev/bthid` |

**Rules**
1. **The service never parses radio data.** It has a few typed commands, checks every argument itself, and refuses any PSM or CID not on its list. New profiles add to that list explicitly. It checks that each argument is present and of the right type before reading it, because libnv aborts the program otherwise.
   This includes SDP: the service hands over a connected socket, and `bluetoothd` parses the replies.
2. **The service never waits.** Casper calls are synchronous, so it starts a non-blocking connect and returns the socket at once; `bluetoothd` waits for completion in `kqueue`. Every connect names the adapter to use; without one the kernel picks the first that fits, which may not be the one holding the bond.
3. **Drop the user as well as entering capability mode.** A raw HCI socket opened as root keeps its privileges, so this costs nothing. Clear the supplementary groups too, and first: the sandbox does not allow it afterwards.
4. **Log every new input device, and limit how many can exist.**
5. **One internal interface for all privileged operations,** from the first commit, so that the service could be replaced by our own parent process without touching the engines.
6. **Without Casper support, say so.** Such a build runs the same calls in-process with no sandbox, and must log that at startup. A debug option does the same on purpose; forbidden calls otherwise show up as `ECAPMODE` and in `ktrace`.

**What it does not protect.** A compromised `bluetoothd` can still create an input device and type as whoever is logged in, control the adapter through the raw HCI socket, and read the pairing keys. The sandbox protects the rest of the system: root, files, other network access and running programs. Per-device parsing processes could narrow this later, and the engine interface should not rule them out.

**Consequences elsewhere**
* `libsdp` opens its own connections, so `bluetoothd` reads a device's SDP records with its own client, `sdp.c`, over a socket the Casper service opens (D455).
* `bluetoothd` does not start `virtual_oss`, since the sandbox cannot run programs. `virtual_oss` runs separately, unmodified, and opens its own connections (D164).
* Saved devices are written through a directory descriptor opened at startup. Hotplug and resume use service calls.

### 3.7 Side by Side With the Base Stack

The new stack is installed beside the base one and replaces none of its files.

| Part | Arrangement |
| --- | --- |
| Programs | `bluetoothd` and `btctl` install under a configurable prefix, `/usr/local` by default. |
| Bonds and settings | Own files. Existing pairings are imported by reading the old files, which are never changed. |
| `bthid` | A separate new module. It registers `hidbus` on `bthid` itself, so the `hidbus` in the standard kernel needs no change. |
| Netgraph modules | Same names as the base ones, so only one set can be loaded. Ours go in a second kernel directory (such as `/boot/kernel.btupdate`), chosen once in the boot menu; the next reboot returns to the normal kernel. It is rebuilt after each kernel update. |
| Startup script | `bth`, enabled with `bth_enable`. Base already has a script called `bluetooth`. |
| Adapter startup | Stock `devd` runs `service bluetooth quietstart` for every `ubt`, and the stock `rc.d/bluetooth` builds the graph, for either stack (D103). No `devd` rule of our own is needed: `bluetoothd` notices the adapter within 5 seconds, and [docs/settings.md](docs/settings.md) shows an optional rule for noticing it at once (D134). |
| User and group | The install adds the user `_bluetooth` and the group `bluetooth`, and creates `/var/db/bluetooth`. Removing the new stack removes them. |
| `sdpd` | Shared. It checks who registers a service, so `bluetoothd.casper` opens that connection. |

**Switching between the base stack and this one is to be as seamless as possible (D104):** the same graph and `devd` rule, one setting in `rc.conf` for each stack, and a clear message when both are enabled. `fbsd-ble` was a proof of concept and is never installed together with this stack.

**Only one stack runs.** `bluetoothd` refuses to start with the stock Netgraph modules, or while `hcsecd` or `bthidd` is running, and the startup scripts check the same. Switching stacks takes a reboot, because `ng_btsocket` cannot be unloaded.

**Development and test system: FreeBSD 15.1,** on the test machine itself, with its own adapter. It stays 15.1 until the machine is upgraded.
* **The code is written against `CURRENT`,** whose Bluetooth source is imported unchanged before the first change to it, and built and run on 15.1, as `fbsd-ble` was. This avoids a large port at the end.
* **Modules are built against the source of the running kernel,** 15.1's. The few places where 15.1 differs are kept together in one list. Known so far: several `NG_HCI_EVMSK_*` constants are wrong in 15.1's `ng_hci.h`, and only `CURRENT` tells `devd` when an adapter is initialised or powered off. 15.1's kernel stops periodic `kqueue` timers, `bluetoothd`'s adapter check among them, when they fall due during a suspend; `CURRENT` restarts them on waking, and on the test laptop a line in `/etc/rc.resume` does it until the move to 16 (D138).
* **A kernel fault stops the real machine,** so changed Netgraph modules are only ever booted once from their own kernel directory, and `bthid` is loaded by hand, never at boot, until the startup script of Phase 2b loads it on that kernel. The machine uses UFS, which has no boot environments, so a rehearsal comes first; a backup to another disk is not required (PROVENANCE D53). The routine is in [docs/testing.md](docs/testing.md).
* **`CURRENT` is compared with our copy** every few weeks and before each milestone, and relevant changes are brought in. A trial build and run on `CURRENT` comes before the work is called finished.

**Kept easy to reuse,** so that using it, or parts of it, elsewhere stays a matter of packaging:
1. The source is laid out like the FreeBSD tree, so kernel changes are ready-made patches.
2. No path is hard-coded; the prefix is a build setting.
3. Kernel changes stay compatible with `hcsecd` and `bthidd`, so the base stack keeps working on this project's kernel modules.

### 3.8 Room for Other BLE Devices

HID comes first, but nothing in the design may assume that a BLE device is a HID device. Only `bthid` and the HOGP code know about HID.

| Kind of device | What it needs | Status |
| --- | --- | --- |
| Connected sensors (heart rate, thermometer, blood pressure) | GATT reads, writes, notifications, indications | Covered: generic GATT in the LE engine and the client protocol |
| Sensors that never pair | Known-device records without keys, unencrypted ATT | Covered: optional keys (3.2) |
| Sensors that only advertise (beacons, many temperature tags) | Long-running passive scan, advertising data passed to clients | Room left: the client protocol reserves advertisement events. Scanning must coexist with the pending reconnect request |
| Long-range or large advertisements | Extended advertising commands | Later. The controller refuses to mix old and extended commands (Vol 4 Part E, §3.1.1), and the kernel's `LE_Create_Connection` is one of the old ones. The kernel and `bluetoothd` must therefore switch together, so all LE scan and connect commands go through one place in the engine |
| Devices using LE L2CAP channels | Credit-based flow control in `ng_l2cap` | Later, new kernel work; the service's list of allowed channels can grow |
| FreeBSD acting as a sensor or peripheral | Advertising, a GATT server, answering `LE_Long_Term_Key_Request` | Later; the ATT code keeps client and server roles separate |
| LE Audio | Isochronous channels through `ng_ubt` and `ng_hci` | Out of scope |

**Rules**
1. The GATT interface for clients is generic. Services such as Battery are ordinary users of it, not special cases.
2. Automatic reconnection is chosen per device: on for input devices, off for everything else, and changed with `btctl set` ([docs/settings.md](docs/settings.md)). The controller's accept list and its number of connections are limited, so a sensor read once an hour need not hold a connection.
3. The client protocol is versioned and can gain message types without breaking existing clients.
4. Access is checked in one place, so it can later be granted per device or per app.

### 3.9 Backwards Compatibility

What the base system's Bluetooth tools, settings and pairings do while this stack runs instead of the base one. It was worked out from the source, then tried on the laptop (G10, K586), except where a row says otherwise. All 18 Bluetooth tools of FreeBSD 15.1 are listed (`usr.sbin/bluetooth`, `usr.bin/bluetooth`; K177).

**Keeps working unchanged**

| What | How |
| --- | --- |
| Programs using Bluetooth sockets: `rfcomm_sppd`, `rfcomm_pppd`, `btpand`, `l2ping`, `virtual_oss` | Socket interfaces stay. Kernel changes only add to the public headers; existing structures, messages and ioctls keep their layout and numbers, checked by `tools/tests/layout-test.sh` against 15.1 (K472). The exceptions are corrections of base's own mistakes against the Core specification: the LE Connection Complete event's Peripheral_Latency (K113) and the event mask constants (K20, K163). The Classic ones need pairing keys answered, by `bluetoothd` from Phase 3 (D105). Tried (K586): `l2ping` works, except with the DualSense, whose echo replies are malformed and dropped by the kernel, as by the base stack. `rfcomm_sppd`, `rfcomm_pppd` and `btpand` are untested: no device offering them. |
| `sdpd`, `sdpcontrol` | Not replaced. Both worked (K586). |
| `hccontrol`, `l2control`, `btsockstat` | The stock `rc.d/bluetooth` keeps building the graph, so the node names (`ubt0hci`, `ubt0l2cap`) and hooks are the ones these tools expect (D103). Reading state is safe, and worked (K586); `hccontrol` commands that change the controller (reset, scan, LE settings) can undo what `bluetoothd` set up, as they can for `hcsecd` today. |
| Firmware loaders: `iwmbtfw`, `rtlbtfw`, `ath3kfw`, `bcmfw` | Run by `devd` when the adapter appears, before any stack; they do not talk to it. |
| `bthost` | Only reads `/etc/bluetooth/hosts`. Worked (K586). |

**Supported on purpose**

| What | How |
| --- | --- |
| Link keys and PINs known to `hcsecd` | Link keys imported once, at an adapter's first attach, the old files only read (G12, store.md section 6). PINs are not kept: those devices pair again, with the PIN typed. |
| `/etc/bluetooth/ubtN.conf` and `/etc/defaults/bluetooth.device.conf` | Still read by `rc.d/bluetooth` when it builds the graph, as on the base stack; `bluetoothd` also reads `local_name`, for `btctl adapters` and LE. A changed name reaches the adapter only when the graph is built again (K586). |
| `service bluetooth start ubt0`, `restart` | Unchanged: it builds the graph, and `bluetoothd` notices the new graph within 5 seconds (D103, D107, D108); 3 s on the laptop (K586). On an adapter already running, base's `start` fails and shuts the graph down, as on the base stack: use `restart`. |
| `bthidcontrol` | Works only with `bthidd`. A message naming the `btctl` command, for this stack, is not built: it would change a base program. |

**Not decided yet**

| What | Why |
| --- | --- |
| `bluetooth-config` | A script that pairs a Classic device by scanning with `hccontrol`, then writing a block into `hcsecd`'s configuration, enabling `hcsecd` and asking for it to be restarted (K177). With `bluetoothd` it would set up a device for a program that is not running. Either it learns to use `btctl`, or it says that pairing is done with `btctl`. |

**Changes that users may notice**
* Keyboards and mice appear through `hidbus` instead of `vkbd`, so configuration tied to old device names needs updating.
* Ordinary users cannot open ATT or SMP directly, unless the `sysctl` allows it (O6).
* A second program opening ATT or SMP to the same device gets an error.
* `hccontrol reset` disturbs a running `bluetoothd`, which must notice the reset and set the adapter up again. The kernel then carries nothing until `rc.d/bluetooth` sets the adapter up again (K590), so `bluetoothd` lets go of it, logs that `service bluetooth restart ubt0` is needed, and takes it back after (G11).

### 3.10 Failure and Recovery

A crash should be a short interruption that repairs itself. When `bluetoothd` dies, its descriptors close, so its input devices are removed, as O2 says, and they return after the restart. Keeping them alive across a crash was considered and not chosen: it needs a waiting period and a safe way to reclaim devices in the kernel, for something that should be rare.

| Failure | Response |
| --- | --- |
| `bluetoothd` crashes | Restarted after about a second by `daemon(8)`. |
| It keeps crashing | Give up after a few tries and log it clearly; a faulty device or an attacker may be the cause. `daemon(8)` limits the total number of restarts (`-C`, at most 128), so a way to start the count afresh after a healthy period is still to be found (section 5). |
| `bluetoothd.casper` dies | `bluetoothd` exits, and both restart together. |
| The adapter disappears or resets | `bluetoothd` keeps running and keeps input devices (O2), and sets the adapter up again when it is back. |
| One device misbehaves | Only that device is dropped, with a growing delay between retries. |
| A saved file is damaged | It is set aside and logged. Bonds are never silently overwritten. |

**Starting after a crash.** The kernel goes on accepting reconnections while nobody is there to encrypt them; in `fbsd-ble` this left a mouse dead for about three minutes. So `bluetoothd` always starts by turning auto-connect off, then encrypts or drops every link it finds, and only then turns auto-connect on.

**Room for later.** `BTHID_CREATE` carries a stable ID for each device, so that keeping devices alive could be added without changing existing calls.

### 3.11 Pairing

**`bluetoothd` never talks to the user.** It sends clients facts and questions as structured messages, never text to display. `btctl` and any GUI use the same protocol and decide for themselves how to present it.

| Device | What the user does |
| --- | --- |
| Keyboard | Types the 6-digit code shown by the client on the new keyboard |
| Phone or computer | Confirms that both sides show the same number |
| Mouse, sensor or other device that cannot use a code | Agrees once (below) |
| Older Classic device | Enters its PIN |

**Rules**
1. **A user always starts it.** A device is paired only while an authorised client (O5) is pairing it. For a pairing started by the other side, such as a phone, a client must first make the computer visible, and it then gets the questions. Unknown devices are refused at any other time.
2. **One pairing at a time.** Another client is told that `bluetoothd` is busy. If the client that started it goes away, or nobody answers in time, the pairing is cancelled.
3. **Scan results are shared.** Several clients can receive them; scanning stops when the last one is done.
4. **A device that cannot use a code needs the user's agreement, and the client asks for it.** Clicking Pair beside a named device in a GUI counts. `btctl` asks, or takes `--yes`. Without it, `bluetoothd` stops with a "needs confirmation" error.
5. **The result says what the device can do,** such as moving the pointer or typing, as plain information. This is known only after connecting, and it is not a warning: ordinary mice often declare a keyboard, as the `fbsd-ble` test mouse does.
6. **Two things are worth a warning:** a device that advertises itself as a keyboard but pairs without a code, and a paired device whose abilities change later.

Agreeing to a mouse can therefore also admit something that types. The protection is that the user starts the pairing and chooses the device.

**Later:** a per-device "pointer only" setting, off by default because it can break extra mouse buttons; and a bridge for desktop Bluetooth panels that expect another system's service, built on this protocol without changing `bluetoothd`.

### 3.12 More Than One Adapter

A device is paired with one particular adapter and knows it by that adapter's address, so each bond belongs to the adapter it was made with.

* **Adapters are identified by their Bluetooth address,** not by `ubt0`, so a dongle keeps its bonds in another USB port. Settings files keep their existing `ubtN` names (3.9).
* **A device paired with two adapters has two bonds,** each with its own settings.
* **Each adapter has its own reconnect list.**
* **With one adapter, the user never has to name it.** With several, clients use a default adapter unless told otherwise.
* **Bonds of an absent adapter are kept,** and `btctl` says that they belong to an adapter that is not present.

### 3.13 Source Layout

The files as they are, from the top layer down, in the places FreeBSD uses for similar code (brought up to date after task Q10). Tests sit beside what they test, in each folder's `tests/`.

```text
1. WHAT PEOPLE USE
   usr.bin/bluetooth/btctl/         btctl.c  match.c  btctl.1
                                    installed as /usr/local/bin/btctl
        |
        |  /var/run/bluetoothd.sock  (client_proto.h: what both agree on)
        v
2. THE DAEMON (sandboxed, user _bluetooth)
   usr.sbin/bluetooth/bluetoothd/
                                    installed as /usr/local/sbin/bluetoothd
     bluetoothd.c  bluetoothd.8     start-up and main loop
     sandbox.c  stack.c             entering the sandbox; one stack only
     client.c                       messages from btctl and GUIs
     daemon.c                       the daemon's decisions for one adapter
     daemon_attach.c                the adapter appearing, going, reset
     daemon_adapter.c               adapter settings: name, power, SSP
     daemon_devices.c               finding, connecting, forgetting
     daemon_pair.c  daemon_gatt.c   pairing requests; GATT for clients
     device_store.c                 saved devices and keys
     hcsecd_import.c                the base stack's pairings, once
     hid.c                          input devices, through /dev/bthid
     hid_abilities.c  hid_release.c what a Report Map offers; releases
     log.c  clock.c  evq.c          logging, the clock, event queues

3. PROTOCOL ENGINES (inside the daemon)
     engine.h                       what both engines provide
     hci.c  hci_codes.h             the raw HCI socket of each engine
     ad.c                           advertising and inquiry data
     LE engine                      (le_impl.h: what its files share)
       le.c                         scanning, set-up, the event queue
       le_conn.c                    links, encryption, channels
       le_pair.c  le_sm.c           pairing; the Security Manager
       le_crypto.c                  the Security Manager's cryptography
       le_gatt.c  le_hid.c          GATT for clients; HID over GATT
       att.c  gatt.c  hogp.c        ATT, GATT, HID over GATT rules
     Classic engine                 (classic_impl.h: what its files share)
       classic.c                    set-up, inquiry, names, secured links
       classic_pair.c               pairing: PIN and SSP
       classic_hid.c                HID connections
       sdp.c                        SDP records
     later: avrcp.c                 media buttons (D163)

4. THE PRIVILEGED HELPER
     priv.c                         the Casper service, run as
                                    bluetoothd.casper (docs/casper.md)
        |                    |
        |  /dev/bthid        |  Bluetooth sockets
        v                    v
5. KERNEL: INPUT             KERNEL: BLUETOOTH (existing, changed)
   sys/dev/hid/              sys/netgraph/bluetooth/
     bthid.c  bthid.h          socket/   ng_btsocket
     ps5dsense_bt.c            l2cap/    ng_l2cap
     xbox_btgp.c               hci/      ng_hci
   sys/modules/hid/            drivers/ubt/ ng_ubt (the AX201, K195)
     bthid/  ps5dsense_bt/   share/man/man4/
     xbox_btgp/                ng_btsocket.4  ng_hci.4
   tests/sys/hid/
        |
        v
   hidbus -> mouse, keyboard and gamepad drivers

6. START-UP AND SETTINGS
   libexec/rc/rc.d/bth              start-up script
   /etc/bluetooth/                  settings
   /var/db/bluetooth/               saved devices and keys
   a devd rule                      optional, docs/settings.md
```

Outside `freebsd/`, `tools/` builds, installs and fuzzes (`install-bth.sh`, with the gamepad drivers apart in `install-gamepads.sh`), and `patches/` holds the change as patches against FreeBSD. The folders are those of the source. `tools/install-bth.sh` installs under the prefix of 3.7, `/usr/local` by default: `bluetoothd` in `sbin`, `btctl` in `bin`, `rc.d/bth` in `etc/rc.d`, the manual pages in `share/man`. `btctl`, a command for every user, is in `usr.bin/bluetooth/` as base's `bthost` is (Q11). There is no `bthid.4` yet; `bthid`'s interface is in docs/bthid.md.

**Naming,** following FreeBSD's own habits (PROVENANCE K51):
* **Kernel files** always carry their driver's name: `ng_hci_*`, `bthid.c`.
* **Daemon files** have no common prefix. One is used only to group related files, such as `le_`, `classic_` and `daemon_`. A file named after a protocol (`att`, `gatt`, `hogp`, `sdp`, `le_sm`) holds its rules; `le_*` and `classic_*` files connect those rules to devices, each named for its job (`le_gatt`, `classic_hid`, `classic_pair`) (Q10).
* **Functions** start with the name of their file, such as `gatt_read()`, except those private to one file. A function shared only among a module's own files, through its `*_impl.h`, may go without a prefix, such as `pair_end()`, or with a short one of the module's own, such as `cconn_go()`, but never with another module's (Q9). None start with `bt_`, which `libbluetooth` uses.
* **No file is named `smp`,** which in FreeBSD means multiple processors; the Security Manager is `le_sm`.

---

## 4. Phased Implementation Roadmap

**Status:** Phases 0 and 1, the milestone and Phase 2a are done. Phase 2b is nearly done: what is left is in its section below and in [docs/checklists.md](docs/checklists.md). Phase 3 is under way: Classic pairing, sound, and Classic HID devices such as game controllers work; what is left is in its section below. [docs/tasks.md](docs/tasks.md) has the details. What must work before each phase counts as finished is in [docs/checklists.md](docs/checklists.md).

### Phase 0: Design Decisions
1. Done: O1 to O7 (section 5).
2. Write short specifications before code: the `/dev/bthid` interface (done, [docs/bthid.md](docs/bthid.md)), the `bluetoothd.casper` commands (done, [docs/casper.md](docs/casper.md)), and the client protocol (done, [docs/client.md](docs/client.md)). Also done, for the inside of the daemon: [docs/engine.md](docs/engine.md) and [docs/store.md](docs/store.md).
3. Done: `blued` reviewed for SSP and Capsicum patterns (PROVENANCE K35).

### Phase 1: Kernel Protocol & `bthid` Foundation
The first tasks, in small steps, are in [docs/tasks.md](docs/tasks.md).

1. Bring the `fbsd-ble` Netgraph changes onto the `CURRENT` (`main`) source, building and running on 15.1 (3.7): LE auto-connect and connection-parameter forwarding.
2. Stop the kernel from using a link that no longer exists when an Encryption Change arrives (K57). Fix the LE event mask constants, let the kernel accept the remaining SSP events quietly (raw HCI sockets already receive them), and add LE flow control. Done: the K57 fix (D76), the constants (D95), flow control (D117) and the SSP events (D118, to be shown on hardware in Phase 3).
3. Write `bthid`: cloning device, `BTHID_CREATE`, asynchronous attach, framed requests, bounded queue, link state, teardown on close.
4. Test the bridge with a small userland program that plays a fake keyboard and mouse, so it can be proven without any Bluetooth hardware. Cover requests during attach, late answers, and closing the device mid-request: this path is new, since `freebsd-bthid` handled input only.
5. Done (D116): as its own patch, require privilege to connect to ATT and SMP (O6), with tests for root, an ordinary user, and the `sysctl` turned off.

### Milestone: One Working Mouse
The shortest path through the new design to a real device, before the full daemon is built. **Done** (2026-12-26, D114): the test mouse, and a BLE keyboard beside it, used for a day through `bluetoothd`.

* **Goal:** the LE test mouse, paired through a slim `bluetoothd`, moves the pointer through `/dev/bthid` and `hidbus`, and reconnects after sleeping without its input device being recreated (O2).
* **Needs from Phase 1:** steps 1, 3 and 4. The missing-link fix of step 2 comes along with step 1. LE flow control, SSP events and the ATT/SMP privilege patch (the rest of step 2, and step 5) can follow.
* **Reuses from `fbsd-ble`:** SMP (`btsm.c`, `btsm_crypto.c`), the GATT client and HOGP, with their tests. The full map is in [docs/reuse.md](docs/reuse.md).
* **Included:** one adapter, one device, pairing started from a minimal `btctl`, and a saved bond.
* **Left for Phases 2a and 2b:** the Casper service and sandbox, the full client protocol and its permissions, the GATT cache, several devices, and `rc.d`/`devd` integration. Until permissions exist, the control socket is for root only (opened to everyone, with permission levels, in E5).
* **Kept from day one:** every privileged action goes through the one internal interface of 3.6, so that the sandbox can be added without touching the engine.
* **For testing only:** this version parses radio data without a sandbox, so it is not for daily use.

### Phase 2a: A Safe Daemon
The same mouse as in the milestone, now served by the real `bluetoothd`. **Done (D128).**

1. Turn the milestone's daemon into the full `bluetoothd`, starting with **the sandbox, before other features are added**: `bluetoothd.casper`, the user `_bluetooth`, `kqueue` loop, `/var/db/bluetooth` device store, and starting from `service bluetooth start` on the graph it builds (D103).
2. Complete the client protocol ([docs/client.md](docs/client.md)), except its Classic and generic GATT parts: `/var/run/bluetoothd.sock`, its permission levels (done, D119), and `btctl`; connecting, disconnecting and device settings are done (E6a, D122), and the adapter requests (E6b, D124).

### Phase 2b: Complete LE Support
Something that can be used day to day for LE devices.

1. Complete the LE engine, adapting the `fbsd-ble` code and its tests: GAP scanning, SMP pairing/bonding (LTK + IRK), pairing with a code, RPA resolution, ATT queue, GATT cache, Battery Service (`0x180F`).
2. Extend the milestone's HOGP path to several devices at once: BLE mice and keyboards that survive sleep and laptop suspend. Held keys and buttons are released when a device drops out (D143). Each device's abilities are read from its Report Map and shown, and the advertised kind is saved at pairing (D145). A paired device's GATT layout is cached, so it is usable sooner after a wake: about 0.9 s instead of 2.4 s for the K580 (D148). The adapter resolves private addresses with the saved IRKs, each device in device privacy mode (D151). Laptop suspend done (D139): a mouse and a keyboard come back after each suspend on 15.1, with a line in `/etc/rc.resume` for 15.1's parked timers (D138). The battery level of a device that reports one is shown in `btctl devices` (D168).
3. Implement the `rc.d` script and `devd` rule in their side-by-side form (3.7). Run `bluetoothd` under `daemon(8)`, with the clean start of 3.10. Done (D136): `bth` starts `bluetoothd` at boot on `kernel.btupdate` and loads `bthid` itself; no `devd` rule of our own (D134).
4. Read a non-HID BLE device through `btctl`, using only the generic GATT interface, to prove that the engine does not depend on HID. Done: listing and reading a phone (F6b1, K315), writing (F6b2a, K320); watching, with the K580 and the phone's notified and indicated values (F6b2b, K355, K376); telling clients of a changed layout, on simulated devices and with the phone (F6b2c, K378, K381). Pairing where the LE device shows a number to compare or to type (`compare`, `enter-code`) is not planned yet.

### Phase 3: Classic Engine, Audio & Hardening
Begun on 2026-12-27 with a Classic speaker, before Phase 2b's step 4 and the rest of its tasks (D152).

A quick check on 2026-12-23 found nothing in the design that blocks Classic. Known points for this phase: the engine must check encryption itself (K56); devices call us, so we listen before connecting; the HID descriptor comes from SDP (read in the end by `bluetoothd`'s own client, D455, not `libsdp`); and it is open whether headphones that call us need a listener while `virtual_oss` still makes its own connections.

1. Implement the Classic engine: Inquiry, Link Key authentication, SSP with the pairing agent, legacy PIN pairing, Classic HID framing. First check the pending FreeBSD work on SSP noted by `fbsd-ble`. Show on hardware that the kernel accepts the SSP events (D118). Then dual-mode bonds and CTKD, which need both engines. Done: the engine beside LE, and Inquiry with names and classes in `btctl scan` (G2a, D154); Secure Simple Pairing is turned on at each attach, with page scan off around the write and put back (G2b1, D156); `btctl pair` pairs a Classic device by SSP Just Works, link keys are saved, and each link to a paired device is authenticated and encrypted, so unmodified `virtual_oss` played a tone on the UE BOOM 2 (G2b2a, D158). With Secure Simple Pairing set off (`btctl adapter ssp off`), it paired with a PIN and played too (G2b2b, D166). A phone pairs by comparing a number, saved with an authenticated key, and a Classic keyboard's code is shown, the latter on the simulated adapter only (G2b2c, D211). Classic HID devices are connected by `bluetoothd` and reconnect to it by themselves, a channel held by the kernel until the link is encrypted; the DualSense works through `hgame` (G7b, D467; G7c, D476). A virtual cable unplug works both ways, `btctl forget` telling the device and a device's own unplug forgetting it (G7d, D481); HIDP's SUSPEND is not sent, since a suspend of this laptop ends every link (K477). A Classic scan pauses while `bluetoothd` connects a device, as for a pairing, so pairing and connecting work during a scan (G7e, D487). The DualSense has an optional driver of its own, `ps5dsense_bt`, giving it the layout of FreeBSD's other gamepad drivers; it and `xbox_btgp` are installed apart from the stack, by `tools/install-gamepads.sh` (G7f, D490, D493). Each Classic link's encryption key size is read, and a link with fewer than 16 octets is dropped, as the LE engine already refuses in pairing (H1, D503). Secure Connections for Classic is turned on when the adapter has it, so a device that also has it pairs with P-256 and its link uses AES-CCM, the cipher logged, and such a device on E0 is disconnected (G13, D620). `btctl accept` lets one unknown device pair from its own side for up to a minute, the laptop discoverable meanwhile, in limited discoverable mode, and everything put back; a phone paired so with the number compared and a Secure Connections key, while PIN pairings a device starts stay declined (G14, D625, D630). Not done: dual-mode bonds.
2. Confirm that unmodified `virtual_oss` plays to headphones paired by `bluetoothd` (done: music on the UE BOOM 2 while LE devices are used, and back by itself after a drop-out, G3, D160). Then add minimal AVRCP Target (`PSM 0x0017`; what the UE BOOM 2 sends is known, G4a, D163; put off until a device sends PASS THROUGH). The `virtual_oss` FD handoff is dropped: `virtual_oss` is not changed (D164).
3. Hardening: every parser of outside input has been fuzzed (H2, D566; the saved files, pairing, the adapter's events, advertising, SDP, Report Maps, GATT and the client socket), with what it found fixed or recorded. Add resume recovery and run multi-adapter / suspend-resume stress tests, on the test system and on `CURRENT`, including killing `bluetoothd` and `bluetoothd.casper` with devices connected.
4. Compatibility check (3.9): run the existing base tools, and settings and pairings from a stock system, against the new stack. Done (G10, D588): what was found is in 3.9; the one fault, no setting up again after an adapter reset, is task G11. Importing `hcsecd`'s pairings followed (G12).

### The Risks We Started From
The project began with a list of six places where an earlier sketch of this design would break. Where each is answered:

| Risk | Answer | Shown by |
| --- | --- | --- |
| 1. One `/dev` file for many devices | Each open is one input device (3.3, [docs/bthid.md](docs/bthid.md)) | `bthid` tests, Phase 1a |
| 2. Start-up scripts racing the daemon; adapters coming and going | `bluetoothd` sets up adapters itself through the Casper service; `devd` only tells it that something changed (3.5, [docs/casper.md](docs/casper.md)) | Unplugging, Phase 2b |
| 3. One ATT request at a time; reports arriving before they are understood | A request queue that notifications skip; HID reports held until report IDs are known (3.2) | Phase 2b |
| 4. A slow device freezing the others | Nothing waits, in the kernel queue or in the daemon (3.3, [docs/engine.md](docs/engine.md)) | A slow device beside a mouse, Phase 2b |
| 5. Devices with both Classic and LE | One record, one connection, no key replaced by a weaker one (3.2, [docs/engine.md](docs/engine.md), section 5) | Phase 3 |
| 6. Audio reconnecting and switching profiles | `virtual_oss` makes its own connections and comes back by itself after a drop-out; `bluetoothd` only pairs the device and secures its links (3.4, D164, D160). Microphones are out of scope, so switching to them does not arise yet | Phase 3 |

### Revisit Later
* **Really powering the Bluetooth adapter down** (D124). `btctl adapter off` only leaves the adapter unused: HCI has no command to take its power away. Below HCI there are ways: turning the USB device off (`usbconfig power_off`, which may or may not cut an internal port's power), or the laptop's firmware through a vendor ACPI driver, which this Lenovo has none of in base. A later task: `bluetoothd`'s root service turns the USB device off and on, and the laptop's airplane key could ask for it. First try `usbconfig power_off` on the laptop once, to see whether the adapter goes and comes back cleanly.
* **Falling back to the system speaker,** once sound is working. Idea so far: a small helper outside the sandbox hears from `bluetoothd` that the device is gone, waits about 5 seconds, and changes the output with `virtual_oss_cmd -P`, then changes it back on reconnect. It would be a per-device setting, because headphones that fall back can play private sound out loud. It affects only programs that play through `virtual_oss`.

---

## 5. Design Decisions

| # | Question | Decision |
| --- | --- | --- |
| O1 | How is `bluetoothd` sandboxed, given that capability mode cannot connect Bluetooth sockets? | Sandboxed daemon with a private Casper service (3.6). Not chosen: a hand-written privileged parent as in `dhclient` and `hastd`, which means writing the process handling and messaging libcasper already has; one unsandboxed root process; teaching `ng_btsocket` to connect in capability mode. |
| O2 | When a paired mouse or keyboard disconnects, does its input device stay? | Yes, until it is unpaired or `bluetoothd` stops, also across adapter loss and suspend (3.3). Not chosen: recreating it on each reconnect, as `fbsd-ble` does. |
| O3 | How does `bluetoothd` answer kernel requests? | By ioctl, with requests arriving by `read(2)` so that `kqueue` reports them (3.3). Precedent in base: `autofs`, `ggate`, `iscsi` and `cuse` answer by ioctl; `vkbd` and `uinput` use plain `write(2)` for input. Not chosen: framed `write(2)` as in `fuse`, where every write is a reply; here it would put a header on every input report. |
| O4 | What becomes of the existing stack, `hcsecd`, `bthidd` and `sdpd`? | Both stacks stay installed and only one can be started; nothing in base is replaced (3.7). `sdpd` is kept and shared. Not chosen: replacing base files from the start, as `fbsd-ble` came to do; replacing `sdpd`, whose local socket `rfcomm_sppd`, `rfcomm_pppd`, `btpand` and `sdpcontrol` use. |
| O5 | Who may scan, pair and forget devices? | Root or members of a new `bluetooth` group; any local user may view status (3.2). A paired keyboard can type as whoever is logged in. Not chosen: any local user may do everything; the existing `operator` group, which also gives access to disks and shutdown. |
| O6 | Should opening ATT or SMP directly need privilege? | Yes, for both, as a separate kernel patch with a `sysctl` (3.1). BLE apps go through `bluetoothd`. The nearest precedent is low TCP and UDP ports: an open socket type with some numbers reserved, and a `sysctl` to change it. Ours applies on connect rather than bind, because only one program can hold each channel per device. Not chosen: SMP only, which leaves devices open to interference; no change, which leaves O5 easy to bypass. |
| O7 | Which engine first? | LE. `fbsd-ble` has working, tested code for pairing, GATT and HOGP, proven with a BLE mouse, so failures are more likely to be in the new parts. LE also makes the harder demands on the engine interface. Not chosen: Classic first, where SSP must be written from scratch. |

### Still Open

None of these holds up the first mouse. They are answered in the phase named.

| Question | Phase |
| --- | --- |
| How `daemon(8)`'s restart count starts afresh after a healthy period (3.10) | 2b |
| Which stack starts at boot, when `rc.conf` enables both and the kernel may be either one (3.7) | 2b |
| Touchpad settings after sleep, a held gamepad stick, and "no key" in lists of keys ([docs/bthid.md](docs/bthid.md), section 12) | 2b |
| A C library for clients ([docs/client.md](docs/client.md), section 11) | After 2b |
| Classic devices that cannot encrypt ([docs/engine.md](docs/engine.md), rule 9) | 3 |
| Whether headphones and speakers reconnect by themselves ([docs/settings.md](docs/settings.md)) | 3 |
| Listening for headphones that call us, and how `virtual_oss` gets its sockets ([docs/casper.md](docs/casper.md), section 10) | 3 |
| Whether PIN pairing is written before SSP. Suggested, not decided | 3 |
