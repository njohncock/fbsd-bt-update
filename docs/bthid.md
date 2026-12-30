# The `/dev/bthid` interface

**Status: experimental, version 0.** Built so far: `BTHID_GET_INFO` (run, K68),
`BTHID_CREATE` with the `READY` record and closing (task A3, run, K72),
input reports through `write` (task A4, run, K75), `OUTPUT` with
`poll` and `kqueue` (task A5, run, K78), and `SET` and `GET` with
`BTHID_ANSWER` (task A6, run, K81), and `BTHID_SET_LINK` with suspend
and resume (task A7, run, K84). Limits and closing or killing at every
moment are tested by `bthid_stress` (task A8a, run, K87), also on the kernel with extra checks (task A8b, run, K90). It may change without notice
until the version reaches 1.

This is this project's own interface, not a published standard. It says how
`bluetoothd` (a program) and the `bthid` driver (in the kernel) talk to
each other, so that Bluetooth keyboards, mice and other input devices can use
FreeBSD's own HID drivers.

Marks such as **K28** and **D21** refer to
[PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md).
K is a fact with its source; D is a decision of ours.

## 1. The idea

```text
 peripheral <--radio--> bluetoothd <--/dev/bthid--> bthid -> hidbus -> hms, hkbd, ...
                        (program)                   (------- kernel -------)
```

`bluetoothd` opens `/dev/bthid`, describes one input device, and then:

| Direction | How | What |
| --- | --- | --- |
| Program to kernel | `ioctl` | Set up, link state, answers |
| Program to kernel | `write` | Input reports: movement, keys |
| Kernel to program | `read` | Requests: LEDs, rumble, settings, questions |

Closing the descriptor removes the device. `uinput(4)` and `vkbd(4)` work in
much the same way; the numbered answers follow `autofs` (K14).

**What each side must match.** The kernel side must behave as FreeBSD's
`hid_if.m` and `hidbus` expect, on both 15.1 and `main`. Everything else is
ours to change.

**What stays out of the kernel.** The driver knows nothing about pairing,
GATT, Classic or LE. It never parses a report. Working out what a device
sent is `bluetoothd`'s job, inside its sandbox.

**One name for all of it.** The module is `bthid`, the file is `/dev/bthid`,
and each device it creates is `bthid0`, `bthid1` and so on, with `hidbus`
attached: what `usbhid` is for USB. It is not `bthidd`, with two d's, which is
the old Bluetooth HID daemon in base.

## 2. One descriptor, one device

- Each `open` gives a separate, empty instance (`devfs_set_cdevpriv(9)`).
- One instance carries **one HID report descriptor**. An LE peripheral may
  have several HID Services, each with its own Report Map, and their report
  IDs may overlap (K32). Such a peripheral uses one instance per service, as
  a USB device with several HID interfaces has one `usbhid` for each.
- The node is owned by `root:wheel`, mode `0600`. The Casper service opens it
  and passes the descriptor to `bluetoothd`, limited to `read`, `write`,
  `event` and the four ioctls below.
- An instance can be created once. To create the device again, close and
  reopen. *Why: with no "destroy" call there is only one way for a device to
  go away, and it is the one that also covers a crash.*

### States

| State | Entered by | `read` | `write` |
| --- | --- | --- | --- |
| New | `open` | `EINVAL` | `EINVAL` |
| Attaching | `BTHID_CREATE` succeeds | Works | Dropped until a driver starts input |
| Ready | The `READY` record is queued, error 0 | Works | Delivered |
| Failed | The `READY` record is queued, error not 0 | That record, then `ENXIO` | `ENXIO` |

From any state, closing the last descriptor ends the instance. In Failed,
that is the only useful thing left to do.

**Only closing removes the device.** An administrator's `devctl detach` or
`devctl delete` of `bthidN` is refused with `EBUSY`, so `bluetoothd` never
holds an instance whose device has gone (D55). Stopping `bluetoothd` removes
its devices.

**Where it sits.** Each device is `bthidN` directly under `root`, with
`hidbus` below it: `root -> bthid0 -> hidbus -> hms`. FreeBSD's `nvmf`
places devices created by an ioctl the same way (D54).

The link (section 6) is separate: a Ready device may be connected or not.

## 3. Limits

| What | Limit | Reason |
| --- | --- | --- |
| Report, with its ID byte | 1024 bytes | `hidbus` truncates larger ones (K28) |
| Report descriptor | 4096 bytes | An LE Report Map is at most 512 (K32); Classic gets some room |
| Packed nvlist | 8192 bytes | Descriptor plus names |
| Name, device ID | 79 bytes and a NUL | `struct hid_device_info` has 80 (K28) |
| Requests waiting to be read | 64 | Bounded memory. Enough for a burst while `bluetoothd` is busy |
| Questions awaiting an answer | 1 per instance | See section 5 |
| Time to answer | 5 seconds, `sysctl hw.bthid.timeout_ms` (100 to 60000) | The same as `usbhid` (K29); a setting until answers are measured (D59) |
| Devices in total | 32, `sysctl` | A limit on what a compromised `bluetoothd` can create |

The 4096, 8192, 64 and 32 are our own first guesses (D21).

## 4. Calls

The ioctls are in group `'B'`: `BTHID_GET_INFO` 32, `BTHID_CREATE` 33,
`BTHID_SET_LINK` 34 and `BTHID_ANSWER` 35 (D51). `bthid` also accepts
`FIONBIO`, which non-blocking mode sends, and `FIOASYNC` turned off; turning
it on gives `EINVAL`, as there is no SIGIO (D52). Any other ioctl gives
`ENOTTY`.

All integers are in host byte order. Structures have fixed-size fields, no
hidden padding, and carry addresses as 64-bit integers, so a 32-bit program
on a 64-bit kernel needs no translation. Reserved fields must be zero; the
kernel refuses anything else with `EINVAL`, so that they can be given a
meaning later.

### `BTHID_GET_INFO` (out, 32 bytes)

Works in every state. `bluetoothd` calls it first.

| Offset | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `version` | u32 | Interface version, now 0 |
| 4 | `max_nvlist` | u32 | Largest nvlist accepted |
| 8 | `max_descriptor` | u32 | Largest report descriptor |
| 12 | `max_report` | u32 | Largest report |
| 16 | `max_record` | u32 | Buffer size that always suffices for `read`: the 16-byte header and the largest report |
| 20 | `queue_length` | u32 | Requests that can wait |
| 24 | `timeout_ms` | u32 | Time to answer |
| 28 | `reserved` | u32 | 0 |

### `BTHID_CREATE` (in, 16 bytes)

| Offset | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `version` | u32 | Version the program was built for |
| 4 | `length` | u32 | Size of the packed nvlist |
| 8 | `data` | u64 | Its address |

Keys in the nvlist:

| Key | Type | Required | Meaning |
| --- | --- | --- | --- |
| `name` | string | Yes | Shown to the user and to HID drivers, as printable ASCII: every other byte becomes `?` (D131) |
| `device-id` | string | Yes | Stable ID, unique among live instances |
| `descriptor` | binary | Yes | The HID report descriptor, unchanged |
| `vendor`, `product`, `version` | number, up to 65535 | No, default 0 | From the peripheral's PnP ID, if its vendor number is a USB one (below) |

- **It returns at once.** Checks are made first; attaching then happens on a
  kernel thread. *Why: some drivers ask the device a question while attaching
  (K30). If this call waited, `bluetoothd` would be waiting for itself.*
- **The device ID** comes from the device's record ([store.md](store.md)) and is a random value, not the
  Bluetooth address, because it ends up as the serial number that programs
  can read from the input device. One peripheral with several HID Services
  adds the service's index.
- **The bus type** is always Bluetooth (`BUS_BLUETOOTH`).
- **Vendor numbers.** A PnP ID says who issued its vendor number: the
  Bluetooth SIG (source 1) or the USB Implementers Forum (source 2) (K34).
  `bluetoothd` passes the three numbers on only for source 2, and otherwise
  leaves all three at 0. *Why: FreeBSD has one vendor field and names its
  vendors by USB number, so a Bluetooth number could be mistaken for another
  company's.* For LE, it reads the PnP ID from the primary Device Information
  Service, which describes the device itself, and saves it with the device.
- **An unknown key is refused**, so a mistyped or too-new key is noticed.
- **The version must match exactly** while the interface is experimental.
- **Call it only when the peripheral can answer:** connected, encrypted, and
  its reports known. The link starts out as "connected". A device that sleeps
  while `bluetoothd` restarts therefore returns when it next wakes.
- If the link drops before `READY`, drivers may have attached with wrong
  settings. `bluetoothd` closes the instance and creates it again on the next
  connection.

| Error | Cause |
| --- | --- |
| `EPROTONOSUPPORT` | Version does not match |
| `E2BIG` | nvlist or descriptor too large |
| `EINVAL` | Bad nvlist, a missing, unknown or invalid key, or an empty descriptor |
| `EFAULT` | Bad address |
| `EBUSY` | This instance was already created |
| `EEXIST` | Another live instance has this device ID |
| `ENOSPC` | Too many devices |

### `BTHID_SET_LINK` (in, 4 bytes)

A u32: 1 for connected, 0 for not. See section 6. Repeating the current value
is not an error. `EINVAL` for any other value or before `BTHID_CREATE`.

### `BTHID_ANSWER` (in, 24 bytes)

Answers a `SET` or `GET` request.

| Offset | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `sequence` | u32 | From the request |
| 4 | `error` | u32 | 0, or an error number |
| 8 | `length` | u32 | Bytes of data; `GET` with error 0 only, otherwise 0 |
| 12 | `reserved` | u32 | 0 |
| 16 | `data` | u64 | Address of the data |

| Error | Cause | What `bluetoothd` does |
| --- | --- | --- |
| `ESRCH` | Nothing is waiting under this number: too late, or never asked | Drop the answer. This is normal |
| `EMSGSIZE` | More data than was asked for | A bug; the question still waits |
| `EINVAL` | Error number out of range, wrong report ID, empty data, or length where none belongs | A bug; the question still waits |
| `EFAULT` | Bad address | A bug; the question still waits |

The error number must be 1 to `ELAST`. *Why: the kernel uses negative values
such as `ERESTART` for its own purposes (K31), and passing one in from a
program would confuse the caller.*

### `write`: input reports

- One call carries exactly one report, and nothing else.
- If the descriptor uses report IDs, the first byte is the ID and is not 0.
  Otherwise the report starts directly. For LE, `bluetoothd` adds the ID,
  because it is not part of what the peripheral sends (K32).
- It never waits.
- Before a driver has started input, reports are dropped and the call
  succeeds. No one was listening.

| Error | Cause |
| --- | --- |
| `EINVAL` | Empty, a zero ID where one is needed, or not yet created |
| `EMSGSIZE` | Longer than the longest input report in the descriptor |
| `ENXIO` | The device failed or is gone |

The length check is a **safety rule**, not a nicety. `hidraw` copies each
report into a slot sized from the descriptor without checking the length
itself (K28), so an over-long report would overwrite kernel memory. The limit
must be the one last given to `hidbus`, since a driver may replace the
descriptor while attaching.

### `read`: requests

- One call returns exactly one record: a 16-byte header, then `length` bytes.
- With nothing waiting, it waits, or returns `EAGAIN` if the descriptor is
  non-blocking. `bluetoothd` uses non-blocking mode.
- If the buffer is too small, it returns `EMSGSIZE` and the record stays.
- `kqueue` (`EVFILT_READ`), `poll` and `select` report when a record waits.
  `kn_data` is the size of the next record. A failed or gone device reports
  `EV_EOF`.

| Offset | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `operation` | u8 | Below |
| 1 | `report_type` | u8 | 1 input, 2 output, 3 feature (as in `hid.h`); 0 for `READY` |
| 2 | `report_id` | u8 | 0 if the descriptor uses no IDs |
| 3 | `reserved` | u8 | 0 |
| 4 | `sequence` | u32 | 0 when no answer is wanted |
| 8 | `length` | u32 | Bytes that follow |
| 12 | `value` | u32 | Depends on the operation |

| Number | Operation | Data | `value` | Answer |
| --- | --- | --- | --- | --- |
| 1 | `READY` | None | 0, or why attaching failed | No |
| 2 | `OUTPUT` | The report | 0 | No |
| 3 | `SET` | The report | 0 | Yes |
| 4 | `GET` | None | Most bytes wanted | Yes, with the report |

`READY` with 0 means `hidbus` attached. It does not promise that a driver
wanted the device, and a driver module may still be loaded for it afterwards.

A program must ignore an operation it does not know, answering it with
`EOPNOTSUPP` if `sequence` is not 0.

**Report IDs in data.** In both directions, if the descriptor uses report
IDs, the data starts with the ID byte. FreeBSD's drivers expect this (K28).
`report_id` repeats it for convenience. For LE, `bluetoothd` removes the ID
before sending and adds it to what comes back (K32).

### What `bluetoothd` does with each request on LE

From HIDS, table 2.5 (K32):

| Request | GATT procedure |
| --- | --- |
| `OUTPUT` | Write Without Response |
| `SET`, output or feature | Write |
| `GET` | Read |
| `SET`, input | Write, if the peripheral allows it; otherwise answer `EOPNOTSUPP` |

### What `bluetoothd` does with each request on Classic

From HIDP, sections 3.1.2 and 3.2 (K450, K461). HIDP's payloads carry the
report ID first exactly as `bthid` does, so the data passes unchanged and
only HIDP's header octet is added or taken away (task G7b).

| Request | HIDP message |
| --- | --- |
| `OUTPUT` | DATA (Output) on Interrupt |
| `SET` | SET_REPORT on Control, answered by HANDSHAKE |
| `GET` | GET_REPORT on Control, followed by the report ID only if `report_id` is not 0; answered by DATA, or by a HANDSHAKE error |

One question at a time is sent, as HIDP 3.2.1 asks; a HANDSHAKE error
becomes `EBUSY` (NOT_READY), `EINVAL` (invalid report ID or parameter),
`EOPNOTSUPP` (unsupported request) or `EIO`. Answers over 512 bytes are
refused with `EMSGSIZE` for now: the engine's events carry at most that.

## 5. Questions and answers

1. A driver asks. If another question is open on this instance, the driver
   waits its turn. The question is then queued with a new sequence number.
2. `bluetoothd` reads it, asks the peripheral, and carries on with other work.
3. It answers with `BTHID_ANSWER`, and the driver continues.

- **One at a time.** *Why: `usbhid` does the same (K29), and ATT allows only
  one request at a time anyway, so more would only queue somewhere else.*
- **The clock** starts when the question is queued. After 5 seconds the
  driver gets `ETIMEDOUT`. If the question was not yet read, it is removed.
- **Numbers** go up by one for each question and skip 0. An answer is
  accepted only for the question now open, and only once it has been read.
  An answer to a question not yet read gets `ESRCH`, as for a question
  never asked (D60).
- **Waiting one's turn** is not timed. Each question ahead ends within the
  timeout, so the wait is bounded (D60).
- **A late answer** gets `ESRCH` and is never given to a newer question. ATT
  allows a peripheral 30 seconds, so `bluetoothd` may still be waiting for the
  old one when the next question arrives. It queues the next one, and answers
  `EBUSY` if it cannot send it in time.
- **Order.** `OUTPUT`, `SET` and `GET` are read in the order they were made.

**`OUTPUT` never waits.** Its caller, such as the keyboard driver setting an
LED, gets success once the report is queued. If 64 records already wait, the
new one is refused with `ENOBUFS`. *Why refuse the new one and not drop the
oldest: the caller learns the truth, and a sequence of reports never gets a
hole in the middle.* `READY` has a place of its own and cannot be lost.

## 6. When the peripheral sleeps

The input device stays (D2). `bluetoothd`:

1. Writes reports that release whatever is held (below).
2. Calls `BTHID_SET_LINK` with 0.

While the link is down:

- `SET` and `GET` fail at once with `ENOTCONN`, including one already open or
  waiting its turn.
- **`OUTPUT` is still queued.** `bluetoothd` keeps the newest LED state and
  drops the rest. *Why: Caps Lock may be pressed on another keyboard while
  this one sleeps. If the kernel dropped the report, `bluetoothd` would
  restore an old LED state on waking.*
- `write` still works, so late release reports are not lost.

When the peripheral returns and the link is encrypted, `bluetoothd` calls
`BTHID_SET_LINK` with 1, then sends it the current LED state. It does not
replay other output, such as rumble.

If the descriptor has changed, it closes the instance and creates a new one.

### Releasing what is held

For each input report ID that has been seen, start from the **last report
received**, change only these fields, and write the result:

| Field | Set to |
| --- | --- |
| Buttons, keys and other one-bit values | 0 |
| Lists of pressed keys (arrays) | 0 |
| Relative movement and wheels | 0 |
| Absolute value with a "no position" state, such as a hat switch | A value outside its range |
| Any other absolute value, such as a stick or touch position | **Unchanged** |
| Anything on a vendor's usage page, 0xFF00 to 0xFFFF | **Unchanged** |

Starting from the last report is what keeps a stick or a touch point from
jumping to 0, which is usually a corner and not the centre. Vendor fields
are left alone because what they mean is not known: a made-up all-zero
message could mislead a program reading `hidraw` (D142). If the last report
held nothing, none is written.

If `bluetoothd` crashes it cannot do this, but then the device goes away.

## 7. Laptop suspend

FreeBSD stops all programs **before** it suspends devices, and starts them
again only after resuming them (K31). A question asked in between can never be
answered; each would hold up suspend or resume for 5 seconds.

So from the moment `bthid` is told to suspend until its children have
resumed, `SET` and `GET` fail at once with `ENOTCONN`. `OUTPUT` is queued as
usual.

## 8. Closing

When the last descriptor closes, by choice or because the program died:

1. Mark the instance as closing. Every open and later question fails at once
   with `ENXIO`, and `OUTPUT` is refused.
2. **Wait for attaching to finish.** FreeBSD refuses to detach a device that
   is still attaching (K30). Step 1 makes sure this is quick.
3. Detach and delete the device, which also removes `hidbus` and its drivers.
4. Free the instance.

`close` returns when this is done, so the same device ID can be used again
straight away.

Rules for the driver:

- Never wait for a thread while holding a lock that thread needs. In
  particular, step 2 must not hold the bus topology lock.
- Requests and input use separate locks, so that a driver may send a report
  while handling one.
- Copy data from the program before taking a lock.
- Stopping input must wait for a report that is being delivered.
- One device that is slow to attach must not delay others.
- The module refuses to unload while any instance is open.

## 9. The kernel side: `hid_if.m`

| Method | What `bthid` does |
| --- | --- |
| `get_rdesc` | Returns the descriptor from `BTHID_CREATE` |
| `intr_setup` | Keeps the callback and fills in the four maximum sizes. **Called with no callback, it must change nothing**: that only asks for polling support (K28) |
| `intr_unsetup` | Forgets the callback |
| `intr_start`, `intr_stop` | Lets input through, or stops it |
| `write` | Queues `OUTPUT` |
| `set_report`, `get_report` | Queues `SET` or `GET` and waits |
| `intr_poll` | Does nothing |
| `read` | Not provided; `hid_if.m` says it should not be used |
| `set_protocol`, `set_idle` | Not provided. The mouse and keyboard drivers ignore the failure (K30) |
| `ioctl` | Not provided; its users are USB or I2C devices |

`intr_poll` serves the kernel debugger and panic screen, when no program runs.
A Bluetooth keyboard cannot work there.

## 10. Security

- **The descriptor is untrusted.** It comes from a radio and is parsed by
  FreeBSD's kernel HID parser, as a USB device's is. `bluetoothd` checks its
  structure first, but the parser remains exposed. `main` has a parser fix
  for very large item counts that 15.1 lacks (K33).
- **Every length and number from the program is checked**, as if
  `bluetoothd` had been taken over.
- **Each new device is logged** with its name and device ID, unprintable
  characters replaced. The name the drivers below and evdev see
  (`hw.name`) is cleaned the same way, so a taken-over `bluetoothd` cannot
  put control codes into kernel messages (D131).
- A compromised `bluetoothd` can still type. This interface limits the number
  of devices it can create, not what they send (ROADMAP 3.6).

## 11. Tests

A small program plays a fake device, so no Bluetooth is needed.

1. A mouse moves the pointer; a keyboard types; closing removes both.
2. The Caps Lock LED arrives as `OUTPUT`.
3. A fake touchpad's questions arrive before `READY`. Answer them correctly,
   with an error, and not at all.
4. A late answer gets `ESRCH`, and the next question gets its own answer.
5. An answer sent before the question was read is refused.
6. Close, and kill the program, in each of: attaching, a question open,
   others waiting their turn, input arriving.
7. Link down with a question open; an LED change while down; link up.
8. Release reports, including a gamepad with a stick held to one side.
9. Every error in the tables above, with wrong sizes, addresses, versions and
   reserved fields. An over-long report while `hidraw` is open.
10. The queue filled up; 32 devices; the same device ID twice.
11. Suspend and resume with a fake touchpad.
12. Create and close many times under a kernel with `INVARIANTS` and
    `WITNESS`, which catch locking mistakes.
13. All of it on 15.1; later on `main`.

## 12. Open questions

None of these holds up the first mouse.

1. **Settings lost while asleep.** Touchpads are switched into multi-touch
   mode by a `SET` during attach. If one forgets that when it disconnects,
   something must send it again, and it is not clear who. Needs a real LE
   touchpad.
2. **A stick held as the link drops** stays where it was. Moving it to the
   centre means guessing the centre.
3. **The array rule** in section 6 (0 means "no key") must be checked against
   FreeBSD's drivers with test 8.
4. **The time to answer.** 5 seconds comes from USB. Measure how long real
   LE and Classic peripherals take to answer through `bluetoothd`, and set
   the default of `hw.bthid.timeout_ms` from that (D59).
5. **Damaged descriptors.** Feeding the kernel's HID parser deliberately
   broken descriptors is left out of the tests on 15.1, whose parser `main`
   has since corrected (K33). Try it on `main` (D62).
