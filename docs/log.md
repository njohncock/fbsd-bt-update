# Project log

Test results, laptop runs and the project's decisions: what was tried, what
happened, and what was decided, with the reasons. Where the project's facts
and code come from, and under which licences, is in
[PROVENANCE.md](../PROVENANCE.md).

The entries before D180 were moved here from PROVENANCE.md word for word,
with their numbers (task P1, D180, D181). K and D numbers are shared by
both files: a number missing here is there. Unlike PROVENANCE.md, this is
an ordinary log and may be tidied. Newest last.

## Labels

| Label | Meaning |
| --- | --- |
| **Read** | Seen in the source or specification named. Not run. |
| **Tested** | Run by this project, with the result recorded. |
| **Observed** | Seen in one of the hardware tests of section 3.1. |
| **Reported** | Someone else's statement, not checked. |
| **Judgement** | A choice or an estimate, with its reasons. |

## Facts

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

#### K322. P1: PROVENANCE.md split (2026-12-27, Tested)
As D180 and D181. Each entry was classified by hand from its title, label
and text, with automatic signals as a guide (specification citations,
FreeBSD files, licence and adaptation words, laptop mentions), and the
counts and the ten least certain choices were shown to the owner first.
Stayed in PROVENANCE.md: 115 K and 13 D entries (readings of the
specifications and of FreeBSD's source; the code copied and adapted from
`fbsd-ble`, its checks against Core and the A9 kernel changes; the licence
and Observed entries; D19, D25, D36, D46, D47, D48, D65, D71, D75, D106,
D162, D180, D181). Moved here: 206 K and 168 D entries, in their order,
under this file's own header and a copy of the labels. PROVENANCE.md gained
a note on the gaps in its numbers; rules 7 and 8 changed as D180 and D181
say. A script, run on the file as it was before against the two new
files, found each of the 321 K entries and 181 D rows in exactly one file
and byte for byte the same; its first run found D1 and D19 run into the
table's header line by the moving script, which was fixed and run again
from the original. PROVENANCE.md went from 499,638 to about 120,000 octets.
References to PROVENANCE.md in README.md, CLAUDE.md, eight documents and
four comments in code and scripts now name docs/log.md where the entry
moved; the code comments changed only.

#### K323. R1, commit 1: `le.c` split, in its old order (2026-12-27, Tested on simulated devices)
As D183. `le.c` (2,593 lines, 110 functions) became `le.c` (set-up, the
event queue, commands, the start sequence, scanning and advertising reports;
32 functions), `le_conn.c` (29), `le_pair.c` (18), `le_hid.c` (15) and
`le_browse.c` (16), each function in its old relative order with its
comment and its section marker, and the tables of callbacks (`hci_ops`,
`gatt_ops`, `pairing_ops`, `hogp_ops`) beside the functions they stood by.
`le_impl.h` holds the constants, `struct conn`, `struct ctx`, `struct le`,
the two `_Static_assert`s, the test-hook macros and the prototypes of the
32 helpers now shared between files: 31 found by a scan of the bodies, and
`sys_sockerror`, reached only through the `SOCKERROR` macro, found by the
first build. Six of them clashed with static functions of the same name
in `classic.c`, `client.c`, `daemon.c` or `hogp.c` and were prefixed:
`done`, `queue`, `rearm`, `pair_done`, `on_disconnected`, `on_encryption`
became `le_` names. New files carry the licence header and a file comment.
The Makefiles of `bluetoothd` and `le_test` list the new files, the test
flags given to each of them. Done by a script; checks: a second script
found each of the 110 functions once, unchanged but for `static` and the
six names (shown to catch a changed `return` first); the constants,
structures, test hooks and callback tables found unchanged; no new line
over 80 columns. Built as K156, no warnings: 318 of 319, `sandbox_test:drop`
skipped; the same under ASan and UBSan as K161, no report. `bluetoothd`
SHA-256 begins `226354e809b3877c`. Not run on the laptop.

#### K324. R1, commit 2: the engine's files reordered (2026-12-27, Tested on simulated devices)
As D183, after K323. Within each file, by a script from a hand-written
order: helpers before their callers, sections in the order of what the
file handles, its calls last, with new section headings. `le.c`: events;
connections by ID, handle, device or descriptor; commands, scanning and
the start sequence; advertising reports with `hci_ops`; calls. `le_conn.c`:
a connection's record; its ATT and SMP channels; the link up, encrypted,
down; timers; calls. `le_pair.c`: already in its course, only headings
changed. `le_hid.c`: the GATT cache; HID set-up with `hogp_ops`; calls.
`le_browse.c`: finding the layout; reads and writes; calls. Forward
declarations left: `cmd_done` (a callback `command` passes) and
`disc_next` (it and `disc_step_done` call each other). Checks as K323,
against the original `le.c`: 110 functions found once and unchanged but
for `static` and the six names; callback tables and test hooks unchanged;
no new line over 80 columns. 318 of 319, plain and under ASan and UBSan,
no report. `bluetoothd` SHA-256 begins `843db7d6b022b52a`. Each new file
still includes everything `le.c` did; trimming that is left for later. Not
run on the laptop.

#### K325. R1, commit 3: the engine's files include what they use (2026-12-27, Tested on simulated devices)
As agreed in the session after K324: each of the five files had kept all of
`le.c`'s includes. A script chose each file's system and project headers by
the names it uses, in style(9) order, with `le_impl.h` last among the
project headers it sorts with; the five project headers `le_impl.h` already
gives were dropped from all of them. `le_impl.h` now includes
`<sys/socket.h>` itself: `hci.h` uses `socklen_t` with only
`<sys/types.h>`, and the first build broke in `le_hid.c` and `le_browse.c`,
which no longer included it. `hci.h` is left as it is. Checks: `le_impl.h`
compiles alone; with each kept include removed in turn, the file failed to
build or, where it still built, uses the header's names itself (`htole16`,
`errno`, `free`, `send`) and gets it only through another header, so it is
kept (style(9)); a scan found no name used without its header but those
`le_impl.h` gives for its own structures. Function check as K323, 0
problems. 318 of 319, plain and under ASan and UBSan, no report.
`bluetoothd` SHA-256 begins `8f74e4d7d8fc0e9a`. Not run on the laptop.

#### K326. R1 on the laptop (2026-12-27, Tested)
As usual, each root step asked first: `bth` stopped, `install-bth.sh`
(`bluetoothd` SHA-256 begins `8f74e4d7d8fc0e9a`, as K325), `service
bluetooth restart ubt0` (worked first time, state 0x3), `bth` started at
20:50:50. Its start was as before: the enhanced event, Secure Simple
Pairing, extended scanning and connections, address resolution for 1
device. The mouse was usable 812 ms after its link came up, the K580 1006
ms, both as before; the K580's `state=5` line came with its reconnect, as
K316. No other kernel message. The owner found both working.

#### K327. R2, commit 1: `daemon.c` split, in its old order (2026-12-27, Tested on simulated devices)
As D183 and D185. `daemon.c` (2,423 lines, 80 functions, no section
markers) became `daemon.c` (30 functions), `daemon_attach.c` (11),
`daemon_pair.c` (10), `daemon_devices.c` (15), `daemon_gatt.c` (7) and
`daemon_adapter.c` (7), each function in its old relative order with its
comment. `daemon_impl.h` holds the constants, `struct dev`, `struct ereq`,
`struct pairing`, `struct daemon`, the `NOW()` and `NOW_MS()` macros and
the prototypes of the 35 helpers now shared: 33 found by a scan of the
bodies, and `real_clock` and `real_ms`, reached through those macros. The
test clock pointers stay in `daemon.c` under `DAEMON_TESTING`;
`daemon_inputs` keeps its `#ifdef DAEMON_TESTING` in `daemon_devices.c`;
`zero_addr` moved to `daemon_attach.c`, its only user; `hid_send`'s forward
declaration stays in `daemon.c`, and `expire_found`'s, `on_engine`'s,
`handle`'s and `pair_done`'s gave way to the header. Two stray comments,
describing `attach()` and `classic_attach_now()` but sitting above
`classic_keys_now()` (review item C5), moved with it, unchanged, to be put
right by the reorder. Two names clashed with static functions elsewhere,
`found` (`classic.c`) and `reply` (`client.c`), and became `daemon_found`
and `daemon_reply`, as calls and definitions only: `ev->found` and the
word in comments are untouched. The Makefiles list the new files
(`DAEMON_SRCS` in the tests', for `daemon_test` and `client_test`, each
file given the test flags). Done by a script. Checks: the K323 check,
made to read its renames from a file and to rename calls only where told,
found each of the 80 functions once and unchanged but for `static` and the
two names (and caught a changed `return`; R1's files still pass it); the
constants and structures, the clock pointers, `zero_addr`, `hid_send`'s
declaration and the stray comments found unchanged; no new line over 80
columns. Built as K156, no warnings: 318 of 319, `sandbox_test:drop`
skipped; the same under ASan and UBSan as K161, no report. `bluetoothd`
SHA-256 begins `7d0cf48f14c3051c`. Not run on the laptop.

#### K328. R2, commit 2: the daemon's files reordered (2026-12-27, Tested on simulated devices)
As D183 and D185, after K327, by a script from a hand-written order, with
section headings. `daemon.c`: clocks (with the test clock pointers);
telling the client; the device table; requests to the engines; events
from the engines (`done`, `handle`); calls. `daemon_attach.c`: saved
devices and their caches; the Classic engine; attaching and detaching;
calls. `daemon_pair.c`: the end of a pairing; a Classic pairing; calls.
`daemon_devices.c`: found devices and scanning; links; HID set-up; the
words that describe a device; calls. `daemon_gatt.c`: replies and values;
calls. `daemon_adapter.c`: adapter settings; the name in the configuration
file. Two corrections beside the order: `daemon_kind_word` and
`daemon_class_word` moved from `daemon_pair.c` to `daemon_devices.c`, where
D185 put them and commit 1 had not (both are declared in `daemon.h`, so
nothing else changed); and the two stray comments of K327 went back above
the functions they describe, `attach()` and `classic_attach_now()`, which
had none. `hid_send`'s forward declaration went, as it now comes before
its use; `zero_addr` stays. Checks: the K327 check found 78 functions
unchanged and reported only `attach` and `classic_attach_now`, each shown
to be its original with the stray comment above it (and `attach` without
`static`); no new line over 80 columns. 318 of 319, plain and under ASan
and UBSan, no report. `bluetoothd` SHA-256 begins `aedc55db1f68bc4d`. Not
run on the laptop.

#### K329. R2, commit 3: the daemon's files include what they use (2026-12-27, Tested on simulated devices)
As K325 for the engine. Each of the six files had kept all of `daemon.c`'s
includes; a script chose each one's headers by the names it uses, in
style(9) order, with `<sys/types.h>` first and `daemon.h` and
`daemon_impl.h` always. `<strings.h>` went from all of them: in the
original only a variable named `index` matched anything of it. Checks:
`daemon_impl.h` compiles alone; with each kept include removed in turn,
the file failed to build or, where it still built, uses the header's names
itself (`clock_gettime` in `daemon.c`, `snprintf`, which `daemon.h` also
brings) or it is `<sys/types.h>`, kept first as style(9) asks. The K327
check: 78 functions unchanged, `attach` and `classic_attach_now` as K328.
318 of 319, plain and under ASan and UBSan, no report. `bluetoothd`
SHA-256 begins `6c635438930ff633`. Not run on the laptop.

#### K330. R2 on the laptop (2026-12-27, Tested)
As K326, each root step asked first: `bth` stopped, `install-bth.sh`
(`bluetoothd` SHA-256 begins `6c635438930ff633`, as K329), `service
bluetooth restart ubt0` (worked first time, state 0x3), `bth` started at
21:01:56, its start as before. The mouse was usable 800 ms after its link
came up, the K580 1156 ms (HID services read in 832 ms, against 607 ms in
K326: within today's spread, and R2 does not touch the engine); the K580's
`state=5` line came with its reconnect, as K316. No other kernel message.
The owner found both working.

#### K331. Two loose ends of R1 tidied (2026-12-27, Tested on simulated devices)
A small fix (D179), agreed in the session. `hci.h` now includes
`<sys/socket.h>`, and `le_impl.h`'s include of it for `hci.h` (K325) is
gone. A correction to K325: `hci.h` uses `socklen_t` only in its test
hooks, under `HCI_TESTING`, so only the test build of the engine broke,
never `bluetoothd`; the old `hci.h` compiled alone without `HCI_TESTING`
and failed with it, and the new one compiles alone either way, as does
`le_impl.h`. And `le.c` no longer repeats the ten test-hook `#define`s and
their `#else` that `le_impl.h` holds (K323): its `#ifdef LE_TESTING` keeps
only the five pointers. 318 of 319, plain and under ASan and UBSan, no
report. `bluetoothd` SHA-256 begins `38a4c345eabf53f9`. Not run on the
laptop: no code a running `bluetoothd` uses changed.

#### K332. Q1 (review B4): `struct engine_event` made smaller (2026-12-27, Tested on simulated devices)
As D187. In `engine.h`, `found`, `keys`, `hid` and `report` are now an
anonymous union, its comment naming the kind each belongs to; nothing that
uses them changed. The struct went from 1,444 bytes to 576. A
`_Static_assert` keeps it under 1 KB: with 512 bytes added outside the
union, the build stopped ("1088 < 1024"). Read first: each producer
(`le.c`, `classic.c`, `le_pair.c`, `le_hid.c`, `le_browse.c`) and reader
(`daemon.c`, `daemon_gatt.c`) uses only its kind's part, and every wipe of
an event covers the whole struct. The first test run gave 20 failures and
1 broken test, all from a stale build, not the code: about 40 test objects
shared by several test programs (`daemon*.c`, `fake_le.c`, `hid.c`,
`gatt.c`, `hci.c` and others) are not rebuilt when a header changes, so the
test programs mixed both sizes of the struct. A touch of `engine.h` showed
it: every object of `bluetoothd` itself was rebuilt, these were not; so the
builds installed on the laptop were never stale. The tests are now built
clean whenever a header changes; mending `tests/Makefile` is left for
later. Built clean, the suite passed; under ASan and UBSan, from clean,
`daemon_test:any_order` read 3 from a `bool` in `daemon_found()`: that test
filled all four parts of each random event, which now overlap. It now
draws every value in the same order as before, so its 20,000 events follow
the same course, and fills only the kind's own part. 318 of 319, plain and
under ASan and UBSan, both built clean, no report. `bluetoothd` SHA-256
begins `4ca9559b01964cb4`. Not run on the laptop.

#### K333. Q1 on the laptop (2026-12-27, Tested)
As K330, each root step asked first: `bth` stopped, `install-bth.sh`
(`bluetoothd` SHA-256 begins `4ca9559b01964cb4`, as K332), `service
bluetooth restart ubt0` (worked first time, state 0x3), `bth` started at
21:21:56, its start as before. The mouse was usable 987 ms after its link
came up, the K580 998 ms; the K580's `state=5` line came with its
reconnect, as K316. No other kernel message. The owner typed, moved the
mouse and clicked, and found all of it normal.

#### K334. Q2 (review B3): one event queue for all (2026-12-27, Tested on simulated devices)
As D189. New `evq.c` and `evq.h`: a first-in, first-out queue of
fixed-size items with `evq_init`, `evq_push` (0, ENOBUFS when a droppable
item meets the limit, ENOMEM), `evq_pop`, `evq_len`, `evq_clear` and
`evq_free`; growing takes a new array and wipes the old, a pop wipes the
slot it leaves, clear and free wipe what is left. It holds no state; its
one test hook, `evq_calloc`, exists only under `EVQ_TESTING`. Used by
`le.c` (`le_queue`, `deliver`, `le_free`; `take()` went), `classic.c`
(`queue`, `deliver`, `classic_free`), the daemon's engine events
(`on_engine`, `daemon_run`, `detach`, and the failed `attach`, now
`evq_clear`) and its client events (`tell`, `daemon_run`, `daemon_free`).
Each keeps its policy: the engines drop FOUND (and HID_REPORT for LE) past
their limits (`LE_EVENTS_MAX`, `classic.c`'s 256) and abort on ENOMEM for
anything else; the daemon logs and drops. Only wiping changed. Four gaps
closed, all copies of events left in memory: `classic.c`'s `deliver()`
and `classic_free()` left the slot they freed and their copy (Classic
KEYS carry link keys); the failed attach dropped the daemon's waiting
engine events without wiping; `tell()` wiped nothing. New `evq_test`, four
cases: order through growth and mixed use, wiped slots and clear, the
limit, no memory. Six faults put into `evq.c` one at a time were each
caught by the case meant for them (a pop leaving its slot, clear not
wiping: `wiped`; the droppable flag ignored, the limit one late: `limit`;
last in first out: `order` and others; no memory emptying the queue:
`no_memory`). A first fault run read stale objects, as `make` saw source
and object with the same second; it was run again with the objects
deleted before each build and each case judged by its exit code. 322 of
323, `sandbox_test:drop` skipped, plain and under ASan and UBSan, both
built clean, no report. `bluetoothd` SHA-256 begins `da941d26983bf4c6`.
Not run on the laptop.

#### K335. Q2 on the laptop (2026-12-27, Tested)
As K333, each root step asked first: `bth` stopped, `install-bth.sh`
(`bluetoothd` SHA-256 begins `da941d26983bf4c6`, as K334), `service
bluetooth restart ubt0` (failed once, then worked on the retry, as K286;
state 0x3), `bth` started at 21:40:41, its start as before. The mouse was
usable 961 ms after its link came up, the K580 1170 ms; the K580's
`state=5` line came with its reconnect, as K316. The owner typed, moved
the mouse and found both working. The speaker, over Classic: at 21:41:26
and 21:41:44 `bluetoothd` gave it its link key and its link was
encrypted, those events going through the Classic engine's new queue;
`virtual_oss` as K295, the tune for 16 s (two whole loops, the nearest to
the 15 s the owner chose), then `virtual_oss` stopped. The owner heard it
play without stutters. No other kernel message.

#### K336. The tests' shared objects rebuilt when a header changes (2026-12-27, Tested on simulated devices)
A small fix (D179), agreed in the session; the gap of K332. Read in
`share/mk` of `releng/15.1`: `bsd.progs.mk` builds the objects that
several programs share (`_PROGS_COMMON_OBJS`) in the top-level make before
it recurses into each program, and there, with no program chosen,
`bsd.dep.mk`'s `DEPENDOBJS` is empty, so they are compiled without `-MD`,
get no dependency file and depend only on their source. `tests/Makefile`
now makes them, in the top-level make only, depend on every header they
may read: `bluetoothd`'s, the tests', `sys/netgraph/bluetooth/include` and
`sys/dev/hid/bthid.h`, more than each needs. Checked from a clean build:
a second build compiled nothing; touching `engine.h`, `tests/fake_le.h`
and `ng_hci.h` in turn rebuilt every shared object each time, and the
objects of a single program only where their own dependency files name
the header (`gatt_test` reads neither `engine.h` nor `fake_le.h`;
`le_test` reads `engine.h` only). 322 of 323, plain and under ASan and
UBSan, no report. The rule of K332, to build the tests clean after a
header change, is no longer needed. The reading of `share/mk` is K337 in PROVENANCE.md.

#### K339. Review C5: comments and docs brought up to date (2026-12-27, Compiled and tested on simulated devices)
A small fix (D179), agreed in the session. docs/engine.md: the status says
the design is built, and that sections 3 and 4 are not yet one set of
calls for both engines (review B1); the diagram names today's files and
`evq.c`; rule 8, which said only `hci.c` reads one shared control socket,
now says each engine reads its own socket and both get the events both
listen for (K338), each ignoring links not its own (read in `le_conn.c`
and `classic.c`: `on_disconnected` and `on_encryption` look the number up
in their own tables). `engine.h`: "the part needed for the first working
mouse" replaced. `client.h`: lists the 17 requests `client.c`'s table
has, not 8. `daemon.h`: "The adapter's address" moved back above
`daemon_addr()`. The stacked comments in `daemon.c` were already fixed
(K328). Comments only in code: built, 322 of 323 tests pass. The header
changes rebuilt the shared test objects without a clean build, the first
use of K336.

#### K341. Q3 (review C1): HCI constants in one place (2026-12-27, Compiled and tested on simulated devices)
As D191. New `hci_codes.h`: the values `ng_hci.h` lacks (K340), each with
its section; the nine error codes are now defined once, not in
`classic.c`, `le_impl.h` and `hci.c` (`ERR_DISALLOWED` and
`ERR_USER_ENDED` had been in two each). `classic.c` builds its `OP_` and
`EV_` names from `ng_hci.h`'s names (through `LINK()` and `BASEBAND()`)
or `hci_codes.h`'s, and includes `<bluetooth.h>`; its own numbers are
gone. `hci.c`'s LE resolving-list OCFs stay there, being defined once and
not in `ng_hci.h`. The kernel header is unchanged. `classic_test.c` keeps
its own copies, now with a comment why. Proof of no change: the
disassembly with relocations (`objdump -dr`) of `classic`, `hci`, `le`,
`le_conn`, `le_pair`, `le_hid` and `le_browse` is identical before and
after; with `ERR_EXISTS` made 0x0c on purpose, `classic`'s differed, so
the comparison would catch a wrong value. 322 of 323, plain and under
ASan and UBSan, no report. No laptop step: the compiled code is the same.

#### K342. Q4 (review C2): one clock module (2026-12-27, Tested on simulated devices)
As D193. New `clock.c` and `clock.h`: `clock_ms()` and `clock_s()`, each
read from `CLOCK_MONOTONIC`, with the hooks `clock_ms_fn` and
`clock_s_fn` under `CLOCK_TESTING`. Removed: `hci.c`'s `mono_ms()` and
`hci_clock`, `classic.c`'s `now_ms()`, `att.c`'s `att_now()` and
`att_clock`, `le_pairing.c`'s `le_pairing_now()` and `le_pairing_clock`,
`daemon.c`'s `real_clock()`, `real_ms()`, `daemon_clock` and `daemon_ms`;
`le_conn.c` and `le_pair.c` call `clock_s()`, and the daemon's `NOW_MS()`
is `clock_ms()` as `int64_t`. The tests set the two new hooks in place of
the five (13 lines; `daemon_test`'s `fms` now returns `uint64_t`), and a
new `clock_test` checks the real readings agree with each other and with
`CLOCK_MONOTONIC`, and that each hook works alone. Two deliberate faults
in `clock.c` (seconds one late, the milliseconds hook ignored) were each
caught by its case. 324 of 325, plain and under ASan and UBSan, no
report. `btctl` keeps its own clock (D193). Laptop check after Q6.

#### K343. Q5 (review C3): table dispatch in `client.c` (2026-12-27, Tested on simulated devices)
As D193. `struct op` gains a handler (`op_fn *run`) and, for `op_device()`
and `op_gatt()`, a kind; the 17 entries name them with designated
initializers, which `-Wmissing-field-initializers` accepts where it
refused positional ones. `request()` calls `op->run(..., op->kind)` in
place of the chain of 17 `strcmp`s, and "hello first" compares the
handler with `op_hello`. `watch` and `scan`, written inline before, are
now `op_watch()` and `op_scan()`; `cancel`, the old fall-through, is
named. Every handler takes the kind, unused ones marked `__unused`.
Deliberate faults: `forget` with `R_CONNECT` and "hello first" not
checked were each caught by a `client_test` case; `scan` given
`op_watch` did not build (`op_scan` unused). 324 of 325, plain and under
ASan and UBSan, no report. Laptop check after Q6.

#### K344. Q6 (review C4): a shared protocol header for `btctl` and the daemon (2026-12-27, Tested on simulated devices)
As D193. New `bluetoothd/client_proto.h`: the socket path, the version,
the largest request (8192) and reply or event (32768), the 17 request
names, the five events, the two question kinds, five reply words and two
values (`classic`, `service`) that `btctl` compares against. `client.h`
includes it in place of its own four limits; `client.c` uses it in
`ops[]`, the events, the questions, `error_word()` and `gatt_word()`
(`no-device` and the rest each appear in both), every `ok`, the transport
and the GATT type; `btctl.c` drops its `PATH`, `VERSION` and `IN_MAX`
(32768, the same as `CLIENT_OUT_MAX`) and uses the header for its
requests and comparisons, through `-I${.CURDIR:H}/bluetoothd` in its
Makefile. Key names stay as text. Proof of no change: the disassembly
with relocations of `client.pieo` and of `btctl.pieo` (the latter built
from the old sources for the comparison) is identical before and after;
the strings section itself was not compared. 324 of 325 plain and under
ASan and UBSan, no report; `btctl`'s own tests 5 of 5. Laptop check
next.

#### K345. Q4, Q5 and Q6 on the laptop (2026-12-27, Tested)
As D193, one check for the three; each root step asked first: `bth`
stopped, `install-bth.sh` (`bluetoothd` SHA-256 begins
`bad1971a0d278420`, as built; `btctl` `eee334851d5be387`, byte for byte
the one installed at F6b2a, as Q6 changed nothing compiled), `service
bluetooth restart ubt0` (failed once, then worked, as K286; the kernel's
`HCI_Reset` timeout and the usual `could not forward` lines with it),
`bth` started at 22:27:10, its start as before. The mouse was usable 761
ms after its link came up, the K580 1026 ms, its `state=5` line as K316;
the owner found both working. As the owner's user: `btctl devices` listed
the three devices, the speaker marked `classic`; `btctl scan 5` printed
seven lines; `btctl gatt list` on the K580 gave its layout, 45 lines,
from GAP onwards.

#### K346. Review C6: the test Makefile tidied (2026-12-27, Tested on simulated devices)
A small fix (D179), agreed in the session. `tests/Makefile`:
`classic_test` and `stack_test`, which need no OpenSSL, moved out of the
`.if ${MK_OPENSSL} != "no"` block; `LIBADD.le_pairing_test` put beside
its test; a comment at the top says why the flags are per file (one
object per source, so all its programs share them). `-DATT_TESTING` and
`-DLE_PAIRING_TESTING` dropped: nothing reads them since Q4 removed
their hooks, and the first was set inside the OpenSSL block though
`gatt_test` and `hogp_test` use `att.c` outside it. Built from clean:
324 of 325, plain and under ASan and UBSan, no report. Built
`WITHOUT_OPENSSL`: 12 programs, now with `classic_test` and
`stack_test` (10 before the change), 235 of 235 pass.

#### K347. Kernel review fixes and the quieter `state=5` message (2026-12-27, Compiled)
A small fix (D179), agreed in the session after a read-only review of the
kernel changes, with D195. `ng_hci_ulpi.c`: `ng_hci_le_cancel()` and
`ng_hci_le_initiate()` log an alert when no mbuf can be had for LE Create
Connection Cancel, a deferred LE Create Connection or the background one,
saying what then waits; nothing else changes. `ng_hci_evnt.c`:
`le_con_done()` moved above its two callers, its forward declaration
removed, and a comment's "hcsecd" made "bluetoothd". The raw socket's
`SET_LE_EXTENDED` comment says that `bluetoothd` reads the value back
after every set; the ioctl still is not answered, since answering it needs
a node reply and a new helper, an interface change gaining nothing today.
`ng_btsocket_l2cap.c`: data on a channel waiting for encryption
(`W4_ENC_CHANGE`) is still dropped, now logged at the info level as "Data
before encryption dropped", hidden by default; other states keep the
error. Built with `tools/build-modules.sh` against `../freebsd-src-15.1`,
0 warnings. The disassembly of `ng_hci_evnt.o` and `ng_hci_cmds.o` is
identical before and after (the object rebuilt after the edit);
`ng_hci_ulpi.o` differs, as the new log lines must. The new strings are in
`ng_hci.ko` (3) and `ng_btsocket.ko` (1). Found while planning, not
changed: stock `ng_btsocket_hci_raw_send_sync_ngmsg()` sets EINVAL for a
reply that does not match and then returns 0, so a GET ioctl can report
success with the caller's buffer unchanged. The out-of-memory lines are
checked by reading only. Next, the boot test of docs/testing.md section 6:
`ng_hci.ko` and `ng_btsocket.ko` replaced in `/boot/kernel.btupdate`,
the old ones kept beside them, then a restart into `kernel.btupdate`.

#### K348. K347's modules booted on the laptop (2026-12-27, Tested)
The boot test of docs/testing.md section 6 for K347. `ng_hci.ko` and
`ng_btsocket.ko` were put in `/boot/kernel.btupdate` at 23:01, the old
ones kept as `.prev`, and the laptop restarted into `kernel.btupdate` at
23:02. The loaded modules are byte for byte the ones built (SHA-256
`ng_hci.ko` begins `4b65af04e9235cea`, `ng_btsocket.ko` `8bc85960ee5fbd38`).
`bth` started `bluetoothd` on `ubt0` by itself at boot, with `hcsecd`
and `bthidd` not running, so step 5 was not needed. The mouse was usable
781 ms after its link came up, the K580 1023 ms after a key press woke
it; the owner found typing and the mouse working. No panic and no new
kernel errors. The K580's `state=5` error line did not appear this boot
(the last in `/var/log/messages` was at 22:28, before the restart), and
neither did the new "Data before encryption dropped" line, which is
hidden at the default `debug_level` of 3 (`NG_BTSOCKET_INFO_LEVEL` is 4,
`ng_btsocket.h`). Whether a packet was dropped on this connection was
therefore not seen; the line itself was not checked at level 4. The
out-of-memory alerts in `ng_hci_ulpi.c` remain checked by reading only.
The speaker was not tried.

Then, asked first, `net.bluetooth.l2cap.sockets.seq.debug_level` was
raised to 4 as root and the owner turned the K580 off and on. Its channel
was closed and opened again (L2CA_Connect response, result 0), and the
data that followed arrived on the connected channel, so nothing was
dropped and "Data before encryption dropped" did not appear; the race
behind K316's line did not happen on this connection. The K580 typed
again. The level was set back to 3. The new line is still not seen.

#### K349. S1: the battery and Service Changed after ready (2026-12-27, Tested on simulated devices)
Task S1 (D198, D199). `hogp.c`: `start_notifications()` subscribes the
Input Reports first, counted in `pending` as before, then calls
`gatt_watch_changed()` and `start_battery()`, which are no longer
counted: the Battery Level read and both CCC writes end in their own
callbacks (`on_late_done()`, and `on_bat_read()` without `done()`), which
never touch the count, since they may end after `ready`, even after
`rediscover()`. A battery value is still passed on. Before, a failure to
queue the battery read set `GATT_ERR_CLOSED`; now it is ignored, as a
failed battery or Service Changed subscription already was. Changed from
the plan as first written: the Service Changed watch cannot be both
registered before and queued after the Input Reports, since one call does
both; called right after them, it is still registered before any answer
can arrive, since sending delivers nothing. docs/tasks.md corrected.
`hogp_free()` is called only just before `gatt_free()`, which calls back
nobody, so a late end cannot reach a freed `hogp`. Tests: `hogp_test`
records the answered requests and battery values at the first `ready`:
`cache_used` 4 of its 7 requests (the Input Reports), `cache_hash` 5 of
8, `battery_read` no battery value yet; the new `late_after_rediscover`
sends a Service Changed indication from the simulated device just after
`ready`, while the three procedures wait, and checks that discovery runs
again to one more `ready`, without error, with 4 usable Input Reports,
the battery read and a report passed on. `le_test:hid_drops` dropped the
link after every request of a full setup, expecting only DISCONNECTED;
now it finds the answers until HID_SERVICE (the full count less 3) and
drops after each of those. Built with `WARNS=6` from clean, no warnings:
`kyua test` 325 of 326, `sandbox_test:drop` skipped (needs root); the
same under ASan and UBSan as K161, no sanitizer report. Three deliberate
faults, one at a time, each caught: a late battery read calling `done()`
(`late_after_rediscover`), the Service Changed write counted again
(`cache_used`, `cache_hash`, `late_after_rediscover`), the battery read
counted again (`battery_read`, `cache_used`). Found while doing so: a
rebuild within the same second as an edit was not made, since `make`
compares times to the second, so each fault was built after removing the
objects. `bluetoothd` built with settings.md's command, no warnings:
SHA-256 begins `74a3fc0ab54e1057`. Not run on the laptop yet.

#### K350. S1 on the laptop: the plan (2026-12-27, Plan)
Written down, committed and pushed before anything starts. The laptop is
on `kernel.btupdate` with the mouse and K580 connected; K348's times, from
that boot, are the comparison (mouse 473 ms, K580 653 ms to read the HID
services). Each root step asked first. (0) As root, `tools/install-bth.sh`
(only `bluetoothd` changes, from `bad1971a0d278420` to `74a3fc0ab54e1057`,
the old one kept in `/var/backups/bth/`), then `service bth restart`; both
devices reconnect. (1) The owner turns each device off and on, a few times
each; the "usable ... HID services read in" lines are read from
`/var/log/messages`. (2) `btctl devices` shows the K580's battery; typing
and the mouse work. To go back: `/var/backups/bth/bluetoothd` reinstalled,
then `service bth restart`.

#### K351. S1 on the laptop: the result (2026-12-27, Tested)
As K350. Asked first, as root: `tools/install-bth.sh` replaced only
`bluetoothd` (`bad1971a0d278420` with `74a3fc0ab54e1057`, the old one in
`/var/backups/bth/`), then `service bth restart` at 23:36:19. Both
devices came back over links that stayed up ("encrypted in 0 ms"; mouse
159 ms, K580 463 ms), not comparable with a reconnect. Then the owner
turned each device off and on. "HID services read in": the mouse 359,
359 and 412 ms (K348: 473 ms), usable 664 to 763 ms after its link came
up; the K580 514, 494, 494 and 495 ms (K348: 653 ms), usable 863 to
924 ms (K348: 1023 ms). Encryption took 305 to 429 ms, as before. The
saving, about 60 to 115 ms for the mouse and 140 to 160 ms for the K580,
is about three round trips at the 30 to 50 ms interval. K348's times are
one reconnect each, so the comparison is rough. `btctl devices` showed
the K580's battery (90 %); the owner found typing and the mouse working.
No warnings from `bluetoothd`.

#### K353. F6b2b: `gatt-watch`, `value` and `gatt-ended` (2026-12-28, Tested on simulated devices)
Task F6b2b (D201, D202), on K352's rules. **Engine** (`le_browse.c`,
`le.h`, `le_impl.h`): `le_gatt_watch()` with 16 slots for each link
(`LE_WATCHES_MAX`); the checks of `gatt-read`, then a characteristic with
Notify or Indicate and a CCC among its descriptors, else EPERM; Notify
when it has both. One `gatt_subscribe()` for each handle; the request
ends when the CCC write is answered (an ATT error as EIO with its
code), or at once if the handle is watched already; up to 4 requests
share a waiting write. Off: `gatt_unsubscribe()`, waiting requests end
with ECANCELED, and the slot stays taken until the write's answer comes,
since gatt.c keeps the write's callback apart from the subscription and
still calls it. A write refused, inside the call or later, lets the slot
go with `gatt_forget()`. A `gatt_subscribe()` that sends nothing gives
ENOTCONN when the channel has gone (EPIPE), else EBUSY or ENOMEM.
`ENGINE_GATT_NOTIFY` (handle in `code`, value in `report`) is droppable
in `le_queue()`. When the link goes, waiting requests end with ENOTCONN.
**Daemon** (`daemon_gatt.c`): watchers counted per device and handle (16
handles, `DAEMON_WATCHES_MAX`); `DAEMON_VALUE` only for a counted
handle; `gatt_watches_end()` from `link_down()` and from the detach in
`daemon_attach.c`, with one `DAEMON_GATT_ENDED` if any watch was
counted; answers still to come for that device then leave the counts
alone. `daemon_cancel()` marks a waiting on, which is not replied to and
is taken back when its answer comes. **Changed from the plan, for the
owner's agreement:** the plan asked the engine only when a count went
from 0 to 1; each on is passed to the engine instead, so that every
client's `generation` and handle are checked: a second client with an
old `generation` gets `stale` rather than riding on the first. It costs
no write: the engine answers at once for a handle it watches. Off is
passed on only by the last watcher. **Clients** (`client.c`,
`client_proto.h`, `client.h`): `gatt-watch` (Control), up to 16 watches
and waiting ons for each client (`CLIENT_WATCHES_MAX`, `limit`); `busy`
while a request on the same handle waits; on for a watched handle or off
for one not watched is `ok` at once; values only to watchers, counted
and droppable; `gatt-ended` to each client that watched the device,
never dropped, which also ends its watches; a client that goes ends its
watches and has its waiting ons taken back. `gatt-watch` in `features`.
**btctl:** `btctl gatt watch DEVICE HANDLE [-t seconds]`, printing
`watching`, then `0xHHHH: ` and each value as `gatt read` prints one
(now one function for both); it ends after `-t` (1 to 86400 s) or ^C
with an off, or on `gatt-ended` with a message and exit status 1.
client.md sections 5, 7, 8 and 9 to match. **Tests:** `le_test`
`gatt_watch` (Notify 01 00, Indicate 02 00, both chosen as Notify,
values passed on, an empty one, an indication confirmed, a repeated on
with nothing sent, every refusal and that nothing was written, a refused
CCC write twice, off and 00 00, off again, two requests sharing one
write, off while the write waits and 00 00 in the end, the slot used
again, the link dropping), `gatt_watch_slots` (16 slots, EBUSY for a
17th and for a fifth waiting request, a slot freed by off) and
`gatt_watch_hogp` (the simulated mouse's Battery Level, which HOGP
watches: nothing written for the watch, its value to both, and HOGP's
notifications kept after the watch's off); `daemon_test` `gatt_watch`
(two ons both passed to the engine, the last off only passed on, ENOENT
and ESTALE taken back, the engine's EBUSY, 16 handles, a client gone
before the answer, the link going with an on waiting, a device without
and with a record, the adapter going); `client_test` `gatt_watch`
(`features`, View refused, bad keys, client.md test 10's two clients,
`busy`, values only to watchers and an empty one, device-error with its
code, a client gone before its answer, `limit` from the client and from
the daemon's 16 handles, a client's watches ended when it goes,
`gatt-ended`) and `gatt_values_lost` (2000 values to a client that does
not read: some read, the rest counted in `lost`). Built with `WARNS=6`,
no warnings: `kyua test` 331 of 332, `sandbox_test:drop` skipped (needs
root), btctl's 5 of 5; the same under ASan and UBSan as K161, no
sanitizer report. Five deliberate faults, one at a time, each built
from removed objects and each caught: an on answered before its write
(`le_test:gatt_watch`), Indicate chosen over Notify (the same), a failed
on not taken back (`daemon_test:gatt_watch`), values to every client
and a client's watches kept after it goes (`client_test:gatt_watch`).
Built with settings.md's commands, no warnings: `bluetoothd` SHA-256
begins `e0fafd7ef74bdbc9`, `btctl` `8e1d1cb4d20d5f48`. Not run on the
laptop yet. Watches across a layout change are F6b2c's.

#### K354. F6b2b on the laptop: the plan (2026-12-28, Plan)
Written down, committed and pushed before anything starts. Each root step
asked first; lengths chosen just before each step. (0) As root,
`tools/install-bth.sh` (`bluetoothd` from `74a3fc0ab54e1057` to
`e0fafd7ef74bdbc9`, `btctl` from `eee334851d5be387` to
`8e1d1cb4d20d5f48`, the old ones kept in `/var/backups/bth/`), then
`service bth restart`; the mouse and K580 reconnect. (1) `btctl gatt list`
of the K580 for its Battery Level and a handle in its HID Service; `btctl
gatt watch` of the Battery Level prints `watching`, and a value if the
level changes meanwhile; after its end, `btctl devices` still shows the
battery, and typing works. (2) A watch on the HID handle is refused with
`not-allowed`. (3) The phone with nRF Connect, as F6b1's steps: a
characteristic that notifies and one that indicates, each watched, the
owner sending values from the phone. (4) Watching one, the phone's
Bluetooth turned off: `btctl` says the link ended. To go back: the copies
in `/var/backups/bth/` reinstalled, then `service bth restart`.

#### K355. F6b2b on the laptop: steps 0 to 2, the phone's deferred (2026-12-28, Tested)
As K354. Asked first, as root: `tools/install-bth.sh` replaced
`bluetoothd` (`74a3fc0ab54e1057` with `e0fafd7ef74bdbc9`) and `btctl`
(`eee334851d5be387` with `8e1d1cb4d20d5f48`), the old ones in
`/var/backups/bth/`, then `service bth restart` at 00:08:40; the mouse and
K580 back at once over links that stayed up. (1) The K580's layout listed;
`btctl gatt watch` of its Battery Level (0x001D) for 5 s printed
`watching` and ended with exit status 0; no value, the level staying at
90 %; afterwards `btctl devices` still showed the battery, so HOGP's
subscription was kept, and the owner found typing working. (2) A watch on
an Input Report (0x002A) refused with `not-allowed`. (3) The phone in nRF
Connect, found by name once the owner had its advertising carry the name;
the first `connect` was followed by `not-connected` for `gatt list`, with
nothing logged, the second worked. Its server had a notify value (0x0090,
CCC 0x0091) and an indicate value (0x0096, CCC 0x0097). Both watched:
`watching` for each, and reading the CCCs back from the phone gave
`01 00` and `02 00`, so both writes reached its server, and the watches
ended after `-t` with exit status 0. No value arrived. The owner sent
010203 from nRF Connect, but reading 0x0090 still gave its old `1e 00`,
and whether the phone sent anything was not seen: nRF Connect's way of
sending is still to be worked out. Steps 3's values and (4) are deferred,
by the owner. The phone disconnected with `btctl disconnect`. No warning
from `bluetoothd`. The new programs stay installed.

#### K357. F7: the manual pages (2026-12-28, Checked)
Task F7 (D204, D205). settings.md has a section "Watching a value" for
`btctl gatt watch`, and its first lines say the pages carry its
instructions. `btctl/btctl.1` (400 lines): the 18 commands of `usage()`
in SYNOPSIS; DESCRIPTION with the levels of client.md 3 (View: `devices`,
`watch`, `adapters`) and how a device is named; each command in a
subsection as settings.md orders them, in its words; FILES the socket;
EXIT STATUS 0, 1, and 2 for bad arguments, 1 also when `gatt watch` ends
with the link; EXAMPLES from settings.md. `bluetoothd/bluetoothd.8` (228
lines): `bluetoothd [-d] adapter`; one adapter, LE and Classic, the
adapter of `rc.d/bluetooth`, the 5-second check, one stack at a time;
`-d` (LOG_PERROR); starting with `rc.d/bth`, its four `rc.conf`
settings and settings.md's commands to switch stacks; Security, from
`bluetoothd.c`, `sandbox.h` and `priv.h`: root first, then `_bluetooth`
in capability mode, `bluetoothd.casper` keeping root and checking every
request, `bluetoothd` ending when it ends; the levels; the HID Service
closed; the store owned by `_bluetooth`, 0700 and 0600 (store.md), not
"root only" as the plan's text had it; SIGNALS TERM and INT; FILES;
EXIT STATUS; CAVEATS, ROADMAP.md's early-boot limit and the `bthid`
module's place. Layout as base's `hccontrol.8`. Found, and written as
the code does it rather than changed: `btctl` reads a handle with
`strtoul()` base 0, so `0030` is octal (24), not 0x30; the page says so.
Also seen: `bluetoothd.c`'s first comment still says the socket is open
to root only, which the levels (E5) changed. `MAN=` set in both
Makefiles, which now build `btctl.1.gz` and `bluetoothd.8.gz`;
`tools/install-bth.sh` installs the pages from the source in
`${PREFIX}/share/man/man1` and `man8`, mode 444, keeping any it
replaces. Checks: `mandoc -Tlint` gives only "referenced manual not
found" for `btctl(1)` and `bluetoothd(8)`, not installed yet; nothing at
`-Wwarning`. A script, not kept, compared the rendered SYNOPSIS of
`btctl.1` with `usage()`, all 18 the same but for `on | off` spaced as
mdoc does, `bluetoothd.8`'s with `usage()` and `getopt()` ("d"), and
each `btctl` command settings.md shows with the page: none missing.
`install-bth.sh -n` lists the two pages. Both programs built again,
unchanged: `bluetoothd` `e0fafd7ef74bdbc9`, `btctl` `8e1d1cb4d20d5f48`.
Not yet read by the owner, nor installed.

#### K358. F7 on the laptop: the pages installed (2026-12-28, Tested)
Asked first, as root: `tools/install-bth.sh` installed only
`/usr/local/share/man/man1/btctl.1` (`6f6c22a18f4e320c`) and
`/usr/local/share/man/man8/bluetoothd.8` (`67e61722ec203784`), mode 444;
the programs, `bth` and `bthid.ko` were already installed and left
alone. `man -w` finds both; `man btctl` and `man bluetoothd` show them.
`mandoc -Tlint` still says "referenced manual not found" for each other's
page: it looks in the manual database, which `makewhatis` has not yet
rebuilt (the weekly periodic run does, or `makewhatis /usr/local/share/man`
as root); not run, as it was not part of the step. The owner's reading of
the pages is still to come.

#### K359. Sandbox review, and items 1 to 3 as a small fix (2026-12-28)

A read-only security review of the sandbox code (`sandbox.c`, `priv.c`,
`bluetoothd.c`'s start, `log.c`), at the owner's request. No way out of
the sandbox was found. Seven findings, all low or for information:

1. `caph_enter()` reports success on a kernel without capability mode
   (`capsicum_helpers.h`), so `bluetoothd` could run unsandboxed unawares.
   Not so on GENERIC, which has both Capsicum options.
2. A `_bluetooth` of uid or gid 0 would have left it root.
3. Descriptors inherited from whoever started it went into the sandbox
   with every right.
4. No resource limits: in capability mode it can still fork, and fill
   `/var` through the store.
5. The store directory's mode is not checked, only its owner (each file
   is checked on loading).
6. The adapter name is only checked for length before it goes into a
   settings path; only root starts `bluetoothd`.
7. Not linked with `-z now` (partial RELRO), as FreeBSD's default.

The running daemon's descriptors, listed as root with `procstat -f -C`
(the owner agreed): every descriptor limited except the two Casper
channels and the kqueues it made inside; nothing inherited under
`rc.d/bth`, so item 3 did not happen in practice; the two Casper
processes held only `/dev/null`, their process descriptor and channel
(and `system.syslog` its log socket). The adapter's directory has
`CAP_MKDIRAT`, inherited from the store, which it does not need.

The owner agreed items 1 to 3 as a small fix: `sandbox_enter()` calls
`cap_enter()` and checks `cap_getmode()`; `sandbox_drop()` refuses uid or
gid 0 with EINVAL before changing anything; `main()` starts with
`closefrom(3)`. New test `sandbox_test:drop_zero`. `kyua test` 332 of
333, `sandbox_test:drop` skipped (needs root); under ASan and UBSan the
same, no reports. A deliberate fault (the uid and gid check removed) was
caught by `drop_zero`. Restoring it first gave a stale pass of the fault:
the object is `sandbox.pieo`, not `sandbox.o`, and the restore fell in the
same second (K356); rebuilt and rerun after removing the right object.
Items 1 and 3 are not tested by the suite: 1 needs a kernel without
capability mode, 3 is checked on the laptop. `bluetoothd` built,
`821fdf96dac8fd9c`, not yet installed.

#### K360. The sandbox fix on the laptop (2026-12-28)

With the owner's agreement, as root: `sandbox_test:drop` passed (uid and
gid 27, one group, no way back to root), the first run as root since
early on. `install-bth.sh` replaced only `bluetoothd` (`821fdf96dac8fd9c`);
`service bth restart` at 09:11:21. It started without complaint, so
`cap_getmode()` found capability mode. `procstat -f -C` on the new daemon
showed the same descriptors and rights as K359, nothing inherited, and
the two Casper processes unchanged. The mouse was usable 212 ms after its
link came up, the K580 980 ms after its own; the owner found both working.

#### K361. Review of the code that takes outside input; items 2 and 3 as small fixes (2026-12-28)

A read-only review, at the owner's request, of what reads from the radio
(`hci.c`, `le.c`, `ad.c`, `classic.c`, `att.c`, `gatt.c`, `hogp.c`,
`le_pairing.c`, `le_pair.c`, `hid_abilities.c`, `hid_release.c`), from
local users (`client.c`) and from disk (`device_store.c`, the settings
file). No memory-safety fault was found: every parser checks the whole
layout before reading, discovery always moves forward, pairing checks
the peer's public key, refuses a reflected key or confirm and the debug
key, compares in constant time and asks for 16-byte keys, and pairing a
remote device starts is refused in both engines. Seven findings:

1. Classic pairing says DisplayYesNo but never shows the Numeric_Value,
   which Core Vol 4 Part E 7.7.42 says such a host "shall display"; with
   a peer that requires MITM protection and has a display, Vol 3 Part C
   Table 5.7 gives Numeric Comparison with both confirming and an
   authenticated key, saved as authenticated (`daemon_pair.c`). Medium.
2. A pairing that gives a paired device's identity address took over
   that record and replaced its keys, whatever their strength. Low to
   medium: the user has to pair with the other device first.
3. Replies to a client that does not read were queued without limit (only
   events were limited): any local user could grow `bluetoothd`'s memory.
4. A peer may repeat the ATT MTU exchange, also to a smaller MTU;
   `gatt.c`'s comment says it only grows. No overflow: buffers are full
   size.
5. Classic links do not check the encryption key size (KNOB); nothing
   uses Classic data yet.
6. Legacy LE pairing is accepted without Secure Connections (by design,
   for older devices).
7. Read By UUID does not check that the first pair's handle is in range.

The owner agreed items 2 and 3 as small fixes, then item 1 to be
planned.

Item 3: replies waiting for one client are limited to 256 KiB
(`CLIENT_REPLIES_BYTES_MAX`); past that the client is closed and the log
says so. client.md section 9 has the limit. Test
`client_test:replies_unread`: a View client with a small buffer sends
`devices` without reading; it is closed well before its 20000 requests,
and another client is still answered.

Item 2: `save_paired()` refuses with EAUTH ("rejected") a pairing that
would replace a paired record's key by a weaker one: none, or
unauthenticated for authenticated, or without Secure Connections for
with; the log says to forget the device first. An equal or stronger key
still replaces it, as after a reset, with a notice in the log. Test
`daemon_test:pairing_identity`.

`kyua test` 334 of 335, `sandbox_test:drop` skipped (needs root); under
ASan and UBSan the same, no reports. Three deliberate faults, each
caught: no reply limit (`replies_unread`); no strength check, and the
Secure Connections part removed (`pairing_identity`, at the reply and the
kept key). Objects removed before each build (K356). Faults were applied
with paths written out: a removal through shell variables was refused by
a safety check and not run. `bluetoothd` built, `f0fc206ca7ccf143`, not yet installed.

#### K362. K361's fixes on the laptop (2026-12-28)

With the owner's agreement, as root: `install-bth.sh` replaced only
`bluetoothd` (`f0fc206ca7ccf143`, the old one kept in `/var/backups/bth`);
`service bth restart` at 09:32:21, started without warnings. The owner
found the mouse and the K580 both working. Neither new limit was met in
use: no client was closed, and no pairing was made.

#### K363. The keyboard code in settings.md and btctl(1) (2026-12-28)

The owner asked how a keyboard's code appears and whether the manual
pages say so: they did not, since settings.md did not. As a small fix,
agreed: a paragraph in settings.md's pairing section and the same in
`btctl.1` under `pair`: `btctl` prints "Type 042917 on the device, then
Enter.", the code is new for each pairing, a program that cannot show a
code is warned when a keyboard pairs without one, and a Classic keyboard
using Secure Simple Pairing cannot be paired yet (G2b2c). Checked against
`btctl.c` (the message, and that `btctl` always sets `can-show`) and
`le_pair.c`. `mandoc -Tlint -Wwarning` quiet. The installed page is
replaced at the next `install-bth.sh`.

#### K365. G2b2c written and tested (2026-12-28, Tested with the simulated adapter; Read)

As planned in docs/tasks.md (D208, D209, D210), with K364's reading.
`classic.c`: listens for the IO Capability Response and keeps it for our
pairing (`on_io_resp`). A User Confirmation Request from a device that
is DisplayYesNo and sets a MITM bit (0x01, 0x03, 0x05; reserved values
not) becomes ENGINE_QUESTION ENGINE_Q_COMPARE with the number, answered
by `classic_answer()`; a number above 999999 is declined, EAUTH. Any other
stays the agreement. The IO Capability Reply is DisplayYesNo only if the
client can show a code, otherwise NoInputNoOutput; `classic_pair()` takes
`can_show`. A User Passkey Notification in our pairing becomes the
show-code question (D210); out of range, from another device or outside
a pairing, it is ignored. `le_impl.h`: the event mask gains bit 58 (User
Passkey Notification), which it lacked; the IO Capability Response,
bit 49, was in it. Daemon: `daemon_compare()`. `client.c`: the question
goes out as `compare`, code as six digits; `answer` takes exactly one of
`code` and `accept`, and `accept` false refuses a comparison or a PIN.
`btctl`: "Does the device show 042917? Type y if it does, n if not:",
only `y` or `yes` a yes; `-y` does not answer it. settings.md,
`btctl.1` and client.md say so; "A Classic keyboard ... cannot be
paired yet" (K363) replaced.

Tests: `classic_test` `pair_compare`, `pair_compare_not` (seven cases
and another device's response), `pair_compare_range`,
`pair_passkey_note`; `daemon_test:classic_compare`;
`client_test:pair_compare`; `le_test:start_masks` checks the new mask,
`0x243f5fffffffffff`. 340 of 341 pass, plain and under ASan and UBSan,
with no report; `sandbox_test:drop` skipped, as it needs root. `btctl`'s
5 pass. Faults, one at a time, each caught: never comparing
(`pair_compare`); `can_show` ignored, and the MITM bit not checked
(`pair_compare_not`); a notification from any device
(`pair_passkey_note`); compare sent as show-code
(`client_test:pair_compare`); bit 58 left out (`le_test:start_masks`).
The first run of `le_test` after the mask change failed on that check,
which an earlier search had missed; its value and comment were
corrected. `btctl`'s question is only read: its tests cover matching
only. Built: `bluetoothd` `d05f43fe4b1930f6`, `btctl` `4c978676b477b465`;
not installed.

#### K366. G2b2c on the laptop (2026-12-28, Tested on the laptop)

`bluetoothd` `d05f43fe4b1930f6`, `btctl` `4c978676b477b465` and `btctl.1`
installed with `install-bth.sh`, the old ones in `/var/backups/bth/`; `bth`
restarted at 09:57:11 with no warning, the new event mask taken (the
adapter set-up went through). Mouse usable in 332 ms, K580 in 879 ms;
the owner confirmed both work.

The phone (Android), paired over Classic from `btctl pair`, run by the
owner. First attempt: the comparison was asked (`Does the device show
...?`), so the adapter gave the phone's IO Capability Response,
DisplayYesNo with a MITM bit; the owner saw only an approval request on
the phone, answered `n`, and `btctl` ended `timed-out`; the log has
`classic: pairing failed (status 0x5)`. Most likely the answer came after
the 25 seconds, and the phone's number was missed or late: on the second
attempt it was shown. The question was also easy to miss, since `btctl
pair` by name goes on listing the scan's devices while it asks. Second
attempt, by ID after a scan with its output discarded: the phone and
`btctl` showed the same number, the owner said yes on both, and the
phone was saved. Read from the store as root, the flags only: the
phone's link key `authenticated yes sc no` (type 0x05), the speaker's
`authenticated no sc no`. Not 0x08 because Secure Connections host
support is not turned on in the adapter (K276), a separate gap. The
phone reconnected by itself, was given its key and encrypted. The paired
record took a new ID, not the one the scan gave. The phone was then
forgotten (`btctl forget`, exit 0) and removed on the phone; the speaker,
turned on, reconnected, was given its key and encrypted. No warning in
the log throughout. The Classic keyboard code is tested only with the
simulated adapter.

#### K367. `btctl pair` by name: only the device asked for shown (2026-12-28, Tested; Read)

From K366: `btctl pair "name"` printed every device its scan found, and
went on printing them while it asked a question, so the question
scrolled away. A small fix as D179, agreed in the session. New
`match_shown()` in `match.c`: in a scan every device is shown; while
pairing by name only one with that exact name, and none once the
pairing has begun. `pair_by_scan()` sets the name and, before
`pair_id()`, the pairing; the scan itself runs as before (D129), the
other devices still collected for the "more than one device" list.
`bluetoothd` and the protocol unchanged. Test `match_test:shown`; 6 of 6
pass, plain and under ASan and UBSan. Fault, the pairing ignored: caught.
Restoring it, the test program was not relinked, being linked in the
same second (K356 at the link step); removed and rebuilt, all pass.
Laptop, the built `btctl` run from the build directory, not installed:
`pair "no such device" -t 5` printed two lines, against eight from the
installed one. The question staying the last line is only read: it needs
a real pairing. Built: `btctl` `6341a714fb925e28`; installed with
`install-bth.sh`, the old one in `/var/backups/bth/`, and the same check
with the installed `btctl` printed two lines.

#### K368. Phase 2b's checklist read against the log (2026-12-28, Read)

At the owner's request, each open box of docs/checklists.md's Phase 2b
was read against docs/log.md. Ticked, with the evidence beside each:
a mouse and a keyboard at once (K160, K198, K348; the mouse's own sleep
shown only before the keyboard came, K146); a keyboard paired with a
code (K160); a non-HID device read with `btctl` (K315, D175); `service
bth` start, stop and boot (K183, K242, D136); a keyboard at the login
prompt (K242); the refusal beside base (K194 on the laptop with
`hcsecd`; `bthidd` by `stack_test` only); killing `bluetoothd` (K182);
use on more than one day (K198). The note that Classic devices do not
work with the test kernel until Phase 3 corrected (D160). Still open:
the mouse smooth while another device is slow; a USB adapter pulled out
(a second adapter); the reconnect box and client.md tests 8, 10 and 11
(F8); the rest of settings.md run word for word (`btctl(1)` itself done,
D206); removing it all leaving the laptop as it was. Only the documents
changed.

#### K369. F8: the reconnect default and test 8, the code (2026-12-28, Tested with the fake engines)

As planned (D212, D213). `daemon_pair.c` `save_paired()`: a new LE record
starts with `reconnect` 0 and `reconnect_pending` (new in `struct dev`,
memory only); a record already saved keeps its own. `daemon_devices.c`
`hid_ready()`: with services and the flag, `reconnect` 1 saved, the
reconnect list rebuilt, a `device` event; `daemon_device_set()` with a
reconnect value clears the flag. Classic records unchanged. settings.md
and `btctl.1` say the new default; `mandoc -Tlint` quiet.

Tests: `daemon_test:pairing` now off after pairing and on after the HID
set-up; new `daemon_test:reconnect_default` (no HID, a failed set-up,
none at all: off; the user's off kept through a set-up; a restart before
the set-up: off; paired again, its own setting kept).
`client_test:pair_compare` gains compare ignored (`timed-out`) and
cancelled (`cancelled`), and enter-pin cancelled; the `questions` test's
comment says where each case of test 8 is. 341 of 342 pass, plain and
under ASan and UBSan, no report; `sandbox_test:drop` skipped. Faults:
never turned on (`pairing`); the user's choice ignored
(`reconnect_default`); each caught. Built: `bluetoothd`
`93b8e3d44b2b3f2c`; not installed.

#### K370. F8 on the laptop (2026-12-28, Tested on the laptop)

`bluetoothd` `93b8e3d44b2b3f2c` and the new `btctl.1` installed with
`install-bth.sh`, the old ones in `/var/backups/bth/`; `bth` restarted at
11:17:33 with no warning; mouse usable in 122 ms, K580 in 1115 ms; both
kept `reconnect` on, so records already saved were left alone. Test 11:
as root (`doas`, uid 0), `btctl gatt read`, `gatt watch -t 3` and `gatt
write 00` on the K580's Input Report 0x002a (read and notify only) each
answered `not-allowed`, exit 1. Test 10: two `btctl gatt watch -t 8` on
the K580's Battery Level (0x001d) and a `gatt read` meanwhile: the read
gave `5a` (90%), both watches printed `watching` and ended cleanly; no
value, the level not changing; afterwards the battery still shown, no
warning. The reconnect box: `btctl set "KM BT5.0" reconnect off`, `bth`
restarted at 11:19:00: still `(reconnect off)` and not connected; the
owner switched the mouse off and on and clicked for some seconds: the
pointer did not move, nothing logged; the two open links were the K580's
and, most likely, the speaker's. `reconnect on` at 11:20:00: the mouse
back by itself within the second, usable in 672 ms; the owner confirmed
the mouse and keyboard work. Not shown here: the new default itself,
which needs a fresh LE pairing (K369 tests it with the fake engine), and
a non-input LE device staying away.

#### K371. bluetoothd's own log file (2026-12-28, Read; dry run)

At the owner's request, as a small fix (D179): `bluetoothd` gets its own
log, `/var/log/bluetoothd.log`. Read in releng/15.1's `syslog.conf(5)`:
a program specification (`!prog`) applies to the blocks after it, and
`!-prog` excludes one; `include` reads the `.conf` files of a directory,
here `/etc/syslog.d` and `/usr/local/etc/syslog.d` at the end of
`/etc/syslog.conf`. Every matching line logs, so the base file's
`daemon.info /var/log/daemon.log`, before any include, still catches
`bluetoothd`: moving its lines out of `daemon.log` needs `!-bluetoothd`
in `/etc/syslog.conf` itself, which is left to the administrator and
said in settings.md (this corrects what was told to the owner first).
`syslogd.c:312` opens log files `O_WRONLY|O_APPEND`, without creating
them. Following base's `ppp` (`/etc/syslog.d/ppp.conf`,
`/etc/newsyslog.conf.d/ppp.conf`): `bluetoothd.syslog.conf` (`!bluetoothd`,
`*.*`) and `bluetoothd.newsyslog.conf` (644, 5 kept, 1000 KB, `JC`), which
`install-bth.sh` installs into `/usr/local/etc/syslog.d/` and
`/usr/local/etc/newsyslog.conf.d/`, creating the log file if missing and
saying when `service syslogd reload` is needed. `bluetoothd.8` (logging,
FILES) and settings.md (install; remove, now also the manual pages)
updated. `mandoc -Tlint` quiet, `sh -n` passes, the dry run lists the new
steps. Not yet installed. The code went in as `15cae97`, whose log entry
a failed script left out; added in the next commit.

Installed on the laptop, the owner agreeing: `install-bth.sh` put both
files in place (`5a6eb4913d1d6b40`, `621d18eecfd9c661`), created
`/var/log/bluetoothd.log` (root:wheel, 644) and replaced `bluetoothd.8`
(the old page in `/var/backups/bth/`); `service syslogd reload`. A test
line sent with `logger -p daemon.info -t bluetoothd` reached both
`bluetoothd.log` and `daemon.log`; one tagged `otherprog` did not reach
`bluetoothd.log`. `bluetoothd` itself not restarted: its next message
goes to the new file too, by the same rule.

#### K372. btctl: a handle with a leading 0 refused, not read as octal (2026-12-28, Tested with unit tests; tried live)

At the owner's request, as a small fix (D179), one of F7's leftovers
(D206): `btctl gatt read`, `write` and `watch` read the handle with
`strtoul(..., 0)`, so `0030` was octal, 24. Now `match_handle()` in
`btctl/match.c` takes decimal, or hex after `0x`/`0X`, 1 to 0xffff, and
refuses a number with a leading 0 and more digits, saying to write
`0x0030` or leave out the 0s; it also refuses signs and spaces, which
`strtoul` let through. One `parse_handle()` in `btctl.c` replaces the
three copies. settings.md (a sentence under "Reading a device's
services") and `btctl.1` say so. New test `match_test:handles`; `btctl`'s
7 tests pass, plain and under ASan and UBSan; with the leading-0 check
removed `handles` failed, as it should. Live, from the build directory:
`0030` refused with the hint; `0`, `abc`, `70000` refused; `0x0030` and
`48` accepted (the K580 was asleep: `not-connected`). `mandoc -Tlint`
quiet. Built: `btctl` `338cfed1bac88feb`. Installed with `install-bth.sh`,
the owner agreeing, with `btctl.1` (`f4e69aa784bfcba8`); the old ones in
`/var/backups/bth/`; the installed `btctl` refuses `0030` with the hint.

#### K373. Two out-of-date header comments (2026-12-28, Compiled)

At the owner's request, as a small fix, F7's last leftover (D206):
`bluetoothd.c`'s header said it was "for the first working mouse" and
that the client socket is open to root only; it is open to every user,
root and the `bluetooth` group at Control and others at View (client.md
sections 2 and 3, since E5). `btctl.c`'s header, of the same age, lacked
`--pin` and `adapter ssp` and said `pair` takes only an ID. Comments
only: both programs build with no warning; nothing to install.

#### K374. Comments and status lines brought up to date (2026-12-28, Read; compiled)

At the owner's request, a sweep for comments and documents behind the code.
Searched our code (not stock FreeBSD's kernel files, whose `XXX` notes are
upstream's) and every document but docs/log.md and docs/tasks.md for
"not yet", "for now", "first working mouse", "later", phases and tasks
named as future, then read each hit against the code. Changed: README.md's
status ("early development", "nothing is ready to install"); ROADMAP.md's
status ("Phase 1"), Phase 2b step 4 (now done but for F6b2b's phone steps
and F6b2c), Phase 3 step 1 (G2b2c), and the milestone's root-only socket
(opened in E5); client.md's status ("nothing here has been built") and its
section 11 note on passing sockets to `virtual_oss` (dropped, D164);
settings.md's status lines (F1 shown, D136; writing shown, K320);
store.md's (the cache, F4b; Classic link keys, G2b2a); reuse.md's ("a
plan"); testing.md's (latest stage 3 boot K348); casper.md's `sdpd_open`
marked not built; in code, `engine.h`'s list of questions (compare was
missing) and `le.h`'s "first working mouse". Left as accurate: the
Phase 3 notes on `adapter-set default`, `engine.h`'s note that the engines
have no common calls yet, `classic.c`'s "not supported yet" for a User
Passkey Request. Not done: a line-by-line check of every comment against
the code, only those the search found; the checklist box "the documents
describe what was built" stays open. `bluetoothd` builds with no warning.

#### K375. F6b2b on the laptop, the phone's steps: the plan (2026-12-28, Plan)
K355's deferred steps 3 and 4, at the owner's request. Written down,
committed and pushed before anything starts. Nothing is installed and
nothing needs root: the `bluetoothd` and `btctl` installed (K371, K372)
already have F6b2b, and `btctl` is run as the owner, who is in the group
`bluetooth` (Control). Lengths chosen just before each step. (1) The phone
in nRF Connect advertising its name with its GATT server as in K355;
`btctl scan`, `connect`, `gatt list`, the notify and indicate handles
noted. (2) `btctl gatt watch` of the notify value, the owner sending
values from nRF Connect's server; each value seen with its handle.
(3) The same for the indicate value. (4) Client.md test 10 with the
phone: two `btctl gatt watch` of the notify value at once and a third
`btctl` reading it, both watchers printing the same values. (5) Watching
one value, the phone's Bluetooth turned off: `btctl` says the link ended
and exits with status 1; `btctl devices` still shows the mouse and K580.
If the phone does not send (K355), how nRF Connect sends a notification
is worked out with the owner before going on; a fault in our code is
recorded and gets its own task. Nothing to put back afterwards.

#### K376. F6b2b on the laptop: the phone's steps (2026-12-28, Tested)
As K375, as the owner, no root. (1) The phone found by name with `btctl
scan 10`; `connect` worked the first time; `gatt list` gave K355's layout,
AAA1 (notify) at 0x0090 with its CCC at 0x0091, AAA2 (indicate) at 0x0096
with its CCC at 0x0097. (2) Three watches of AAA1, 90 and twice 120 s,
printed `watching` and no value, ending with exit status 0, while the owner
sent values from nRF Connect's server; AAA1's CCC read `01 00` during a
watch and `00 00` after; AAA1 still read `1e 00`. The owner found that
nRF Connect's server did not list the laptop as a connected client, so it
sent to no one. Once the owner had changed things on the phone so that it
was listed (what was done there not recorded), a fourth watch printed
`0x0090: 30 31 30 32 30 33  "010203"` and `0x0090: 61 61 62 62  "aabb"`,
the text the owner typed, and ended after 120 s with status 0, the CCC back
to `00 00`. The layout read before it was unchanged, though it may have come
from the copy already discovered (a changed layout is F6b2c). (3) AAA2:
the CCC `02 00` while watched; `"0405"` and `"ccdd"` printed in order, the
second sent by the phone only after the first, so the first was
presumably confirmed (not checked against the ATT rules); status 0, CCC
`00 00` after. (4) Client.md test 10: two watches of AAA1 at once, a third
`btctl gatt read` during them giving `61 61 62 62` and the CCC `01 00`;
both watchers printed `"1111"` then `"2222"`, ended after 120 s with
status 0, the CCC `00 00` after. (5) A new watch of AAA1; the phone's
Bluetooth turned off: `the link to <id> ended`, exit status 1. `bluetoothd`
logged nothing throughout. The mouse was then shown not connected; moved
by the owner it worked, and the log said usable 650 ms after its link came
up, so it had been asleep. Nothing to put back.

#### K378. F6b2c: the code and its tests (2026-12-28, Tested on simulated devices)
As D217 and D218, with one change found by the tests. **Engine**
(`le_browse.c`, `le_impl.h`, `engine.h`, `le.h`): when a discovery for
clients ends, `sc_watch()` looks for Service Changed (0x2A05) with
Indicate and a CCC among its descriptors, and calls `gatt_watch_changed()`
without waiting for the write. `sc_changed()`: a range over the watch's own
handle forgets it (looked for at the next discovery); during a discovery it
marks it to be run again; with no layout it does nothing; otherwise the
layout and generation go, `ENGINE_GATT_CHANGED` is queued first, reads and
writes waiting on a handle in the range are marked stale (their answer
becomes ESTALE, the value thrown away), and every watch ends: waiting
requests ESTALE, in the range `gatt_forget()`, outside `gatt_unsubscribe()`.
Changed from the plan: the discovery starts again as soon as the requests
already sent have come back, not after it has run to the end, which did
the whole discovery twice (`gatt_changed_discovering` found it). **Daemon**:
`gatt_watches_end()` takes a `changed` flag and tells `DAEMON_GATT_CHANGED`;
`daemon.c` calls it on the engine's event. **Clients**: `client.c` sends
`gatt-changed` as it sends `gatt-ended`, to the clients with an answered
watch on the device, never dropped; `client_proto.h` has the name.
**`btctl gatt watch`** prints "the services of ID changed: list them again
with gatt list" and exits 1. client.md, `btctl.1` and settings.md say so.
**Tests**, new: `le_test` `gatt_changed` (not watched before a listing,
the CCC 02 00 after; the indication confirmed; the event; the in-range
CCC left at 01 00, the other turned off; no values after; the old
generation `stale` for read and watch; a new generation; a second change
told, a third with no layout not), `gatt_changed_waiting` (read in the
range `stale`, outside it answered; a write in the range `stale` though
the device took it; two requests waiting for a CCC write `stale`, the slot
usable again), `gatt_changed_discovering` (two listings waiting get one
answer each, the new layout; fewer requests than two discoveries),
`gatt_changed_own_handle`, `gatt_changed_not_watched` (another UUID, no
Indicate, no CCC; lengths 3 and 5, start 0, start after end, a
notification), `gatt_changed_hogp` (HOGP's subscription shared, its
services found again, the clients' layout dropped); `daemon_test`
`gatt_changed`; `client_test` `gatt_changed` and
`gatt_changed_not_dropped` (behind values that were dropped). Built with
no warnings: `kyua test` 350 of 351 (`sandbox_test:drop` skipped, root);
under ASan and UBSan, `obj/san`, 350 of 351 and no sanitizer report;
`btctl`'s 7 pass. Deliberate faults, each rebuilt (the object checked
rebuilt, after a first run where one was not, K356): all watches
forgotten, reads not marked stale, writes' stale ignored, no second
discovery, never watched, the own handle kept, the daemon telling
`gatt-ended`, the client dropping it, waiting watch requests not told:
each failed its test. `mandoc -Tlint` as before (two STYLE notes in
existing lines). About 160 lines of code and 540 of tests. Built:
`bluetoothd` `a8cfc95da170543b`, `btctl` `7a90726ef47684db`.

#### K379. F6b2c on the laptop: the plan (2026-12-28, Plan)
Written down, committed and pushed before anything starts. Each root step
asked first. (0) As root, `tools/install-bth.sh` (`bluetoothd`
`93b8e3d44b2b3f2c` to `a8cfc95da170543b`, `btctl` `338cfed1bac88feb` to
`7a90726ef47684db`, `btctl.1`, the old ones kept in `/var/backups/bth/`),
then `service bth restart`; the mouse and K580 reconnect. (1) As the owner:
the phone in nRF Connect as in K376, `btctl scan`, `connect`, `gatt list`,
a watch on AAA1 that shows a value. (2) A new watch on AAA1; the owner
changes the phone's server while connected (a service added or removed);
`btctl` says the services changed and exits 1. (3) `gatt list` again: the
new layout. (4) The K580: a battery watch still works, and typing. If the
phone sends no Service Changed, that is recorded and the owner judges. To
go back: the copies in `/var/backups/bth/` reinstalled, then `service bth
restart`.

#### K380. F6b2c on the laptop: installed; the phone's Service Changed has no CCC (2026-12-29, Tested)
As K379. (0) Asked first, as root: `tools/install-bth.sh` replaced
`bluetoothd` (`93b8e3d44b2b3f2c` with `a8cfc95da170543b`), `btctl`
(`338cfed1bac88feb` with `7a90726ef47684db`) and `btctl.1`, the old ones
in `/var/backups/bth/`; `service bth restart` at 00:43:42, the log as
usual (SSP on, extended, resolution on for 1 device); the mouse and K580,
asleep, worked when used, the owner said. (1) The phone was found over LE
only once nRF Connect's Advertiser was turned on with the name (before
that, only by the Classic inquiry, as a phone); `connect` and `gatt
list` worked, the same handles as K376. Found: the phone's Service
Changed (value 0x0003, Indicate) has no CCC: the next characteristic's
declaration is at 0x0004 (Part G 3.3: a value follows its declaration),
and a read of 0x0004 is `bad-request`. Part G 7.1 has a client configure
it through a CCC, so by K378 `bluetoothd` did not watch it, and a change
on the phone could not be seen. The phone also has Client Supported
Features (0x2B3A) and the Database Hash (0x2B2A). By the owner's choice
(D219), `sc_watch()` now also subscribes when there is no CCC, writing
nothing, and acts on an indication if one comes. `le_test
gatt_changed_not_watched` changed: without a CCC it is watched, nothing is
written (no Write Request seen by the simulated device) and an indication
is acted on; another UUID and no Indicate still are not. With the old
rule put back the test failed. `kyua test` 350 of 351, the same under
ASan and UBSan with no report. Built: `bluetoothd` `12cb5e47ba2f7985`,
`btctl` unchanged (`7a90726ef47684db`). Steps 2 to 4 wait for it to be
installed.

#### K381. F6b2c on the laptop: the phone's change seen (2026-12-29, Tested)
As K379 and K380, each root step asked first. Installed as root:
`bluetoothd` `12cb5e47ba2f7985` (replacing `a8cfc95da170543b`, kept in
`/var/backups/bth/`), `btctl` unchanged; `service bth restart` at
00:54:29, the log as usual. As the owner: the phone found over LE,
connected and listed. A 180 s watch of AAA1 ended at its time with status
0, nothing changed on the phone (the owner could not find where). A second
watch, the owner restarting nRF Connect's server: the phone ended the link,
`the link to <id> ended`, status 1 (`gatt-ended`, not a change). With
the Advertiser on again, connected again: the layout now had a Current Time
service (0x1805) at 0x00a7, added while not connected. A 240 s watch, the
owner adding a service with the server running: `btctl` printed `the
services of <id> changed: list them again with gatt list` and exited with
status 1, so Android indicated Service Changed without a CCC (D219);
`gatt list` then gave the new layout, with Link Loss (0x1803) at 0x00ad.
`bluetoothd` logged nothing. The K580, awake: its layout listed (Service
Changed at 0x000a, Battery Level at 0x001d), a 5 s battery watch printed
`watching` and ended with status 0, no value as the level stayed at 90 %,
`battery 90%` still shown; typing works, the owner says. Not seen on
hardware: a request waiting during a change, a change during a discovery,
a device that offers a CCC (the K580 and mouse were never changed); those
rest on K378's tests. The new programs stay installed.

#### K382. A found device stayed "connected" after `btctl disconnect` (2026-12-29, Tested with the fake engine)
Found in F9 part 1 (D222), with the phone: after `btctl disconnect ID` of
a device only found by a scan, `btctl connect ID` answered `connected` in
2 ms and every `gatt list` `not-connected`. `daemon_disconnect()`
(`daemon_devices.c`) made its E_DISCONNECT request without setting
`r->dev`, so the engine's answer found no device and `link_down()` was
never called: the daemon kept the device connected, and `daemon_connect()`
answered at once without asking the engine, while the engine had no link.
`drop_held()` (`daemon.c`), for paired devices, sets it. K355's first
`connect` followed by `not-connected` was probably the same (the phone had
been disconnected with `btctl disconnect` in K315). Fixed as a small fix
(D179, agreed in the session, D223): `r->dev = v->num`. `daemon_test
gatt_found` sent `ENGINE_DISCONNECTED` after the disconnect, which the real
engine does not send for a link it ends itself (`le_disconnect()`), and so
hid the fault: it now answers the request as `le.c` does and checks that a
following connect asks the engine. Without the fix it failed (3 checks).
`kyua test` 350 of 351, the same under ASan and UBSan with no report.
Built: `bluetoothd` `fad4560bf46afe4f`.

#### K383. F9 part 1: settings.md as the owner (2026-12-29, Tested)
As D222, run as the owner (group `bluetooth`), the owner's devices in place
of the examples. "Reconnecting automatically": `btctl devices`; `set "KM
BT5.0" reconnect off` showed `(reconnect off)`, `on` took it away; an
unknown name refused (`no known device is called "Nobody"`). "Connecting
and disconnecting": the mouse, awake, `disconnect` printed `disconnected;
it stays away until "btctl connect" or until bluetoothd restarts`, it
stayed dead when moved and clicked, the owner said; `connect` said
`connected` and it worked. "Reading a device's services", with the phone:
the first `scan 10` missed it, still linked from F6b2c; once that link was
ended it was found, but `connect` then answered at once and `gatt list`
`not-connected`: K382, fixed, installed as root (asked) as `bluetoothd`
`fad4560bf46afe4f` (replacing `12cb5e47ba2f7985`, kept in
`/var/backups/bth/`), `bth` restarted at 01:20:33. Then as written: found
by `scan 10`, `connect` by ID, `gatt list` as described; `gatt read` of
`0x0090` and `144` gave `1e 00`, `0090` refused with the hint; `gatt
write` of `0a1b`, and of `01` with `--no-response`, exit 0 with nothing
printed, both shown by nRF Connect, the owner said; a write to the CCC
`not-allowed`; on the mouse the HID Service and its characteristics
`[closed]`, a read and a watch there `not-allowed`. Not as written: `gatt
list` names only some well-known UUIDs (0x2B3A, 0x2B29, 0x2B2A unnamed),
where settings.md says "a name for well-known ones". "Watching a value":
`watch ... -t 60` printed `0x0090: 66 39  "f9"` as the owner sent it,
then ended with status 0. "A name of your own": an alias shown in
`devices` and usable as a name, then removed. "The adapter": `adapters`
showed `loq-nathan (ubt0)`; a name set and shown, `""` gave the default
back; `refresh` logged. Then the fix live: the phone disconnected and
connected again, `connect` took 9.3 s and `gatt list` worked.

#### K384. F9 part 2: the plan (2026-12-29, Plan)
Written down, committed and pushed first. As the owner, no root, the owner
at the laptop's own keyboard and touchpad. (1) `btctl adapter off`: the
mouse and K580 stop, `adapters` says off; `btctl adapter on`: both come
back when used. (2) "Pairing a device": `btctl forget "KM BT5.0"`, the
mouse put in pairing mode by the owner, `btctl pair "KM BT5.0" -y`; then
`btctl devices` shows it without `(reconnect off)` once its HID services
are set up (D214's default at a fresh LE pairing), and it works. If the
pairing fails, it is tried again with `btctl scan 20` and pair by ID, as
settings.md says; the mouse is unusable until one works. The K580 is not
touched.

#### K385. F9 part 2: the adapter off and on, the mouse paired again (2026-12-29, Tested)
As K384, as the owner. `btctl adapter off` printed its warning ("Bluetooth
is off: no device is connected, so Bluetooth keyboards and mice stop
working until ..."), `adapters` said `off`, no device connected, and the
mouse and K580 stayed dead, the owner said; `adapter on`, nothing printed,
`on`, both worked again when used. "Pairing a device": `btctl forget "KM
BT5.0"` (exit 0, gone from `devices`); the mouse in pairing mode; `btctl
pair "KM BT5.0" -y` scanned, found it with a new address and ID, kind
`mouse`, printed `paired`; `devices` then showed it `paired, connected`
with its abilities and without `(reconnect off)`: D214's default at a
fresh LE pairing seen for the first time. The mouse works, the owner says.
The K580 untouched.

#### K386. F9 part 3: the plan (2026-12-29, Plan)
Written down, committed and pushed first; each root step asked.
"Playing sound": the UE BOOM 2 on, `/etc/bluetooth/hosts` already has
its short name (K294); as root the `virtual_oss` command exactly as
written; as the owner `mpg123 -a /dev/dsp.bt` with music of their choice,
a length chosen then; stopped as written, as root. "Starting at boot":
as the owner, the build exactly as written (`tools/build-modules.sh`, then
both programs into `obj/prog`); `tools/install-bth.sh -n` as root (shows
only). "To go back" as root, word for word: `service bth stop`, `sysrc`
of the three settings, `hcsecd` and `bthidd` started; the mouse and K580
then not expected to work (the base system's stack has no LE HID). Then
"To use this one", word for word, which puts `rc.conf` back as it is
now; the mouse and K580 work again. The owner at the laptop's own
keyboard throughout. To go back if a step fails: `service hcsecd
onestop`, `service bthidd onestop`, `sysrc hcsecd_enable=NO
bthidd_enable=NO bth_enable=YES`, `service bth start`.

#### K387. F9 part 3, and what was only read (2026-12-29, Tested; Read)
As K386, each root step asked. "Playing sound": `virtual_oss` as root
exactly as written, exit 0; `/dev/dsp.bt` made, mode `crw-rw-rw-`;
`bluetoothd` gave the speaker its key and encrypted the link. K295's
tune was gone with that session's scratch folder; remade from its
description (scratch folder, not in the repository) and played 60 s to
`/dev/dsp.bt` as the owner: fine, no stutters, the owner said. Stopped
with settings.md's `kill`, run as `sh -c` under `doas` since the pid file
is readable by root only; `virtual_oss` gone, `/dev/dsp.bt` gone.
"Starting at boot": the build as written, as the owner, exit 0, no
compiler warnings; `install-bth.sh -n` as root listed 8 files, all
"already installed". "To go back", word for word: all four exit 0,
`hcsecd` and `bthidd` running, `bluetoothd` not; the mouse and K580 dead,
as expected (the base stack is stock, `pkg check -s FreeBSD-bluetooth`
clean, and has no LE). "To use this one", word for word: all four exit
0, `rc.conf` as before (`bth_enable=YES`, the other two `NO`); the mouse
usable 349 ms after its link came up; mouse and K580 work, the owner
said. The refusal of `service bth start` while `hcsecd` or `bthidd` is
enabled was not tried.

Read only. "To remove it": its 8 paths are the 8 `install-bth.sh`
installs, and `kldxref` follows the module's removal; `sysrc -x`, tried
on a scratch file, removes `bth_enable` but says `unknown variable` and
exits 1 for each name never set. PIN pairing: `btctl adapter ssp` and
`pair --pin` exist (`btctl.c:1140`, `:88`); `/etc/rc.d/bluetooth` takes
the device name. The `devd` rule: devd.conf(5) runs only the action of
the highest-priority matching statement; the base rule is priority 100,
ours 110 and repeats its actions; `/etc/devd.conf` reads
`/usr/local/etc/devd`; `bth` has the extra command `refresh`, which
rc.subr's `quiet` prefix accepts.

Wording fixed: `gatt list` names only the commonest UUIDs (K383; settings.md
and `btctl.1`); "To install it" now names the manual pages and log
settings; "To remove it" says the `unknown variable` messages are harmless.
`mandoc -Tlint`: the same three STYLE notes as before.

#### K389. S2 on the laptop: the mouse's gaps while other devices are busy (2026-12-29, Tested)
As D225 and D226, `tools/mouse-gaps.py` (K388) as the owner, the owner
moving the mouse in circles; `bluetoothd` `fad4560bf46afe4f`. The script
first found the mouse's four evdev nodes (pointer, keyboard, consumer and
system keys, all with the same `uniq`), so it reads all and measures the
one with `EV_REL`; later it also printed the first report's time and
listed gaps over 50 ms. Lengths chosen by the owner: 20 s.

| Case | Reports | Median | 95% | 99% | Largest | > 50 ms | > 100 ms |
| --- | --- | --- | --- | --- | --- | --- | --- |
| a. nothing else | 2285 | 8.8 | 9.0 | 9.2 | 17.8 | 0 | 0 |
| b. K580 `gatt list` and battery reads, 752 requests, and 12145 `btctl devices`, in 20 s | 2286 | 8.7 | 17.2 | 17.5 | 34.8 | 0 | 0 |
| c. `btctl scan 20` | 2264 | 8.7 | 9.0 | 17.4 | 192.6 (at 12.33 s) | 1 | 1 |
| c. again | 2281 | 8.8 | 9.0 | 17.4 | 17.7 | 0 | 0 |
| d. K580 woken by a key, reconnected and set up, 25 s | 2840 | 8.8 | 9.0 | 17.3 | 87.5 | 2 | 0 |
| e. K580 switched off while connected, then `btctl connect` to it for 25 s of the 40 | 4570 | 8.8 | 9.0 | 9.1 | 17.7 | 0 | 0 |
| f1. `virtual_oss` for the UE BOOM 2, switched off, the tune written | 2286 | 8.8 | 8.9 | 9.1 | 26.6 | 0 | 0 |
| f2. the speaker on, the tune played 25 s | 2268 | 8.7 | 9.0 | 17.2 | 52.6 | 1 | 0 |

Times in ms. The mouse reports about every 9 ms; no report was dropped in
any case. The owner felt no hitch in b, c, d and f2 (asked), and heard the
music play fine. b: about one report in twenty one interval late, the count
unchanged, so late, not lost; whether from `bluetoothd` kept busy (some 600
requests a second, far beyond any real program) or from the K580's radio
time is not known. c: the 192.6 ms gap did not come again, and the owner
felt none; a pause of the hand cannot be told from it. d: the two gaps over
50 ms were not timed (the script then listed only gaps over 100 ms). f1:
the tune's writes blocked until stopped at 25 s; the speaker connected by
itself (key given, encrypted) as soon as it was switched on, so
`virtual_oss` was trying to reach it.

The phone was left out: its LE advertising showed its name once, a connect
to it gave up after a minute (`unreachable`), then it was not seen again.

Found on the way, in case d's first try: `btctl connect` to the sleeping
K580 gave up after a minute, and at that moment `bluetoothd` logged
"address resolution not turned on, status 0xc". In `hci.c`, `res_done()`
reaches `RS_RES_ON` only with a resolvable device on the reconnect list,
and Command Disallowed is retried `HCI_RETRIES` (20) times
`HCI_RETRY_MS` (50 ms) apart, about 1 s, then left: resolution stays off
until the list next changes. The K580 reconnected by itself afterwards
(case d), so it did no harm here; after case e's connect gave up there was
no warning. The log has it once before. Not part of S2; to be planned.

#### K391. S2: case c twice more (2026-12-29, Tested)
At the owner's request, after K389's one gap of 192.6 ms. `btctl scan 20`
with the mouse measured for 20 s, as in K389: third run 2282 reports,
median 8.8, 95% 9.0, 99% 9.2, largest 17.6 ms; fourth run (the first
report 1.9 s after the scan began, the scan running throughout) 2077
reports, median 8.7, 95% 9.0, 99% 10.5, largest 17.7 ms; none over 50 ms
in either. The long gap came in one run of four.

#### K393. F5c: the change and its tests (2026-12-29, Tested on simulated devices)
As D228 and D229, from K392. `hci.c`: Command Disallowed for a resolving
list step that outlasts the retries, with no scan of ours, is now "busy"
(`res_busy()`): logged once ("address resolution waits: the adapter is busy
connecting; trying again every 5 s"), the resolving list left unknown for
this round, not taken as unsupported, and the accept list set and
auto-connect turned on as before; the list is then not marked as given, and
`rs_end()` sets the same list again `HCI_RES_AGAIN_MS` (5000 ms, `hci.h`)
later from `hci_timer()`, with nobody waiting for its answer, until Enable
on is accepted (then "address resolution on for N devices", as before) or
there is nothing to resolve. A new list meanwhile takes its place. A real
refusal (any other status) is handled as before. About 50 lines of code,
120 of tests.

Test `hci_test:resolving_busy`: refused turning on, again 5 s later (not
before), refused again, then the same list meanwhile written in full and
accepted, nothing more after, and only then taken as given; refused turning
off, then resolution on at the next try; a new list before the time, and
nothing after; freed while waiting. The four other resolving list tests
unchanged. All tests: 351 of 352 (the root-only test skipped), plain and
under ASan and UBSan, no sanitizer reports. Five deliberate faults, each
rebuilt (checked in the build log, a second apart, K356): the busy branch
removed, never set again, taken as given while busy, busy not cleared on
success: each failed `resolving_busy`; clearing the timer at each start
removed: still passed, since the timer acts only between lists and each
list's end sets it, so that line was removed as redundant and all tests run
again: the same results. Built for the laptop: `bluetoothd`
`48006e1abbbd170e`, no compiler warnings.

#### K394. F5c on the laptop: the plan (2026-12-29, Plan)
Committed and pushed first. As root, asked: `tools/install-bth.sh` (only
`bluetoothd` changes; the old copy kept in `/var/backups/bth`), then
`service bth restart`. Then as the owner: the mouse and K580 reconnect;
the trigger repeated three times, `btctl disconnect` of the K580, let it
sleep, `btctl connect` to it until `unreachable`, watching the log: any
"waits" line should be followed within about 5 s of the connect ending by
"address resolution on for 1 device"; afterwards the K580 reconnects when a
key is pressed and the mouse works. The race cannot be caused at will: a
run without the "waits" line shows only that nothing broke. To go back:
the old `bluetoothd` from `/var/backups/bth`, and `service bth restart`.

#### K395. F5c on the laptop (2026-12-29, Tested)
As K394. Installed as root, `bluetoothd` `48006e1abbbd170e` replacing
`fad4560bf46afe4f`, `bth` restarted at 11:49:17: "address resolution on for
1 device", the mouse usable 335 ms after its link came up; the K580 woken,
both work, the owner said. Three runs with the K580 left alone:
(1) `btctl disconnect`, then `btctl connect` at 11:52:28: "address
resolution waits: the adapter is busy connecting" at 11:52:29, `unreachable`
at 11:53:28, "address resolution on for 1 device" at 11:53:29. (2) `btctl
connect` alone, the K580 already on the reconnect list: no line, as after
K389's case e. (3) As (1): "waits" at 11:55:07, on at 11:56:06, as the
connect gave up. Afterwards the K580 reconnected by itself at a key press
and both devices work, the owner said.

So the trigger is a `btctl connect` that puts a device back on the
reconnect list: the list is set again while the kernel's direct LE Create
Connection is pending, which auto-connect off does not cancel (K392), and
the adapter refuses for the whole connect. It came every time, not as a
rare race; K389's warning at the end of the connect, rather than its start,
is not explained. Before F5c, resolution was left off after the 1 s of
retries; now it is on within about a second of the connect ending.

#### K396. Unneeded and unused declarations removed (2026-12-30, Tested)
At the owner's request, every `bluetoothd`, `btctl` and kernel source file
was compiled by clang with its own build flags, test builds included, and
its syntax tree searched for prototypes before a definition that comes
before the first use, and for declarations used nowhere. Not covered:
`ng_bluetooth.c` (no compile command), `tests/sys/hid`, and struct and enum
tags (clang does not mark them used when only named). Found in
`bluetoothd`: four unneeded prototypes (`att.c` `kick`, `classic.c`
`inquire`, `gatt.c` `op_start` and `op_done`); `priv_adapter_list()`
called by nothing; `hci_damaged()`, `gatt_dead()` and `daemon_pair()` used
only by tests but outside any `*_TESTING` block; some unused `#define`s,
most in complete tables of the specification's codes; and crypto functions
and `gatt_exchange_mtu()` used only by tests, kept for planned features.
The upstream netgraph files have about 35 such prototypes, kept as
style(9) asks for them.

Changed, as a small fix (D179, D231): the four prototypes removed;
`priv_adapter_list()` removed (the Casper service's `adapter_list` command
stays, as docs/casper.md describes it); `hci_damaged()`, `gatt_dead()`
(with a new `GATT_TESTING`, set for `gatt.c` in tests/Makefile) and
`daemon_pair()` moved under their `*_TESTING` blocks, with
`daemon_pair_entering()`'s comment no longer leaning on `daemon_pair()`.
`bluetoothd` built with no warnings; the suite passes 351 of 352 (the
root-only skip), plain and under ASan and UBSan with no reports. Nothing
installed: the program's behaviour is unchanged.

#### K397. F10: the marker, built and tested (2026-12-30, Tested)
`ng_hci_main.c` gains the read-only sysctl `net.bluetooth.hci.btupdate`,
1. `stack.c` gains `stack_ours()`, which reads it and the file `ng_hci`
was loaded from (`kldfind`, `kldstat`); `bluetoothd` loads `ng_hci` if it
is not loaded and refuses before the sandbox, naming that file, when the
sysctl is missing. `rc.d/bth`'s prestart loads `ng_hci` (`load_kld`) and
refuses the same way (`required_modules` are loaded after prestart,
rc.subr). `bluetoothd.8` and settings.md say so.

The modules built with no warnings (`strings` finds the sysctl in
`ng_hci.ko`, `93f6b54c4f2c3d1d`); `bluetoothd` (`c4b696b61b660fbd`) with
none. New tests `stack_test:marker` (a fake sysctl: 1 and 2 accepted; 0, a
short answer and ENOENT taken as the base system's; EPERM passed on) and
`marker_real`, which on this laptop reports `/boot/kernel.btupdate/ng_hci.ko`
without the marker, as expected before the install. The suite passes 353
of 354 (the root-only skip), plain and under ASan and UBSan with no
reports. Three deliberate faults in `stack_ours()` were each caught by
`marker`; the faulty objects were rebuilt, as the failures show, though the
script's check of the build log missed the object's name. `rc.d/bth`
checked with `sh -n` only.

#### K398. F10 on the laptop: the plan (2026-12-30, Planned)
At commit after this entry. Each root step asked first.
1. As root: the installed `ng_hci.ko` (`4b65af04e9235cea`) kept as
   `/boot/kernel.btupdate/ng_hci.ko.f10prev`; the new one installed there;
   `kldxref /boot/kernel.btupdate`; then `tools/install-bth.sh` for
   `bluetoothd` and `bth`. `ng_hci` cannot be unloaded while in use, so
   nothing changes until a restart.
2. Restart into `kernel.btupdate`: `sysctl net.bluetooth.hci.btupdate`
   reads 1, `bth` started by itself, the mouse and K580 work.
3. Restart into the normal kernel: `bth` refuses at boot, naming
   `/boot/kernel/ng_hci.ko`; `service bth onestart` says the same.
4. Restart into `kernel.btupdate` to carry on.
To go back: the `.f10prev` copy over `ng_hci.ko`, `kldxref`, the old
`bluetoothd` and `bth` from `/var/backups/bth/`. If the new kernel module
faults, restarting into the normal kernel is the way back.

#### K399. F10 on the laptop: steps 1 and 2 (2026-12-30, Tested)
K398's steps 1 and 2, done by the owner. Checked after the restart, as an
ordinary user: `/boot/kernel.btupdate/ng_hci.ko` is the build of K397
(`93f6b54c4f2c3d1d`), the earlier one kept as `ng_hci.ko.f10prev`
(`4b65af04e9235cea`); the installed `bluetoothd` is K397's
(`c4b696b61b660fbd`) and `/usr/local/etc/rc.d/bth` matches the
repository. The running kernel is `/boot/kernel.btupdate/kernel`,
`sysctl net.bluetooth.hci.btupdate` reads 1, and `bluetoothd ubt0` was
started at boot under `daemon(8)`, as `bth` starts it (`service bth
status` not run, as it needs root to read the pid file). The mouse
reconnected by itself (`bthid0`, 09:01:42) and the K580 at a key press
(`bthid1`, 09:03:45); the owner found both working. Steps 3 and 4, the
normal kernel, are next.

#### K400. F10 on the laptop: step 3 (2026-12-30, Tested)
K398's step 3. After a warm restart into the normal kernel, checked as an
ordinary user: the running kernel is `/boot/kernel/kernel`, `ng_hci` was
loaded from `/boot/kernel/ng_hci.ko`, and `net.bluetooth.hci.btupdate` is
an unknown oid. At boot `bth` refused, logged by `/etc/rc` at 09:06:50:
"/boot/kernel/ng_hci.ko is the base system's ng_hci, not this project's:
start the kernel that has this project's modules." No `bluetoothd` ran, no
pid file was written and no `bthid` device attached. The stock `ng_ubt`
attached `ubt0` again after the warm restart, as in K244. Then, as root
with the owner's agreement, `service bth onestart` printed the same
message and exited 1, with nothing started. Step 4, the restart into
`kernel.btupdate`, is next.

#### K401. F10 on the laptop: step 4 (2026-12-30, Tested)
K398's step 4. The owner first started the normal kernel again by mistake
(boot 09:10, shut down 09:11; not checked), then restarted into
`kernel.btupdate` at 09:12. Checked as an ordinary user: the running kernel
is `/boot/kernel.btupdate/kernel`, `net.bluetooth.hci.btupdate` reads 1,
and `ng_hci.ko` (still K397's build, `93f6b54c4f2c3d1d`), `ng_ubt.ko` and
`bthid.ko` were loaded from `/boot/kernel.btupdate`. `bth` started
`bluetoothd ubt0` under `daemon(8)`, with its Casper and syslog helpers.
The mouse reconnected by itself (`bthid0`, 09:12:49) and the K580 shortly
after (`bthid1`, 09:12:59); the owner found both working. K398's four
steps are done.

#### K403. Where a source tree can come from (2026-12-30, Read)
For F11 part 1, read on the laptop as an ordinary user, nothing changed.
The laptop is a pkgbase system: `pkg which /boot/kernel/kernel` names
`FreeBSD-kernel-generic-15.1p8`, and the `FreeBSD-base` repository
(`base_release_1`) is enabled. The source comes in two packages, both
installed here at 15.1p8: `FreeBSD-src-sys`, only `/usr/src/sys` (497 MiB
installed), and `FreeBSD-src`, the rest of `/usr/src`, `share/mk` among it
(896 MiB). Packages that did not change keep older versions (`FreeBSD-acct`
is 15.1p4). `pkg check -s FreeBSD-src-sys FreeBSD-src` reports one checksum
mismatch, `sys/netgraph/bluetooth/drivers/ubt/ng_ubt_intel.c`, `fbsd-ble`'s
AX201 fix (CLAUDE.md), and nothing else, so a tree from packages can be
checked for changes without git. `/usr/src` also holds a git checkout,
at `06c2e9b7685b` (2025-11-26, an ancestor of the kernel's commit), with
the packages' files over it, so git sees almost every file as changed;
this entry first said it was at the kernel's commit, which was not
checked until K408. The installed `/usr/share/mk`
lacks files that `/usr/src/share/mk` has, among them `kmod.opts.mk`,
`bsd.sanitizer.mk` and the `local.*.mk` files; whether the module build
needs them is not known. `pkg-rquery(8)` gives a package's installed size
(`%s`) but no download size; `pkg install -n` runs as an ordinary user,
and whether it states a download size was not seen, the package being
installed already. git is installed here from ports, not the base system.

#### K406. Fetching the source: sizes, and builds from each (2026-12-30, Tested)
For F11 part 1, as an ordinary user, into the scratch folder. **git:**
from `https://git.FreeBSD.org/src.git`, which serves a commit by its full
hash; `ls-remote` gave `releng/15.1` at `3eb35a58c777`. A sparse checkout
of `sys` and `share/mk`, `--depth 1 --filter=blob:none`, took 48 s and left
156 MiB of git objects and a 588 MiB `sys` and 0.7 MiB `share/mk`, about
750 MiB in all. A commits-only fetch of the branch's last 100 commits
(`--filter=tree:0`) was 236 KiB and found a commit by its 12-digit form.
**pkg:** `FreeBSD-src-sys-15.1p8` is an 88 MiB download, 497 MiB
installed (K407). **Builds:** `tools/build-modules.sh` against the sparse
git tree, and against the unpacked package with the installed
`/usr/share/mk` in place of the source's (a copy of the script with its
git check taken out), built all modules with no warnings; `bthid`,
`ng_bluetooth`, `ng_btsocket`, `ng_hci`, `ng_l2cap` and `ng_ubt` were
identical, byte for byte, to those installed in `/boot/kernel.btupdate`
(`ng_hci` `93f6b54c4f2c3d1d`). The installed `ubtbcmfw` is the stock one,
so it differs. So on pkgbase, `FreeBSD-src-sys` alone is enough.

#### K408. F11 part 1: get-source.sh (2026-12-30, Tested)
`tools/get-source.sh` and `tools/source.sh`, as D404, with
`tools/build-modules.sh` reading the choice from `obj/source` (or `BASE`)
and checking the tree again before each build, and `build-debug.sh`
passing its `BASE`. On the laptop: `/usr/src` refused, by git (at
`06c2e9b7685b`, not the kernel's commit) and by pkg (`ng_ubt_intel.c`
changed); `../freebsd-src-15.1` used, a clean git checkout at
`3eb35a58c777`; `build-modules.sh` from it built all modules, no warnings,
`ng_hci` `93f6b54c4f2c3d1d` as installed. The package route from the
package fetched for K406 (`PKGFILE`) unpacked and checked the tree in
13 s, and `build-modules.sh` from it built the same six modules as
installed. `-n` printed the package plan with "download: 88 MiB" and the
free space. `tools/tests/get-source-test.sh`, with no network (the git
route from a local repository holding the kernel's commit, at the
branch's head and behind it): 34 passed, 0 failed, in 2.5 minutes. Git
trees at the right commit used, and refused at another commit, with a
file changed or added, or without `share/mk`; a plain copy refused, and
used with `-F` and a warning, `force=1` recorded; `-F` alone a usage
error; a `DEST` the script did not make left alone; nothing asked off a
terminal without `-y`; only `sys` and `share/mk` fetched; a second run
fetching nothing; its own stale tree replaced, git and package; the
package tree refused with a file changed or missing, a link changed or
another version. Two faults found on the way and fixed: messages split
over two lines ran their second half as a command, and git refused
root's `/usr/src` ("dubious ownership"), now trusted for trees owned by
root only. Only read: `build-debug.sh` (a kernel build). Not yet done:
the real download on the laptop (F11's laptop steps).

#### K409. The programs need the source's share/mk (2026-12-30, Tested)
For F11 part 2, as an ordinary user. `bluetoothd` and `btctl` built with
`-m /usr/share/mk` stop at once: "Could not find src.opts.mk", then
`MK_CASPER` undefined; `src.opts.mk` is in `/usr/src/share/mk` only. With
the source's `share/mk` (`../freebsd-src-15.1`) both built, no warnings,
identical to the installed ones (`bluetoothd` `c4b696b61b660fbd`, `btctl`
`7a90726ef47684db`). Ways to get `share/mk`: a sparse git fetch of
`share/mk` alone at the kernel's commit, 16 MiB of git objects (the
commit's trees and the top-level files come with it) and 0.7 MiB of
files; the package `FreeBSD-src-15.1p8`, all the userland source, a
127 MiB download (`pkg fetch`, nothing confirmed); or `/usr/src/share/mk`
when `FreeBSD-src` is installed: here `pkg check -s FreeBSD-src` passes,
in 5 s. `/var/cache/pkg` holds the `FreeBSD-src` packages pkg has
installed, 15.1p8 among them.

#### K410. F11 parts 1 and 2: share/mk, and build.sh (2026-12-30, Tested)
`get-source.sh` (D406) now finds or fetches the programs' `share/mk` as
well as the kernel source, and keeps a part of its own folder that still
matches when another part is replaced; `obj/source` records both, and
`tools/source.sh`'s `src_chosen` checks them (the modules' build does not
depend on the programs' `share/mk`). `tools/build.sh` runs
`get-source.sh`, `build-modules.sh` and the two programs. On the laptop:
`build.sh` chose `../freebsd-src-15.1` for both and built everything in
7 s, no warnings, each module and program identical to the installed
ones. From a scratch folder made only from packages (`FreeBSD-src-sys`
from K406 and `FreeBSD-src` read from `/var/cache/pkg`, `/usr/src` hidden
with `USRSRC`), with `obj/prog` removed first, `build.sh` again built
every module and both programs identical to those installed, the modules
with `/usr/share/mk` and the programs with the unpacked `share/mk`.
`tools/tests/get-source-test.sh`, no network: 51 passed, 0 failed, in
about 3.5 minutes; new cases: `/usr/src/share/mk` accepted here from
`FreeBSD-src`; the kernel source by package with `share/mk` by git
(16 MiB said), recorded in `.mk`, found again with nothing to download;
both by package, with the hint that git would make `share/mk` 16 MiB,
only `share/mk` kept; a changed `share/mk` file refused by the programs'
check and not by the modules'; a stale kernel source replaced with
`share/mk` kept and not fetched again. A fault found by the tests and
fixed: with no folder there yet, an empty path matched an empty one, so
the script tried to keep parts of a folder that did not exist. Not yet
done: a real download through the script; F11 parts 3 to 5.

#### K411. How the kernel files differ from main and from 15.1 (2026-12-30, Tested)
For F12, as an ordinary user. `freebsd/sys/netgraph/bluetooth` against
`../freebsd-src` at S1 (`eda7715f4ff0`): 19 files differ, about 1,330
changed lines (`diff -ruN`, lines starting `+` or `-`); against
`../freebsd-src-15.1` (S1a): 26 files, about 1,480 lines. Between S1 and
S1a, `git diff --stat` gives 14 files changed in that folder (76
insertions, 96 deletions). `sys/dev/hid/bthid.c`, `bthid.h` and
`sys/modules/hid/bthid/Makefile` are in neither. The module Makefiles in
`sys/modules/netgraph/bluetooth` are the same as both. No patch file is
in the repository.

#### K413. F11 part 3: install-bth.sh (2026-12-30, Tested)
`tools/install-bth.sh` now also makes the kernel folder (a copy of
`/boot/kernel`, space checked), puts in `ng_bluetooth`, `ng_hci`,
`ng_l2cap`, `ng_btsocket` and `bthid` (and `ng_ubt` with `-u`), makes
`_bluetooth` (27:27) and `bluetooth` (28) with `pw` if missing, and
refuses modules built for another kernel: `build-modules.sh` now writes
`obj/modules/KERNEL`, the `uname -v` it built for, which must be found in
the folder's `kernel` file. `-r` makes the folder again from
`/boot/kernel`; `/boot/kernel` is refused without `-K`, and
`/boot/kernel.old` always. `pw -R` works as an ordinary user on a scratch
root once `pwd_mkdb -i -p -d` has made its databases.
`tools/tests/install-test.sh`, as an ordinary user, each run into a
scratch root with a stand-in `kernel` holding the running kernel's
version and the stock modules from `/boot/kernel`: 66 passed, 0 failed.
Cases: `-n` changes nothing; the first install (every module, user,
group and file checked; `ng_ubt` and `ubtbcmfw` stock; nothing backed
up); a second changes nothing and runs no `install`; `-u`, with the
stock `ng_ubt` backed up; a changed file replaced and kept; a changed
`/boot/kernel` noted, then remade with `-r` (with the note that `ng_ubt`
goes back to stock) and with `-r -u`; modules for another kernel refused
with and without `-r`, changing nothing; `/boot/kernel` without `-K`,
`kernel.old`, a folder deeper in or outside `/boot`, `-K -r` and a
folder with no kernel refused; `-K` into `/boot/kernel`, with the stock
modules backed up; another folder name; uid 27 or gid 28 taken by
another name refused, changing nothing; `bluetooth` under another number
used, noted; refused as an ordinary user without `ROOT` or `-n`. On the
laptop, after `build-modules.sh` (each module identical to the
installed one), `install-bth.sh -n` as an ordinary user found every
module, user, group and file already installed and `ng_ubt` this
project's. Not tested: the not-enough-space stop. With `-r -n`, the
lines for modules compare with the old folder, not the copy to come.

#### K414. F11 part 4: remove-bth.sh (2026-12-30, Tested)
`tools/remove-bth.sh` removes the programs, startup script, manual pages,
log settings and `bth_` lines of `rc.conf`; the kernel folder with `-k`,
the users and groups with `-U`; with `KERNDIR=/boot/kernel -K`, puts the
stock modules back from `/var/backups/bth` and removes `bthid.ko`. It
stops, changing nothing, while `bth_enable` is yes, `bluetoothd` runs, or
for `-k` while the folder is `kern.bootfile`'s or named by `kernel=` in
`loader.conf`. `/var/db/bluetooth`, `/var/log/bluetoothd.log` and the
backups are kept. `sysrc -R` runs `chroot`, which needs root, so under
`ROOT` it uses `sysrc -f`. `tools/tests/install-test.sh` now covers it
too: 110 passed, 0 failed. Removal cases: refused while enabled; `-n`
changes nothing; every file and `bth_` line gone, folder, user, saved
devices and log kept; a second run changes nothing; `-k` refused while
`loader.conf` names the folder; `-k -U` leaves `master.passwd` and
`group` as before the install and `/boot/kernel` untouched; the `-K`
removal refused without `-K` and with `-k`, then every stock module
back. On the laptop, `remove-bth.sh -n` as an ordinary user stopped:
`bth` is enabled. Only read: the `bluetoothd` running and running-kernel
checks, which `ROOT` skips.

#### K415. F11 laptop step: a real download by get-source.sh (2026-12-30, Tested)
As an ordinary user, with the owner's agreement, `/usr/src` hidden
(`USRSRC=/nonexistent`) and `DEST` in the scratch folder. The first run
fetched `FreeBSD-src-sys-15.1p8` and then stopped, "no package file":
it looked for `<name>-<digits>.pkg` with a name that already holds the
version; `pkg fetch -o DIR` writes `DIR/Hashed/<name>-<version>~<hash>.pkg`.
Fixed to look for `<name>~*.pkg` or `<name>.pkg`. The second run took
44 s: 88 MiB by `pkg fetch`, `share/mk` at `3eb35a58c777` by git (about
16 MiB). `tools/build.sh` with the same `USRSRC` and `DEST`, `obj/prog`
removed first, built every module (with `/usr/share/mk`) and
`bluetoothd` and `btctl` (with the fetched `share/mk`), each identical to
the installed one. Without them, `build.sh`'s own `get-source.sh` run
chose `../freebsd-src-15.1` again, as it should. Disk: the message said
497 MiB, `pkg rquery %sb`, which is the files' own size (`du -A`: 508 MiB
for `sys`, 33,186 files); `du` gave 589 MiB for `sys` and 610 MiB in all,
the small files taking whole blocks. The estimate is now a fifth more,
596 MiB. `tools/tests/get-source-test.sh` gains the fetch step itself,
with a stand-in `pkg` that copies the package where `pkg fetch -o` puts
it: 52 passed, 0 failed; the same case against the old search stops
with "no package file". `obj/source` put back and the download deleted.

#### K416. F11 laptop steps: install-bth.sh as root, remove-bth.sh -n (2026-12-30, Tested)
On `kernel.btupdate`, with the owner's agreement, after K415's rebuild
from `../freebsd-src-15.1`. `doas -n tools/install-bth.sh` reported every
module (`ng_bluetooth`, `ng_hci`, `ng_l2cap`, `ng_btsocket`, `bthid`),
the user and groups and every file "already installed", `ng_ubt` "this
project's, left as it is", ran no `install` or `kldxref`, and exited 0;
`bluetoothd` kept running (same three processes). `tools/remove-bth.sh -n`
as an ordinary user stopped, exit 1, "bth is still enabled", as it
should while `bth_enable` is YES.

#### K418. F12 part 1: make-patches.sh (2026-12-30, Tested)
`tools/make-patches.sh`, as an ordinary user, writes
`obj/patches/bt-update-main.patch` (against S1, read with `git archive`
from `../freebsd-src`: 24 files, 3,885 lines) and
`bt-update-15.1.patch` (against `../freebsd-src-15.1` from `obj/source`:
31 files, 4,231 lines; 16 of the files differ between S1 and 15.1). No
time stamps; new files start from `--- /dev/null`. Faults found on the
way: `git archive` refuses its whole list when one path is missing (the
new `bthid` files), so only paths S1 has are asked for; `awk -v` cannot
take a value with newlines. FreeBSD's `patch` keeps a `.orig` copy of
each file it changes by default (patch(1), `-b`: "currently the
default"); `--posix` stops that but then does not make new files;
`-V none` does both, a backup type not in the manual's list but in
`usr.bin/patch/backupfile.c`, S1 and S1a, line 220. `make` finds a
source tree's own `share/mk` by looking upward, and that sets `SRCTOP`,
by which `bthid`'s Makefile finds `bthid.c`; given another tree's
`share/mk` with `-m`, it builds from that tree instead. `make obj` must
run on its own before `make`. `tools/tests/patches-test.sh`, no network:
34 passed, 0 failed: two runs give the same patches; each patch applied
to a clean copy of its base with `patch -p1 -V none` (dry run, then for
real, no `.orig` or `.rej`) and with `git apply` (check, then for real,
a second time refused), the result identical to `freebsd/`; the 15.1
patch applied to a copy of the whole of `sys/` with `share/mk` and the
manual pages, then `make obj` and `make` in the two module folders, the
objects' `machine` link in that copy, and all seven modules identical to
`build-modules.sh`'s. Not run: the fetch of S1's files when `MAIN` lacks
the commit.

#### K421. Does 15.2 need its own patch? (2026-12-30, Tested)
As an ordinary user, at the owner's request. `git ls-remote` of
git.FreeBSD.org: `releng/15.0`, `releng/15.1` (S1a), `releng/15.2`
(`188a89823921`) and `stable/15`; `main` now at `b90ebb89476c`, not
looked at. Only the paths in S1b fetched sparsely at depth 1 into the
scratch folder: 17 MiB. `bt-update-15.1.patch` on 15.2's files: `patch
-p1 -N --dry-run` fails one hunk each in `ng_btsocket.4`, `ng_hci.4` and
`ng_l2cap_llpi.c`, and `git apply --check` refuses them: hunks that
carry main's change to those files, which 15.2 already has (K420). A
patch made from 15.2's files as `make-patches.sh` would make it holds 31
files, as 15.1's. So 15.2 needs its own patch. Not built: that needs all
of 15.2's `sys/`, and running it needs a 15.2 kernel; 15.2's change to
`hidbus.h` moves the hidbus ivar numbers, so modules built for 15.1
must not be loaded into a 15.2 kernel (they are rebuilt for each kernel
anyway, D49).

#### K425. F12: a patch per release, patches/, and the hand steps (2026-12-30, Tested)
`tools/make-patches.sh` now writes `patches/bt-update-16-current-eda7715f4ff0.patch`
(24 files), `bt-update-15.1.patch` (31) and `bt-update-15.2.patch` (31;
13 of its files differ between main and 15.2), against commits fixed in
the script, read with `git archive` from the first clone that has each:
here `../freebsd-src` has all three. The patches hold no commit of this
repository, so a test can tell they are current. `tools/tests/patches-test.sh`,
no network: 44 passed, 0 failed: each committed patch the same as a new
run's, and no other; two runs the same; each applied to its base with
`patch -p1 -V none` and `git apply`, identical to `freebsd/`, a second
`git apply` refused; the 15.1 patch built in a whole source tree, all
seven modules identical to `build-modules.sh`'s. Today's main (S1c):
the 16-current patch applies with `patch -N` (one hunk 6 lines on) and
`git apply --check`, and the result keeps main's new length check in
`ng_ubt_intel.c` (K424). `make install KMODDIR=/boot/kernel.btupdate`
in the two module folders, into a scratch `DESTDIR` with my own owner
and group, put all six modules there and ran `kldxref`; `ng_hci`,
`bthid` and `ng_ubt` identical to `build-modules.sh`'s. settings.md's
"To install it by hand" and "To remove it by hand", run as written with
every system path moved under a scratch root (and `pw -R`, `sysrc -f`,
no owner, no `service`): the same files, modes and contents as
`install-bth.sh` and `remove-bth.sh -k -U` leave there. README.md's
"Patching by hand" commands only read, apart from those trials.

#### K428. ng_ubt with main's length check; patches against main at S1c (2026-12-30, Tested)
A small fix agreed by the owner (D179): K427's six lines. `build-modules.sh`:
no warnings; only `ng_ubt.ko` changed (`fa1505465c813b14`, was
`f2d8852b7c7598a2`), the other modules identical to the installed ones.
With the check in `freebsd/`, the 16-current patch made against S1 adds
it, and on S1c `patch -N` ignores both hunks of `ng_ubt_intel.c` as
already applied and `git apply --check` refuses it; so its base moved to
S1c (`bt-update-16-current-b90ebb89476c.patch`, 24 files, 3,887 lines).
**A fault, and an unasked download:** in a clone fetched with
`--filter=blob:none`, `git archive` of the patched paths asked
git.FreeBSD.org for the files of the whole tree (with lazy fetching off
it names `.arcconfig`, at the top of the tree, as the first missing
object): about 335 MiB arrived before it was stopped, all in
`obj/patch-bases/16-current`, which was deleted. `make-patches.sh` now
reads each file with `git ls-tree` and `git cat-file` with
`GIT_NO_LAZY_FETCH=1`, allowing lazy fetching only for the sparse
checkout, which fetches only the sparse paths. Its fetch route, never
run before, failed at that checkout until then; with all clones hidden
(`SEARCH=/nonexistent`) it then fetched the three bases, 16, 17 and
17 MiB, and wrote patches identical to those read from the full clones.
`tools/tests/patches-test.sh`: 44 passed, 0 failed, both reading only
those sparse copies (whose size did not change) and with the full
clones. The kernel test of the new `ng_ubt` is K429.

#### K429. Kernel test: ng_ubt with main's length check (2026-12-30, Tested on the laptop)
On `kernel.btupdate` (`15.1-RELEASE-p8`, `3eb35a58c777`), each root step
asked first: (1) `tools/install-bth.sh -u`, replacing only
`/boot/kernel.btupdate/ng_ubt.ko` (`f2d8852b7c7598a2`, kept in
`/var/backups/bth`) with `fa1505465c813b14`, and `kldxref`; (2) restart
into `kernel.btupdate`; (3) check that `ubt0` attaches (the AX201 path
through `ubt_intel_get_img_type()`), `bth` starts by itself, and the
mouse and keyboard work. Way back: the stock kernel (Bluetooth missing,
testing.md), then `cp /var/backups/bth/ng_ubt.ko /boot/kernel.btupdate/`
and `kldxref`.

**Result: passed.** Steps 1 and 2 were done before the check:
`/boot/kernel.btupdate/ng_ubt.ko` is `fa1505465c813b14` (written
16:14:08, `linker.hints` 16:14:09), and the laptop booted
`kernel.btupdate` at 16:15:06, after it; `kldstat` shows `ng_ubt.ko`
loaded from that file. Step 3, read as an ordinary user:
`ubt0` (`0x8087:0x0026`) attached at 16:15:35 with no `ubt` errors in
`dmesg` or `/var/log/messages`; `net.bluetooth.hci.btupdate` = 1;
`bluetoothd` running under `daemon(8)` from 16:15:35 with its Casper
service, so `bth` started by itself; `btctl devices` showed the KM BT5.0
and the K580 paired and connected, and `bthid0` and `bthid1` attached
`hms1`, `hkbd2` and `hkbd3`. The owner confirmed that both the mouse and
the keyboard work. **Limit:** this was most likely a warm restart, so
the adapter may have kept its firmware (K244) and the AX201 path
through `ubt_intel_get_img_type()` may not have been fully exercised;
a start from power off is unchecked.

#### K433. G6a: an Xbox controller is LE, pairs, and loses its triggers (2026-12-30, Tested on the laptop)
On `kernel.btupdate` with K429's `ng_ubt`, as an ordinary user. A first
`btctl scan 20` with the controller in pairing mode found nothing that
could be it; the second, `btctl scan 30` with the logo flashing fast,
found a new LE device of kind `gamepad`, with no name and no Classic
entry; a 6-second scan before pairing gave its name, "Xbox Wireless
Controller". So the owner's controller uses LE (HOGP), not Classic HID.
No address recorded. `btctl pair <id> -y`: `paired`, no code asked.
`btctl devices`: `paired, connected`, `[gamepad]`, battery 50%. The
kernel made `bthid2` (vendor `0x045e`, product `0x0b13`), `hidbus6` and
`hgame0` "Xbox Wireless Controller Gamepad", as
`/dev/input/event17` (`root:games`, 0660); mouse and keyboard stayed
connected. Asked through `EVIOCGBIT` and `EVIOCGABS` by a scratch
program: `ABS_X`, `ABS_Y`, `ABS_Z`, `ABS_RZ` (0 to 65535), `ABS_HAT0X`,
`ABS_HAT0Y` and 15 keys from `BTN_TRIGGER`; no trigger axis. The owner
saw the triggers not working. The Report Map, read as root (asked) from
the controller's GATT cache file into a scratch folder and decoded
there: report ID 1, a Game Pad collection holding X and Y, then Z and
Rz, as 16-bit values from 0 to 65535; then Simulation Controls Brake
(0xC5) and Accelerator (0xC4), each 10 bits from 0 to 1023 with 6
padding bits; a hat switch, 15 buttons, and a Consumer page field; an
output report ID 3 on the Physical Interface page. `hgame` maps only
Generic Desktop axes (K432), so the triggers are dropped in the kernel,
before evdev; `bthid` and `bluetoothd` pass them through.

#### K438. G6b: which control is which on the Xbox Wireless Controller (2026-12-30, Tested on the laptop)
As an ordinary user, a scratch reader on `/dev/input/event17` (`hgame0`)
for 90 s while the owner pressed each control in a given order, with
pauses. Buttons, as `hgame` numbers them (`BTN_TRIGGER` + n - 1 for HID
button n): A 1, B 2, X 4, Y 5, left bumper 7, right bumper 8, View 11,
Menu 12, Xbox 13, left stick click 14, right stick click 15; buttons 3,
6, 9 and 10 of the 15 declared were not pressed by any control tried.
Sticks, from 0 to 65535 and resting between about 31,300 and 34,600:
left stick X (right is high) and Y (up is low); right stick Z
(right is high) and Rz (up is low). So up is already the low end, as
evdev expects, and no axis needs turning round. D-pad: `ABS_HAT0Y` read
-1 at rest; up gave `ABS_HAT0X` 1 with `ABS_HAT0Y` still -1, and right
gave 1 and 1, each a step round from the true direction, as K437
predicts for this controller's hat (1 to 8, null state). The triggers
and the Consumer field send nothing to evdev (K433), so they were not
in this pass.

#### K440. G6b: the controller's triggers and Share button (2026-12-30, Tested on the laptop)
`hidraw.ko` (stock, from `/boot/kernel.btupdate`) loaded by `kldload`,
asked first: `hidraw0` to `hidraw6`, one beside each HID device, the
controller's `hidraw6`; `hgame0`, the mouse and the keyboard kept their
drivers. The nodes are `root:operator` 0600, so a scratch reader that
decodes only the trigger and Consumer fields of report 1 (byte offsets
from K433's Report Map) ran as root, asked first, on `/dev/hidraw6` for
60 s while the owner pressed each trigger slowly down and up, then
Share. Every report was 17 octets with ID 1, as the Report Map gives.
Left trigger: Brake (0xC5), 0 at rest rising smoothly to 1023; right
trigger: Accelerator (0xC4), the same. Share: the Consumer field, usage
0xB2 Record (K439), 1 while pressed.

#### K442. G6b: xbox_btgp built; the scripts and patches carry it (2026-12-30, Compiled, scripts tested)
`build-modules.sh` builds `xbox_btgp.ko` (`89fff55d102dc48f`) with no
warnings, after `opt_kbd.h` was added to its `SRCS` (the first build
stopped there); the other modules identical to those in
`/boot/kernel.btupdate`, apart from `ubtbcmfw.ko`, which this project
does not install. `kldxref -d` on a scratch copy: module
`xbox_btgp_hidbus`, depending on `hid`, `hidbus`, `hidmap`, `hgame` and
`evdev`, and one hidbus PnP entry. `bthid_fake` compiles with the new
test (`-g` runs only the gamepad tests). `install-bth.sh`,
`remove-bth.sh -K`, `bth`'s `required_modules`, `make-patches.sh`
(the three patches made again: 26, 33 and 33 files), README.md's
"Patching by hand" and settings.md's hand steps carry `xbox_btgp`.
`tools/tests/install-test.sh`: 112 passed, 0 failed;
`tools/tests/patches-test.sh`: 47 passed, 0 failed. Not yet run: the
module loaded, and `bthid_fake -g` (testing.md stage 2, K443).

#### K443. Stage 2 test: xbox_btgp with fake devices (2026-12-30, Tested on the laptop)
On `kernel.btupdate`, `hidraw` and `hgame` already loaded, each root step
asked first: (1) `kldload obj/modules/xbox_btgp.ko`; (2) `bthid_fake -g`
as root, which makes fake devices only (a gamepad, the Xbox controller
with its vendor and product, and the same with another product) and
grabs their input devices; (3) `kldunload xbox_btgp`. The real
controller keeps `hgame0` throughout: a driver loaded later does not
take over a device already attached. If the laptop stops: restart, the
normal boot loads nothing of this.

**Result: passed.** `kldload` of `xbox_btgp.ko` (`89fff55d102dc48f`):
no kernel message; `hgame.ko`'s references went from 1 to 2. The real
controller kept `hgame0` on `hidbus6`. `bthid_fake -g`: 77 checks, 0
failed. The gamepad without vendor or product still got `hgame`; the
fake Xbox controller got `xbox_btgp0`, not `hgame`, offered the eleven
button codes, `KEY_RECORD`, the hat, the sticks from 0 to 65535 with
flat 2048 and the triggers from 0 to 1023; every button, Share, both
triggers, both sticks and six hat values (1, 3, 5, 7, 2 and 0) gave the
codes and values the map says; the same Report Map with product 0x0b12
got `hgame1`, not `xbox_btgp`. Every fake device detached cleanly, with
no kernel error. `kldunload xbox_btgp`: `hgame.ko` back to 1 reference;
the real controller, mouse and keyboard still connected.

#### K444. Laptop test: xbox_btgp with the real controller (2026-12-30, Tested on the laptop, steps 1 to 3)
On `kernel.btupdate` (`15.1-RELEASE-p8`), each root step asked first.
`install-bth.sh -n` shows two changes only: `xbox_btgp.ko`
(`89fff55d102dc48f`) added to `/boot/kernel.btupdate` with `kldxref`,
and `/usr/local/etc/rc.d/bth` (`19b8f973df54e72e`, kept in
`/var/backups/bth`) replaced by the one that also loads `xbox_btgp`
(`0629dcf137b320a5`). (1) `tools/install-bth.sh`; (2) `service bth
restart`, which stops `bluetoothd` (the input devices go) and starts it
again, loading `xbox_btgp`; the controller woken by its Xbox button if
it does not come back by itself; (3) check that it attaches as
`xbox_btgp`, not `hgame`, and the owner tries every control with the
scratch reader on its input device, triggers and Share included; mouse
and keyboard back; (4) later, asked separately, a restart of the laptop
with the controller connecting by itself. Way back: `cp
/var/backups/bth/bth /usr/local/etc/rc.d/`, `rm
/boot/kernel.btupdate/xbox_btgp.ko`, `kldxref /boot/kernel.btupdate`,
then a restart (a module in use is not unloaded).

**Result of steps 1 to 3: passed.** (1) `install-bth.sh`, asked: only
the two planned changes, the old `bth` kept in `/var/backups/bth`. (2)
`service bth restart`, asked: within 12 s `xbox_btgp.ko` was loaded
(`hgame.ko` 2 references) and all three devices back by themselves; the
controller became `bthid0` (vendor `0x045e`, product `0x0b13`) with
`xbox_btgp0` "Xbox Wireless Controller Gamepad" on `hidbus4`, not
`hgame`; `/dev/input/event10`, `root:games` 0660, offering `ABS_X`,
`ABS_Y`, `ABS_RX`, `ABS_RY` (0 to 65535), `ABS_Z`, `ABS_RZ` (0 to 1023),
the hat and 12 keys. Until the controller's first report after
connecting, every axis reads 0. (3) The scratch reader, as an ordinary
user, while the owner pressed each control: A `BTN_SOUTH`, B
`BTN_EAST`, X `BTN_WEST`, Y `BTN_NORTH`, bumpers `BTN_TL` and `BTN_TR`,
View `BTN_SELECT`, Menu `BTN_START`, stick clicks `BTN_THUMBL` and
`BTN_THUMBR`, Share `KEY_RECORD`; left stick up `ABS_Y` 0 and right
`ABS_X` 63,544; right stick up `ABS_RY` 5,432 and right `ABS_RX`
65,535; the D-pad up, right, down and left each the right direction
and centred on release; left trigger `ABS_Z` from 31 smoothly to 1023
and back to 0, right trigger `ABS_RZ` from 34 to 1020 and back. The
Xbox button gave nothing at the first, quick press; held about half a
second, three times, it gave `BTN_MODE` down and up each time. Mouse
and keyboard reconnected and in use. Step 4, a restart of the laptop,
not yet done.

#### K447. A PS5 DualSense controller uses Classic Bluetooth (2026-12-30, Tested on the laptop)
The owner asked whether PS5 controllers use LE or Classic. FreeBSD's
`ps5dsense` (`main`, `sys/dev/hid/ps5dsense.c:257`) matches USB only,
so its source does not say. As an ordinary user, `btctl scan` with the
owner's controller in pairing mode (Create and PS held): two scans of
30 and 40 s found no controller; the third, 40 s, found one Classic
device of kind `gamepad` named "DualSense Wireless Controller", and no
LE device that could be it. No address recorded, nothing paired. So
it needs Classic HID, which is not built (roadmap Phase 3, step 1).

#### K452. G7a: the DualSense's HID record (2026-12-30, Tested on the laptop)
As an ordinary user, the controller in pairing mode and not paired: a
15 s `btctl scan` found it; `bthidcontrol -a <address> query` (S1, base)
read its HID and PnP Information records without pairing; the address
is not recorded. Name "DualSense Wireless Controller"; vendor 0x054c,
product 0x0ce6, version 0x0100 (the same product number as `ps5dsense`'s
one USB entry, K447); Control PSM 0x11, Interrupt PSM 0x13 (K450);
HIDReconnectInitiate TRUE, HIDBatteryPower TRUE, HIDNormallyConnectable
FALSE: the controller pages the host to reconnect, and the host must be
page scanning and accept it (K450, Table 5.7). `sdpcontrol search HID`
gave the service class 0x1124 and profile version 1.0 only. Report
descriptor, 320 octets (SHA-256 `4973a0e7c7f2cce7…`, kept outside the
repository), decoded: one Game Pad collection. Input report 1: X, Y, Z,
Rz as 8 bits each (0 to 255); a hat switch from 0 to 7 with a null
state; buttons 1 to 14; Rx and Ry as 8 bits each, all on Generic
Desktop, so all within what `hgame` maps (K432), and its hat starts at
0 as `hgame` expects (K437). On a vendor page 0xFF00: input report 0x31
of 77 octets with output report 0x31, and output reports 0x32 to 0x39;
on 0xFF80, 17 feature reports (IDs 0x05, 0x08, 0x09, 0x0B, 0x20, 0x22,
0x80 to 0x83, 0xF0 to 0xF2, 0xF4 to 0xF7). What the vendor reports hold,
and which report the controller sends by default, is not known: no
report has been received.

#### K456. G7b part 1: the Classic channels in the Casper service (2026-12-30, Tested, simulated)
`bluetoothd.casper`'s `l2cap_connect` switches on `sdp` (PSM 0x0001),
`hid-control` (0x0011) and `hid-interrupt` (0x0013) (K450, D455), as
docs/casper.md section 4 planned: Classic only; `encrypted` must be false,
since the kernel ignores it on a Classic PSM (K56); `mtu`, when given,
sets `SO_L2CAP_IMTU` (a 16-bit value, `ng_l2cap_cfg_opt_val_t`), with the
kernel's default of 672 already what HIDP asks (5.2.3.1), so
`priv_l2cap_connect()` gains channel numbers but no MTU argument. The
socket is bound with `BDADDR_BREDR` for these (the kernel's bind ignores
the type) and connects to the PSM with CID 0. `att` and `smp` unchanged.
`l2cap_listen` still refuses everything (G7c). Built as an ordinary user
with `tools/build.sh`: no compiler warnings; `kyua test` 353 of 354
(`sandbox_test:drop` skipped, needs root). `priv_test` (12 cases): the
three names refused for LE peers ("Classic only"), with `encrypted` true
("no effect"), and with an MTU of 47 or 65536; through the separate
service too; near-miss names (`SDP`, `hid`, `hid-control `,
`hid_interrupt`) still "not switched on". A connect that succeeds is not
tested: it would page a real device, and comes with the laptop test of
G7b. Only compiled and unit-tested; nothing installed.

#### K458. G7b part 2: the SDP client (2026-12-30, Tested, simulated)
New `sdp.c` and `sdp.h` in `bluetoothd`, written from Core v7.0 Vol 3
Part B (K457), HIDP (K450) and DI; nothing adapted from `libsdp`. A
state machine like `att.c`: the caller sends what it is given on the
`sdp` channel (K456) and feeds back each packet; one
SDP_SERVICE_SEARCH_ATTR_REQ for one service class and up to 8 attribute
ranges, continued with a new TransactionID and the state given until the
answer is whole. MaximumAttributeByteCount is the incoming MTU less 24
(header, count, 17 octets of state), so each response fits; an MTU under
48, L2CAP's least, is refused. Our own limits, none from the
specification: the answer at most 8192 octets (a HID descriptor is at
most 4096 in `bthid`), 64 requests, 10 s per response. Refused, ending
the query: a short or wrong-length PDU, another TransactionID, an
unexpected PDU ID, a count over the maximum or past the end, state over
16 octets or not filling the PDU, anything unasked (EPROTO);
SDP_ERROR_RSP (EIO, its code kept). The reader takes data elements with
the sizes Table 3.1 allows and lengths that fit; 16-bit UUIDs in all
three sizes against the Base UUID; walks a whole AttributeLists, any
framing error EPROTO; unknown attribute values are never descended into.
A HID record is used only with Control 0x11, Interrupt 0x13 and a Report
descriptor of 1 to 4096 octets; optional attributes of the wrong type
are ignored. A PnP record needs its four values; the primary one wins.
Not connected to `classic.c` yet (part 4). Built as an ordinary user, no
compiler warnings (`-Werror`). New `sdp_test`, 18 cases: the request
octet by octet; the DualSense's own descriptor (K452) in a record, whole
and in 37-octet pieces cut through elements; 15 damaged responses; the
server's error; unasked packets; a device that never answers (not
before 10 s, then ETIMEDOUT); send failures; too much data and too many
requests; every type with every size index; lengths one short and
4 GiB; UUIDs and booleans; unusable HID records and one usable after
them; an alternative of stacks; PnP choice; every octet of the
DualSense answer changed to 9 values, every truncation, and 20,000
random answers. The first run failed two cases, both in the code: an
MTU of 47 was taken, and a query ended by an unasked packet could still
be started; both fixed. `kyua test` 371 of 372 (`sandbox_test:drop`
skipped, root); the same under ASan and UBSan with K161's flags (102
compiles with them), no report. Only compiled and unit-tested.

#### K459. G7b part 3: the saved SDP record (2026-12-30, Tested, simulated)
As D456: `device_store.c` keeps `<id>.sdp` beside `<id>.cache`, saved,
read and deleted by the same code (now `blob_save()`, `blob_delete()`,
`blob_load()`, with the cache's functions calling them unchanged), with
its own limit of 8192 octets; `forget` deletes `.sdp` and `.sdp.tmp`
before the device file, and a load deletes an unfinished `.sdp.tmp`.
The device file's format and version are unchanged. `sdp.c` gains
`sdp_hid_save()` and `sdp_hid_restore()`: "BTSD", version 1, the PSMs,
parser version, subclass, country, five booleans as 0, 1 or 0xff, the
supervision timeout, the descriptor's length and bytes, then FNV-1 of
all before it, little-endian as `hogp.c`'s cache (same `fnv_hash.h`,
public domain); a record is saved and restored only if usable (PSMs
0x11 and 0x13, a descriptor of 1 to 4096 octets) and every part holds.
At most 4122 octets. Nothing calls these yet (part 4). Built as an
ordinary user, no compiler warnings. New cases: `sdp_test:saved` (the
DualSense's record read back the same; each of its octets changed
refused by the checksum; every cut and one octet more; magic, version,
each PSM, each flag and the length wrong and re-sealed, each refused;
unusable records and a buffer one short not saved; a 4096-octet
descriptor fits exactly), `device_store_test:sdp_files` (saved and read
beside the cache; too long deleted and logged, the cache left; open to
others refused; delete; limits; an unfinished one deleted by a load;
forget removes all), and `.sdp` names left alone by a load. `kyua test`
373 of 374 (`sandbox_test:drop` skipped, root); the same under ASan and
UBSan, no report. Only compiled and unit-tested.

#### K460. G7b part 4a: the SDP records read on a connection (2026-12-30, Tested, simulated)
As agreed in the session: `classic_conn.c`, new, makes the Classic
engine's connections. `classic_connect(c, req, dev, addr)` opens the
`sdp` channel through the Casper service (K456) from the adapter's
address, which the daemon now gives with `classic_local()` from
`le_addr()`; the kernel pages the device and makes the link, and a
paired device's link is secured by `classic.c` as before (K293). The
channel's socket is watched in the engine's kqueue (writable: connected,
checked with `SO_ERROR`; then readable). The HID record (service class
0x1124: the protocol lists, then attributes 0x0201 to 0x020E) is asked,
then the PnP Information record (0x1200: 0x0201 to 0x0205), the channel
closed, `ENGINE_SDP` (dev, error) queued, then `ENGINE_DONE` for the
request. ENOENT: no usable HID record, and no PnP question. A failed or
empty PnP question is not a failure: the record is kept without vendor
numbers. Our own limit of 30 s on the channel's opening; `sdp.c`'s 10 s
on each request. Refused through `ENGINE_DONE`: ENOTSUP before set-up,
ENXIO without the adapter's address, EBUSY for a device already being
connected, ENOSPC past 4 at once; EINVAL for device 0. Freeing the
engine cancels each (ECANCELED). The engine holds up to 8 records, the
oldest replaced; `classic_sdp_get()` gives one in `sdp_hid_save()`'s
form with its PnP values (`struct engine_pnp`, new in engine.h, so
events stay small), and `classic_sdp_set()` takes a saved one back
(for part 4c). The daemon, on `ENGINE_SDP` without error for a paired
device, saves `<id>.sdp` (D456) and, if the vendor numbers were issued
by USB (source 2), the device file's `hid` line, as for LE. `struct
classic` moved from `classic.c` to `classic_impl.h`, unchanged but for
the new fields; `rearm()` and `classic_run()` take in the connections'
timers and sockets; the connection functions are named `cconn_*`, as
`le_conn.c` already has a `conn_timeout()`. Nothing calls
`classic_connect()` yet (part 4c). Built as an ordinary user, no
compiler warnings. New cases in `classic_test` (the test plays the
device's SDP server over a socket pair): `connect_sdp` (the DualSense's
records end to end: the channel to its address from ours, Classic, not
"encrypted"; HID then PnP; the channel closed; the record and USB-IF
numbers read back), `connect_refused`, `connect_open_timeout` (not
before 30 s), `connect_open_fails`, `connect_no_hid`, `connect_no_pnp`
(empty, and SDP_ERROR_RSP), `connect_sdp_timeout` (not before 10 s),
`connect_dropped` (ENOTCONN), `connect_damaged` (EPROTO, nothing held),
`sdp_records` (given back, damaged refused, the oldest replaced past
8); in `daemon_test`, `classic_sdp` (the address given; an error saves
nothing; saved with USB's numbers, the rest of the device kept;
numbers from the SIG not saved; nothing for an unknown device; forget
deletes the file). The DualSense's descriptor moved to `tests/ds_desc.h`,
shared by `sdp_test` and `classic_test`. The first run found two
mistakes in the new tests, not the code (a closed channel read as a
request; the set-up's own ECANCELED on freeing), both fixed. `kyua
test` 384 of 385 (`sandbox_test:drop` skipped, root); the same under
ASan and UBSan, no report. Only compiled and unit-tested.

#### K462. G7b part 4b: the HID channels (2026-12-30, Tested, simulated)
As agreed in the session, GET_REPORT and SET_REPORT included. `classic.c`
keeps a table of up to 16 ACL links (handle, address, encrypted), from
Connection Complete (its Encryption_Enabled), Encryption Change and
Disconnection Complete, and tells `classic_conn.c`; securing (K293) is
unchanged. `classic_connect()` now refuses a device without a link key
(EACCES, HIDP 5.4.3), opens the `sdp` channel (which makes the link),
reads the records unless the engine holds them (then no ENGINE_SDP),
waits until the link is encrypted (EACCES if encryption fails, ENOTCONN
if the link goes), opens HID Control, then HID Interrupt, closes the
`sdp` channel only then (so the link is never without a channel), and
says ENGINE_CONNECTED, then ENGINE_DONE; 30 s at each step; EISCONN if
connected; up to 8 connections. DATA Input on Interrupt becomes
ENGINE_HID_REPORT (index 0) without its header; anything else, and
anything on Control unasked, is dropped; reports over 512 octets are
dropped and logged (the engine's events; the DualSense's largest input
report is 77 octets and its ID, K452). `classic_hid_send()` sends DATA Output on Interrupt.
`classic_hid_get()` and `classic_hid_set()` send GET_REPORT (the ID only
if not 0) and SET_REPORT on Control, one at a time (EBUSY), 5 s
(ETIMEDOUT); DATA of the asked type answers GET as ENGINE_HID_ANSWER, new,
then ENGINE_DONE; HANDSHAKE results become 0, EBUSY, EINVAL, EOPNOTSUPP or
EIO, and SUCCESSFUL or the wrong type for a GET, EPROTO (K461 for the
octets). Either channel closing, the link going, or VIRTUAL_CABLE_UNPLUG
from the device (logged; its bond is G7d's) ends the connection:
Interrupt, then Control closed, a question pending ENOTCONN, then
ENGINE_DISCONNECTED. `classic_disconnect()` does the same, or gives up a
connection being made (ECANCELED). Freeing the engine cancels questions
and connecting, without ENGINE_DISCONNECTED. In the daemon: on
ENGINE_CONNECTED for a Classic device, the input device is made from the
engine's record with the new `hid_attach_map()`, the vendor numbers if
USB issued them, and its abilities noted; `hid.c` keeps descriptors of
up to 4096 octets (was 512); output reports for Classic devices go to
`classic_hid_send()`; SET and GET from the kernel, while the link is up,
go to the Classic engine through `hid_set_ask()` and are answered with
`hid_answer()` (data from ENGINE_HID_ANSWER; a GET done without data,
EIO); LE devices' stay EOPNOTSUPP, as before. Built as an ordinary user,
no compiler warnings. In `classic_test` (the test plays the three
channels over socket pairs and the link over the fake adapter):
`connect_sdp` now goes on to the channels, in order, after the link is
encrypted, and checks EISCONN; new `connect_held` (a record held: no SDP
question; a link encrypted before the connect), `connect_hid_fails`
(encryption refused, never encrypted in 30 s, the link gone while
waiting, Control refused, Interrupt failing), `hid_reports`,
`hid_get_set` (the request octets, the answer, every HANDSHAKE result,
EBUSY, EPROTO, 5 s, malformed), `hid_down` (Interrupt closed with a
question pending, Control closed, the link gone, unplug,
`classic_disconnect()`, freed with a question pending); the 4a cases
reworked for a paired device; in `daemon_test`, `classic_hid` (a
600-octet descriptor and USB's numbers given to bthid; input; output to
the Classic engine, not LE; GET answered with its data; SET's error; a
GET done without data; refused at once; ENOTCONN after the link went).
Mistakes found on the way were in the new tests (events checked before
the engine had run; a stale test store left by running `daemon_test`
outside kyua, removed). `kyua test` 390 of 391 (`sandbox_test:drop`
skipped, root); the same under ASan and UBSan, no report. Nothing calls
`classic_connect()` yet (part 4c). Only compiled and unit-tested.

#### K463. G7b part 4c: the wiring (2026-12-30, Tested, simulated)
As agreed in the session. In the daemon: `connect` for a paired Classic
device goes to `classic_connect()` (new `classic_connect_now()`), not LE;
the engine's EISCONN is `ok`, EACCES `rejected` (EAUTH), ENOENT (no HID
record) `failed` with a log line, the others as LE's (`unreachable`).
`disconnect` for one calls `classic_disconnect()` and replies at once; no
reconnect list. `forget` drops the engine's record (`classic_sdp_set()`
with length 0, new) and ends its connection. After a Classic pairing, a
device whose Class of Device has major class 0x05 (Peripheral, as
`daemon_class_word()` already reads it) is connected once with no client
waiting (req 0; a failure is logged); others, such as the speaker, are
not. Once the Classic engine is set up, each paired Classic device's
`<id>.sdp` is given to it, with the device file's vendor numbers
(`give_sdp_records()`). In the engine: a record given back is marked not
read in this run; a connection made from one reads it again once, after
ENGINE_CONNECTED, on the still open `sdp` channel (D456); ENGINE_SDP
follows and the daemon saves it; if the connection is up the daemon
calls `classic_hid_up()` again, and `hid_attach_map()` makes the input
device anew only if the descriptor changed. A reading again that fails
(the channel closed, 10 s of silence) leaves the connection; one cut by
the connection ending gives ENGINE_SDP (ENOTCONN) before
ENGINE_DISCONNECTED. `cconn_timeout()` rewritten to fold every deadline a
connection has (a question and a reading at once). docs/client.md says
how `connect` and `disconnect` work for Classic HID, and that the
DualSense, which is not normally connectable, answers only in pairing
mode until G7c. Built as an ordinary user, no compiler warnings. In
`classic_test`: `connect_held` now checks the reading again and that the
next connection reads nothing; new `reread` (channel closed, silence,
a changed record kept, a record dropped, disconnected while reading).
In `daemon_test`: new `classic_connect_wiring` (a gamepad connected after
pairing, not on LE; connect's four answers; disconnect; forget dropping
the record), `classic_sdp_given` (given at start with the vendor
numbers; the same record read again keeps the input device, a changed
one makes it anew); `classic_pair_saved` now checks the speaker is not
connected. `kyua test` 393 of 394 (`sandbox_test:drop` skipped, root);
the same under ASan and UBSan, no report. Only compiled and
unit-tested.

#### K464. Laptop test: the DualSense over Classic HID (2026-12-30, Tested on the laptop)
G7b part 5. On `kernel.btupdate` (`15.1-RELEASE-p8`), each root step
asked first; userland only. `tools/build.sh -y`: `bluetoothd`
`421b2c0b385bc549`, `btctl` `7a90726ef47684db`, no compiler warnings.
`install-bth.sh -n` shows one change: `/usr/local/sbin/bluetoothd`
replaced (was `c4b696b61b660fbd`, kept in `/var/backups/bth`); the
modules, `btctl` and `rc.d/bth` are already the same. (1)
`tools/install-bth.sh`; (2) `service bth restart` (the mouse, keyboard
and Xbox controller drop for a few seconds and come back by themselves;
the Xbox controller woken by its button if not); (3) the DualSense put in
pairing mode, `btctl scan`, then `btctl pair <id> -y`; `bluetoothd`
connects it once by itself after pairing (Class of Device major 0x05);
(4) check: `btctl devices` shows it connected; `dmesg` shows `bthid` and
`hgame` attaching (`ps5dsense` matches USB only); the `.sdp` file and
`hid` line written; the owner tries the sticks, triggers, d-pad and
buttons with the scratch reader on its input device; the mouse,
keyboard and Xbox controller unaffected; (5) `btctl disconnect`: the
input device's link goes down; (6) noted only: pressing PS later is not
expected to reconnect it (it is not normally connectable, and incoming
connections are G7c). Addresses kept out of the log. Way back: `cp
/var/backups/bth/bluetoothd /usr/local/sbin/`, then `service bth
restart`; `btctl forget` removes the DualSense.

**Result: passed.** (1) `install-bth.sh`, asked: only `bluetoothd`
replaced. (2) `service bth restart`, asked: the stop worked, the start
failed in `rc.subr`'s module check: `xbox_btgp` is registered as
`hidbus/xbox_btgp`, so `kldstat -m xbox_btgp` failed, and loading it
again was refused (it was loaded): `bluetoothd` was not running.
`service bth forcestart`, asked, started it; the mouse came back, the
K580 and the Xbox controller after a key and the Xbox button. Fixed by
D465 (K466), `bth` no longer loading the driver; its new `rc.d/bth`
installed (`install-bth.sh -x`, asked) and `xbox_btgp` added to
`kld_list` in `/etc/rc.conf` (`sysrc`, asked). (3) The DualSense in
pairing mode, found by a 12 s scan, `btctl pair -y`: `paired`;
`bluetoothd` connected it by itself: `btctl devices` `paired, connected
… (classic) [gamepad]`; `bthid1` with vendor 0x054c, product 0x0ce6 from
its PnP record, `hidbus5`, `hgame0` "DualSense Wireless Controller
Gamepad", `/dev/input/event14` (group `games`), axes X, Y, Z, Rx, Ry, Rz
(0 to 255), the hat, 14 buttons. (4) The owner pressed every control
with the scratch reader on it: Square, Cross, Circle, Triangle buttons 1
to 4; L1, R1 5, 6; L2, R2 7, 8, with Rx and Ry moving smoothly 0 to
about 250; Create, Options 9, 10; L3, R3 11, 12; PS 13; the touchpad
press 14; left stick X and Y; right stick Z and Rz; the d-pad right in
every direction (its hat starts at 0, so K437 does not apply). The
layout is `hgame`'s generic one (joystick button codes, right stick on
Z/Rz, triggers on Rx/Ry); a driver for it is not part of G7b. The mouse
stayed connected. Read as root, asked: `<id>.device` (242 octets) and
`<id>.sdp` (346 octets), both 0600; the `hid` line `054c 0ce6 0100`.
Logged once: `bthid: …: held keys will not be released: Report Map not
understood` (bthid's release of held controls on link loss does not
cover this Report Map; normal use unaffected). (5) `btctl disconnect`:
`paired`, not connected; `event14` kept with its link down. The kernel
logged twice `unexpected L2CAP data packet. Invalid channel state,
cid=68, state=5`: state 5 is waiting for the device's Disconnection
Response (`ng_l2cap.h`), so a report sent after our request was dropped;
harmless. `btctl` answered with LE's wording ("it stays away until
btctl connect or until bluetoothd restarts"), not true for Classic,
which has no reconnect list: to be reworded. (6) PS pressed: not
reconnected, as expected (the device connects to us; G7c). Not tried:
`btctl connect` by itself, which the connection after pairing shares
(`classic_connect_now()`).

#### K466. xbox_btgp made optional (2026-12-30, Tested, scripts)
D465. `build-modules.sh`: all modules rebuilt, no compiler warnings.
`tools/tests/install-test.sh`: 119 passed, 0 failed, with new checks: no
`xbox_btgp.ko` without `-x`, the installed `bth` not loading it, `-x`
installing it, a copy left without `-x`, `-r` warning that it would go
and not keeping it, `remove-bth.sh -K` removing it. `make-patches.sh`
run: the three main patches no longer carry it; `xbox_btgp.patch`, 2
new files. `tools/tests/patches-test.sh`: each base patched, then
`xbox_btgp.patch` applied with patch(1) and git apply, the same as
`freebsd/`; the 15.1 tree patched with both and every module built the
same as `build-modules.sh`'s.

#### K471. G7c part 1: a Classic channel held until the link is encrypted (2026-12-30, Compiled)
D468. `ng_l2cap`: L2CA_ConnectInd gains `encryption`, the link's state
when the request came (the struct grows by one octet, so `ng_l2cap.ko`
and `ng_btsocket.ko` go together, as `install-bth.sh` installs them).
`ng_btsocket_l2cap.c`: a request to a socket listening with
`SO_L2CAP_ENCRYPTED`, on a BR/EDR link not yet encrypted, is answered
pending (0x0001, status authentication pending 0x0001) and its new
socket held (`NG_BTSOCKET_L2CAP_HELD`, state W4_ENC_CHANGE, out of
`accept()`'s sight until connected, as every incoming socket is); on
the link's encryption change it is answered successful and goes on as
before (configuration, then `accept()`), or, encryption off, refused
security block (0x0003); after 30 s without it, also security block
(the device waits at least 60 s, K470). A closed listener or socket
answers a held channel refused no resources (0x0004), because
`ng_l2cap` refuses an L2CA_Disconnect for a channel still awaiting our
answer. The report on the pending answer is told apart by its own flag
(`NG_BTSOCKET_L2CAP_PEND_SENT`): `ng_l2cap` reports answers in the
order sent, and the final one may follow at once. A lost link closes a
held socket as before (`ng_l2cap_con_fail()` sends L2CA_DisconnectInd
for every channel). Nothing changes for a listener without the option,
nor for LE. Not done, noted: GAP 5.2.2.2's last rule (a Secure Simple
Pairing device asking before encryption has its link dropped) is not
applied: the request is held instead, which also serves devices that
ask at once while the Classic engine secures the link; the laptop test
will show what the DualSense does. A link encrypted at its setup
(Security Mode 3) is not known to `ng_l2cap` (its `encryption` starts
at 0 and only an Encryption Change sets it), so its channel would be
refused after 30 s; this project does not use that mode
(Write_Authentication_Enable does not apply with Secure Simple Pairing,
K469). `ng_btsocket(4)` documents `SO_L2CAP_ENCRYPTED`, before not
there at all. `build-modules.sh`: no compiler warnings (a first run
stopped at two missing semicolons in the new prototypes). Patches
regenerated; `patches-test.sh` 61 passed, 0 failed (each base patched,
the 15.1 tree's modules built the same). The userland suite 393 of 394
(`sandbox_test:drop` skipped, root). Only compiled: nothing loaded; the
held path needs part 2's listener and a device (part 4).

#### K472. G7c part 1 fixed: base's interfaces kept, and checked (2026-12-30, Compiled; Tested by script)
The owner asked whether our kernel changes are backwards compatible
with the base stack. Part 1 (K471) had grown L2CA_ConnectInd from 12 to
14 bytes (`ng_l2cap.h`, until then the same as 15.1's), so a mix of our
`ng_l2cap.ko` with a stock `ng_btsocket.ko`, or the reverse, would have
refused every incoming L2CAP channel; ROADMAP 3.9 says messages keep
their layout. With the owner's agreement: the field is gone and
`ng_l2cap.h` is stock again. Instead `ng_l2cap_l2ca_con_ind()` sends the
existing L2CA_EncryptionChange right after the indication when the
link is already encrypted, and a listener with `SO_L2CAP_ENCRYPTED`
holds every Classic request until an encryption change (at once on an
encrypted link). Reading that path found part 1 would never have
worked: for a dynamic channel, stock `ng_l2cap_l2ca_encryption_change()`
leaves `lcid` 0, so `ng_btsocket_l2cap` never found the socket (only a
socket with CID 0, such as a listener, could match). It now carries the
channel's own ID (`ch->scid`, the ID an accepted socket keeps as its
`cid`); no program in base or ours reads that message. Also, a change
reaching a socket with `need_encrypt` and no timeout pending (a key
refresh on an open LE ATT socket, as before) no longer calls
`ng_btsocket_l2cap_untimeout()`, which asserts when there is none.
Our socket structure gains `ident` in padding: size 224 and every
field's offset as in 15.1, as `btsockstat` reads it.

New `tools/tests/layout-test.sh`, run by `patches-test.sh`: every
record of the public headers (`sys/netgraph/bluetooth/include`, as a
program includes them after `btsockstat`'s headers) laid out by clang
(`-fdump-record-layouts-complete`), against 15.1's (`tools/source.sh`):
same size and alignment, each of base's fields at the same offset with
the same type and name; and every macro (`cc -dM -E`) with the same
value. Added records, fields in padding and constants pass. Changes
made on purpose earlier are listed in the script with their records:
`ng_hci_node_up_ep`'s `reserved` named `le_pkt_size` (K206, same
layout); `ng_hci_le_connection_complete_ep`, whose Peripheral_Latency
is 2 octets (K113), so its later fields move and it grows from 18 to 19
octets; the SSP event mask constants (K20, K279, as in `main`) and the
LE ones (K163), 30 values in all. These three were not known as
exceptions to ROADMAP 3.9 until now (K236 had only read the changes);
the roadmap names them. 496 records compared. The test was shown to
fail with part 1's field put back, and with a constant renamed.
`build-modules.sh`: no compiler warnings. Patches regenerated (the main
patch one file smaller); `patches-test.sh` 62 passed, 0 failed. Only
compiled: nothing loaded.

#### K473. G7c part 2: the Casper service listens on the HID channels (2026-12-30, Tested, simulated)
`l2cap_listen` (`priv.c`) now opens a listening socket for
`hid-control` (PSM 0x0011) or `hid-interrupt` (0x0013), nothing else
(`sdp`, `att`, `smp` and unknown names refused, `ENOTCAPABLE`, logged).
Always with `SO_L2CAP_ENCRYPTED` (no argument for it), so the kernel
holds each channel until the link is encrypted (K472). Bound to the
given adapter address with the PSM; `bind` gives `EADDRINUSE` for
another socket with that PSM and address (K42), not logged. Listen
backlog 4, `SOCK_NONBLOCK`, close-on-exec. Rights: accept, read, write,
event, get socket options, socket and peer name, which an accepted
socket inherits (K44). Read in the kernel: a channel goes to the
listener bound to the exact address before one bound to any
(`ng_btsocket_l2cap_pcb_by_addr()`), so base `bthidd`, which listens
bound to any, would not get these channels while ours listen. New
client call `priv_l2cap_listen()`. Tests (`priv_test`): every refused
name; with Bluetooth sockets present (skipped without
`ng_btsocket`), directly and through the separate service process, on
an address no adapter has: the option reads 1; bound name and PSM;
`accept()` gives `EAGAIN` at once; rights exactly as listed, so
`setsockopt` and `connect` give `ENOTCAPABLE`; the same channel and
address again `EADDRINUSE`; another address, and the same one after
closing, allowed. A first run failed one check, `fcntl(F_GETFL)`, which
needs a right the socket rightly lacks; dropped. The suite 395 of 396
(`sandbox_test:drop` skipped, root), the same under ASan and UBSan
(`obj/san`), no reports. Not yet used by `bluetoothd` (part 3).

#### K474. G7c part 3: `bluetoothd` accepts a HID device connecting to it (2026-12-30, Tested, simulated; Read)
Looked up: Core Vol 4 Part E 7.3.18, Scan_Enable 0x00 no scans, 0x01
inquiry scan only, 0x02 page scan only, 0x03 both. The Classic engine
(`classic.c`, `classic_conn.c`):
- **Listening:** once set up and with the adapter's address, it opens
  `hid-control` and `hid-interrupt` with `priv_l2cap_listen()` (K473),
  tried once; on failure it logs "not listening for HID devices" and
  connections from here still work.
- **Who:** `classic_sdp_set()` now takes the device's address (the
  daemon passes the stored one), so the engine knows each saved record's
  device. A channel from an address without a saved record is closed,
  and logged.
- **Order (HIDP):** Control opens a connection in a new state,
  `K_CTL_IN`, for 30 s; Interrupt from the same device then makes it
  up, by the same path as a connection made from here (`go_up()`,
  factored out): `ENGINE_CONNECTED`, and no `ENGINE_DONE` when no
  request was made (`fail()` too sends none then). Interrupt first, a
  second Control, or Control while connected, closed and logged.
- **Collision:** a Control from the device while our own connection has
  not yet opened Control takes over: ours stops (its sdp channel
  closed), and our request ends `ok` once theirs is up; after our
  Control, theirs is closed.
- **Reading again** (D456): a record not read in this run is read over
  an sdp channel opened, once up, over the device's link, 30 s to open.
- **A wrong key** (HIDP 5.4.3.4.3): Authentication Complete failing on a
  paired device's link now disconnects it, reason 0x05 Authentication
  Failure, for any paired device; pairing outside a pairing was already
  declined.
- **Page scan** (HIDP 5.4.2): once a held record says
  HIDReconnectInitiate TRUE (kept per record), Read_Scan_Enable once in
  the run; with bit 1 (page scan) off, Write_Scan_Enable with it set,
  bit 0 (inquiry scan) kept, logged; never turned off here.
Tests (`classic_test`, a fake listener and accept on socket pairs):
`incoming_ok`, `incoming_refused`, `incoming_collision`,
`listen_fails`, `page_scan`; `secure_failed` now expects the
disconnect; the link helper answers a page scan check under way, since
the DualSense's record reconnects by itself. `daemon_test`: the address
given with the record. My test mistakes on the way: a helper name taken,
and two expectations missing the `ENGINE_SDP` of a reading again ended
with its connection, which the engine rightly sends. The suite 400 of
401 (`sandbox_test:drop` skipped, root), the same under ASan and UBSan,
no reports. `client.md` updated. Not run on the laptop yet (part 4).

#### K475. Laptop test: the DualSense connecting to us (2026-12-30, Tested on the laptop, steps 1 to 4)
A stage 3 test (`docs/testing.md`, section 6): `ng_l2cap.ko` and
`ng_btsocket.ko` change (K471, K472). Commit under test: the one that
records this plan. Built: `build-modules.sh` and `build.sh`, no
warnings. Dry run of `install-bth.sh -x`: `ng_l2cap.ko` 931b90e408976c8f
(replacing a9b848c4548d018c) and `ng_btsocket.ko` 828161787bc6a7f0
(replacing 8bc85960ee5fbd38) in `/boot/kernel.btupdate`, `kldxref`, and
`bluetoothd` cd5ed4f838233db8 (replacing 421b2c0b385bc549); the old
copies kept in `/var/backups/bth`; nothing else changes.
1. Install with `install-bth.sh -x`, as root. The running system keeps
   its loaded modules and `bluetoothd` until the restart.
2. Restart, choosing `kernel.btupdate` in the boot menu. This is also
   K444's step 4: `xbox_btgp` loaded by `kld_list` before the Xbox
   controller connects.
3. In a new session: `kern.bootfile`, the loaded modules and their
   files' hashes, `bluetoothd`'s log ("listening for HID devices",
   anything about page scan), the mouse and keyboard back.
4. The DualSense, paired with a saved record (K464): switched off, then
   PS pressed. Expected: it connects by itself, `btctl devices` shows it
   connected, `bthid` and `hgame` attach, the controls work; the log
   shows its link encrypted before "connected to us". Any kernel message
   about a held channel noted.
5. The Xbox controller woken: `xbox_btgp` attached (K444).
Way back: restart and choose nothing, which starts `/boot/kernel`; or
copy the two modules and `bluetoothd` back from `/var/backups/bth` and
restart.

Results. (1) and (2) done by the owner; afterwards `install-bth.sh -n
-x` found everything already installed. (3) `kern.bootfile`
`/boot/kernel.btupdate/kernel`; `kldstat -v`: `ng_l2cap.ko`,
`ng_btsocket.ko`, `bthid.ko`, `xbox_btgp.ko` and the rest loaded from
`/boot/kernel.btupdate`, the files' hashes as planned (`ng_l2cap`
931b90e408976c8f, `ng_btsocket` 828161787bc6a7f0), `bluetoothd`
cd5ed4f838233db8. `xbox_btgp` loaded at boot by `kld_list`, the first
half of K444's step 4. `bluetoothd`'s log: "Secure Simple Pairing turned
on", "classic: listening for HID devices", nothing about page scan, no
errors. No kernel message from L2CAP or the sockets. The KM BT5.0 back
24 s after `bluetoothd` started; the K580 not woken during the test.
(4) The DualSense switched off, then PS pressed, the laptop not touched:
it connected by itself. Log, in order: "a paired device asked for its
link key: given", "a link to a paired device encrypted" (22:38:50),
"device 4 connected to us" (22:38:51), `bthid` created, and once the
known "held keys will not be released: Report Map not understood"
(K464). `btctl devices`: `paired, connected … (classic) [gamepad]`;
`bthid1` (vendor 0x054c, product 0x0ce6), `hidbus5`, `hgame0`. No kernel
message about a held channel, nor any other from L2CAP. The owner found
the controls working, the right stick on Z and Rz and the triggers on
Rx and Ry: the controller's own Report descriptor names them so (K452),
`hgame` passes usages through unchanged (`sys/dev/hid/hgame.c:65-70`);
the layout K464 recorded, not a fault. FreeBSD's own drivers give the
standard layout instead (right stick ABS_RX and ABS_RY, triggers ABS_Z
and ABS_RZ): `ps5dsense` in `main` by replacing the descriptor, over USB
only (K477). (5) Not done: the Xbox controller was not at hand; to be done
when it is, with K444's step 4.

#### K479. G7d: virtual cable unplug both ways (2026-12-30, Tested, simulated)
As agreed in D478. **From the device:** `classic_conn.c`'s
`control_input()`, on HID_CONTROL VIRTUAL_CABLE_UNPLUG (0x15), drops a
pending GET or SET (ENOTCONN), sends no HANDSHAKE, closes Interrupt then
Control (ENGINE_DISCONNECTED, as before), then queues the new
ENGINE_UNPLUGGED; other HID_CONTROL from a device stay ignored. The
daemon, for a known device not being paired, forgets it with
`forget_dev()`, the body of `daemon_forget()` moved out unchanged but
for the Classic link: the file, the input device, the engine's record
(`classic_sdp_set()` with none) and its link key go and clients see it
removed, with nothing sent to the engine; while it is being paired it is
kept and logged. **From us:** the engine keeps HIDVirtualCable from the
record (`crecord.cabled`) and notes it when a connection comes up
(`cconn.cabled`). `daemon_forget()` now calls the new
`classic_unplug()`: for a connected device with a Virtual Cable it drops
a pending question and a reading again (ENGINE_SDP, ECANCELED), sends
HID_CONTROL VIRTUAL_CABLE_UNPLUG on Control, answers the request at once,
and waits in the new state K_UNPLUG, ignoring what the device sends,
until the device closes a channel, the link goes, or 2 s pass; then
Interrupt and Control are closed (ENGINE_DISCONNECTED). A disconnect
meanwhile is answered `ok` and changes nothing. Without a Virtual Cable,
or if the send fails, it is `classic_disconnect()`. Docs: client.md,
store.md section 6 and `btctl.1` (`forget`, `.Dd` December 30). Built as
an ordinary user (`tools/build.sh`), no compiler warnings; `bluetoothd`
e330349e97e9e2ae, `btctl` unchanged (7a90726ef47684db). Tests:
`classic_test:hid_down` now expects ENGINE_UNPLUGGED after an unplug from
the device, with a GET pending (ENOTCONN, only the GET on Control, no
HANDSHAKE), and SUSPEND from the device ignored; new
`classic_test:unplug`: with a Virtual Cable, the device closing
Interrupt, not closing (nothing at 1999 ms, closed at 2000 ms), the link
going, the engine freed (no event), and without one, nothing sent;
`daemon_test:classic_connect_wiring` expects `classic_unplug()` from
`forget`; new `daemon_test:classic_unplugged`: kept while being paired,
then forgotten (file, key, record, the removed event; no unplug or
disconnect of ours), a second unplug ignored, `forget` afterwards
ENOENT. On this system an AF_UNIX SOCK_SEQPACKET socket pair returned
the GET (2 octets) and the unplug (1 octet) together in one 3-octet
`recv()`, so the test reads them by length. `kyua test` 402 of 403
(`sandbox_test:drop` skipped, root); the same built with K161's flags,
`MAKEOBJDIRPREFIX` `obj/san`, every compile with them: 402 of 403, no
AddressSanitizer or UndefinedBehaviorSanitizer report. Only compiled and
unit-tested; the laptop check of D478 is still to come.

#### K480. Laptop check of G7d (2026-12-30, Tested on the laptop)
On `kernel.btupdate`, each root step asked. `install-bth.sh -n -x`:
only `bluetoothd` (e330349e97e9e2ae, replacing cd5ed4f838233db8) and
`btctl.1` (8ac38b76bf34da5a) change, the old copies in
`/var/backups/bth`; installed with `install-bth.sh -x`, `service bth
restart` (23:10:00): "listening for HID devices"; the KM BT5.0 and the
K580 back at once. (1) The DualSense, PS pressed: connected to us
(link key given, encrypted, "connected to us"), `bthid`, as K475.
(2) `btctl forget` with it connected: `ok`; logged "classic: device 4
unplugged" (23:19:23), so the unplug was sent: its saved record said
HIDVirtualCable TRUE. The kernel logged four times "unexpected L2CAP
data packet. Invalid channel state, cid=70, state=5" (reports after our
close, as K464). Whether the device closed Interrupt or the 2 s ran out
is not logged. (3) PS pressed, not in pairing mode: nothing in the log,
with page scan on (`hccontrol read_scan_enable` 0x2); a device still
holding its bond would have asked for a link key, logged "an unknown
device asked for a link key: declined" (`classic.c`). So the DualSense
most likely deleted its bond, as HIDP 3.1.2.2.3 asks; indirect, since
its memory cannot be read. (4) Paired again: a first `btctl pair … -y`
run while a 40 s `btctl scan` was still going said `paired`, but the
connection after pairing failed ("SDP: Device busy", then "not connected
after pairing"); `btctl connect` once the scan had ended: "a paired
device … not authenticated (status 0x5): disconnected", `unreachable`:
the DualSense refused the new key, probably because its HID channels
never opened, so its Virtual Cable was not established (HIDP 4.5.1) and
it did not keep the pairing; our side dropped the link and did not pair
(HIDP 5.4.3.4.3). That record forgotten (nothing sent, not connected).
In pairing mode again, a 12 s scan ended first, then `btctl pair … -y`:
`paired`, connected by `bluetoothd`, `bthid2`, `hgame0`; the owner found
the controls working; mouse and keyboard connected throughout. (5) Read
as root, asked: the first 20 octets of the new `<id>.sdp`: magic and
version 1, PSMs 0x0011 and 0x0013, parser version 0x0111, subclass 0x08,
country 0, then HIDVirtualCable 1, HIDReconnectInitiate 1,
HIDBatteryPower 1, HIDNormallyConnectable 0, HIDBootDevice 0,
supervision timeout 0x1f40. **Correction:** D478 and the G7d row said the
DualSense's HIDVirtualCable is FALSE, from `tests/ds_desc.h`; that value
came from the tests' own record (`sdp_test.c`, `ds_answer()`, whose
flags are left unset), not from the device, which says TRUE. Follow-up,
not part of G7d: pairing while a scan is running leaves a Classic HID
device paired on our side only.

#### K484. G7e: Classic connections pause the scan (2026-12-30, Tested, simulated)
As agreed in D483. **The fault shown again first,** as an ordinary user,
with `bluetoothd` e330349e97e9e2ae, using the paired UE BOOM 2 (switched
off) rather than the DualSense, since the refusal comes before any page:
`btctl connect` while a `btctl scan 25` ran: "classic: device 2: SDP:
Device busy", `unreachable`, in 0.00 s; once the scan had ended: "SDP:
Host is down", `unreachable`, after 5.12 s (a real page, timing out). So
the adapter refuses to page during an inquiry (EBUSY, K482's 0x0c most
likely). **The change:** `classic.c`'s pause for a pairing now also
covers connections: `paused()` is a pairing or `conn_hold` > 0, checked
where the inquiry and names stopped for a pairing (`inquire()`,
`inquiry_over()`, `name_next()`, `cancelled()`); `radio_free()` lets a
waiting pairing and waiting connections go once neither runs; new
`classic_hold()` (counts, cancels a running inquiry) and
`classic_unhold()` (the scan goes on when no one holds it).
`inquire()` while paused also answers a scan asked meanwhile, which
before could stay unanswered if asked during a pairing. In
`classic_conn.c`, `classic_connect()`, when no ACL link to the device
exists, holds the scan and either pages now (`page()`, the former body)
or waits in the new state K_WAIT until `cconn_go()`; the 30 s step
limit starts from the page; the hold ends when the sdp channel is open
(the link is up), when the connection fails, or when the device's own
Control channel replaces ours (G7c). Devices connecting to us and the
reading again over an existing link are unchanged. client.md notes it,
and that `virtual_oss`'s own connections are not covered. Built as an
ordinary user, no compiler warnings; `bluetoothd` 6f680e35441e0a60. New
`classic_test` cases: `connect_scan_paused` (cancel sent, no page until
it completes, then the page and the scan again, the connection made),
`connect_scan_fail` (the channel not opened: the request fails and the
scan goes on; refused while paging with no scan: a scan asked meanwhile
answered, started only after; freed while waiting: no page),
`connect_names_wait` (a name being asked is waited for, not cancelled),
`pair_then_connect_scan`. `kyua test` 406 of 407 (`sandbox_test:drop`
skipped, root); the same with K161's flags in `obj/san`: 406 of 407, no
ASan or UBSan report. Only compiled and unit-tested; the laptop check is
to come.

#### K485. G7e on the laptop, and the inquiry not yet started (2026-12-30, Tested on the laptop, then simulated)
On `kernel.btupdate`, each root step asked: `bluetoothd` 6f680e35441e0a60
(K484) installed with `install-bth.sh -x` (only it changed) and `service
bth restart`; the K580 back at once, the KM BT5.0 22 s later, once
woken. (1) `btctl connect` of the UE BOOM 2 (off) while `btctl scan 25`
ran: "SDP: Host is down", `unreachable`, after 5.12 s, as with no scan
in K484: paged, not refused; the scan ran to its end. (2) The DualSense
forgotten (not connected, nothing sent), put in pairing mode, found by a
40 s scan, `btctl pair … -y` 10 s in, the scan still running: `paired`,
but again "SDP: Device busy" and "not connected after pairing". Cause,
read in `classic.c`: `pair_end()` restarts the scan by sending Inquiry,
and `inquiring` became true only when its Command Status came back; the
daemon's connection after pairing came in between, found no inquiry,
held nothing back and paged, and the adapter, by then inquiring,
refused. A pairing asked at that moment had the same gap. **Fix:**
`inq_pending`, from the Inquiry sent until its status; `radio_free()`,
`pair_go()`, `classic_hold()`, `classic_unhold()`, `pair_end()` and a
scan turned on treat it as an inquiry under way; `inquiry_started()`,
when the inquiry has started while a pairing or connection waits or the
scan was turned off meanwhile, cancels it at once, and when it failed
lets those waiting go on. New `classic_test:connect_inquiry_pending`: a
connection after pairing while the Inquiry is pending pages only once it
has started and been cancelled; a pairing likewise; a scan turned off
then cancelled once started. Built as an ordinary user, no warnings;
`bluetoothd` 5932445ba3631deb. `kyua test` 407 of 408 (`drop` skipped,
root); with K161's flags in `obj/san` 407 of 408, no ASan or UBSan
report. The DualSense is left paired on our side only, to be forgotten
and paired again with the fix installed.

#### K486. Laptop check of G7e (2026-12-30, Tested on the laptop)
On `kernel.btupdate`, each root step asked: `bluetoothd` 5932445ba3631deb
(K485) installed with `install-bth.sh -x` (only it changed), `service bth
restart`; mouse and keyboard back. The DualSense's record from K485
forgotten. (1) The DualSense in pairing mode, a 40 s `btctl scan`
started, `btctl pair … -y` 10 s in, the scan still running: `paired`,
then the connection after pairing at once: link key given, encrypted,
`bthid2` (vendor 0x054c, product 0x0ce6), `hidbus6`, `hgame0`; no
"Device busy"; the owner found the controls working. (2) `btctl
connect` of the UE BOOM 2 (off) during a 25 s scan: "SDP: Host is
down", `unreachable`, after 5.12 s, as in K485. The KM BT5.0, the K580
and the DualSense connected at the end.

#### K491. G7f: ps5dsense_bt built; the gamepad install apart (2026-12-31, Compiled; scripts tested)
`tools/build-modules.sh` builds `ps5dsense_bt.ko` (fcd5bf5799ad9cc9)
with the rest: 0 compiler warnings, `bthid_fake` with the new DualSense
test included. `tools/make-patches.sh`: `patches/ps5dsense_bt.patch`,
2 files, 172 lines; the main patches unchanged. `tools/tests/
patches-test.sh`: 79 passed, 0 failed, the new patch applied after each
base's with `patch -p1` and `git apply`, and built from a patched 15.1
tree, its `ps5dsense_bt.ko` the same as `build-modules.sh`'s. D490:
`tools/install-gamepads.sh` written; `tools/tests/gamepads-test.sh`, new:
28 passed, 0 failed; `tools/tests/install-test.sh` with `-x` gone: 118
passed, 0 failed. Its dry run on the laptop would put both drivers in
`/boot/modules` and noted the `xbox_btgp.ko` an earlier `-x` left in
`/boot/kernel.btupdate`. The laptop's `kern.module_path` is
`/boot/kernel.btupdate;/boot/modules;…`. Not yet run: `bthid_fake`'s
DualSense test (root, with the module loaded) and the controller itself.

#### K492. Laptop check of G7f (2026-12-31, Tested on the laptop)
Each root step asked. `install-gamepads.sh` put `xbox_btgp.ko`
(89fff55d102dc48f) and `ps5dsense_bt.ko` (fcd5bf5799ad9cc9) in
`/boot/modules`; the `xbox_btgp.ko` an earlier `-x` left in
`/boot/kernel.btupdate`, the same file, removed and `kldxref` run;
`ps5dsense_bt` added to `kld_list`; `kldload ps5dsense_bt` loaded it from
`/boot/modules/ps5dsense_bt.ko`. `bthid_fake -g`: two checks of the new
DualSense test failed, both faults of the test (the touchpad press
rightly sends nothing, so no frame came; the frame before the right
stick's left R2 pressed); fixed, then 147 passed, 0 failed (the gamepad,
Xbox and DualSense tests). The DualSense, pressed on, connected but kept
`hgame0` on the `bthid2` made before the module was loaded: no new
`bthid` device on reconnecting, so no new probe. `devctl detach hgame0`
worked, but the child could then not be named for `devctl attach`, and
`devctl rescan hidbus6` is not supported ("Operation not supported by
device"); `service bth restart` made the devices again, and the
DualSense, pressed on, got `ps5dsense_bt0` on `hidbus6`, no `hgame`. The
owner found the controls working, the right stick and triggers now
right. Mouse and keyboard back after the restart. Not yet checked:
`kld_list` loading it from `/boot/modules` at boot.

#### K494. A second headset: the JBL TUNE750BTNC plays (2026-12-31, Tested on the laptop)
`bluetoothd` 5932445ba3631deb (K485). The headset was found by
`btctl scan` only once in proper pairing mode: in four earlier scans,
with its blue light flashing twice and pausing, it did not answer
(the adapter's counters rose by 4 commands and 13 events in a 10 s
scan, so the inquiry ran). Found as `headset - (classic)`, no name yet;
`btctl pair … -y`: `paired`, listed as "JBL TUNE750BTNC". Each root step
asked: a line with its address and the name `jbltune750` added to
`/etc/bluetooth/hosts`; `virtual_oss` started as in settings.md with
`-P /dev/bluetooth/jbltune750`: link key given, link encrypted,
`/dev/dsp.bt` made. A tone written from the scratch folder without
setting a format (8-bit, 8 kHz, mono) was heard as a short beep, also
with the device held open to the end; a small program setting 16-bit,
2 channels, 48 kHz with `SNDCTL_DSP_SETFMT`, `SNDCTL_DSP_CHANNELS`,
`SNDCTL_DSP_SPEED` (`sys/soundcard.h`) played 5 s in 4.98 s, and the
owner heard the full tone. So a program playing to `/dev/dsp.bt` should
set its format, as players do. Also seen: once a name is in
`/etc/bluetooth/hosts`, `hccontrol read_connection_list` shows it in
place of the address. Two kernel messages about the headset's link,
"role_change: … ACL connection does not exist" and "unexpected
LP_DisconnectInd … con_handle=256", came around the connection; not
looked into. The owner's desktop mixer (PulseAudio) did not list the
headset: its `module-oss` was loaded for `/dev/dsp0` and `/dev/dsp1`
only, while `/dev/sndstat` listed `dsp.bt` under "Installed devices from
userspace". As the owner, `pactl load-module module-oss
device=/dev/dsp.bt sink_name=bt_headset playback=1 record=0` added the
output `bt_headset` (s16le, 2 channels, 48 kHz); settings.md now says so.
A generated 30 s tune, its format set, played smoothly, as the owner
heard. Sound from a website in the browser, through PulseAudio's
`bt_headset`, played smoothly too.

#### K495. Code review since K361, and items 1, 2 and 4 as small fixes (2026-12-31, Read; Tested on simulated devices)
A read-only review, asked by the owner, of the 129 commits since K361
(`ca7c630..c9bbc47`): mainly `classic_conn.c`, `sdp.c`, the scan holds in
`classic.c` (G7e), the held channel in `ng_btsocket_l2cap.c` and
`ng_l2cap_ulpi.c` (G7c), `xbox_btgp` and `ps5dsense_bt`, and the install
scripts. Checks first, on the unchanged tree: `tools/build.sh`, 0
warnings; `kyua test` 407 of 408 for `bluetoothd` (`drop` skipped,
root), 7 of 7 for `btctl`; the five script suites, 253 checks, all
passed; clang 19.1.7's `--analyze` on the changed daemon files, one
report (item 4). `shellcheck` is not installed, so the scripts were only
read.

Found good: `sdp.c` checks each length against what is left, caps the
sizes and checks the saved record whole on reading it back; the kernel
change is small and each path cites its specification; the drivers only
use hgame callbacks that do not touch hgame's softc (`hgame.c:85-112`,
`171-183` in S1a), so `struct hidmap` as theirs is safe.

Findings:
1. `install-gamepads.sh` ended with `kld_list="..."`, which copied as
   it stands replaces the modules already in the list.
2. `classic.c`'s "an inquiry or a name lookup running, or asked for" was
   written out in seven places; K485's fault was one such place without
   `inq_pending`.
3. `classic_conn.c`: `cconn_timer()` and `cconn_timeout()` each list the
   states with a step limit, and `>=` tests on `enum kstate` depend on
   its order. Not a fault now; left, a task if the owner wants it.
4. `hidp_send()` could return a stale `errno` after a short send (the
   analyzer's report); `rec_find()` cast `const` away; the HID PSMs were
   bare numbers twice in `sdp.c`; `start_ask()` had an unused argument.
5. In the kernel, a held channel's timeout replaces `ETIMEDOUT` with
   `EPERM` in a socket never accepted, and `NG_BTSOCKET_L2CAP_HELD_TIMO`
   sits among the flags. Left.

The owner agreed items 1, 2 and 4 as small fixes (D179):
1. The script, settings.md and README now give `sysrc kld_list+="..."`;
   the two checks in `gamepads-test.sh` match it.
2. `radio_busy()` in `classic.c` replaces the seven written-out tests;
   the tests that check only part of the state are left as they are.
3. `hidp_send()` returns `send()`'s error, or `EIO` for a short send;
   `rec_index()` gives a record's index, used where `const` is needed
   and in `rec_slot()` (where the analyzer otherwise reported a null
   dereference it imagined); `PSM_CONTROL` and `PSM_INTERRUPT` in
   `sdp.c`; `start_ask()` without `c`.

Results: `tools/build.sh` 0 warnings, `bluetoothd` 43ed7225da308735;
`kyua test` 407 of 408; with K161's flags in `obj/san`, 407 of 408 and
no ASan or UBSan report; `--analyze` on `classic.c`, `classic_conn.c`
and `sdp.c` silent; `gamepads-test.sh` 28 of 28 (its first run failed
twice, the test's `+` read as a regular expression; written `[+]`);
`patches-test.sh` 79 of 79 (the patches hold only kernel changes, so
they are unchanged). Not installed on the laptop.

#### K496. Task Q7: the connection steps named (2026-12-31, Tested on simulated devices)
K495's item 3, by the owner's "do item 3" (D494). In `classic_conn.c`,
before: `cconn_timer()` and `cconn_timeout()` each listed the steps
without a step limit (up, and the two SDP questions), and three tests
compared steps by order: `k->state >= K_SECURE` (the sdp channel closing
alone), `>= K_UP` (a log line's "connected") and, written out, the five
steps before our Control. After: `step_limited()`, `made()`,
`before_control()` and `past_records()`, each a switch naming all eleven
steps, no default; `sdp_asking()`; `end()`, `cconn_cancel_all()`,
`take()`, `cconn_input()`, `cconn_timer()` and `cconn_timeout()` use
them. Each set is the one the old test gave, step by step: `>= K_SECURE`
was K_SECURE, K_CONTROL, K_INTERRUPT, K_CTL_IN, K_UP and K_UNPLUG, now
`past_records()`; `>= K_UP` and "K_UP or K_UNPLUG" are `made()`; "not
K_UP, K_HID or K_PNP" (with K_FREE skipped first) is `step_limited()`.
`classic_impl.h` points from the enum to them.

Results: `tools/build.sh` 0 warnings, `bluetoothd` d2618a867121a80f;
`kyua test` 407 of 408 (`drop` skipped, root); with K161's flags in
`obj/san` 407 of 408, no ASan or UBSan report; `--analyze` on
`classic_conn.c` silent. A copy in the scratch folder with a twelfth
step, `K_NEW`, compiled with `-Wall`, gave "enumeration value 'K_NEW'
not handled in switch" once in each of the four. Not installed on the
laptop.

#### K497. Review of the tests; task Q8, the script tests' helpers in one file (2026-12-31, Read; Tested)
A read-only review, asked by the owner, of the tests for duplication:
the `bluetoothd` tests (28,158 lines), `btctl`'s, the three bthid test
programs in `freebsd/tests/sys/hid` (2,916 lines with
`bthid_descs.h`) and the five suites in `tools/tests`. Two checks:
every helper whose name appears in more than one file, with its bodies
compared, and every run of five lines repeated four or more times
within a file.

Found: most helpers shared by name differ in body (the fakes in
`classic_test.c` and `le_test.c` fake different interfaces; only
`fake_setsockopt` and `cmd` match), and the tests keep their own HCI
values by design (D191). Identical between files: `fclock` and
`preload` in `client_test.c` and `daemon_test.c` (16 lines); about five
helpers, some differing, in `bthid_fake.c` and `bthid_stress.c`, each
built from one file by `tools/build-modules.sh`. Within files: an engine
teardown of five lines seven times in `classic_test.c`, the hook set-up
four times in `le_test.c`, request blocks four times in
`client_test.c`. In `tools/tests`: `ok` and `no` the same in all five,
`expect` in three, `check` in two, with `patches-test.sh`'s `check`
showing a failure's output and the others not. All left but the last:
the owner asked for one shared file (D496).

Q8: `tools/tests/lib.sh` (BSD-2, as the other scripts), sourced after
`REPO`; the five suites lose their copies and end with `summary`
(`layout-test.sh` and `patches-test.sh` also where they stop early).
`check` now shows a failing command's first 20 lines in every suite.
Results: `gamepads-test.sh` 28, `get-source-test.sh` 24,
`install-test.sh` 118, `layout-test.sh` 4 and `patches-test.sh` 79,
all passed, the counts as before. A scratch script sourcing `lib.sh`
gave three passes and three failures as meant (a failing `check` with
its output, `expect` with a wrong status, `expect_not` matching; `[+]`
as a literal plus), and status 1.

#### K498. Naming review; task Q9, the renames (2026-12-31, Read; Tested on simulated devices)
A read-only review, asked by the owner, of the daemon's and `btctl`'s
names against style(9) and roadmap 3.13 (K51), by scripted searches;
the kernel additions and the scripts were read. Found as the rules ask:
no camelCase in code (the hits were in comments and strings), macros and
enum values uppercase, typedefs only of function types, `uintN_t` and
`bool`, no function starting `bt_`, no file named `smp`, kernel files
named after their driver, exported functions starting with their
module's name, the kernel additions in their files' own style, and
handlers named `on_<event>` (about 50). Not consistent: of the
functions shared within a split module's own files, 36 of 41 in
`daemon_impl.h` and 26 of 32 in `le_impl.h` have no prefix (Track R kept
the names), and 13 carry another module's (`gatt_done` in
`daemon_gatt.c`, `hid_start` in `le_hid.c` and so on); function types
ended in `_cb` (10), `_fn` (5) or `_t` (2). style(9) says to avoid `_t`
typedefs, though FreeBSD's kernel has `callout_func_t`
(`sys/sys/_callout.h:49`), `driver_filter_t` (`sys/sys/bus.h:250`) and
`hidmap_cb_t` (`sys/dev/hid/hidmap.h:60`) in S1a. Left: `le_on_*` against
`on_le_connected`, the modules' endings `_btgp` and `_bt`, one-letter
variable names that differ in meaning between files.

Q9 (D498), as docs/tasks.md has it. The 13 functions renamed where they
are called, declared or named in comments, and `hid_ready` only before
`(`, as `struct conn` has a field of that name and engine.h's comment
names the event; the seven types renamed to `_cb`. Five lines that grew
past 80 columns wrapped (style(9)). Roadmap 3.13 has the new sentence.
docs/log.md, PROVENANCE.md and docs/tasks.md's older rows keep the old
names.

Proof of no change: each of the 90 objects (`bluetoothd`, `btctl` and
their tests) disassembled before and after (`llvm-objdump -d -r
--no-show-raw-insn`), the old names then mapped to the new in the
"before" text: all 90 the same; 57 were rebuilt, the other 33 have no
changed input. `tools/build.sh` 0 warnings, `bluetoothd`
c6728c6e1b095f3c; `kyua test` 407 of 408 (`drop` skipped, root) and
`btctl` 7 of 7; with K161's flags in `obj/san` 407 of 408, no ASan or
UBSan report; no old name left in `freebsd/` but the field. Not
installed on the laptop.

#### K499. Documentation review: the documents brought up to date (2026-12-31, Read)
A read of every document except docs/log.md and PROVENANCE.md, each claim
checked against the code or the log; a small fix (D179), agreed by the
owner. Out of date, now corrected: README's status (Classic game
controllers and a headset work; what is left), its wording and line
breaks; ROADMAP's status line, its diagram and risk 6 (`virtual_oss` given
a socket by `bluetoothd`, dropped in D164), and two notes that `libsdp`
needed an addition (`bluetoothd` has its own SDP client, D455); casper.md's
`sdpd_open` (not built and not needed for Classic HID) and its note that
the kernel ignores `encrypted` on every Classic channel (since G7c it holds
channels a device opens until the link is encrypted, K471); engine.md's
rule 9, and what it lacked on devices connecting to us, the unplug and the
scan pausing for a connection (G7c to G7e); the Phase 3 checklist, a phone
pairing by comparing numbers ticked (K366) and the Classic game
controller noted; testing.md's latest stage 3 boot (K475, not K348);
settings.md, the gamepad section moved out of the middle of
`install-bth.sh`'s notes. docs/tasks.md is now "Tasks, and how we work",
with a short status in place of the two long ones; its old "Suggested
start" (section 6) and the "`main` branch once the first mouse works" item
are dropped, so "Open" is section 6. CLAUDE.md's line on the first tasks
follows. No code changed.

#### K502. H1 written and tested: each Classic link's key size checked (2026-12-31, Tested with the simulated adapter)
Agreed in D502. `classic.c`: after an Encryption Change with encryption
on (or Key Refresh), and for a link encrypted at Connection Complete,
the engine sends Read_Encryption_Key_Size (OGF 0x05 OCF 0x0008, K500;
`HCI_OCF_READ_ENC_KEY_SIZE` in `hci_codes.h`); the link counts as
encrypted (`clink.encrypted`, `cconn_link_secured()`) only once the
answer's Key_Size is at least `KEY_SIZE_MIN`, 16; a shorter key, a failed
or unanswered read (hci.c's 10 s command limit) or a full queue
disconnects with Authentication Failure (0x05). Answers are matched to
links through a queue of the handles sent, oldest first, with a
generation per read, since hci.c ends commands in the order sent and a
handle can be reused. Logs: `info` "classic: device N encrypted, key
size 16"; `warning` "... encrypted with a key of N octets, fewer than
16: disconnected"; `notice` "...: key size not read (...)". The device
is named by the number the daemon now gives with each key
(`classic_key.dev`, filled in `daemon_attach.c`), else "the device being
paired" or "a device without a key"; no address is logged.
`classic_conn.c`: a device's HID Interrupt goes up only once its link's
key size is known (`incoming_up()`, also from `cconn_link_secured()`),
and is closed with the link otherwise; a HID Control on a link the
engine never saw come up (one older than this run) is closed, logged.
LE: `le_pairing_key_size()`; `le_pair.c` logs "le: device N paired, key
size N" and, for a pairing refused for its key size, a `warning` with the
size offered. `gatt.c`: a Read By Type reply to `gatt_read_uuid()` whose
first handle is outside the range asked for is `GATT_ERR_PROTOCOL` (K361
item 7). Tests: `classic_test` `key_size_refused` (15, 7, a read refused
with 0x2F, none answered, a refresh to 8, a link encrypted from its
set-up) and `incoming_key_short` (channels held, then closed with a
7-octet key; a Control on an unseen link); every test that encrypts a
link now answers the read (`key_size_ev()`), and `incoming_collision` and
`incoming_refused` were restaged so the device's channels come on an
encrypted link, as the kernel allows since G7c; `gatt_test:read_uuid`
(handles 0 and 0x100 outside 1 to 0xff, 0xff kept); `le_pairing_test`
`short_key_refused` (size 0 before, 7 after). Built without warnings;
409 of 410 pass, plain and under ASan and UBSan (a clean `obj/san`),
no reports; the one skipped needs root. Seven deliberate faults, each
caught by its test: minimum 7; a device's channels not waiting; an
unseen link's Control taken; set-up encryption trusted; a failed read
kept; the `gatt.c` range unchecked; the LE size not kept. One real fault
found on the way: the log named a device without a key from an unset
buffer (`link_who()`'s result ignored), fixed. Two test-side slips:
faults run within one second of a restore were not rebuilt by `make`
(restore by `mv` keeps an older time; the script now waits and
touches), and one fault's pattern matched the same line in
`secure_wait()` first. The analyzer: silent on the changed code; one
old note on `gatt.c`'s server (`pos = 0` never read). Not tested here:
the LE log lines (no test reads `le_test`'s log), and the whole on the
laptop. `bluetoothd` f212451065a62c56.

#### K503. H1 on the laptop: every Classic device uses a 16-octet key (2026-12-31, Tested on the laptop)
`kernel.btupdate`, no module changed. Root steps asked first:
`install-bth.sh` put in `bluetoothd` f212451065a62c56 (replacing
5932445ba3631deb), `bluetoothd.8`, and `rc.d/bth` 872b0069f223a4ce (its
only change a comment left from G7f), the old copies in
`/var/backups/bth`; `service bth restart` at 19:30. No warning. The
mouse (LE) usable 302 ms after its link, as before. The DualSense,
switched on by the owner, connected to us: "device 5 encrypted, key size
16" then "device 5 connected to us" in the same second (19:32:37),
`ps5dsense_bt` attached, the controls working as the owner checked. The
UE BOOM 2 connected by itself: "device 2 encrypted, key size 16"
(19:33:55), its link kept. The JBL TUNE750BTNC, through the running
`virtual_oss`, as a 30 s tune began: "device 4 encrypted, key size 16"
(19:34:37); the tune played smoothly, as the owner heard. So no Classic
device here offers less than 16 octets, and none is refused. A short key
is shown only with the simulated adapter (K502); the LE pairing log
lines are not seen, since nothing was paired.

#### K505. 16-CURRENT in a virtual machine: the patches apply and build; `get-source.sh` fixed for snapshot kernels (2026-12-31, Compiled; scripts tested)
In a bhyve virtual machine on the laptop, without a Bluetooth adapter:
FreeBSD 16.0-CURRENT from the 2026-12-28 snapshot, pkgbase, kernel
`main-n293284-9c8d81a3524f` (package
`FreeBSD-kernel-generic-16.snap20261228120712`), clang 21.1.8. This
repository at 935236954cd5. Nothing was installed or loaded.

- `patches/bt-update-16-current-b90ebb89476c.patch` applies with neither
  offset nor fuzz (`patch --dry-run` and `git apply --check`) at its own
  commit, b90ebb89476c, and at 9c8d81a3524f. At 9c8d81a3524f it and the
  two gamepad patches applied, and the four module folders of README.md's
  "Patching by hand" built: the same nine `.ko` files as below, 0
  warnings.
- `tools/build.sh` failed at first: `uname -v` on a snapshot kernel is
  "FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: <date>
  <user>@<host>:<path>", and `src_kernel_branch` took the third word on as
  the branch, so `git fetch` was given `#0 main` (invalid refspec). With
  a checkout made by hand and `-s`, everything built: the nine modules,
  `bthid_fake`, `bthid_info`, `bthid_stress`, `bluetoothd` and `btctl`, 0
  warnings.
- A second fault, found then: `src_kernel_pkg` looked for `uname -v` in
  the kernel file, but in a kernel with this form of version string the
  date is followed by a newline and a tab, which `uname -v` shows as
  spaces, so it never matched, and the package route was refused with
  "no longer the kernel that is running". A 15.1 release's one-line
  string matched, which is why it was not seen before.
- Fixed in `tools/source.sh`, a small fix agreed in the session (D505):
  the branch is the word that ends in `-n<count>-<commit>`, wherever it
  stands; the kernel file is searched for the first line of
  `sysctl -n kern.version` (`src_boot_running`). Four tests in
  `get-source-test.sh`, with `uname` and `sysctl` faked: both forms of
  `uname -v`, and a kernel file with the newline, its own and another
  version. The two new tests for the faults fail on the old code. Suites:
  get-source 28, gamepads 28, install 118, layout 4, patches 79, all
  passing.
- After the fix, `tools/build.sh -y` alone fetched `sys/` and `share/mk`
  at 9c8d81a3524f by git (788 MiB on disk) and built all of the above, 0
  warnings.
- Left, a third fault: the package route is still refused, because this
  `pkg` records a file's checksum as `2$` and a base32 hash, not `1$` and
  the hex SHA-256 that `src_kernel_pkg` compares; `pkg check -s
  FreeBSD-kernel-generic` passes, so the kernel file is the package's.
  The git route is used instead; on 15.1 (`1$`) nothing changes.
  Settled in part by K506.
- Numbered K502 and D502 when committed (ebe0071), the same numbers
  as H1's, written at the same time in another session; renumbered.

Not shown: any of it running, which needs an adapter in the virtual
machine or 16-CURRENT on the laptop.

#### K506. `get-source.sh`: the package route only with pkg's `1$` checksums (2026-12-31, Scripts tested)
K505's third fault, as a small fix (D506). pkg 2.10 (the virtual
machine's) records `/boot/kernel/kernel`'s checksum as `2$` and 103
base32 characters, not `1$` and the hex SHA-256 that pkg 2.9.2 (the
laptop's) records. Two places compare only `1$`: `src_kernel_pkg`, and
`get-source.sh`'s `unpack`, whose sums `src_sums_ok` checks before each
build. Making only the first accept `2$` would let the package route
download `FreeBSD-src-sys` and then refuse what it unpacked.

`src_kernel_pkg` now refuses the package route when the kernel's
checksum is in any form but `1$`, saying so ("records its files'
checksums in a form this script cannot check yet (2$...)"), so git is
used, as K505's fix already allowed. With `1$` nothing changes. Three
tests in `get-source-test.sh`, with `pkg` and `sysctl` faked: `1$` with
the right sum (package route), `1$` with another (refused), `2$`
(refused, saying why); the last fails on the old code, with the old
"is not the one package ... installed". Suites: get-source 31, gamepads
28, install 118, layout 4, patches 79, all passing. In the virtual
machine, `get-source.sh -n` gives the new reason and plans the git
route. The code and tests went into 1febad9, H1's laptop commit in
another session, which took them while they were still uncommitted
here; this entry and the renumbering came after.

Not done: checking `2$` sums. That needs pkg's checksum form looked up
in its source and computed in both places: a task to plan. On the
laptop the route stays as it was until pkg 2.10 and packages built with
it arrive; then it falls back to git the same way. Seen while checking:
`pkg check -s FreeBSD-kernel-generic` on the laptop reports
`/boot/kernel/ng_ubt.ko` changed since the package installed it, which
CLAUDE.md's "stock again" (K174) does not expect; not looked into.

#### K508. H2a written: two fuzz targets for `sdp.c`, and `tools/fuzz.sh` (2026-12-31, Built and run)
Agreed in D507. In `freebsd/usr.sbin/bluetooth/bluetoothd/tests/fuzz`:
`fuzz_sdp_answer.c` (a HID query as `classic_conn.c` makes it, 672
octets of `imtu`, its input as responses, the first octet choosing
whether each TransactionID is set to the one last sent; a finished
answer goes through `sdp_read_hid()` and `sdp_read_pnp()`, and a usable
record through a save and restore that must give it back the same; a
query not finished by the input must end on its timeout, under the test
clock), `fuzz_sdp_saved.c` (a saved `<id>.sdp`: when restored, saving
it must give back the same bytes) and `mkseeds.c` (the starting inputs,
from the DualSense's record as `sdp_test` builds it with `ds_desc.h`:
the answer in one response, in three continuations of 200 octets, with
a made-up PnP record after it, and an SDP_ErrorResponse with 0x0003,
Invalid request syntax (K509); its saved form, 346 octets). No address
or key in any. `tools/fuzz.sh`: `build`, `run TARGET SECONDS`,
`seeds TARGET`, `-n`; base clang, `-fsanitize=fuzzer` with ASan and
UBSan, `-O1 -g`, the warnings `bsd.sys.mk` gives for WARNS=6 with
`-Werror`, everything in `obj/fuzz`. docs/testing.md section 10
describes it. Built without warnings. The seeds checked with a scratch
copy of each target that printed what it reached: "one" and "continued"
read a HID record (a 320-octet descriptor) and saved and restored it;
"with_pnp" also read the PnP record; "error" ended with EIO; the saved
seed restored. A 20 s trial of each, no report: 3,697,142 inputs on
`fuzz_sdp_answer`, 8,846,033 on `fuzz_sdp_saved`. The test suite
unchanged, 409 of 410 (the one skipped needs root); the layout test 4
of 4. The runs of the length the owner chooses are still to come.

#### K510. H2a's runs: 3 minutes each, no finding (2026-12-31, Built and run)
The length chosen by the owner. `tools/fuzz.sh run TARGET 180`, each
from the seeds and K508's trial corpus, as the owner's user.
`fuzz_sdp_answer`: 29,707,534 inputs in 181 s, no report, no crash
file; 245 coverage points and 849 features, a corpus of 261 inputs
(117 KB); at most 357 MB. `fuzz_sdp_saved`: 76,437,979 inputs, no
report; only 29 points and 43 features, 15 inputs: the FNV-1 check at
the end of a saved file turns away almost every changed input before
any field is read, so this target has tried that check far more than
what follows it.

#### K511. `fuzz_sdp_saved` past its checksum: a mode octet, and 3 minutes more (2026-12-31, Built and run)
For K510's finding, agreed by the owner in the session. The target's
input now begins with a mode octet; with bit 0 set the target writes the
right FNV-1 at the file's end before `sdp_hid_restore()`, as
`fuzz_sdp_answer` sets the TransactionID; clear, the check is tried
as given. `mkseeds` puts 1 before the saved seed; docs/testing.md's
table says so. Built without warnings (`sys/fnv_hash.h` needs
`sys/param.h` before it, the first build's only error). K510's corpus,
in the old form, removed. `tools/fuzz.sh run fuzz_sdp_saved 180`:
72,635,814 inputs, no report, no crash file; 40 coverage points and 79
features (K510: 29 and 43), a corpus of 36 inputs. A scratch copy that
printed what it reached, over that corpus: 12 of 37 files restored, with
descriptors of 1 to 269 octets and the five flags 0, 1 and absent, and
each saved back to the same bytes. `fuzz_sdp_answer` unchanged.

#### K513. `install-bth.sh` on 16-CURRENT: the kernel the modules are for, read as the kernel file has it (2026-12-31, Scripts tested)
In the 16-CURRENT virtual machine (K505), with passwordless doas there,
`doas tools/install-bth.sh -n` refused: "the modules in obj/ were built
for ... not the kernel in /boot/kernel". `build-modules.sh` wrote
`uname -v` to `obj/modules/KERNEL`, and `install-bth.sh` and
`install-gamepads.sh` look for it in the kernel file: K505's second
fault again, as the string has a newline in the file and a space in
`uname -v`. The install and gamepad tests did not see it, because they
made their stand-in kernel from `KERNEL` itself.

A small fix (D513): `src_kernel_version` in `tools/source.sh`, the first
line of `kern.version`, written to `KERNEL` and used by
`src_boot_running`. On a release the line is the same as `uname -v`
(on the laptop: "FreeBSD 15.1-RELEASE-p8
releng/15.1-n283714-3eb35a58c777 GENERIC"), so nothing changes there.
The stand-in kernels of `install-test.sh` and `gamepads-test.sh` now hold
`sysctl -n kern.version`, as a real kernel file does; `install-test.sh`
takes `master.passwd` and `group` from `SRCETC` (by default
`/usr/src/etc`), for a machine without `/usr/src`; one test more in
`get-source-test.sh`, for `src_kernel_version` with a two-line
`kern.version`.

Tested, on the laptop (15.1): get-source 32, install 118, gamepads 28,
layout 4, all passing; `patches-test.sh` not run (it was run in a
separate worktree, which has no `make-patches.sh` bases; the change does
not touch it). In the virtual machine, with `SRCETC` holding the two
files from `etc/` at 9c8d81a3524f: install 118, gamepads 28, layout 4,
all passing; with the old `KERNEL` put back, install 59 of 118 fail.
Then `doas tools/install-bth.sh -n` gave the whole plan, exit 0: the
folder made from `/boot/kernel` (169 MiB), five modules, the
`_bluetooth` user and the `bluetooth` group (27, 28), the programs, rc.d
script, manual pages and log settings. The real install follows.

#### K514. 16-CURRENT in a virtual machine: installs and removes cleanly; the modules do not load, `INVARIANTS` (2026-12-31, Tested in a virtual machine)
In the virtual machine of K505, at e3d4469, with passwordless doas:

- `tools/build.sh`, then `doas tools/install-bth.sh`: exit 0. It made
  `/boot/kernel.btupdate` from `/boot/kernel`, installed the five modules,
  the user `_bluetooth` (27) and the groups `_bluetooth` (27) and
  `bluetooth` (28), the programs, `rc.d/bth`, the manual pages and the log
  settings.
- `sysrc hcsecd_enable=NO bthidd_enable=NO bth_enable=YES`,
  `nextboot -k kernel.btupdate`, a restart: `kern.bootfile` was
  `/boot/kernel.btupdate/kernel`, but `bth` did not start ("failed precmd
  routine for bth"). By hand, `service bth start` gave "ng_hci is the
  base system's ng_hci, not this project's", which is wrong: `dmesg`
  showed "KLD ng_hci.ko: depends on netgraph - not available or version
  mismatch". This project's `ng_hci.ko` did not load at all, so the
  sysctl the script looks for was missing.
- The cause, Read: 16-CURRENT's `GENERIC` has `options INVARIANTS` and
  `WITNESS` (`kern.conftxt`), and `NG_ABI_VERSION` adds 0x20000 under
  `INVARIANTS` (`sys/netgraph/netgraph.h:71-85` at 9c8d81a3524f), so the
  kernel's `netgraph.ko` is 0x2000c. The modules are built from
  `sys/modules` without the kernel's options (an empty `opt_global.h`),
  so they ask for 12. 15.1-RELEASE's `GENERIC` has no `INVARIANTS`, which
  is why it was not seen. Not checked: whether anything else in these
  modules differs under `INVARIANTS` or `WITNESS`; building them with the
  running kernel's options would be the way, a task to plan.
- `bth_enable=NO`, a restart into `/boot/kernel/kernel`, then
  `doas tools/remove-bth.sh -k -U`: exit 0. The kernel folder, programs,
  `rc.d/bth`, manual pages, log settings, `bth_enable`, the user and both
  groups were gone; `/var/log/bluetoothd.log` (empty) kept, as the script
  says. The two `rc.conf` lines added for the start were then taken out
  by hand, leaving `rc.conf` as before.

So on 16-CURRENT the scripts install and remove cleanly, and the stack
does not yet run: the modules need the kernel's `INVARIANTS`. Also
seen: `bth`'s message for a module that did not load names the wrong
cause; it could say that `ng_hci` did not load.

#### K520. H2b written: a fuzz target for the Report Map readers; `libusbhid` faults found (2026-12-31, Tested with the sanitizers; fuzzed)
Agreed in D521. `tests/fuzz/fuzz_hid_map.c`: a map (up to 4096 octets)
through `hid_abilities()` and its text, then `hid_release_check()`, and
each input report `hid.c`'s `release_keep()` would keep through
`hid_release_report()`; it aborts if the text holds an unknown word, if
`ninput` is over 63, or over 1 without report IDs, or an input ID is 0
with them, or if releasing a release report changes it again.
`tools/fuzz.sh` builds `libusbhid`'s `parse.c`, `data.c` and `descr.c`
from the `releng/15.1` clone (`USBHID_SRC`) under the sanitizers into
it; `mkseeds` now takes one folder and also writes a seed for each map
of the new `tests/hid_maps.h` (the six maps of `hid_release_test`,
moved unchanged: the test is the old one less those lines, plus the
include) and the DualSense's, with a report of zeros and one of ones
for each input ID; the DualSense's map, refused by
`hid_release_check()` (D141), with none. Findings: (1) on the seeds
alone, UBSan at `parse.c:372` (K518 (1)); by the owner's choice (D519),
recorded and `libusbhid` built without the `shift-base` check. (2) In
the first 20 s, 18,298 inputs, signed overflow at `parse.c:251`
(K518 (2)), from a four-byte Report Size. Fixed in `bluetoothd`:
`counts_ok()` becomes `hid_map_items_ok()`, exported, and also refuses
a Report Size over 8192 bits read unsigned; `hid_abilities()` calls it
before `libusbhid` too, giving 0 for such a map. A first version also
refused one-byte counts of 0x80 and up as negative; `parse.c` masks
them (393 to 401), `hid_release_test:refused` caught it (its Report
Count 255), and it was corrected. New `hid_release_test:items_bounded`:
four-byte size 0x81018FD1 and size 8193 refused by both readers, size
8192 and count 128 kept. The crash input then ran clean; a second 20 s:
420,166 inputs, no report, 272 coverage points. The seeds, checked with
a scratch copy: each of the six maps checked and its reports released
(the K580's four IDs, the KM BT5.0's four), the DualSense's abilities
read and its map refused. Built without warnings; 410 of 411 pass,
plain and under ASan and UBSan, no reports; `bluetoothd`
1ffdead5ac226ae0, not installed. The run of the owner's length is still
to come.

#### K523. H2b's run: 3 minutes, no finding (2026-12-31, Fuzzed)
The length chosen by the owner. `tools/fuzz.sh build`, then
`run fuzz_hid_map 180`, from the seeds and K520's corpus, as the
owner's user: 3,678,640 inputs in 181 s, no report, no crash file; 272
coverage points, as after K520's second 20 s, and 1,651 features, a
corpus of 534 inputs (95 KB); at most 422 MB. `libusbhid` without the
`shift-base` check only (D519).

#### K526. F13 written: the modules built with the running kernel's options; they load on 16-CURRENT (2026-12-31, Tested in a virtual machine; scripts tested; compiled on the laptop)
F13 as agreed (D516, D517, D522).

**Code.** `build-modules.sh` chooses the option headers before building:
a `KERNBUILDDIR` given (refused unless it is a folder holding
`opt_global.h` whose `kernel` file holds the running kernel's version
string, `src_kernel_version`; the draft said its `ident`, the kernel
file is the stricter check); else `kern.conftxt`, written to
`obj/kconf/KERNEL` and given to `config -d obj/kconf/build`, run from
the chosen source's `sys/<arch>/conf` as `build-debug.sh` does, made
again on every build (config takes under a second, so no checksum is
kept); else the modules are refused, the tree and test programs still
made, status 3 (`CONFTXT`, a file or `none`, fakes `kern.conftxt` for
tests). Every module is built with `KERNBUILDDIR` set to the choice.
`build.sh` builds the programs after a status 3, then says so and exits
1. `install-bth.sh` with no `obj/modules` installs the programs, users,
`rc.d/bth`, manual pages and log settings, makes no kernel folder, says
the modules can be built and installed by hand, and exits 0; `-u` and
`-r` are refused then. `rc.d/bth` says "ng_hci did not load: see
dmesg" when it did not load, before the check for the base system's.
README.md's "Patching by hand" gives `KERNBUILDDIR` (a kernel's own
build directory, or one made by `config` from `kern.conftxt`) and the
`buildkernel` way; settings.md's "What it needs" says where the options
come from and what happens without them.

**Correction to K514 and F13's draft:** without `KERNBUILDDIR` the
module build's `opt_global.h` is not empty: `sys/conf/config.mk:9-15`
puts `SMP` and `VIMAGE` in it. All the kernel's other options are
missed, as said.

**Read and checked:** `config` alone writes every `opt_*.h` the modules
use (206 headers from the laptop's `kern.conftxt`, nothing compiled);
the build log shows `-include .../obj/kconf/build/opt_global.h` on every
compile (25 lines).

**On the laptop (15.1), compiled only, nothing installed:** 0 warnings.
`bthid`, `ng_bluetooth`, `ubtbcmfw` and both gamepad drivers are the
same bytes as before; `ng_hci`, `ng_l2cap`, `ng_btsocket` and `ng_ubt`
differ, each explained by its symbols: `KDTRACE_HOOKS` (`opt_global.h`)
makes `mbuf.h`'s inline `m_get` and `m_gethdr` call `sdt_probe`, and
`USB_DEBUG` (`opt_usb.h`, `GENERIC:329`) gives `ng_ubt` its
`usb_debug`. The packaged modules have the same symbols (`nm` of
`/boot/kernel`'s `ng_hci`, `ng_l2cap`, `ng_btsocket`, and the virtual
machine's packaged `ng_ubt`), so the build now matches FreeBSD's own.
Installing them on the laptop is a kernel test, not done, to be asked
for (testing.md). **Also seen:** the laptop's `/boot/kernel/ng_ubt.ko`
(dated 2026-12-25 21:45) has neither symbol and fails `pkg check -s`
(K506): it is not the package's but one built without the kernel's
options, likely left when `fbsd-ble` was removed, so CLAUDE.md's
"`/boot/kernel` stock again" (K174) does not hold for it. Not changed.

**In the virtual machine (16-CURRENT, `INVARIANTS` and `WITNESS`):**
`opt_global.h` defines `INVARIANTS`, `INVARIANT_SUPPORT` and `WITNESS`;
built with 0 warnings; installed; a one-time boot into
`kernel.btupdate`: `bth` started at boot, `ng_hci`, `ng_bluetooth` and
`bthid` loaded, `net.bluetooth.hci.btupdate` 1, and `bluetoothd` running.
It logged "ubt0: Address family not supported" until `ng_btsocket` was
loaded by hand (the base system's `rc.d/bluetooth` loads it when an
adapter appears, and there is none), then "waiting for ubt0", staying
up. On a second such boot `ng_hci`, `ng_btsocket`, `ng_l2cap` and
`bthid` all loaded by `kldload`, and `dmesg` had nothing but `WITNESS`'s
own banner: no lock-order report and no assertion, with no adapter and
so no traffic. Then, on the normal kernel, `remove-bth.sh -k -U` left
the system as before. With `CONFTXT=none`: the modules refused with the
message, the programs built, `build.sh` exit 1, `install-bth.sh -n`
planning everything but the modules. README.md's new steps, run word for
word on a patched copy of the source: both module folders built with
`.../kconf/build/opt_global.h`.

**Tests:** a new suite, `tools/tests/build-test.sh` (19): the running
kernel's `kern.conftxt` used and the modules built with it; `INVARIANTS`
added to a faked one reaching `opt_global.h`, and taken out not;
`CONFTXT=none` refused with status 3, no `obj/modules`, the test
programs built, `build.sh` failing with the programs built; a
`KERNBUILDDIR` that is not a folder, has no `opt_global.h`, or is another
kernel's refused, the running kernel's used; obj/ left as a normal build
leaves it. `install-test.sh` gains 11 (129): `-u` and `-r` refused with
no modules, nothing changed; `-n` and the install without modules; then
the full install. Suites on the laptop: build 19, install 129,
get-source 32, gamepads 28, layout 4; in the virtual machine: build 19,
install 129 (with `SRCETC`), gamepads 28, layout 4. `patches-test.sh`
not run (this change touches no patched file).

Not shown: the stack running on 16-CURRENT with an adapter, where
`WITNESS` and `INVARIANTS` would see real traffic.

#### K528. H2c written: fuzz targets for ATT, GATT and HOGP, and HOGP's cache (2026-12-31, Built and fuzzed)
Agreed in D527. `tests/fuzz/fuzz_gatt.c`: a `gatt_client` with
`hogp_start()` on it, as `le_conn.c` and `le_hid.c` make them, fed PDUs;
a PDU starting 0xFF, with mode bit 0, gets the opcode of the response
to the request outstanding; at the end the 30 s timer runs out under the
test clock. It aborts if a PDU sent is empty or over ATT_MTU, if a
request is sent while one is outstanding (any response opcode ends one,
as `att.c`'s `got_response()` does, a mismatched one as a protocol
error), if an Input Report is over 513 octets or for an index out of
range, or a Battery Level over 100. `tests/fuzz/fuzz_hogp_cache.c`: a
mode octet that makes the cache's FNV-1 right (as K511), then
`hogp_start_cached()`. Two changes from the draft, both from reading
`hogp.c`: a start from the cache is not a discovery, so `hogp_cache()`
writes nothing after it and no round trip can be checked; instead the
target checks that what was taken is within its limits. And its first
check of `nservices` against 8 was wrong: `nservices` counts every HID
Service, kept or not (`hogp.c:288`, 307), so may be up to 255, one
octet in the cache; in the first 20 s it aborted on a cache saying 248
with one service kept, which `load()` rightly takes (it requires the
kept services to be no more than the count, `hogp.c:1117`). Corrected to
0 to 255, and no more kept than the count or 8. `mkseeds` runs `hogp`
against the tests' simulated mouse (`simdev.c`, `simmouse.c`, linked
with base's `libprivateatf-c` for their `ATF_REQUIRE`s) and writes the
mouse's 41 answers, then a notification, an indication and a Read By
Type request from it, once as sent and once with each response's
opcode as 0xFF (Error Responses kept: a first version turned those to
0xFF too, which the target then fixed to the wrong opcode, a protocol
error), and the cache `hogp` made (295 octets with the mode). Checked
with scratch copies: both GATT seeds reach `ready(0)` and two Input
Reports; the cache seed is taken, one HID Service with its 189-octet
map. 20 s trials: `fuzz_gatt` 1,504,093 inputs, 539 coverage points,
no report; `fuzz_hogp_cache` 2,424,588 inputs, 229 points, no report
after the correction. No change to `bluetoothd`; the suite 410 of 411.
docs/testing.md's table has both. The runs of the owner's length are
still to come.

#### K530. H2c's 5-minute runs, and a leak in gatt.c they showed (2026-12-31, Fuzzed; tested in simulation)
The owner chose 5 minutes each. `fuzz_gatt`: 14,910,983 inputs, 599
coverage points, no report, memory steady near 680 MB.
`fuzz_hogp_cache`: 27,883,401 inputs, 230 points, no report, but its
memory rose the whole run, from 437 MB to 1,534 MB. LeakSanitizer does
not run on FreeBSD, so nothing reported it. Counted with ASan's
allocation hooks over its corpus: the mouse's own cache left ten
32-octet blocks per run, other inputs 2 to 12, `fuzz_gatt`'s corpus
none. The cause, read in `gatt.c`: a CCC write `ccc_update()` queues
carries its own `struct ccc_write`, which only `ccc_written()` frees;
`gatt_free()` releases queued transactions without calling back
(`op_release()`), so a client freed with CCC writes still queued
leaked one each. `bluetoothd` does this in `conn_free()` when an LE
device drops before its subscriptions are written: 32 octets a CCC.
Fixed in `op_release()`, which frees the record when the transaction
is a CCC write. Test `gatt_test:free_pending_ccc`: a subscription to a
device that never answers, then `gatt_free()`; under ASan it counts
allocations through the same hooks and requires none left. Shown to
fail on the old code ("1 allocations not freed") and pass on the new.
Both GATT targets now count each input's allocations the same way and
abort on any left; on the old code the mouse's cache seed stops there,
on the new both seeds pass. Clang's `sanitizer/allocator_interface.h`
fails `-Wstrict-prototypes`, so the one function is declared in each
file as that header gives it. The suite 411 of 412, plain and under
ASan and UBSan, no reports; `bluetoothd` 53b30a88f3b19e41, built, not
installed. The 5-minute runs are to be repeated with the count in.

#### K531. H2c's runs repeated with the leak count: clean (2026-12-31, Fuzzed)
Both targets 5 minutes, side by side, each stopping on any allocation
an input leaves (K530). `fuzz_gatt`: 8,145,230 inputs, 609 coverage
points, no report, peak 546 MB. `fuzz_hogp_cache`: 33,676,912 inputs,
240 points, no report, peak 393 MB, against 1,534 MB before the fix.
No crash file from either. What growth remains is the fuzzer's own
(its corpus and tables, and ASan's quarantine of freed memory), since
no input was left holding any allocation.

#### K532. bluetoothd with H2b's and H2c's fixes installed (2026-12-31, Tested on the laptop)
At the owner's word, only `bluetoothd` (53b30a88f3b19e41) was installed,
the old one kept in `/var/backups/bth`, and `bth` restarted. Not
`install-bth.sh`: its dry run would also have put new `ng_hci`,
`ng_l2cap` and `ng_btsocket` in `/boot/kernel.btupdate`, built by F13
with the running kernel's options, a kernel change not asked for. The
`rc.d/bth` it would install (F13's check that `ng_hci` loaded) waits
with them. The mouse was usable 124 ms after its link came up, and
logged nothing new.

#### K536. H2d written: a fuzz target for LE pairing (2026-12-31, Built and fuzzed)
Agreed in D535. `tests/fuzz/fuzz_smp.c`: `le_pairing.c` pairs against
the tests' simulated Peripheral, `tests/smp_peer.c`, unchanged; five
octets set its IO capability, Secure Connections, the debug key pair,
whether the user refuses Just Works or agrees inside the callback, its
largest key size, the keys it distributes and asks for, and the
controller's result; then one octet per PDU it sends passes it on,
drops it, cuts it, changes an octet, replaces it, adds one after it, or
lets the 30 s timer run out. The simulated controller succeeds only for
the key the Peripheral expects. `mkseeds` writes ten seeds, each IO
capability by legacy and Secure Connections, nothing altered; checked
with a scratch copy, all pair, by Just Works or passkey, key size 16,
and Secure Connections passkey reports MITM. Legacy passkey reports
none: I had expected MITM there, but Core v7.0 Vol 3 Part H Table 2.8
marks LE legacy Passkey Entry Unauthenticated, as `le_pairing.c:744`
says and PROVENANCE.md records (K101). In the first 20 s trials the target
stopped four times, each a fault of mine in it, none in `bluetoothd`:
(1) the leak count also saw libFuzzer's own threads allocating, giving
-1 or +1 at random; counted now on the fuzzing thread only
(`_Thread_local`), in `fuzz_gatt` and `fuzz_hogp_cache` as well, where
the same could have given a false finding; (2) it required a pairing
with the debug key pair to succeed, which the engine rightly refuses
(Section 2.3.5.6.1, `le_pairing_test:sc_debug_key_refused`); (3) it
required one where the Peripheral asks for an LTK or IRK, which the
engine never offers and rightly refuses (Section 3.6.1,
`le_pairing.c:509`); (4) a tampered public key off the curve left two
blocks, from OpenSSL's per-thread error queue (`ERR_set_debug`, 43
octets, and one of 32); `ERR_clear_error()` after each input frees
both, so they are OpenSSL's bounded state, not a leak, and the target
now clears it before counting. Then a 20 s trial: 93,305 inputs, 385
coverage points, no report. Randomness stays real (D534): each stop
above repeated on every rerun. No change to `bluetoothd`. The GATT
targets' seeds still pass. The runs of the owner's length are still to
come.

#### K537. H2d's run: 10 minutes, no finding (2026-12-31, Fuzzed)
The owner chose 10 minutes for `fuzz_smp`, slower than the other targets
since every input pairs with real elliptic-curve work. 2,560,094 inputs
in 601 s, 391 coverage points (390 by input 347,673, about the first
tenth of the run, and 391 by input 1,352,706), 183 inputs in the corpus, peak 482
MB. No sanitizer report, no failed check, no leak, no crash file.

#### K540. Headphones found both ways paired over LE, and hung (2026-12-31, Tested on the laptop)
The owner tried to pair their AirPods with `btctl`. (1) The first `btctl scan 60` showed only LE devices: the log has
`classic: inquiry not started (status 0xc)`, Command Disallowed. A
`virtual_oss` started earlier for the JBL headphones, which were off, was
paging them every few seconds (`hccontrol read_connection_list` showed an
ACL link in `W4_CONN_COMPLETE`, a new handle each time), and the AX201
refused the inquiry meanwhile. I stopped that `virtual_oss` without asking
first, which CLAUDE.md asks for. Then the inquiry ran and the AirPods
were found, class `headphones`. (2) The AirPods leave pairing mode after
a short while (the case light turns from flashing white to green), and a
device not seen for a minute takes a new ID at its next scan: a loop
looking for the first ID missed them. (3) Found and paired at once,
`btctl pair <id> -y -t 40` timed out with nothing in the log. The
connection list showed a link to the AirPods' address of the type
`hccontrol` shows for LE, in `W4_CONN_COMPLETE` for the whole 40 s. The
AirPods advertise over LE from the same public address, so `bluetoothd`
had them as one device seen both ways, and `daemon_pair.c` sent a device
seen by LE at all to the LE engine. They never answered the LE
connection. Nothing could force Classic. The rule came with G2a's scan,
before Classic pairing (G2b2a), and `classic_dual` tested it; nothing
in docs/ gives a reason for it beyond that. Task G8 (D541).

#### K542. G8 built and tested (2026-12-31, Built and unit-tested)
In a separate worktree on the branch `pair-transport`, from `f7d7a21`.
`bluetoothd`, `btctl` and `tests/` built as an ordinary user with
`WARNS=6` against the 15.1 clone's `share/mk`: no warnings. `kyua test`:
413 of 414, `sandbox_test:drop` skipped (root). New or changed:
`daemon_test:classic_dual` (found both ways: Classic by default, LE when
asked), `daemon_test:pair_transport` (each transport refused for a device
not found that way, then accepted), `client_test:transport` (three clients:
a `classic` scan gets only the Classic device, an `le` scan only the LE
one, a plain scan both; one adapter scan for all; `bluetooth` and `classik`
refused with `bad-request`; `pair` with `le` for a Classic-only device
gets `wrong-transport`, with `classic` it reaches the Classic engine).
`btctl.1` passes `mandoc -Tlint` apart from three earlier style notes.
Not yet run on the laptop.

#### K543. G8 on the laptop: the AirPods paired over Classic, and play (2026-12-31, Tested on the laptop)
At `552b451`, from K542's build, only `bluetoothd`, `btctl` and `btctl.1`
were installed by hand with `doas install` (the earlier files copied
aside first), not with `install-bth.sh`, which would also have put F13's
modules in `kernel.btupdate`: the modules are unchanged. `service bth
restart` at 22:18:57: started with no warnings, the mouse back in 254 ms,
all six paired devices still listed. The owner put the AirPods in pairing
mode; `btctl pair "<name>" --classic -y -t 120` found them by a Classic
scan and printed `paired` within seconds; `btctl devices` lists them as
`headphones paired ... (classic)`. Sound as settings.md describes, each
root step agreed by the owner: a short name in `/etc/bluetooth/hosts`,
then `virtual_oss` with `-P /dev/bluetooth/<name> -d dsp.bt`. The
connection list showed an encrypted ACL link to them. A 3-second 440 Hz
tone at a fifth of full volume (`ffmpeg ... -f oss /dev/dsp.bt`) played
without error twice; the owner heard the second (the first was played
before the owner was told, and may have been missed). Not tried: plain
`btctl pair` without `--classic` for these headphones, `--le`, `scan
--classic` on the laptop, and the AirPods' microphone.

#### K545. The AirPods: sound in the left earbud only; stereo agreed (2026-12-31, Tested on the laptop)
After K543 the owner heard sound in one AirPod only, both being in. A
tone on the left channel alone (440 Hz) then one on the right alone
(660 Hz), each 2 s at a fifth of full volume, written by `ffmpeg` to
`/dev/dsp.bt`: (1) only the left tone, in the left ear; (2) after the
AirPods had been in the case, `virtual_oss` not restarted, both tones in
the left ear, as AirPods play both channels when they take one earbud to
be alone; (3) `virtual_oss` stopped, the AirPods closed in the case for
about 15 s and put in again, `virtual_oss` started again: only the left
tone; (4) `btctl forget`, then `btctl pair ... --classic` found and
paired them again (the earlier `virtual_oss` had already exited by
itself, probably when the link dropped): only the left tone; (5) as (4),
with `virtual_oss` run without `-B` under `daemon(8)` and `stdbuf -o0`,
its output kept: only `backend_bt: PSM=0x19`, no `No frequency and mode
match`, so the AirPods accepted SBC stereo (K544) and the right channel
is sent as its own. The right earbud does not play it. Not known
whether it plays from another device; the owner may try a phone, and
Apple's reset, which would need pairing again. No change to
`bluetoothd` or `virtual_oss` follows from this.

#### K547. H2e: the two scan targets (2026-12-31, Tested in the fuzzer)
Written as agreed (D546), with no change to `bluetoothd`:
`tests/fuzz/fuzz_adapter.c` and `.h`, the fake adapter both use (and H2f
will); `fuzz_le_scan.c`; `fuzz_classic_scan.c`; their seeds in
`mkseeds.c`; both in `tools/fuzz.sh`.
- **The adapter:** a datagram socket pair as `le_test.c` and
  `classic_test.c` use, every command answered at once with success:
  Command Complete, or Command Status for Inquiry and Remote Name
  Request, as the target says. It also stands in for `log.c`, formatting
  each message and dropping it, so a run writes nothing to standard
  error or syslog, and holds the allocation count of K530 and K536.
- **Each input** starts the engine, answers its start-up commands, turns
  the scan on, then sends the records. The LE target can use the legacy
  or the extended commands; reports are raw, or described and laid out by
  the target with every count and length right.
- **Its checks:** nothing found by a report while not scanning (Classic
  names asked for are exempt, since one may answer after the scan stops);
  no LE device found as Classic or with an address type over 1, no Classic
  one otherwise; no name longer than any report's data; no more devices
  found than reports, results and names sent; no allocation left.
- **Seeds:** three LE (described legacy, described extended, raw legacy)
  and two Classic (described, raw), from invented devices. A scratch
  copy that printed each device found showed every seed reaching
  `ad_parse()`: "Mouse" from both LE report kinds, "Speaker" from an
  Extended Inquiry Result and from a name asked for after the inquiry,
  and nothing from the reports sent while the scan was off.
- **Build:** both targets without warnings, under ASan and UBSan.
- **20-second trials:** `fuzz_le_scan` 125,752 inputs, 324 code points;
  `fuzz_classic_scan` 172,234 inputs, 349 code points. No report, no
  failed check, no leak.

#### K548. H2e's runs: 5 minutes each, no finding (2026-12-31, Tested in the fuzzer)
The owner chose 5 minutes for each; the two ran side by side, from
K547's corpora:

| Target | Inputs | Code points | Corpus | Peak memory | Reports |
| --- | --- | --- | --- | --- | --- |
| `fuzz_le_scan` | 475,475 | 324 | 312 inputs | 450 MB | none |
| `fuzz_classic_scan` | 513,517 | 351 | 367 inputs | 364 MB | none |

No sanitizer report, no failed check, no leak, no crash file. Fewer
inputs a second than in K547's trials (about 1,600 against 6,000), with
the two sharing the machine and each input a whole engine. The LE
target's coverage stayed at K547's 324, so it had already reached what
the scan code can do from these inputs.

#### K552. H2f: the two HCI targets (2026-12-31, Tested in the fuzzer)
Written as agreed (D551), with no change to `bluetoothd`:
`tests/fuzz/fuzz_le_hci.c` and `fuzz_classic_hci.c`, their seeds in
`mkseeds.c`, both in `tools/fuzz.sh`, and more in `fuzz_adapter.c`.
- **The adapter, extended:** the target's answer to each command is now a
  reply it fills in (Command Complete or Status, any status, return
  parameters, or none). Input records can queue up to 8 "plans" for the
  next commands: an error status, the other kind of event, return
  parameters cut short, too long or chosen, or no answer, the clock then
  moved past the 10 s command timeout. A command whose length octet does
  not match what follows now stops the run. It also gives the input
  helpers, the clock and a count of open descriptors. K547's two scan
  targets were moved to the new answer function; their seeds and corpora
  still run clean.
- **Each HCI input** starts the engine, then sends records: calls on the
  engine, events laid out with a handle and the address of one of four
  invented devices (with and without keys and, for Classic, a held HID
  record), raw events, answer plans, the clock, and channels failing to
  open or closing. A channel's far end stays silent.
- **Its checks:** exactly one ENGINE_DONE for each request made, none for
  one never made, checked after the engine is freed; no event inside a
  call; LE secured only with a key size of 16; Classic connected only if
  a link to that address had a key size of 16 or more read, as the
  adapter's answer gave it for that handle (H1); no event naming another
  device; no allocation or descriptor left.
- **Faults in my harness on the way, none in `bluetoothd`:** the first
  10-second runs stopped on allocations left by `strerror()`'s buffer,
  made once a thread on first use. A warm-up in libFuzzer's set-up did not
  cover it, being on another thread; the targets now run one input,
  uncounted, on the fuzzing thread at its first input, after a call to
  `strerror()`. Also, the mouse map I first typed into
  `fuzz_classic_hci.c` lacked two of `hid_maps.h`'s octets and had one
other wrong; it is
  now copied from there, checked equal, and the record's other fields are
  `daemon_test.c`'s.
- **Seeds:** two LE and three Classic. A copy printing every engine event
  showed: the LE reconnection connected, secured with 16, done, then
  disconnected; the LE pairing done with ETIMEDOUT past 30 s; the Classic
  pairing asking to compare numbers, giving the key, done with 0; the
  Classic connection connected after a key size of 16; and with a size of
  7 answered, the connect done with EACCES and no "connected".
- **Build:** both targets without warnings, under ASan and UBSan.
- **20-second trials from the seeds:** `fuzz_le_hci` 90,191 inputs, 768
  code points; `fuzz_classic_hci` 85,860 inputs, 938. No report, no failed
  check, no leak.

#### K553. H2f's runs: 5 minutes each, no finding (2026-12-31, Tested in the fuzzer)
The owner chose 5 minutes for each; the two ran side by side, from
K552's corpora:

| Target | Inputs | Code points | Corpus | Peak memory | Reports |
| --- | --- | --- | --- | --- | --- |
| `fuzz_le_hci` | 689,821 | 818 | 1,153 inputs | 414 MB | none |
| `fuzz_classic_hci` | 902,606 | 976 | 1,552 inputs | 397 MB | none |

No sanitizer report, no failed check (requests each answered once, no
event inside a call, no well-formed-command failure, the key-size rules
held), no allocation or descriptor left, no crash file. Coverage still
grew in both (768 to 818, 938 to 976), so longer runs may reach more.

#### K558. H2g: the client target (2027-01-01, Tested in the fuzzer)
Written as agreed (D556), with no change to `bluetoothd`:
`tests/fuzz/fuzz_client.c`, six seeds in `mkseeds.c`, and the target in
`tools/fuzz.sh`, which now gives every target `FUZZ_WORK`, a folder under
`obj/fuzz/work`. `fuzz_client.c` reuses `fuzz_adapter.c`'s input helpers,
log stubs and counting, not its adapter.
- **What runs:** `client.c` and the daemon's files with `fake_le.c`, as
  `client_test` builds them; a listening socket and the store in the work
  folder, both removed after each input; up to four clients at once, as
  root, as a member of the group `bluetooth`, or as View users (one with
  16 groups, none of them `bluetooth`). Requests are built from the 19
  ops of docs/client.md section 5, keys typed as `client.c`'s table has
  them or with the wrong type; or sent raw, in two pieces, or without
  their end. Devices and numbers seen in replies are reused, so requests
  can name a device found.
- **Its checks:** a View client's message changes no call count of the
  fake engine and no file of the store; each reply answers an id its
  client has open (an id of 0 for a message `client.c` cannot read, as
  `request()` does); at the end every request is answered, after each one
  still open is cancelled through `cancel` and every engine request
  ended; at most `CLIENT_REQUESTS_MAX` open; every message unpacks and
  fits `CLIENT_OUT_MAX`; every `name` and `alias` is valid UTF-8 by
  libc's own C.UTF-8 decoder, without control characters, at most 248
  bytes; no allocation or descriptor left.
- **Faults in my target on the way, none in `bluetoothd`:** the work
  folder's parent was not made, so the first run stopped at once; my end
  check wanted a reply to a scan, which docs/client.md section 5 says
  lasts "until cancelled", now cancelled first; libnv refuses an empty
  binary value, so a `gatt-write` value of no octets is left out, as a
  client must.
- **Seeds**, each followed by a copy printing every message: hello and
  the list with a preloaded device; a scan started, "Mouse" found, then
  connected, "ok"; "Keys" found, paired with a code shown, "ok", the scan
  "cancelled" at the end; a View client refused scan, forget and a new
  adapter name, "not-permitted"; a member of the group setting an alias
  with a control character, listed back as "Desk" and U+FFFD; hello in two
  pieces, then four raw octets, "bad-request" with id 0.
- **The checks tried:** a scratch copy of `client.c` letting View clients
  scan stopped on the View seed at the View check; one keeping control
  characters in names stopped on the alias seed at the name check. Both
  seeds pass on the real `client.c`.
- **Build:** without warnings, under ASan and UBSan.
- **20-second trial:** 13,610 inputs, 1,092 code points; no report. It is
  slow beside the others, since each input starts the daemon, sockets
  and store.

#### K560. H2g's run: 3 minutes, no finding (2027-01-01, Tested in the fuzzer)
The owner chose 3 minutes. `fuzz_client`, from K558's corpus: 114,268
inputs, 1,242 code points (1,092 in the trial), a corpus of 622 inputs,
peak memory 235 MB. No sanitizer report, no failed check (no View client
changed anything, every request answered once, every message whole and
within its limit, every name clean), no allocation or descriptor left,
no crash file. Coverage was still growing, so a longer run may reach
more.

#### K564. H2h's two targets: the saved files (2027-01-01, Built and fuzzed)
`tests/fuzz/fuzz_device_file.c` gives the input's text to
`device_store_parse()` or `device_store_adapter_parse()`. A refusal must
be DAMAGED or NEWER, with a reason, and leave the result untouched; an
accepted device must pass `device_store_valid()`, keep its ID, and come
back the same from `device_store_format()` and a second parse, formatted
to the same text within 4096 octets. `tests/fuzz/fuzz_store_dir.c` lays
out a store folder in `obj/fuzz/work/fuzz_store_dir` from the input: up to
16 files with a device, temporary, `.damaged`, cache, SDP, adapter or junk
name, a folder, or a link to a valid device file outside; contents from
the input, a valid file with one line changed, a valid file, or empty;
closed or open to the group; one of four times. It loads the folder as
another user (when asked), then as its owner twice. Each load runs
`device_store_adapter_load()`, `device_store_load()` and the cache and SDP
loads for four IDs, and is checked against what docs/store.md section 4
says, worked out by the target from the folder beforehand: the exact
devices found, in name order, the newer of two with one address (the
first name at the same time); temporary files gone whoever owns them, a
folder of that name kept (`unlinkat()` leaves it); damaged files of ours
renamed `.damaged`; a newer version, and anything not ours, untouched;
caches and SDP records of ours empty or over their limit deleted, others
read whole; nothing else changed; the file outside unchanged and never
found; the second owner load finding and changing nothing new; no
allocation or descriptor left. Only temporary files are deleted by the
load as another user, which docs/store.md's table allows: a temporary
file is never finished, whoever owns it. `tools/fuzz.sh` builds both, and
links `device_store.c` into `mkseeds`, which writes six device-file seeds
(LE, Classic, dual, a newer version, adapter files of versions 0 and 1) and
eight folders, one for each case in section 4. Built with no warnings. A
printing copy showed each folder seed reaching its case: three devices and
an adapter found with a cache and an SDP record read; four temporary files
deleted and the folder kept; a damaged device and adapter file renamed; a
newer version left; both same-address rules; a file open to others, a
folder and a link refused; two caches and an SDP record deleted; a load as
another user finding nothing. My own slips on the way, in the seeds only:
`VALID()` gave the adapter file a device's extra octet, shifting the
records after it, and three t octets named the wrong device, so the first
"usable" folder held a same-address pair and "dup" lacked its same-time
pair; all corrected and rechecked. Three deliberately broken copies of
`device_store.c` were each caught by their seed alone: without the
owner check ("other"), with the same-time rule reversed ("dup"), and a
formatter dropping the `last` line ("both", in `fuzz_device_file`).
20-second trials side by side: `fuzz_device_file` 3,294,257 inputs, 416
code points; `fuzz_store_dir` 39,635 inputs, 456 code points; no report.
`kyua test`: 411 of 412, `sandbox_test:drop` skipped (root). No change to
`bluetoothd`.

#### K565. H2h's runs: 5 minutes each, no finding (2027-01-01, Fuzzed)
`tools/fuzz.sh run fuzz_device_file 300` and `run fuzz_store_dir 300`,
side by side, from the corpora of the trials in K564.
`fuzz_device_file`: 48,940,285 inputs, 422 code points (the last new one
at input 17,206,861), 1,112 features, corpus 257 inputs, peak 699 MB.
`fuzz_store_dir`: 478,276 inputs, 465 code points, still growing at the
end (the last at input 473,093), 1,683 features, corpus 250 inputs, peak
110 MB. No sanitizer report, no failed check (every load as docs/store.md
section 4 says, every accepted file back the same through the
formatter), no allocation or descriptor left, no crash file.

#### K567. A usability review, and what virtual_oss needs to name a device (2027-01-01, Read)
At the owner's request, a review of how simple tasks are done and how
well `bluetoothd` suits desktop applets, from btctl.1, docs/settings.md,
docs/client.md and these sessions' laptop runs; nothing was run for it.
**Tasks:** pairing is one command (`btctl pair "Name" -y`), with a code
to type for a keyboard and a number to compare for a phone; `devices`,
`watch`, `connect`, `disconnect` and `set … alias` are plain, and
devices can be named by name. Rough: pairing a known device again
needs `btctl forget` first, since its name names the old record; a
device older than Bluetooth 2.1, without Secure Simple Pairing, is asked
for its PIN by `btctl pair` with SSP left on (GAP, Vol 3 Part C, 5.2.2.1;
`classic.c` `on_pin_req()` asks in any pairing of ours), not yet tried
with such a device, and only forcing a PIN on a newer one needs `adapter
ssp off` and a restart as root (corrected in place, at the owner's
request: this said a PIN device needed them; btctl.1's `adapter ssp` entry
and example corrected with it); sound needs a line in `/etc/bluetooth/hosts`, a long `virtual_oss`
command as root and `pactl load-module` for the desktop's mixer, for
each device and after each restart, with nothing done when the device
connects; a phone cannot pair to the laptop (`pair-incoming` is not
built); set-up is from source, with a kernel folder, `loader.conf`,
`rc.conf` and a group to join. Messages are full sentences and errors
plain words. **Applets:** one socket for every client, `btctl` not
favoured; the daemon sends facts and questions and the client words
them; events for devices, batteries and questions; permission checked
per request; slow clients kept from others; restarts documented. Gaps:
the desktop's existing Bluetooth applets are built for another stack's
D-Bus interface, which this project does not offer and whose
documentation its source rules exclude, so applets must be written for
this protocol; messages are `libnv` lists, easy from C only (a client
library is open in client.md section 11); no event gives a device's
sound device; the protocol is version 0, with `pair-incoming`,
`enter-code` and `gatt-changed` still to come. Suggested, in order:
sound set up by itself, pairing a known device again without `forget`,
`pair-incoming`, a client library or a text form. **Read for the first, in S1a** (the releng/15.1 clone):
`lib/virtual_oss/bt/bt.c:372-386` takes a device name only after
`/dev/bluetooth/`, as an address by `bt_aton()` or else a name by
`bt_gethostbyname()`; `lib/libbluetooth/bluetooth.c:289` `bt_aton()`
wants six parts split by colons, each one or two hex digits, so an
address takes up to 17 characters and the whole name up to 32, over
the 26 that `virtual_oss` takes (K290); `bluetooth.c:40` fixes the hosts
file at `/etc/bluetooth/hosts`, with no way to name another. So G5's
first question is answered: a short name in that file is needed for
any address with a two-digit part past the first few, unless
`virtual_oss` changes, which D164 rules out. `usr.sbin/virtual_oss/
virtual_oss/main.c:1787` `init_sndstat()` registers each device it makes
in `/dev/sndstat` as provider "virtual_oss".

#### K569. The `key-refused` warning in words (2027-01-01, Compiled and unit-tested)
A small fix agreed by the owner in the session (D179), after a review of
what a user sees when a paired device refuses its key: `btctl watch`
printed only the protocol word (`  warning: key-refused`), `btctl
devices` showed nothing, the log said "a device refused its key" without
saying which, btctl.1 did not mention it, and Classic devices never
raise it (`classic.c` `on_auth()` only logs and disconnects; task G9).
**Changed:** `btctl.c` `print_warning()` words the two device warnings
`bluetoothd` sends: for `key-refused`, that the device (by alias, else
name) no longer accepts its saved key, may have been reset or paired
elsewhere or be imitated, is not reconnected, and how to pair it again,
with `btctl forget <ID>` on its own line; for `abilities-changed`, that
it declares abilities it did not before; a word it does not know is
shown as it came. `daemon.c` logs `<ID in hex>: refused its saved key;
the key is kept and the device not reconnected` for a known device;
the ID-to-hex loop of `daemon_devices.c` became `id_hex()` in `daemon.c`,
used by both. btctl.1's `watch` entry says what the warning means and
what to do, and that it is seen only for LE devices for now. Marking
such a device in `btctl devices` needs a new field in the device
message, an interface change, so it is left to G9. **Checked:** built,
no warnings (`bluetoothd` daba66ec2d10aef1, `btctl` 9d7c6823083c9a1b);
`kyua test`: `bluetoothd` 413 of 414 (`sandbox_test:drop` skipped,
root), `btctl` 7 of 7; `print_warning()` run in a scratch harness that
includes `btctl.c`, for both words, with and without an alias, and an
unknown word; `mandoc -Tlint` on btctl.1 gives only the three style
notes it gave before. Not installed; not seen with a real device.

#### K573. G9a on the laptop: what a Classic device that refuses its key looks like (2027-01-01, Tested on the laptop)
No root step; `btctl` as the owner, `bluetoothd` as installed
(8b21c331a899bb82), read in its log. The DualSense, paired with the
laptop, was paired by the owner with a phone. **It still had our key:**
`btctl connect` at once after was accepted with the old key
(link key given, encrypted, key size 16, input device up), and at
19:54:44 it connected to us by itself, also with the old key; so pairing
it with a phone did not make it forget the laptop. With the phone
connected, and then with the phone's Bluetooth off after PS was pressed,
`btctl connect` gave `unreachable`, with no link and nothing asked:
PS seemed to make it look only for the phone, and no connection attempt
reached the laptop. **Question 1, us connecting to a device that
refuses our key:** the owner then put the DualSense in pairing mode
(Create and PS) and `btctl connect` was run. The log, in order: "a
paired device asked for its link key: given"; "a paired device asked to
pair outside a pairing: declined" (an IO Capability Request, answered
by `on_io_req()` with a negative reply, reason Pairing Not Allowed,
0x18); "a link to a paired device not authenticated (status 0x5):
disconnected". So the refusal came as Authentication Complete with
Authentication Failure (0x05), after the Controller had turned to
pairing; not 0x06. `btctl connect` answered `unreachable`, though
docs/client.md section 5 says `rejected` for a refused key: the
Classic connection ends with ENOTCONN, not EAUTH. No warning reached
clients, as K569 found. **Question 2, the device connecting to us:** not
seen: a device that has forgotten the laptop does not know it, and the
DualSense reconnects only to the last computer it used, so this case
looks rare; a device that keeps our address but not our key was not
found. **Question 3:** `btctl forget` and `btctl pair "DualSense
Wireless Controller" -y` paired it again at once; connected, key size
16, input device up, under a new ID. **For G9b:** on a link being
secured for a paired device, Authentication Complete with 0x05 (and
0x06, which the specification gives for a missing key, K571) raises
`key-refused`; a `connect` that ends so answers `rejected`, as
client.md says.

#### K578. G9b: Classic devices that refuse their key, the code (2027-01-01, Compiled and unit-tested)
As planned in D575 and agreed in D577. **`classic.c`:** `on_auth()`, for
a paired device's link whose authentication ends with Authentication
Failure (0x05) or PIN or Key Missing (0x06) (K571, K573), calls the new
`key_refused()`: it raises `ENGINE_KEY_REFUSED` for the device whose
saved key has the link's address, then `cconn_link_secured(..., false)`,
so a `connect` waiting on the link ends with EACCES, which
`connect_done()` already turns into EAUTH, `rejected`. The log line and
the Disconnect with Authentication Failure are as before; any other
status raises nothing. **`daemon.c`:** a Classic device's
`ENGINE_CONNECTED`, which comes only after its links are secured,
clears `key_refused`. **`client.c`:** the device message carries
`key-refused`, true, only while the key is refused. **`btctl`:**
`print_device()` adds `(key refused)`; btctl.1's `watch` entry says so
and that `connect` answers that it was rejected, in place of "only for
LE devices for now" (K569). **docs/client.md** sections 6 and 7: Classic
devices send the warning too, with GAP 5.2.2.3 (K576), and the new field.
**Checked:** built, no warnings (`bluetoothd` 26078c622b610546, `btctl`
d6292a186d16dc5a); `kyua test`: `bluetoothd` 415 of 416
(`sandbox_test:drop` skipped, root), `btctl` 7 of 7. New
`classic_test:connect_key_refused` (0x05 and 0x06: the event once, for
device 3, then the connect ended with EACCES and nothing more when the
link goes; 0x08: no event, the connect ended with ENOTCONN once the link
goes) and `daemon_test:key_refused_classic` (the warning, then
`ENGINE_CONNECTED` clearing it); `classic_test:secure_failed` now expects
the event for its 0x05; `client_test` checks the field present in the
warning's device event and absent in a listing. With the old `classic.c`,
`connect_key_refused` failed 6 checks and `secure_failed` 1. `btctl`'s
mark shown in a scratch harness that includes `btctl.c`; `mandoc -Tlint`
gives only the style notes it gave before. Not installed yet.

#### K579. G9b on the laptop, first run, and a fault found: `connect` still answered `unreachable` (2027-01-01, Tested on the laptop)
`bluetoothd` 26078c622b610546 and `btctl` d6292a186d16dc5a installed with
the owner's leave (the old ones kept in `/var/backups/bth` as
`*.pre-G9b`), `btctl.1` with them, then `service bth restart`; the mouse
came back by itself. **Making the DualSense refuse our key:** in pairing
mode alone it accepted the key (20:18:32). Paired with the phone again, the
phone's Bluetooth off and the DualSense in pairing mode, as in K573, it
refused it (20:22:37). **Seen:** the log's "not authenticated (status
0x5): disconnected" then, new, "<ID>: refused its saved key; the key is
kept and the device not reconnected"; `btctl watch` printed the device
with `(key refused)` and K569's warning in words; `btctl devices` showed
`(key refused)`. **The fault:** `btctl connect` answered `unreachable`,
not `rejected`. Our `connect` was still opening its `sdp` channel, which
waits for the link, when the authentication failed; `key_refused()`
ended only connections waiting in K_SECURE or K_CTL_IN
(`cconn_link_secured()`), so this one ended when the link went.
`classic_test:connect_key_refused` had answered the records first, with
the channel open, so it did not see it. **Fixed:** the new
`cconn_key_refused()` in `classic_conn.c` ends every connection to the
device that is not yet up (not K_FREE, K_UP or K_UNPLUG) with EACCES;
the test gains the case with the `sdp` channel left opening
(`l2.unconnected`): `ENGINE_KEY_REFUSED` for device 3, `ENGINE_SDP`
with EACCES, then the connect ended with EACCES. With the old call that
case fails 2 checks; with the fix `kyua test` gives 415 of 416
(`sandbox_test:drop` skipped, root). Built, no warnings: `bluetoothd`
8f00a95f272655e9. Not yet installed.

#### K581. G9b on the laptop, second run: `rejected`, the warning and the mark (2027-01-01, Tested on the laptop)
The fixed `bluetoothd` 8f00a95f272655e9 installed with the owner's leave
(the one before kept as `/var/backups/bth/bluetoothd.G9b-first`), then
`service bth restart`; the mouse came back by itself, and the
DualSense was listed without the mark, which is not saved. The DualSense,
still paired only with the phone (K579), in pairing mode: `btctl
connect` answered `rejected`; the log as in K579 (link key given,
pairing outside a pairing declined, "not authenticated (status 0x5):
disconnected", "<ID>: refused its saved key; ..."); `btctl watch`
printed the device with `(key refused)` and the warning in words, and
`btctl devices` showed `(key refused)`. Then `btctl forget` and
`btctl pair "DualSense Wireless Controller" -y`: paired and connected
at once, under a new ID, with no mark. So G9b's "Done when" is seen on
the laptop. (K580 is not used as a number: it is the keyboard's name.)

#### K586. G10 on the laptop: the base tools beside `bluetoothd` (2027-01-01, Tested on the laptop)
`bluetoothd` 8f00a95f272655e9 under `bth` on `kernel.btupdate`; each root
step asked. **Work:** `bthost` (a name from `/etc/bluetooth/hosts`);
`btsockstat`; `sdpcontrol -l browse` (local `sdpd`), and `search` to the
DualSense (HID record) and the UE BOOM 2 (Audio Sink); `browse` to either
device printed nothing, a `sdpcontrol` matter, searching works;
read-only `hccontrol` (`read_bd_addr`, `read_local_name`,
`read_connection_list`) and `l2control read_channel_list`; `l2ping` to
the UE BOOM 2 (16-octet replies, about 40 ms). **As designed:** ATT and
SMP refused to an ordinary user with EPERM (O6, `le_fixed_privileged` 1),
and to root as a second opener, with the mouse held by `bluetoothd`, with
EADDRINUSE; `bthidcontrol` reaches a device over SDP but works only with
`bthidd`, and the message naming `btctl` was never built;
`bluetooth-config` stops as an ordinary user, and as root would write
`hcsecd.conf`: not run, still undecided. **The DualSense and `l2ping`:**
every echo reply's Data Length is 8 more than the data sent and returned
(44 sent, 52 claimed and 44 received; 4, 12 and 4; 20, 28 and 20), so the
kernel drops each as malformed (K585) and `l2ping` waits: the device's
fault, as with the base stack. **`local_name` in `/etc/bluetooth/ubt0.conf`:**
after `service bth restart`, `bluetoothd` showed it in `btctl adapters`,
but the adapter kept its old name: as with the base stack, only
`rc.d/bluetooth` writes it, when the graph is built (K585); the file was
removed and `bth` restarted. **`service bluetooth start ubt0` with `bth`
running:** the graph was built already, so base's script failed and shut
the graph down (K585), Bluetooth going with it; `bluetoothd` logged "ubt0
has gone; waiting for it". Run again on the bare adapter it built the
graph, and `bluetoothd`, the same process, logged "ubt0 is back" 3 s
later and set the adapter up. `restart` is the command for a running
adapter. **`hccontrol reset`:** the DualSense's link dropped and the
adapter's name went blank, but `bluetoothd` logged nothing in 35 s and
set nothing up again: it has no handling for a reset (its setup runs only
on attach). `service bluetooth restart ubt0` ("Reset failed, retrying"
once) brought it back: "ubt0 was set up again; attaching again", then
"ubt0 is back". **The firmware loader:** nothing in the logs, so not
seen. **Not tried:** `rfcomm_sppd`, `rfcomm_pppd` and `btpand` (no device
offering them); the base stack on this project's modules.

#### K592. G11's code: noticing an adapter reset (2027-01-01, Built and tested; not yet on the laptop)
`hci_ready()` asks the node's state; `le_ready()` passes it on;
`daemon_check()`, when the graph's ID is unchanged, lets go of an
adapter whose INITED bit is gone (K590), logging "ubt0 was reset; to set
it up again: service bluetooth restart ubt0", and waits, as for an
adapter that has gone. `bluetoothd.8` and ROADMAP.md 3.9 say so.
`bluetoothd` a8dd232ec691fec0: no compiler warnings; kyua 417 of 418,
the usual root-only test skipped. New: `hci_test:ready` (set up, reset,
the kernel failing) and `daemon_test:adapter_reset` (nothing done while
set up or while the kernel cannot say; let go once on a reset, the
input device kept; not attached while still reset; back, with the same
input device, once rebuilt). Against the old `daemon_attach.c`,
`adapter_reset` failed 6 checks.

#### K593. G11 on the laptop: a reset noticed (2027-01-01, Tested on the laptop)
`bluetoothd` a8dd232ec691fec0 and its manual installed, the previous
binary kept as `/var/backups/bth/bluetoothd.pre-G11`; each root step
asked. After `service bth restart` the mouse reconnected. `hccontrol
reset` at 23:32:19; at 23:32:21, on the next check, `bluetoothd` logged
"ubt0 was reset; to set it up again: service bluetooth restart ubt0",
`btctl adapters` answered "no adapter", and nothing more was logged in
the 25 s after. `service bluetooth restart ubt0` ("Reset failed,
retrying" once, as in K586) and "ubt0 is back" 10 s later, with SSP,
scanning and the HID listener set up again by the same process; the
mouse connected 2 s after, with the same input device kept.

#### K598. G12's code: importing `hcsecd`'s pairings (2027-01-02, Built and tested; not yet on the laptop)
`hcsecd_import.c` parses `hcsecd.conf` and `hcsecd.keys` as `hcsecd` does
(K595): the lexer's tokens, strings to the last quote on a line, keys only
of 16 octets, a key file line only for an address with an entry, and a
configuration `hcsecd` would refuse giving nothing; where `hcsecd`'s lexer
would skip an unknown character, the file is refused. `bluetoothd.casper`
gains `hcsecd_read`, the two fixed files' text (no link followed, plain
files of at most 64 KiB); `daemon_attach.c` imports once per adapter
folder after loading its devices, marking it with `imported-hcsecd`
unless the read failed or a device was not saved. casper.md, store.md,
`bluetoothd.8` and ROADMAP.md 3.9 say so. `bluetoothd` 59190c9551d83993: no compiler
warnings; kyua 424 of 425, the usual root-only test skipped. New:
`hcsecd_test` (good entries, names with quotes, the key file replacing and
adding keys, 13 refused configurations, every cut-off length, more than 64
entries) and `daemon_test:import_hcsecd`, `import_hcsecd_fails` (a known
device not replaced; a PIN-only entry and one with neither skipped; keys
from both files saved unauthenticated; not asked again, and a forgotten
device not brought back; a failed read retried). My slips, in the tests:
a name's length miscounted twice, and two strings written on one line,
which `hcsecd` reads as one. `fuzz_hcsecd` (seeds: a configuration, with
keys, keys alone): 20 s, 1,483,381 inputs, 211 points, clean;
`fuzz_client`'s seeds clean with the import in the daemon. `hcsecd_read`
itself is untested: `priv_test` runs as the owner, who cannot read the
files.

#### K600. G12 on the laptop, first run, and FreeBSD's example skipped (2027-01-02, Tested on the laptop)
Each root step asked. The laptop's `hcsecd.conf` has 6 device blocks,
FreeBSD's three examples (K599) and three of the owner's, one key among
them; `hcsecd.keys` has 2 lines. `/var/db/bluetooth` and the previous
`bluetoothd` were copied to `/var/backups/bth/*.pre-G12`; `bluetoothd`
59190c9551d83993 and its manual installed, `bth` restarted. Log: "hcsecd's
pairings: 1 imported, 1 already known, 1 with only a PIN, 0 keys not
understood, 0 not saved"; the mark was made and `hcsecd`'s two files kept
their checksums. **A fault:** the one imported was "Dummy", FreeBSD's
example entry with its example key, taken for a pairing; every stock
system has it. The owner had it forgotten (`btctl forget`). **Fixed:** an
entry that is exactly that example, its address with its key, is skipped
and counted as "FreeBSD's example"; the same key elsewhere, or another key
there, is still imported. `bluetoothd` b14fd4202b95819e: no compiler
warnings; kyua 425 of 426, the usual root-only test skipped; new
`hcsecd_test:shipped`, and the example added to
`daemon_test:import_hcsecd`; `fuzz_hcsecd` has the shipped file as a seed,
its seeds and `fuzz_client`'s clean.

#### K601. G12 on the laptop, second run (2027-01-02, Tested on the laptop)
Each root step asked. `bluetoothd` b14fd4202b95819e installed, the
`imported-hcsecd` mark removed so that the import ran again, `bth`
restarted. Log: "hcsecd's pairings: 0 imported, 1 already known, 1 with
only a PIN, 1 FreeBSD's example, 0 keys not understood, 0 not saved";
`btctl devices` listed the same seven devices as before the import, no
"Dummy"; the mark was made again; `hcsecd.conf` and `hcsecd.keys` kept
the checksums of before the first run. The mark keeping a later start
from importing was not tried on the laptop, only in `daemon_test`.

#### K604. Q10's four commits (2027-01-02, Built and tested; not yet on the laptop)
Each commit built with no compiler warnings, kyua 425 of 426 (the usual
root-only test skipped, the same count as before), and every fuzz target
built, its seeds run and then 10 s of fuzzing, clean. (1) `le_browse.c` →
`le_gatt.c` and (2) `classic_conn.c` → `classic_hid.c`: `bluetoothd`'s
disassembly and strings the same as the installed b14fd4202b95819e. My
slip: the first rename was pushed as d08dbf3 with only the file moved,
as `git add` refused the old name, so that commit does not build by
itself; b2fe320 completes it. (3) `le_pairing` → `le_sm`: 677 names, whole
words only; the `simple_pairing` counts in every file unchanged, nothing
under `freebsd/sys` or `patches/` changed; the include guard renamed by
hand, as its leading `_` defeats a whole-word match; columns restored
where the shorter names moved them; the disassembly the same, the strings
differing only in the 13 renamed functions' symbols; `le_sm_test` 29 of
29. (4) `classic.c` (2,003 lines) → `classic.c` (1,485) and
`classic_pair.c` (about 430 moved lines): all 82 functions compared with
the old file, 58 identical and 24 identical but for `static`; 24 shared,
not the 22 said when agreed, as `cancelled()` and `auth_started()` cross
the split as callbacks; none clashes with another file's names. The
command and event macros moved to `classic_impl.h`, the pairing constants
to `classic_pair.c`, four forward declarations replaced by the header's
prototypes; no other line of the old file lost. The program's text is
unchanged; its code is laid out differently, as expected when functions
move between files. ROADMAP.md 3.13's file map has only its names
corrected, its update following this task.

#### K605. Q10 on the laptop (2027-01-02, Tested on the laptop)
Each root step asked. The previous `bluetoothd` copied to
`/var/backups/bth/bluetoothd.pre-Q10`, the Q10 build 0ddc45b1da7b2e8e
installed, `bth` restarted: the mouse reconnected at once; the K580 on a
key press (encrypted in 353 ms, usable in 757 ms); the DualSense on PS, as
a Classic controller (its saved key given, a 16-octet key, its input
device and `ps5dsense_bt` attached). Then `btctl forget` on the DualSense,
pairing mode, and `btctl pair "DualSense Wireless Controller" -y`:
"paired", connected under a new ID, a 16-octet key, the input device made
again. With Secure Simple Pairing on and no PIN asked, the pairing was
SSP, through `classic_pair.c`; the daemon logs no line for a pairing's
steps, so that is inferred, not read. The DualSense's "held keys will not
be released: Report Map not understood" was logged as it has been since
2026-12-30.

#### K610. Q11: `btctl`'s source in `usr.bin/bluetooth/btctl/` (2027-01-02, Built and tested)
`git mv` of the folder with its tests; `btctl/Makefile` finds
`client_proto.h` through `${SRCTOP}/usr.sbin/bluetooth/bluetoothd`;
`tools/build.sh` builds each program from its own folder;
`tools/install-bth.sh` names each program's folder in full;
docs/settings.md and ROADMAP.md 3.13 follow. Built with no compiler
warnings; `bluetoothd` 0ddc45b1da7b2e8e, the same file as installed;
`btctl` 68c0e02529489e5a, its code and strings the same as the installed
d6292a186d16dc5a's, the checksum differing by the folder in its debug
information; `match_test` 7 of 7, the daemon's 425 of 426 (the usual
root-only test skipped); `install-bth.sh -n` names the same destinations,
offering only to replace `btctl` with the same program. Not installed:
nothing the program does changes. Tool suites: build 19, gamepads 28,
get-source 32, install 129, layout 4, all passing; `patches-test.sh` 75
passed and 4 failed, `ng_hci`, `ng_l2cap`, `ng_btsocket` and `ng_ubt` as
built from the patches differing from `obj/modules`' copies. That
comparison uses only the patches, the kernel source and
`build-modules.sh`, none of them changed by Q11, and the suite had not
been run since before the last kernel changes (K527 and others say "not
run"): a fault from before, not looked into here.

#### K612. `patches-test.sh` builds with the kernel's options (2027-01-02, Tested, a small fix)
K610's 4 failures: the patched copy was built with plain `make`, so with
only the default options, while `build-modules.sh` has used the running
kernel's since F13 (K526). The patched source itself matched `freebsd/`
in every check. In `ng_hci.ko` the difference was a DTrace tracepoint
section and `m_gethdr`'s probe; rebuilt by hand with
`KERNBUILDDIR=obj/kconf/build`, `ng_bluetooth`, `ng_hci`, `ng_l2cap`,
`ng_btsocket` and `ng_ubt` were byte for byte as in `obj/modules`. The
test now builds with the caller's `KERNBUILDDIR`, or else
`obj/kconf/build`, as README.md's "Patching by hand" says, stopping if it
has no `opt_global.h`. Run again: 79 passed, 0 failed.

#### K616. G13, parts 1 and 2: Secure Connections turned on, the cipher logged (2027-01-02, Built and tested; not yet on the laptop)
Read first, 7.3.92 (Vol 4 Part E, page 2020): the write is refused with
Command Disallowed (0x0C) while the Controller is paging, page scanning or
has an ACL connection; and LMP Table 3.8 (Vol 2 Part C, page 622): Secure
Connections (Host Support) needs Secure Simple Pairing (Host Support) and
Secure Connections (Controller Support). So `classic.c`'s set-up, unless
Secure Simple Pairing is set off: feature page 2 read (7.4.4); with bit
136, the host setting read (7.3.91); if it is off, written after Simple
Pairing Mode, in the same pause of Scan_Enable, and not after a refused
Simple Pairing Mode. Each outcome logged: turned on, on already, the
adapter without it (P-192), not read, refused. `hci.c` now hands on
Encryption_Enabled as it is (0x01 E0, 0x02 AES-CCM on BR/EDR, 7.7.8; a Key
Refresh as "on, as it was"), the LE engine taking any value but 0x00 as
on, as before; `classic.c` keeps each link's cipher and names it in H1's
key size line, "encrypted, AES-CCM, key size 16". `bluetoothd.8`
describes both. New tests: `classic_test` `setup_sc`, `setup_sc_on`,
`setup_sc_only`, `setup_sc_refused`, `setup_sc_ssp_refused`,
`setup_sc_not` (no bit, page not read, short, another page, setting not
read or reserved) and `cipher_logged` (AES-CCM, kept over a key refresh, a
reserved value); `hci_test` checks 0x02 and a failed key refresh; the set-up
tests answer the new read with bit 136 clear. Built with no compiler
warnings, `bluetoothd` f3d4169332399195; 432 of 433 tests pass (the usual
root-only one skipped); the fuzz targets build, and
`fuzz_classic_hci`, `fuzz_classic_scan` and `fuzz_le_hci` run their seeds
clean. Part 3, a downgrade, waits for the owner.

#### K618. G13, part 3: an E0 link with a Secure Connections key refused (2027-01-02, Built and tested; not yet on the laptop)
As D617. GAP (Vol 3 Part C, 5.2.2.1.2, page 1264, and 5.2.2.2.1, page
1267): if "enabling encryption does not result in the correct encryption
type (i.e. AES-CCM or E0)", the Host "shall fail the channel establishment
and may disconnect the ACL link with error code 0x05 - Authentication
Failure". `classic_key` gains `sc`, filled from the store's `sc yes`
(`daemon_attach.c`); when a Classic link's key size is read, a link whose
saved key has it and whose cipher is E0 is logged ("paired with Secure
Connections but encrypted with E0: disconnected") and dropped through
H1's path, Authentication Failure. Only E0: a link found already
encrypted when the engine first sees it has no cipher known, and is kept.
`bluetoothd.8` says so. New test `classic_test:sc_downgrade` (E0 refused,
AES-CCM kept); with the check disabled it fails, at the expected
disconnection. `fuzz_classic_hci` gives one of its two keys the flag.
Built with no compiler warnings, `bluetoothd` 5741054ca61730c6; 433 of
434 tests pass (the usual root-only one skipped); the fuzz targets build
and `fuzz_classic_hci`'s seeds run clean.

#### K619. G13 on the laptop: Secure Connections for Classic (2027-01-02, Tested on the laptop)
On `kernel.btupdate`, each root step asked. `bluetoothd` 5741054ca61730c6
and its manual installed, the previous one kept as
`/var/backups/bth/bluetoothd.pre-G13`; `service bth restart`. The log:
"Secure Simple Pairing is on in the adapter", then "Secure Connections
turned on", the adapter taking the write at once; read back with K613's
scratch program, feature page 1 bit 67 (Host Support) now 1, page 2 bit
136 still 1. The mouse and the K580 (LE) reconnected as before. The
DualSense reconnected with its old key: "encrypted, E0, key size 16", not
refused (its key `sc no`). Forgotten and paired again (`btctl pair` by
name, `-y`): E0 again, its new key `authenticated no sc no` (0x04): it has
no Secure Connections, and pairs as before. The phone ("Nathan's S20",
not paired since D211): a first `btctl pair` by ID answered `no-device`,
the ID from a scan several minutes old (kept a minute); one started from
the phone was declined ("an unknown device asked to pair outside a
pairing", incoming pairing not being supported); `btctl pair` by name
then reached the number. Since the answer is due within 25 s
(`ANSWER_SECONDS`), too soon to relay, the owner agreed that the laptop's
side answer yes by itself and the owner accept on the phone, the numbers
compared afterwards: the laptop's was 749999, and the phone showed a
number and was accepted. Paired; "device 45 encrypted, AES-CCM, key size
16"; read as root, the flags only, its key `authenticated yes sc yes`
(0x08; 0x05 in D211). `virtual_oss` started by hand for the UE BOOM 2, as
docs/settings.md says, and the 30 s tune played smoothly, as the owner
heard: "device 2 encrypted, E0, key size 16". Not seen: a downgrade (an
`sc yes` device on E0), tested only by `classic_test:sc_downgrade`.

#### K628. G14 built: a pairing the device starts (2027-01-02, Built and tested; not yet on the laptop)
As agreed in D626, with the facts of K622, K624 and K627. `btctl accept
[-t seconds]`, 60 by default and 31 to 60, sends the new `pair-incoming`
request (`client.c`, `daemon_pair.c`), and the Classic engine
(`classic_pair.c`) opens the window. It reads Scan_Enable, the Class of
Device and the number of IACs. With two or more, it reads the current
IACs, writes the LIAC and GIAC and sets bit 13, which is limited
discoverable mode; with one, it is general discoverable mode. It then
turns inquiry scan on. It puts all of it back once the window is over and
at least TGAP(103), 30.72 s, has passed since the start, and Scan_Enable
also when `bluetoothd` stops. In the window, a device with no saved key
that sends its IO capabilities starts the pairing: the engine queues
`ENGINE_PAIR_FROM`, asks its name, and gives the IO reply once the name
is known or after 3 s, DisplayYesNo with "MITM Protection Not Required,
General Bonding" (0x04). The question is `compare` with the number when
both sides can show one, otherwise the new `incoming`, both with the
device's name and address. Declined still: a paired device and a PIN,
leaving the window open, and a pairing without bonding, which ends it
(0x18). Simple Pairing Complete and the key end it in either order; the
device's link is left as it is. `bluetoothd.8` describes the window and,
under CAVEATS, the PIN deviation of D625; `btctl.1` the command;
`docs/client.md` the request and question.

Tests: 11 new in `classic_test` (the number compared, with the key before
Simple Pairing Complete, Just Works refused, no name and a late name, the
window timing out and cancelled before 30.72 s, one IAC only, the three
cases declined, a PIN in a pairing, the limits and a second window or
pairing busy, the link dropped), `daemon_test:classic_incoming` and
`client_test:pair_incoming`. With TGAP(103) set to 0, with the IO reply's
value set back to 0x02, and with paired devices let in, a test fails each
time, at the expected check. `fuzz_classic_hci` can open a window, and
answers the new reads; its new seeds `incoming`, which runs the whole
pairing to its key and end, and `window`, run clean, and a 60 s run found
no crash. Built with no compiler warnings, `bluetoothd` 57f9c7dd1de4b94d,
`btctl` 8f56d1b63613bfca; 446 of 447 tests pass (the usual root-only one
skipped), `btctl`'s 7 of 7 and the tool tests.

#### K629. G14 on the laptop: a phone pairs from its own side (2027-01-02, Tested on the laptop)
On `kernel.btupdate`, each root step asked: `bluetoothd` 57f9c7dd1de4b94d
and `btctl` 8f56d1b63613bfca installed with both manual pages (the old
ones kept as `*.pre-G14` in `/var/backups/bth`), `bth` restarted; the
mouse usable in 117 ms. Before: `hccontrol read_scan_enable` "Inquiry
Scan disabled. Page Scan enabled [0x2]", `read_class_of_device`
`ff:01:0c` (bit 13 clear). The phone, paired in G13, was forgotten on
both sides. A loop read both every 2 s, as root, while the owner ran
`btctl accept` twice. The first window, 60 s, opened "in limited
discoverable mode": `[0x3]` and `ff:21:0c` (bit 13 set) throughout,
then "no device paired in the window", and `[0x2]` and `ff:01:0c` back;
the phone had not yet found the laptop, as it was looking for an older
name. In the second, after a fresh search on the phone, which showed
"loq-nathan (ubt0)", the phone paired from its screen 21 s in:
`btctl accept` printed the phone's name and address, then "Does the
device show 022578?", the owner typed y after comparing it with the
phone's, and it printed `paired`, returning after 31 s; the log has
"no longer discoverable" 31 s after the window opened, so TGAP(103) held,
and the settings were back as before. The link: "encrypted, AES-CCM, key
size 16"; the saved key `authenticated yes sc yes`, as read by root
(those words only). The K580 reconnected after a key press. Found: such a
device is saved without a Class of Device, so `btctl devices` calls the
phone "unknown". Not seen on the laptop: a pairing a device starts with
no window open (G9a saw it declined), and the declined cases in a window.

#### K632. A device that pairs from its side keeps its Class of Device (2027-01-02, Built and tested; not yet on the laptop)
A small fix (D179) for the gap found in K629. With the facts of K631, the
Classic engine now listens for Connection Request (7.7.4). While a `btctl
accept` window is open, it keeps the address and Class of Device of the
last device asking for an ACL link, 0x000000 being unknown; it sends
nothing, as the kernel answers the request. If that device then starts
pairing, `ENGINE_PAIR_FROM` carries the class, and the daemon saves the
device's kind from it, as for a device found by a scan. The class is
dropped when the pairing ends. Tests: `incoming_to_io` now sends a
Connection Request first and checks the class reaches `ENGINE_PAIR_FROM`,
or is left out when unknown (`incoming_no_name`); new
`classic_test:incoming_class_other` (a request before the window, and one
from another device: no class); `daemon_test:classic_incoming` checks the
saved kind is "phone". With the hand-over disabled, `incoming_compare`
fails at the class check. Built with no compiler warnings, `bluetoothd`
aed9288f0d24eb5d; 447 of 448 tests pass (the usual root-only one
skipped); the fuzz targets build and `fuzz_classic_hci`'s seeds run clean.

#### K633. The Class of Device fix on the laptop (2027-01-02, Tested on the laptop)
As K632, each root step asked: `bluetoothd` aed9288f0d24eb5d installed
(the old one kept as `bluetoothd.pre-cod` in `/var/backups/bth`), `bth`
restarted, the mouse and K580 back at once. The phone was forgotten on
both sides and paired again from its own screen in a `btctl accept`
window, the number compared by the owner: "an unknown device asks to
pair" 31 s into the window, then "no longer discoverable", and "encrypted,
AES-CCM, key size 16". `btctl devices` now lists it as `phone`, not
`unknown` (K629).

## Decisions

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
| D20 | Direct LE scanning stays open to ordinary users for now; to be revisited | 3.2, 4 | K25 |
| D21 | The `/dev/bthidbus` interface, version 0, as written in `docs/bthidbus.md`; its limits not taken from K28, K29 or K32 are first guesses | 3.3 | K10, K14, K28 to K33 |
| D22 | One `/dev/bthidbus` descriptor per HID Service, not per peripheral | 3.3 | K32 |
| D23 | Output reports still reach `bluetoothd` while the link is down | 3.3 | Judgement: LED state may change meanwhile |
| D24 | Vendor, product and version are passed to the kernel only when the vendor number is a USB one | 3.3 | K34 |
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
| D37 | The daemon decides and an engine does, as in `docs/engine.md`; a refused key is never deleted by itself. Asked for by the owner; the details are proposals | 3.2 | K19, K53; the split itself is from S8 |
| D38 | Saved devices as in `docs/store.md`: text, one file each, owned by `_bluetooth` and not root, the cache apart, and the HID descriptor checked again in the background. Asked for by the owner; the details are proposals | 3.2, 3.12 | K18, K34, K54, K55 |
| D39 | When a device refuses its saved key, the key is kept and the device waits for the user; clients are told and can offer "Pair again". Confirmed by the owner | 3.2, 3.11 | D37 |
| D40 | Only input devices reconnect by themselves at first; the user can change it for any device, and how is documented for users (`docs/settings.md`, later `btctl(1)`). Decided by the owner | 3.8 | K19 |
| D41 | Classic was checked against the design at the owner's request. Corrected: `encrypted` in the Casper command, event routing, the Classic encryption rule, and how a device with both transports is saved | 3.2, 4 | K56, K57 |
| D42 | The first tasks and working rules in `docs/tasks.md`. Asked for by the owner; the order and details are proposals | 4 | D21, D32, D33, D36 |
| D43 | Coding moves to a session on the FreeBSD laptop; `CLAUDE.md` carries the rules there, and anything touching the running system is asked first. The move was decided by the owner; the details are proposals | 4 | D32, D42 |
| D44 | The original risk list was checked against the plan. Added: a device with both transports connects over one at a time, and tests for a slow device and an unplugged adapter. The check was asked for by the owner; the rule is a proposal | 4 | S13 |
| D45 | All documents were read against each other before moving to the laptop, at the owner's request. Corrected: the allowed ioctls, saved abilities, which phase some tests and the battery level belong to, and when the rehearsal is needed. Open questions are now listed in one place | All | K58, K27, K56 |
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
| D66 | Task A1 is done (K93, K94): `ubt0` attached, the speaker played, and LE auto-connect was missing, as expected. Not expected, and kept in mind for A9: a cancelled LE connection stayed pending, and a scan failed meanwhile (K93). Decided by the owner | 3.7 | K93, K94 |
| D67 | `le_crypto` keeps private keys between 1 and r÷2 (Vol 2, Part H, Section 7.6), in `generate` and in `import`, although the section is in the BR/EDR part and LE's Section 2.3.5.6.1 refers to it for a, b and p: this meets the rule however it is read, at the cost of about two tries per key. A change to code `docs/reuse.md` marks Keep. Not chosen: leaving it, with the rule judged BR/EDR only. Decided by the owner | 3.11 | K97, K98 |
| D68 | Task B1 is done (K95 to K98): `le_crypto.c`, `le_crypto.h` and their 14 tests are in `freebsd/usr.sbin/bluetooth/bluetoothd/`, every sample value is the Core specification's, and all tests pass on 15.1. Starting OpenSSL before a sandbox closes (`docs/reuse.md`) is left for the daemon. Decided by the owner | 3.11 | K95, K96, K97, K98 |
| D69 | `le_pairing`: `LE_PAIRING_DIST_LINK_KEY` corrected to 0x08; received reserved Pairing Failed reasons reported as 0x08; reasons 0x0C to 0x10 defined. The passkey bit order is left as `fbsd-ble` has it, recorded as open until a real keyboard pairs. Decided by the owner | 3.11 | K101, K102 |
| D70 | Task B2 is done (K99 to K103): `le_pairing` builds, matches the specification except for the passkey bit order, which stays open until a real keyboard pairs, and stops before Just Works until the user agrees. Tested only against the simulated device. Decided by the owner | 3.11 | K99, K100, K101, K102, K103 |
| D72 | `gatt.c` turns notifications and indications on and off at the device, sharing the CCC between subscribers, rather than leaving it to the daemon: one place, tested, used by both the HID code and GATT watchers (client.md section 5). Decided by the owner | 3.9, 3.13 | K108 |
| D73 | Task B3 is done (K104 to K108): `att.c` split out of `gatt.c`, both checked against the specification, with several receivers, CCC sharing, a limit of 32 waiting procedures and a Service Changed watch. Tested only against the simulated device. Also a correction: D72's Roadmap column should read 3.2 and 3.8 (the ATT queue and event routing, and the generic GATT interface), not 3.9 and 3.13. Decided by the owner | 3.2, 3.8, 3.13 | K104, K105, K106, K107, K108 |
| D74 | The kernel's default LE connection timing is 30 ms to 50 ms (0x0018 to 0x0028), latency 0, as GAP recommends (K110), with a 4 s supervision timeout (Judgement: a device switched off is noticed in 4 s, and 80 missed events at 50 ms ride out interference; it is more than the specification's lower bound and HOGP's). Replaces S2's mouse timing and S1's 32 s timeout. Devices that ask for other timing get it (K27); per-device timing comes later (engine.md section 6). Decided by the owner | 3.1 | K19, K27, K110 |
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
| D182 | Task P1 done, by the owner, after looking at the result (K322): PROVENANCE.md holds the sources, licences, adapted code and readings, 115 K and 13 D entries; docs/log.md the rest, each entry in one file only and unchanged | docs/tasks.md (P1) | K322, D180, D181 |
| D183 | Track R planned and agreed, by the owner: R1 splits `le.c` (2,593 lines) and then R2 `daemon.c` (2,423 lines) by what each part does, from the code review's B2 and B5 (B5 taken before B1, the engine interface, so that B1 changes smaller files). No behaviour changes; the functions reordered within each new file, by the owner's choice, in a second commit after the plain split, each commit checked function by function. Named R, not B, as track B's task numbers are taken | docs/tasks.md (Track R) | the review (outside the repository), D179 |
| D184 | Task R1 done, by the owner, after the laptop check (K323 to K326): `le.c` is now `le.c`, `le_conn.c`, `le_pair.c`, `le_hid.c` and `le_browse.c` with the private header `le_impl.h`; every function unchanged but for `static` and six names prefixed `le_`; each file includes only what it uses. A third commit, trimming the includes, was added at the owner's request beyond D183's two. `hci.h` still needs `<sys/socket.h>` before it, left as it is. R2 (`daemon.c`) is next. |
| D185 | R2's grouping changed from D183, agreed by the owner before any code: a new `daemon_attach.c` takes the adapter's attach, detach and check, the loading of saved devices and caches and the Classic start, which would have left the core over 1,000 lines; HID set-up and `daemon_kind_word` and `daemon_class_word` go with the devices; `daemon_gatt.c` is kept though small (about 130 lines), since GATT grows with F6b2b and F6b2c. Names that clash take the `daemon_` prefix, as R1's took `le_`. Three commits, as R1. |
| D186 | Task R2 done, by the owner, after the laptop check (K327 to K330): `daemon.c` is now `daemon.c`, `daemon_attach.c`, `daemon_pair.c`, `daemon_devices.c`, `daemon_gatt.c` and `daemon_adapter.c` with the private header `daemon_impl.h`; every function unchanged but for `static`, the calls `found` and `reply` renamed `daemon_found` and `daemon_reply`, and two stray comments put back above `attach()` and `classic_attach_now()` (part of review item C5). Track R is finished. |
| D187 | Track Q planned for the remaining code-review items, by the owner, and its first task Q1 (review B4, a smaller `struct engine_event`) agreed, after being told its gain is mostly clarity: the copying it saves, at most about 3 MB a second for a fast mouse, is far below anything noticeable. B4 does not affect B3 (one shared event queue); the owner chose B4 and then B3, which is to be planned after Q1. |
| D188 | Task Q1 (review B4) done, by the owner, after the laptop check (K332, K333): `struct engine_event` is 576 bytes, its four payloads in an anonymous union, kept under 1 KB by a `_Static_assert`; `daemon_test:any_order` fills only each kind's part. Left open: test objects shared by several test programs are not rebuilt when a header changes (K332), so the tests are built clean after any header change until `tests/Makefile` is mended. B3 is next, as Q2, to be planned. |
| D189 | Task Q2 (review B3, one shared event queue) agreed by the owner, after asking whether the callers could interfere: they share the code only, each keeping its own queue, and `evq.c` holds no state. Left out: whether the daemon should abort, as the engines do, rather than log and drop an event (even a request's DONE) when out of memory. |
| D190 | Task Q2 (review B3) done, by the owner, after the laptop check with the speaker (K334, K335): `evq.c` serves the LE and Classic engines' queues and the daemon's two, each caller keeping its own policy, and every copy left behind is wiped, closing four gaps. Still open from the review: the daemon logs and drops rather than aborting when out of memory (D189), and the tests' missing header dependencies (K332). |
| D191 | Task Q3 (review C1, HCI constants in one place) agreed by the owner: a userland `hci_codes.h` for what `ng_hci.h` lacks, `ng_hci.h`'s names used where it has them, no change to the kernel header (adding the missing names there is left for later, as a kernel change); the tests keep their own copies so a wrong value in the program is still caught. Proof of no change: matching disassembly. |
| D192 | Task Q3 (review C1) done, by the owner (K340, K341): `hci_codes.h` holds what `ng_hci.h` lacks, each error code is defined once, `classic.c` uses `ng_hci.h`'s names, and the compiled code is unchanged. Left for later: adding the missing names to `ng_hci.h` itself, as a kernel change. |
| D193 | Tasks Q4, Q5 and Q6 (review C2, C3 and C4) agreed by the owner, to be done one at a time in that order with one laptop check after all three. Q4 has two clock hooks, not the review's one, because the tests drive seconds and milliseconds separately; `btctl` keeps its own clock. Q6 leaves the key names as text. |
| D194 | Tasks Q4, Q5 and Q6 (review C2, C3 and C4) done, by the owner, after the shared laptop check (K342 to K345): one clock module with two hooks, `client.c` dispatching through its table, and `client_proto.h` shared by `btctl` and the daemon. Left as agreed: `btctl` keeps its own clock; key names stay as text. |
| D195 | The K580's `state=5` message: D176's "change nothing" reversed by the owner. Data that comes before encryption on a channel that asked for it is still dropped, logged at the info level, not as an error; done with the review's small kernel fixes as one small fix (K347). Decided by the owner | 3.7 | K316, K347, D176, D179 |
| D196 | K347 (the review's small kernel fixes and D195's quieter message) done, by the owner, after the boot test (K348): the modules run, the mouse and K580 work, and the `state=5` error line has not appeared since. Left as they are: the "Data before encryption dropped" line is checked by reading only, since no data came before encryption on the K580's reconnect at debug level 4; the out-of-memory alerts likewise; the speaker was not tried on these modules. Decided by the owner | 3.7 | K347, K348, D195 |
| D197 | A read-only review for duplicated code, at the owner's request (2026-12-27), left for now by the owner; nothing changed. Found in the programs: the engines' outer layer in `classic.c` and `le.c` (`wake`, `queue`, `done`, `deliver`, `rearm`, the run loop and the set-up in `*_new`, about 80 to 100 lines); `att_read()` and `smp_input()`, one receive loop (25 lines); `le_gatt_read()` and `le_gatt_write()`, the same checks and slot search (20 lines); smaller repeats in `daemon_pair.c` and `btctl.c`. In the tests: helpers shared in all but name by `bthid_fake.c` and `bthid_stress.c` (about 100 lines), by `classic_test.c` and `le_test.c` (the fake adapter, about 75) and by `client_test.c` and `daemon_test.c` (about 30). The project's kernel changes add no copies beyond stock patterns. Decided by the owner | | |
| D198 | A read-only review of performance, at the owner's request (2026-12-27). `bluetoothd` used 0.32 s of CPU in about 22 minutes of use; while idle it and Casper each wake about 0.6 times a second, from the 5-second check (D107, D134). A report costs about six copies of a 576-byte event and about 9 to 10 system calls, read, not traced. `evq_pop()` moves the whole queue on each pop, of no cost at the usual lengths. Scanning, disk writes and `bthid_write` were found light. The cost that shows is the time to be usable after a reconnect: on the cached path `hogp.c` waits for the hash read, the Service Changed and Battery Level CCC writes, the battery read and one CCC write per Input Report, one at a time (Core Vol 3 Part F 3.3.2), at a 30 to 50 ms interval (Part C 9.3.12.2). The owner chose task S1, the battery and Service Changed after ready. Not chosen for now: not waiting for the Input Report CCC writes, though Part G 3.3.3.3 has a bonded server keep them, and a shorter interval during setup, against GAP's "should". Open, unchecked: whether a report sent before setup ends, such as the K580's waking key press, is dropped by `h_input`. Decided by the owner | | |
| D199 | Task S1 (the battery and Service Changed after ready) agreed by the owner, as written in docs/tasks.md. |
| D200 | Task S1 (the battery and Service Changed after ready) done, by the owner (K349 to K351): `ready` waits only for the Input Report CCC writes, and the battery and Service Changed procedures end after it without touching the count; 325 of 326 tests pass, plain and under ASan and UBSan, three deliberate faults caught; on the laptop the HID services are read about 60 to 115 ms sooner for the mouse and 140 to 160 ms for the K580, the battery still shown. Caveat: the times before are one reconnect each (K348). Still open from D198: not waiting for the Input Report CCC writes, a shorter interval during setup, and whether a report sent before setup ends is dropped. Decided by the owner | | K348, K349, K350, K351, D198, D199 |
| D201 | Task F6b2b (`gatt-watch` and `value` events) planned in full in docs/tasks.md, proposed to the owner. Two choices in it: watchers are counted in the daemon for each device and handle, so the engine holds one subscription for each handle (D177); and a new `gatt-ended` event, since a device without a record, such as the phone, gets no `device` event when its link goes, and a client would not otherwise know that its watches ended. Not chosen: one subscription for each client watch, which would send each value once for each. |
| D202 | Task F6b2b agreed by the owner as written in docs/tasks.md, with the watchers counted in the daemon and the new `gatt-ended` event. |
| D203 | F6b2b changed, agreed by the owner (2026-12-28): the daemon passes every client's `gatt-watch` on to the engine, not only the first for a handle, so that each `generation` and handle is checked; off still only from the last watcher. docs/tasks.md's F6b2b row corrected | 2.4 | K353 |
| D204 | F7 planned in docs/tasks.md (proposed): `btctl(1)` and `bluetoothd(8)` in mdoc(7), settings.md first given a section for `gatt watch`, the pages installed by `install-bth.sh`, checked with `mandoc -Tlint` and a comparison with `usage()` and settings.md | 3.7 | ROADMAP.md 146, client.md 3, settings.md |
| D205 | F7 agreed by the owner as written in docs/tasks.md (2026-12-28) | 3.7 | D204 |
| D206 | F7 done, by the owner's judgement (2026-12-28): `mandoc -Tlint` quiet but for the two pages not yet in the manual database, the comparison found nothing missing (K357), the pages installed and shown on the laptop (K358), and the owner found they read well. Left: `makewhatis` at the next periodic run; `btctl` reading a leading 0 as octal, and `bluetoothd.c`'s stale first comment, both noted in K357 | 3.7 | K357, K358, D204 |
| D207 | The sandbox review's items 1 to 3 done as a small fix (K359, K360). Left open: item 4 (resource limits, to be planned in docs/tasks.md if wanted), 5 (store directory mode), 6 (adapter name in `main()`), 7 (`-z now`), and the adapter directory's unneeded `CAP_MKDIRAT` (2026-12-28) | 3.6 | K359, K360 |
| D208 | G2b2c planned (proposed): Numeric Comparison in Classic pairing, from K361 item 1; the owner agreed items 2 and 3 of K361 as small fixes and item 1 to be planned (2026-12-28) | 3.13; client.md 6 | K361 |
| D209 | G2b2c agreed by the owner as written in docs/tasks.md (2026-12-28) | 3.13 | D208 |
| D210 | User Passkey Notification added to G2b2c, by the owner: a Classic keyboard's code shown as the existing `show-code` question; tested only with the simulated adapter for want of a Classic keyboard; the event mask looked at if the adapter does not deliver it (2026-12-28) | 3.13 | D208, D209, K363 |
| D211 | G2b2c done, by the owner (2026-12-28): K365, K366. Left open: Secure Connections host support for Classic, so keys are P-256 (type 0x08 not 0x05); `btctl pair` by name listing the scan while it asks; whether 25 seconds is enough for a comparison; the paired record taking a new ID; the Classic keyboard code tested only with the simulated adapter | 3.13 | D208, D209, D210, K365, K366 |
| D212 | F8 planned (2026-12-28): the reconnect default of settings.md (LE devices on once their HID services are set up, off otherwise), test 8 for the questions that exist, tests 10 and 11 shown on the laptop, the reconnect box on the laptop; LE `compare` and `enter-code` left to their own task. Proposed | Phase 2b | K368 |
| D213 | F8 agreed by the owner as written in docs/tasks.md, after the questions were explained (2026-12-28) | Phase 2b | D212 |
| D214 | F8 done, by the owner (2026-12-28): K369, K370; the reconnect box and the box for client.md tests 8, 10 and 11 ticked. Left: the new default shown on the laptop at the next fresh LE pairing; LE `compare` and `enter-code` for their own task; test 10 with the phone under F6b2b | Phase 2b | D212, D213, K369, K370 |
| D215 | Sound set up by a user without root written up as task G5, a draft for discussion, at the owner's request (2026-12-28): `bluetoothd.casper` starts the base system's `virtual_oss` for a paired audio device on a Control client's request, after a finding-out step; the `devfs` rule for `/dev/cuse` left to administrators | 3.6 | K290, K371 |
| D216 | F6b2b done, by the owner (2026-12-28): K355 (the K580's battery watched, a HID handle refused) and K376 (the phone's notified and indicated values, client.md test 10 with two watchers and a reader, `gatt-ended` when the phone's Bluetooth went off). Left: F6b2c, and checking against the ATT rules that the indication was confirmed | Phase 2b | K355, K376 |
| D217 | F6b2c planned (2026-12-28) in docs/tasks.md: `le_browse.c` watches Service Changed once a client has listed a device, sharing HOGP's subscription on a HID device; a change drops the whole layout and generation, ends every watch on the device (forgotten in the range, turned off outside it) and the requests in the range with `stale`, and sends `gatt-changed` to the clients that watched it; `btctl gatt watch` exits 1. Proposed | Phase 2b | K377 |
| D218 | Task F6b2c agreed by the owner as written in docs/tasks.md (2026-12-28), with the five choices: HOGP unchanged, the whole layout dropped, every watch on the device ended, a waiting write `stale`, only watchers told. |
| D219 | F6b2c changed, by the owner (2026-12-29): a Service Changed without a CCC, as on the owner's Android phone, is also watched, nothing written, and acted on if indicated; reading the Database Hash not taken up | Phase 2b | K380 |
| D220 | F6b2c done, by the owner (2026-12-29): K378 (the tests, plain and sanitized, the deliberate faults), K380 and K381 (on the laptop, the phone's added service ended a watch with the message and was listed; the K580 unaffected). Left: a waiting request, a change during discovery and a device with a CCC on hardware, by the tests only | Phase 2b | K378, K380, K381 |
| D221 | Task F9 planned (2026-12-29): settings.md run word for word in three parts (as the owner; with input interrupted, re-pairing the mouse; as root, sound and switching stacks), removal, PIN pairing and the `devd` rule read only. Proposed | Phase 2b | D136 |
| D222 | Task F9 agreed by the owner (2026-12-29): all three parts; the K580 is not paired again | Phase 2b | D221 |
| D223 | A small fix agreed in the session (D179), 2026-12-29: `daemon_disconnect()` names the device on its request to the engine, so a found device's link is marked down (K382) | 2.4 | K382 |
| D224 | F9 done, by the owner: settings.md run word for word on the laptop (K383, K385, K387), its wording fixed where it was wrong, one bug found and fixed on the way (K382); the Phase 2b box for `btctl(1)` and settings.md ticked. Only read: "To remove it", PIN pairing, the `devd` rule; not tried: `bth` refusing to start while `hcsecd` or `bthidd` is enabled | Phase 2b | D221, D222 |
| D225 | Task S2 proposed, at the owner's request: the mouse's smoothness measured as the gaps between its `evdev` reports while other devices are read, scanned, slow or out of range; the reading of `bluetoothd`'s loop first. Judgement: 100 ms, about two to three of the laptop's connection intervals (D74), as the line a gap must not cross beyond the baseline; to be agreed | Phase 2b | D198, D224 |
| D226 | Task S2 agreed by the owner as written (2026-12-29), with case f and the script in `tools/` | Phase 2b | D225 |
| D227 | S2 done, by the owner (K389, K391): the mouse kept its 9 ms rhythm with nothing over 100 ms in every case but one scanning run of four (192.6 ms, unexplained, perhaps the hand), no report lost, no hitch felt; the Phase 2b box ticked. The phone was not tested. The address resolution left off after a refused command (K389) is to be planned | Phase 2b | D225, D226 |
| D228 | Task F5c proposed, at the owner's request: address resolution left off after Command Disallowed outlasts 1 s of retries (K389) is a real path, not a test error: the trigger, a `btctl connect` giving up, is a documented action, and the refusal is allowed by Core Vol 4 Part E 7.8.44; it is a race, seen twice in one day and not every time, and harmless with these devices, since the only one with an IRK reconnects by its identity address. Fixed by trying again from the 5-second check, after reading what was pending | Phase 2b | D151, D227 |
| D229 | Task F5c agreed by the owner as written (2026-12-29) | Phase 2b | D228 |
| D230 | F5c done, by the owner (K392 to K395): a resolving list step refused as busy beyond the retries is tried again every 5 s, and resolution is on within about a second of a `btctl connect` ending, where before it was left off; the trigger found to be a connect that puts a device back on the reconnect list, every time. Unexplained: K389's warning at the end of a connect. By the simulated tests only: a refusal of the first step no longer taken as unsupported | Phase 2b | D228, D229 |
| D231 | Unneeded and unused declarations removed, agreed by the owner as a small fix (K396): four prototypes, `priv_adapter_list()`, and three test-only functions moved under `*_TESTING`; crypto functions, `gatt_exchange_mtu()`, spec code tables and upstream code kept | Phase 2b | K396 |
| D232 | The project is an alternative stack installed alongside the base system's, and a testing ground, not a replacement on its way into base; whether it, or parts of it, ever join base is left for later, by the owner (2026-12-30). README.md, ROADMAP.md (1, 3.3, 3.5, 3.7, 3.9, 3.13, Phase 3, O4) and PROVENANCE.md's opening reworded; the plan to rename `bth`, accept `hcsecd_enable` and `bthidd_enable` as old names, and retire `hcsecd` and `bthidd` dropped. The source rules are unchanged. Past entries keep their wording | All | — |
| D233 | Tasks F10 (a marker in this project's `ng_hci`, checked by `bth` and `bluetoothd`) and F11 (installing to try it: fetch the source, build, an install that makes the kernel folder, installs the Netgraph modules and makes the users, `ng_ubt`'s AX201 fix only on request, the main kernel only with `-K`, and a removal script) as written in docs/tasks.md. Proposed, to be agreed by the owner | Phase 2b | — |
| D234 | Tasks F10 and F11 agreed by the owner as written in docs/tasks.md, F10 first (2026-12-30) | Phase 2b | D233 |
| D402 | F10 done, by the owner (2026-12-30): `ng_hci` reports `net.bluetooth.hci.btupdate` = 1, and `bth` and `bluetoothd` refuse to start without it, naming the module loaded (K397). On the laptop: started on `kernel.btupdate` with both devices working (K399, K401), refused on the normal kernel at boot and with `service bth onestart` (K400). That refusal comes at the new `ng_hci` check, before the `bthid` one the task names | Phase 2b | D233, D234 |
| D404 | F11 part 1 rewritten at the owner's request (2026-12-30): `get-source.sh` uses, in order, a tree the user names (`-s`, refused when it fails or cannot be checked unless `-F`), `/usr/src` from pkgbase checked with `pkg check -s`, `/usr/src` as a clean git checkout at the kernel's commit, then downloads the smallest set that works, saying first what, how large and why, and asking. `build-modules.sh` accepts a tree checked by `pkg`, which widens D49. Proposed, to be agreed by the owner | Phase 2b | D49, D233, D234, K403 |
| D405 | F11 part 1 as rewritten (D404) agreed by the owner (2026-12-30) | Phase 2b | D404 |
| D406 | The programs' `share/mk` is found or fetched by `get-source.sh` too, the smallest way first (git 16 MiB, else the package `FreeBSD-src`, 127 MiB, keeping only `share/mk`); from packages, the same release at any patch level is accepted. Agreed by the owner (2026-12-30) | Phase 2b | D404, K409 |
| D407 | Task F12 (patch files for patching by hand: `tools/make-patches.sh`, a patch against S1 and one against the running release, and "Patching by hand" in README.md) as written in docs/tasks.md. Proposed, to be agreed by the owner | Phase 2b | K411 |
| D412 | F12 as written in docs/tasks.md (D407) agreed by the owner (2026-12-30), to follow F11 | Phase 2b | D407 |
| D417 | F11 done, by the owner (2026-12-30): `get-source.sh` (K406 to K409, a real download K415), `build.sh` (K410), `install-bth.sh` (K413) and `remove-bth.sh` (K414), with the scratch tests passing (110 install and removal, 52 `get-source.sh`); on the laptop the root install changed nothing and both devices kept working, and `remove-bth.sh -n` refused while `bth` is enabled (K416). Not run as root on a real system: making the kernel folder and users, and a removal; covered only by the scratch tests | Phase 2b | D233, D234, D404 to D406 |
| D419 | Added to F12 at the owner's request (2026-12-30): the main patch named `bt-update-16-current-<S1>.patch`; the patches kept in `patches/` in the repository; "Installing by hand" in settings.md, each step of `install-bth.sh` and `remove-bth.sh` as plain commands, README.md pointing to it. Agreed | Phase 2b | D407, D412 |
| D422 | A patch for each supported release, not only the running kernel's (K421): `make-patches.sh` reads each release's files from a local clone or fetches only the patched paths (about 17 MiB each, said and asked); `patches/` holds 15.1's, 15.2's and the 16-current one; each tested by applying it to its release's files; built and run only on 15.1 until the laptop moves. Proposed, to be agreed by the owner | Phase 2b | K421, D419 |
| D423 | D422 agreed by the owner (2026-12-30), and today's main checked (K424, K425) | Phase 2b | D422 |
| D426 | F12 done, by the owner (2026-12-30): `make-patches.sh` and its 44 tests, `patches/` for 15.1, 15.2 and 16-current, "Patching by hand" in README.md and the hand steps in settings.md (K418, K421, K425, K428) | Phase 2b | D407, D412, D419, D422 |
| D430 | Task G6a (an Xbox controller: finding out, no code; a scan, a pairing attempt only if it is LE, and the reading for Classic HID if it is Classic) as written in docs/tasks.md, at the owner's request. Proposed, to be agreed by the owner | Phase 3 | — |
| D431 | Task G6a agreed by the owner as written (2026-12-30) | Phase 3 | D430 |
| D434 | Task G6b (a driver of its own for the Xbox Wireless Controller over Bluetooth, `xbbtgp`, adapted from `xb360gp`, matching only vendor 0x045e product 0x0b13 on Bluetooth, loaded by `bth`) as written in docs/tasks.md, at the owner's request. Chosen over patching `hgame` because it changes nothing for other devices and leaves base untouched, and gives gamepad button codes. Proposed, to be agreed by the owner | Phase 3 | K432, K433 |
| D435 | Task G6b agreed by the owner (2026-12-30), with the driver named `xbox_btgp` in place of D434's `xbbtgp`; a hyphen (`xbox-btgp`, asked first) cannot be used in a driver name, since FreeBSD's module macros paste it into C identifiers (`sys/sys/bus.h:915`, `sys/sys/module.h:119-174`) | Phase 3 | D434 |
| D436 | G6a done, by the owner (2026-12-30): the controller uses LE and pairs; `hgame` drops its triggers (K432, K433); the next plan, G6b, agreed | Phase 3 | D430, D431, D435 |
| D445 | The driver keeps the name `xbox_btgp`, not `xbox1gp`, and the controller over USB is left aside, by the owner (2026-12-30). `xbox_btgp` matches only Bluetooth; FreeBSD has no driver for these controllers over USB (`usbhid` takes the Xbox 360 pad's vendor interface only, `usbhid.c:763-767`), so USB would be other work, outside this project's Bluetooth scope. Not checked on hardware | Phase 3 | D435, K441 |
| D446 | Noted in docs/tasks.md, section 7 (Open), at the owner's request (2026-12-30): `xbox_btgp` as a FreeBSD patch of its own once FreeBSD has BLE HID, and two `hgame` fixes (K437, K432) as patches that help now. Read only: `xbox_btgp` has run only under this project's `bthid` | Phase 3 | K432, K437, K441 |
| D448 | Task G7a (Classic HID: finding out, no code; HIDP, SDP, L2CAP and DI read, base `bthidd` and `libsdp` as reference, the DualSense's SDP records read with `sdpcontrol`) as written in docs/tasks.md, at the owner's request, with HIDP added to `refs/` (S24). Proposed, to be agreed by the owner | Phase 3 | K447 |
| D449 | Task G7a agreed by the owner as written (2026-12-30) | Phase 3 | D448 |
| D453 | G7a done, by the owner (2026-12-30): the reading (K450, K451) and the DualSense's HID record (K452) recorded, and the plan agreed: G7b (the first connection, made by us, kept as one task), G7c (the device connecting to us), G7d (disconnects, unplug, suspend), written in docs/tasks.md as drafts, each to be agreed before its code; Classic keyboards and mice, and the DualSense's vendor reports, later | Phase 3 | D448, D449, K450 to K452 |
| D454 | Task G7b agreed by the owner as written (2026-12-30) | Phase 3 | D453 |
| D455 | G7b reads SDP with a small client of its own inside `bluetoothd`, chosen by the owner (2026-12-30). Not chosen: `libsdp` behind a wrapper (its `sdp_search()` blocks, so it would need a thread and its private session structure), and a helper program running `libsdp` unchanged (it would parse radio data outside the sandbox, against ROADMAP 3.6, rule 1). The client is permanent, not a one-off: Classic HID, the PnP Information record and AVRCP (G4b) all use it; it only asks (ServiceSearchAttribute), and `sdpd`, `sdpcontrol` and `libsdp` stay as they are. An outgoing SDP query already works beside a running `sdpd` (`bthidcontrol query`, K452); `sdpd` restarted while a query is open is unchecked (K42) | Phase 3 | D454, K35, K42, K451 |
| D456 | G7b keeps a Classic device's HID record in its own file, `<id>.sdp`, beside `<id>.cache`, chosen by the owner (2026-12-30): saved and read as the cache, so that a device with both transports keeps both engines' layouts; the vendor and product go in the existing `hid` line, so the device file's format does not change. Read over SDP at the first connection after pairing; later connections start from it; read again once after each start of `bluetoothd` and each return of the adapter, a changed descriptor saved and the input device made again, as for LE (store.md 5). Not chosen: sharing `<id>.cache`, which the two engines would overwrite for a dual-mode device | Phase 3 | D455, K459 |
| D465 | `xbox_btgp` made optional at the owner's request (2026-12-30): it was added for one controller and need not be part of the stack. `rc.d/bth` loads only `bthid`; `install-bth.sh -x` installs the driver (without `-x` a copy is left, and `-r` says it would go); `kld_list="xbox_btgp"` in rc.conf loads it at boot; `make-patches.sh` writes it as `patches/xbox_btgp.patch`, new files only, applied after the main patch. Also fixes a fault found in K464: `service bth restart` with the driver loaded failed, because `rc.subr` checks a required module by its registered name, `hidbus/xbox_btgp`, then refused to load it again. Loading it only when the controller connects was considered: `devmatch` would load `hgame` first (it sorts the list) and `hgame` would keep the device, and `bluetoothd` loading it would give the sandbox a new privilege; not done. | G6b | D434 |
| D467 | Task G7b taken as done by the owner (2026-12-30): K456 to K464; on the laptop the DualSense paired, was connected by `bluetoothd` after pairing (the same code as `btctl connect`, which was not typed by itself), and every control worked through `hgame`. Follow-ups noted, not part of G7b: `btctl disconnect`'s LE wording for Classic devices; bthid not releasing held controls for the DualSense's Report Map; a driver for the DualSense's layout | Phase 3 | D454 |
| D468 | Task G7c agreed by the owner (2026-12-30) with the kernel module change (B): `ng_btsocket_l2cap.c` answers a Classic channel to a listening socket that asks for encryption "pending" until the link is encrypted, then "successful", or "refused, security block". Chosen over accepting at once and ignoring data until encryption in `bluetoothd` (A), which does not meet HIDP 5.4.3.4.3. Read for it: no HCI setting meets it for Secure Simple Pairing devices (Core Vol 4 Part E 7.3.24; no HCI Write_Encryption_Mode in Core v7.0); base FreeBSD's Classic security is link-level (`rc.d/bluetooth:173-198`, both settings off by default) and base `bthidd` has no encryption check, so base accepts HID channels before encryption: a fix worth offering to FreeBSD. Only `ng_btsocket.ko` changes; GENERIC has no Bluetooth | Phase 3 | D453 |
| D476 | Task G7c taken as done by the owner (2026-12-30): K470 to K475; on the laptop, on `kernel.btupdate` after a restart, the DualSense switched off and on reconnected by itself, its link encrypted before `bluetoothd` was given the channel, and its controls worked through `hgame`. K475's step 5 (the Xbox controller, with K444's step 4) left for when the controller is at hand. Follow-ups noted, not part of G7c: G7d (unplug and suspend); a driver for the DualSense's layout (right stick on Z and Rz, triggers on Rx and Ry, as its Report descriptor names them, K475) | Phase 3 | D468 |
| D478 | Task G7d agreed by the owner (2026-12-30), narrowed from the draft: virtual cable unplug both ways only, as written in docs/tasks.md. Not built, by K477: link loss (met by K462), SUSPEND and EXIT_SUSPEND (this laptop's suspend detaches the adapter, K247; `bluetoothd` has no notice of a suspend), and the daily encryption restart (HIDP's rule is for devices before Core v2.1; for later ones the Link Manager refreshes the key; for older ones the host could only stop and restart encryption, which may send data in the clear). The DualSense's HIDVirtualCable was taken to be FALSE (from `tests/ds_desc.h`); it is TRUE (K480), and the laptop check showed the unplug | Phase 3 | D453, K477 |
| D481 | Task G7d taken as done by the owner (2026-12-30): K479 (the tests, plain and under ASan and UBSan) and K480 (on the laptop, `btctl forget` of the connected DualSense sent VIRTUAL_CABLE_UNPLUG, after which it no longer reconnected; paired again, it worked). An unplug sent by a device is shown only with the simulated device. Follow-up noted, not part of G7d: pairing a Classic HID device while a scan is running leaves it paired on our side only (K480) | Phase 3 | D478 |
| D483 | Task G7e agreed by the owner (2026-12-30) as drafted: a Classic connection about to page waits for no inquiry or name request, cancelling a running inquiry as pairing does, the scan going on afterwards; the fault shown again first | Phase 3 | K480, K482 |
| D487 | Task G7e taken as done by the owner (2026-12-31): K484 to K486; the tests pass, plain and under ASan and UBSan; on the laptop the DualSense paired and connected while a scan ran, and a connect during a scan was attempted rather than refused (shown with the speaker off). Settles D481's follow-up on pairing during a scan. Not covered: Classic channels opened by other programs (`virtual_oss`) during a scan (client.md) | Phase 3 | D483 |
| D488 | Task G7f agreed by the owner (2026-12-31) as drafted, the driver named `ps5dsense_bt` | Phase 3 | D476, K477 |
| D490 | The optional gamepad drivers, `xbox_btgp` and `ps5dsense_bt`, are installed apart from this stack, by `tools/install-gamepads.sh`, in `/boot/modules`, both unless named, at the owner's wish (2026-12-31): they need nothing from `kernel.btupdate` but `bthid`, and `/boot/modules` is searched after any kernel folder. `install-bth.sh -x` is withdrawn, and with it D465's "put in by `install-bth.sh` with an option"; still loaded by `kld_list`, not by `bth` | Phase 3 | D465, D488, K491 |
| D493 | Task G7f taken as done by the owner (2026-12-31): K489, K491, K492; built without warnings, `bthid_fake`'s DualSense test passes, and on the laptop the DualSense gets `ps5dsense_bt` with the right stick on ABS_RX and ABS_RY and the triggers on ABS_Z and ABS_RZ. Not yet seen: `kld_list` loading it from `/boot/modules` at boot. Settles D476's follow-up on a DualSense layout driver | Phase 3 | D488, D490 |
| D494 | Task Q7 (K495's item 3, the connection steps named, not ordered) asked for by the owner ("do item 3") and so agreed; written as docs/tasks.md describes, no behaviour change | docs/tasks.md (Q7) | K495, K496 |
| D495 | Task Q7 done, by the owner (K496): the connection steps of `classic_conn.c` are named in four switches without a default, no test uses their order, and the behaviour is unchanged. Settles K495's item 3; its item 5 (kernel cosmetics) stays left | docs/tasks.md (Q7) | D494, K495, K496 |
| D496 | Task Q8 (the script tests' helpers in one file, `tools/tests/lib.sh`) asked for by the owner ("yes, do the lib.sh") after the test review (K497), and so agreed; the review's other findings left as they are | docs/tasks.md (Q8) | K497 |
| D497 | Task Q8 done, by the owner (K497): the five script suites share `tools/tests/lib.sh`, with the counts they had. The test review's other findings stay left (D496) | docs/tasks.md (Q8) | D496, K497 |
| D498 | Task Q9 (names that point to the wrong module, and `_cb` for every function type) agreed by the owner as drafted, with `_cb` the owner's choice; roadmap 3.13 gains the sentence on functions shared within a module | docs/tasks.md (Q9), ROADMAP.md 3.13 | K498 |
| D499 | Task Q9 done, by the owner (K498): the 13 functions carry their own module's prefix, every function type ends in `_cb`, and the machine code is unchanged. The naming review's other findings stay left | docs/tasks.md (Q9) | D498, K498 |
| D500 | Hardening review (2026-12-31), by the owner's choice: track H drafted in docs/tasks.md, H1 the Classic encryption key size checked (at least 16 octets, as LE asks; with K361 item 7's `gatt.c` check) and H2 fuzzing the parsers with libFuzzer, one part at a time. Left for later: a setting to refuse LE legacy pairing, `BIND_NOW` and `_FORTIFY_SOURCE` in the Makefiles, a kernel with extra checks or KASAN for G7c's held channel, and the robustness tests of Phase 3 step 3 | docs/tasks.md (track H) | K361, K500 |
| D501 | H1's minimum Classic key size fixed at 16 octets, not a setting, by the owner (2026-12-31), Vol 2 Part H 3 forbidding a user to set the key size (K501); every Classic key size logged, and a key below 16 logged as a warning for later investigation; LE pairing to log its key size the same way; Set Min Encryption Key Size not used, so that short keys are still seen | docs/tasks.md (H1) | D500, K500, K501 |
| D502 | Task H1 agreed by the owner (2026-12-31), as drafted with D501's minimum and logging | docs/tasks.md (H1) | D500, D501 |
| D503 | Task H1 done, by the owner (2026-12-31): K502, K503. Every Classic device here (DualSense, UE BOOM 2, JBL TUNE750BTNC) uses a 16-octet key; a short key refused only with the simulated adapter; the LE pairing log lines not yet seen on the laptop. Next: H2a, to be planned in full | docs/tasks.md (H1) | D502, K502, K503 |
| D504 | Task H2a drafted in docs/tasks.md at the owner's request (2026-12-31): two libFuzzer targets for `sdp.c` (an SDP answer fed as PDUs, and a saved `<id>.sdp`), seeds made at build time from the DualSense's record, `tools/fuzz.sh` to build and run them in `obj/fuzz/` | docs/tasks.md (H2a) | D500, D503 |
| D505 | Two faults in `tools/source.sh` with snapshot and self-built kernels (K505) fixed as a small fix (D179), agreed by the owner in the session (2026-12-31): the branch read from the word ending in `-n<count>-<commit>`, and the kernel file checked against the first line of `kern.version`. The third fault, `pkg`'s `2$` checksums, left for the owner to decide; see D506 | tools/source.sh | D179, K505 |
| D506 | K505's third fault met by a small fix (D179), agreed by the owner in the session (2026-12-31): the package route refused, with the reason, when pkg's checksum for the kernel is not `1$`, and git used. Checking pkg 2.10's `2$` sums left as a task to plan | tools/source.sh | D179, D505, K506 |
| D507 | Task H2a agreed by the owner (2026-12-31), as drafted in D504 | docs/tasks.md (H2a) | D504 |
| D512 | Task H2a done, by the owner (2026-12-31): K508 to K511. Two fuzz targets for `sdp.c` and `tools/fuzz.sh`; 3 minutes each, no finding; `fuzz_sdp_saved` made to get past its checksum (K511). Next: H2b, the HID Report Map, to be planned in full | docs/tasks.md (H2a) | D507, K508, K510, K511 |
| D513 | K513's fault met by a small fix (D179), agreed by the owner in the session (2026-12-31): the kernel the modules are for recorded as the first line of `kern.version`, as the kernel file holds it, not `uname -v`; the tests' stand-in kernels made the same way; `SRCETC` for `install-test.sh` | tools/source.sh, tools/build-modules.sh | D179, D505, K513 |
| D515 | Task H2b drafted in docs/tasks.md at the owner's request (2026-12-31): a fuzz target for the HID Report Map readers (`hid_abilities.c`, `hid_release.c`), with `libusbhid`'s parser compiled in under the sanitizers | docs/tasks.md (H2b) | D500, D512 |
| D516 | Task F13 drafted in docs/tasks.md at the owner's request (2026-12-31): the modules built with the running kernel's options, from `kern.conftxt` through `config -d` and `KERNBUILDDIR`, after K514; what to do for a kernel without `kern.conftxt` left for the owner | docs/tasks.md (F13) | K513, K514 |
| D517 | F13 changed at the owner's request (2026-12-31): with no `kern.conftxt` the modules are refused, not built with empty headers, the message naming `INCLUDE_CONFIG_FILE`, `KERNBUILDDIR` and building by hand; a user's `KERNBUILDDIR` is used first when given; only the modules are refused, `build.sh` still building the programs; README.md's "Patching by hand" to give `KERNBUILDDIR` and the `buildkernel` way. Still a draft | docs/tasks.md (F13) | D516, K514 |
| D521 | Task H2b agreed by the owner (2026-12-31), as drafted in D515 | docs/tasks.md (H2b) | D515 |
| D519 | `libusbhid`'s shift of a negative Usage Page (K518 (1)), by the owner: recorded, base not changed, maps with a vendor page not refused, and `libusbhid` built for fuzzing without UBSan's `shift-base` check, every other check kept; whether to report it to FreeBSD is left for later | tools/fuzz.sh, docs/testing.md | D521, K518 |
| D522 | Task F13 agreed by the owner (2026-12-31), as changed in D517, with its open point settled: with the modules refused, `install-bth.sh` installs only the programs and what needs no module, and says the modules are missing and can be built and installed by hand | docs/tasks.md (F13) | D516, D517 |
| D524 | Task H2b done, by the owner (2026-12-31): K518, K520, K523. The Report Map readers fuzzed with `libusbhid`'s parser built in, 3 minutes, no finding at the end; `libusbhid`'s overflow at `parse.c:251` kept out by `hid_map_items_ok()`, its shift at 372 recorded (D519). The new `bluetoothd` not installed yet; reporting the two faults to FreeBSD left for later. Next: H2c, ATT and GATT, to be planned in full | docs/tasks.md (H2b) | D521, D519, K518, K520, K523 |
| D525 | Task H2c drafted in docs/tasks.md at the owner's request (2026-12-31): two fuzz targets, the LE side's PDUs through `att.c`, `gatt.c` and `hogp.c`, and HOGP's saved cache, with seeds from the tests' simulated mouse | docs/tasks.md (H2c) | D500, D524 |
| D527 | Task H2c agreed by the owner (2026-12-31), as drafted in D525 | docs/tasks.md (H2c) | D525 |
| D529 | Task F13 taken as done by the owner (2026-12-31): K526; on 16-CURRENT the modules load and `bluetoothd` starts without an adapter, with no `WITNESS` or `INVARIANTS` report; on 15.1 four modules differ, each explained (`KDTRACE_HOOKS`, `USB_DEBUG`), not installed on the laptop. The laptop's `/boot/kernel/ng_ubt.ko`, not the package's (K526), left as it is by the owner: the scripts use it only as the `ng_ubt` a kernel folder made without `-u` gets, which `kernel.btupdate` (made with `-u`) does not use, to word `install-bth.sh`'s note, and in a removal from `/boot/kernel` (`-K`), which the laptop does not have; a FreeBSD kernel update replaces it | docs/tasks.md (F13) | D522, K526 |
| D533 | Task H2c closed by the owner (2026-12-31): two targets, the gatt.c leak fixed with a test, runs clean with the leak count. Left open: F13's modules and rc.d/bth not installed | docs/tasks.md (H2c) | D527, K528, K530, K531, K532 |
| D534 | Task H2d drafted in docs/tasks.md at the owner's request (2026-12-31): one fuzz target, LE pairing against the tests' simulated Peripheral, its PDUs altered as the input says, `bluetoothd`'s code unchanged | docs/tasks.md (H2d) | D533 |
| D535 | Task H2d agreed by the owner (2026-12-31), as drafted in D534, with randomness left real | docs/tasks.md (H2d) | D534 |
| D538 | Task H2d closed by the owner (2026-12-31): `fuzz_smp`, every pairing method reached against the simulated Peripheral, a 10-minute run clean; no change to `bluetoothd`. H2e, advertising data, next to plan | docs/tasks.md (H2d) | D535, K536, K537 |
| D539 | Task H2e drafted in docs/tasks.md at the owner's request (2026-12-31): two fuzz targets running the real LE and Classic engines against a fake adapter while scanning, fed advertising reports, inquiry results and names; the harness is to be reused by H2f | docs/tasks.md (H2e) | D538 |
| D546 | The owner agreed task H2e as drafted (2026-12-31), including H2f reusing its engine harness. | Phase 3 | D539 |
| D541 | Task G8 agreed by the owner (2026-12-31), from K540: `--classic` and `--le` for `btctl pair` (the engine is forced; a device not found or saved that way gets `wrong-transport`) and for `btctl scan` (a filter of what that client is sent; both engines still scan, as reworking the shared scan is a task of its own), through an optional `transport` key in `pair` and `scan`. The owner asked for both options. Also, without a transport, a device found by inquiry pairs over Classic unless saved as LE, so headphones and phones found both ways need no option. Not chosen: leaving the default as LE, which keeps plain `btctl pair` hanging on such headphones. |
| D549 | Task H2e closed by the owner (2026-12-31): `fuzz_le_scan` and `fuzz_classic_scan`, the whole engines scanning against `tests/fuzz/fuzz_adapter.c`, every seed reaching `ad_parse()`, 5 minutes each with no finding; no change to `bluetoothd`. H2f, the adapter's other events, is next, reusing the fake adapter. | Phase 3 | K547, K548 |
| D550 | Task H2f drafted in docs/tasks.md at the owner's request (2026-12-31): two fuzz targets on H2e's fake adapter, the LE and Classic engines driven by calls, events and chosen answers to their commands; findings if a request is not answered exactly once, an event comes inside a call, a command is malformed, a link is reported secured with a key size under 16 or not the adapter's, or an allocation or descriptor is left. Awaits the owner's agreement. | Phase 3 | D546, D549 |
| D551 | The owner agreed task H2f as drafted (2026-12-31). | Phase 3 | D550 |
| D554 | Task H2f closed by the owner (2026-12-31): `fuzz_le_hci` and `fuzz_classic_hci` on the shared fake adapter, its answers chosen by the input; every seed reaching the end of its pairing or connection; 5 minutes each with no finding, coverage still growing; no change to `bluetoothd`. H2g, `client.c`'s requests, is next. | Phase 3 | K552, K553 |
| D555 | Task H2g drafted in docs/tasks.md at the owner's request (2027-01-01): one fuzz target, `fuzz_client`, running `client.c` and `daemon.c` with `fake_le.c` as `client_test` does, fed client connections at both levels, messages raw or built, engine events, reads and closes; findings if a View client changes anything, a request is answered twice or never, a reply is malformed or too long, a name is not cleaned, a limit breaks, or something is left. Awaits the owner's agreement. | Phase 3 | D554 |
| D556 | The owner agreed task H2g as drafted (2027-01-01). | Phase 3 | D555 |
| D557 | README.md brought up to date at the owner's request (2027-01-01), after a check against the project: "Trying it" no longer says 15.1 with `GENERIC` only, and names 16-CURRENT in a virtual machine and the kernel options from `kern.conftxt` or `KERNBUILDDIR` (F13, K514, K526); the 16-CURRENT patch line says it applies and builds, and that modules built by `tools/build.sh` load in the virtual machine, not the patched tree's own (K502, K526); the status names `--classic` and `--le` (G8), hardening under way (H1, H2a to H2f), and dual-mode bonds rather than "devices with both Classic and LE" as not done; the closing paragraphs rewrapped, and a stray blank line that split one sentence removed. Only read and checked, no code. | Phase 3 | G8, H1, F13 |
| D559 | README.md's closing paragraphs made a section of their own, "Credits", at the owner's request (2027-01-01): FreeBSD's Netgraph stack and `fbsd-ble` first, then NextBSD, `blued` and `freebsd-bthid` as a list with what each inspired, then where code came from (PROVENANCE.md), the BSD-2-Clause licence and the use of AI tools. Wording only. | Phase 3 | D557 |
| D561 | Task H2g closed by the owner (2027-01-01): `fuzz_client` running `client.c` and the daemon with `fake_le.c`, clients at both levels; its View and name checks shown to catch a broken copy of `client.c`; 3 minutes with no finding, coverage still growing; no change to `bluetoothd`. H2h, the saved files, is the last part of H2. | Phase 3 | K558, K560 |
| D562 | Task H2h drafted in docs/tasks.md at the owner's request (2027-01-01): `fuzz_device_file` for the device and adapter files' text in memory, with a round trip through `device_store_format()`, and `fuzz_store_dir` for whole folders on disk under `obj/fuzz/work`, loaded as owner and as another user, against docs/store.md section 4's rules. Awaits the owner's agreement. | Phase 3 | D561 |
| D563 | Task H2h agreed by the owner as drafted in D562 (2027-01-01): work starts on `fuzz_device_file` and `fuzz_store_dir`. | Phase 3 | D562 |
| D566 | Task H2h closed by the owner (2027-01-01): `fuzz_device_file` and `fuzz_store_dir`, their checks shown to catch three broken copies of `device_store.c`, 5 minutes each with no finding, `fuzz_store_dir`'s coverage still growing; no change to `bluetoothd`. This ends H2: eight parts, thirteen targets, built by `tools/fuzz.sh`. What they found: the `gatt.c` leak of a queued subscription's record (fixed, K530), and two faults in base's `libusbhid`, the overflow at `parse.c:251` (kept out by `bluetoothd`'s own pre-check, K518) and the shift at `parse.c:372` (recorded, base unchanged, D519); reporting those two to FreeBSD is left for later. | Phase 3 | K564, K565 |
| D570 | Task G9 drafted at the owner's request (2027-01-01), after K569: Classic devices that refuse their key raise `key-refused` as LE ones do, from Authentication Failure (0x05) or PIN or Key Missing (0x06), after a finding-out step on the laptop (G9a); the device message gains `key-refused` and `btctl devices` marks such a device | Phase 3 | K569, K571 |
| D572 | Task G9 agreed by the owner as drafted in D570 (2027-01-01); G9a, the finding out on the laptop, starts | Phase 3 | D570 |
| D574 | Task G9a closed by the owner (2027-01-01): on the laptop a paired Classic device refusing our key gave Authentication Failure (0x05) after the Controller turned to pairing, no warning, and `unreachable` from `btctl connect`; a device connecting to us without our key was not seen (K573) | Phase 3 | K573 |
| D575 | Task G9b planned at the owner's request (2027-01-01), a draft: `on_auth()` raises `ENGINE_KEY_REFUSED` on 0x05 or 0x06 and ends a waiting `connect` as refused (`rejected`); a Classic device connecting with its key clears the refusal; the device message gains `key-refused` and `btctl` marks it | Phase 3 | K569, K571, K573 |
| D577 | Task G9b agreed by the owner (2027-01-01), as planned in D575, after checking it against GAP 5.2.2.3 (K576): for a bonded device that fails authentication the user is told, which G9b adds | Phase 3 | D575, K576 |
| D582 | Task G9b, and with it G9, closed by the owner (2027-01-01): a paired Classic device that refuses its saved key raises `key-refused` (the warning, the `key-refused` field, `(key refused)` in `btctl`), a `connect` to it answers `rejected`, and pairing it again clears it, as GAP 5.2.2.3 asks (K576); the fault found on the laptop fixed with a test (K579); installed, `bluetoothd` 8f00a95f272655e9 and `btctl` d6292a186d16dc5a | Phase 3 | K578, K579, K581 |
| D583 | Task G10 drafted at the owner's request (2027-01-01): the compatibility check of roadmap 3.9, each row tried on the laptop or marked why not, no code, faults becoming their own tasks | Phase 3 | ROADMAP.md 3.9 |
| D584 | Task G10 agreed by the owner as drafted in D583 (2027-01-01) | Phase 3 | D583 |
| D587 | Task G11 drafted (2027-01-01), as G10 asks of a fault it finds: `bluetoothd` sets the adapter up again after a reset it did not send (K586) | Phase 3 | K586 |
| D588 | Task G10 done, by the owner (2027-01-01): every row of roadmap 3.9 tried on the laptop or marked why not (K586, K585); one fault in this project's code, no handling of an adapter reset, written up as G11; base's `rc.d/bluetooth start` on a running adapter and the DualSense's malformed echo replies recorded as not this project's; ROADMAP.md 3.9 updated | Phase 3 | D583, K585, K586, D587 |
| D589 | Task G11 agreed by the owner as drafted in D587 (2027-01-01) | Phase 3 | D587 |
| D591 | G11 replanned by the owner as option B (2027-01-01): a Reset clears the kernel's INITED bit (K590), so `bluetoothd` cannot set itself up again without duplicating `rc.d/bluetooth`; it notices, lets go of the adapter, logs the restart command and takes the adapter back after it. Not chosen: A, setting the adapter up itself; C, running `rc.d/bluetooth` automatically | Phase 3 | K590, D587 |
| D594 | Task G11 done, by the owner (2027-01-01): `bluetoothd` notices an adapter reset by another program, lets go of the adapter, logs the restart command and takes it back after `service bluetooth restart ubt0`, input devices kept (K592, K593). Setting the adapter up again by itself (option A) is not planned | Phase 3 | D591, K592, K593 |
| D596 | Task G12 drafted at the owner's request (2027-01-01): importing `hcsecd`'s link keys once, read by `bluetoothd.casper` and parsed in the sandbox, PIN-only entries and devices already known skipped | Phase 3 | K595, ROADMAP.md 3.9 |
| D597 | Task G12 agreed by the owner as drafted in D596 (2027-01-01) | Phase 3 | D596 |
| D602 | Task G12 done, by the owner (2027-01-02): `hcsecd`'s link keys imported once per adapter folder, read by `bluetoothd.casper` and parsed in the sandbox, saved unauthenticated; devices already known, PIN-only entries and FreeBSD's shipped example skipped; the old files only read (K598, K600, K601). `fuzz_hcsecd` has had a 20 s trial only | Phase 3 | D597, K598, K599, K600, K601 |
| D603 | Task Q10 agreed as drafted (2027-01-02): the renames `le_browse.c` → `le_gatt.c`, `classic_conn.c` → `classic_hid.c`, `le_pairing` → `le_sm` (files, functions, types, constants, test), and `classic.c`'s pairing moved into `classic_pair.c`, `on_key_req()` staying and `on_key()`, `classic_cancel()` moving. These are the old → new names, recorded once; older entries keep the old ones | Phase 3 | docs/tasks.md (Q10) |
| D606 | Task Q10 done, by the owner (2027-01-02): `le_gatt.c`, `classic_hid.c`, `le_sm.c`/`.h` and `classic_pair.c`, no behaviour change (K604, K605). d08dbf3 alone does not build, b2fe320 completing it; left, not rewritten, as `dev` is shared. ROADMAP.md 3.13 next | Phase 3 | D603, K604, K605 |
| D607 | ROADMAP.md 3.13 brought up to date after Q10, at the owner's request (2027-01-02): the map shows the files as they are (`btctl` in `usr.sbin`, the `daemon_*` files, both engines' files, `priv.c` as the helper, the gamepad drivers, the changed `ng_ubt`, no `bthid.4` yet), checked against the tree; the naming rules gain Q10's file naming and allow a module's own short prefix such as `cconn_` | Phase 3 | D603, D606 |
| D608 | ROADMAP.md 3.13 says where the programs are installed (`/usr/local/sbin/bluetoothd`, `/usr/local/bin/btctl`), at the owner's question; task Q11, moving `btctl`'s source to `usr.bin/bluetooth/btctl/`, drafted, not agreed | Phase 3 | D607, docs/tasks.md (Q11) |
| D609 | Task Q11 agreed as drafted (2027-01-02) | Phase 3 | docs/tasks.md (Q11) |
| D611 | Task Q11 done, by the owner (2027-01-02): `btctl`'s source in `usr.bin/bluetooth/btctl/`, installed where it was, its code unchanged (K610). `patches-test.sh`'s 4 failures, from before Q11, looked into next | Phase 3 | D609, K610 |
| D614 | Task G13 drafted (2027-01-02): Secure Connections host support for Classic, turned on at attach when the adapter has it; the cipher logged; what to do about a downgrade read first; no Secure Connections Only mode. The AX201 supports it (K613) | Phase 3 | K613, D211 |
| D615 | Task G13 agreed, by the owner (2027-01-02), as drafted | Phase 3 | D614 |
| D617 | G13's downgrade rule, by the owner (2027-01-02): a device whose saved key was made by Secure Connections and whose Classic link comes up with E0 is disconnected, as a short key is (K618) | Phase 3 | D615, K616 |
| D620 | Task G13 done, by the owner (2027-01-02): Secure Connections host support turned on at attach when the adapter has it; each Classic link's cipher logged; an `sc yes` device on E0 disconnected (D617); no Secure Connections Only mode. On the laptop the phone paired with a 0x08 key and AES-CCM, the DualSense and UE BOOM 2 on E0 as before (K616, K618, K619) | Phase 3 | D615, D617, K619 |
| D621 | Direct LE scanning by ordinary users stays open, by the owner (2027-01-02): the kernel's raw HCI socket keeps letting any user send LE Set Scan Parameters and Enable, so that installing this stack interferes as little as possible with the base stack and how it normally works. Removed from ROADMAP.md's "Revisit Later"; no kernel change. How much such a scan disturbs `bluetoothd`'s own is untested | Phase 3 | O5, O6 |
| D623 | Task G14 drafted (2027-01-02): pairing started by the other device, during a `btctl accept` window in which the Classic adapter is discoverable and bondable (GAP 4.1.2, 4.3), one unknown device, its number compared in that terminal; outside it, and for paired devices, PINs and passkeys, declined as today | Phase 3 | K622, K619, D620 |
| D625 | Task G14 revised against the specification (2027-01-02): discoverable for at least TGAP(103) whatever ends the window; limited discoverable mode in full (Class of Device bit 13 and the LIAC, general mode if the adapter has one IAC); "MITM Protection Not Required – General Bonding" in the reply; a keyboard's code shown, not declined. A deviation from GAP 4.3.2.1, agreed: a PIN (legacy) pairing started by the other device is declined even in the window; `btctl pair --pin` still pairs such a device | Phase 3 | K622, K624, D623 |
| D626 | Task G14 agreed as revised (2027-01-02) | Phase 3 | D625 |
| D630 | Task G14 done (2027-01-02): `btctl accept [-t seconds]` and the `pair-incoming` request open a window of 31 to 60 s in which one Classic device not yet paired may pair from its own side; the adapter is discoverable meanwhile, in limited discoverable mode when it can listen for two IACs, for at least TGAP(103), then Scan_Enable, the Class of Device and the IACs are put back; the laptop answers DisplayYesNo with general bonding and no MITM, the user compares the number or agrees to a device without one; paired devices, pairings without bonding and PINs stay declined, the last a deviation from GAP 4.3.2.1 (D625) noted in `bluetoothd.8`. On the laptop the phone paired so, with AES-CCM and a key `authenticated yes sc yes` (K629). Found: such a device is saved without a Class of Device, so it shows as "unknown"; a possible follow-up, from the Connection Request event | Phase 3 | D626, K627, K628, K629 |
