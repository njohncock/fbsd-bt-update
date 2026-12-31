# fbsd-bt-update: start here

An update to FreeBSD's Bluetooth system. README.md says what each document is
for. This file holds the rules for every working session.

## Where things stand

- **The first tasks are done** (D78), and many since. New tasks are planned
  in docs/tasks.md and agreed with the owner before any code is written for
  them. A small fix (a few lines, self-contained, no new feature or
  interface) skips docs/tasks.md: it is agreed in the session and recorded
  in docs/log.md as usual (D179). Kernel changes still follow
  docs/testing.md.
- Work on the `dev` branch and push there. No pull requests unless asked.
- Development and testing are on **FreeBSD 15.1**, written against `CURRENT`.
  Stay on 15.1 until the owner says that the laptop has been upgraded.

Read ROADMAP.md, docs/tasks.md and PROVENANCE.md sections 1 to 5 first, then
the document for the task at hand.

## Sources (strict; the full rules are in PROVENANCE.md)

- Only Bluetooth SIG specifications, FreeBSD's source, public-domain material
  and code under BSD, MIT, ISC or Apache 2.0, checked file by file. Also
  documents a SIG specification names as normative and the SIG hosts, such
  as the 1394 TA's AV/C documents (D162).
- Never open, search for or quote GPL code or pages about it: no BlueZ, no
  Linux kernel Bluetooth or `uhid`. Never use `takawata/FreeBSD-BLE` or its
  derivatives. See the exclusions list.
- Formats, constants and cryptographic steps are looked up, never remembered.
  If a document is missing from `refs/`, ask for it.
- What came through `fbsd-ble` is confirmed at the original source, and that
  source is recorded.
- Every new source or licence, code adapted from elsewhere and fact read in
  a source goes into PROVENANCE.md; every test result, laptop run and
  project decision into docs/log.md; both in the same commit as the work.
  K and D numbers go on across both files (D180, D181). PROVENANCE.md's
  entries are corrected by new ones, not rewritten; one added in error may
  be removed, with the owner's permission. docs/log.md may be tidied.

## Working with the owner

- Discuss, then act once they agree. One small task at a time.
- Explain in plain words what a change does and why.
- Say what was tested, what was only compiled, and what was only read.
- Test lengths are left open, and chosen just before a test.
- One roadmap, without version numbers, kept up to date.

## This may be a laptop in daily use

- Read docs/testing.md before anything that touches the kernel.
- **Ask first, every time,** before loading or unloading a module, rebooting,
  stopping or starting a Bluetooth service, or changing `/boot`, `/etc` or
  `/var/db`. Never run `hccontrol reset` without asking.
- **Do not work as root.** Build and edit as an ordinary user. Commands that
  need root are shown to the owner first.
- **Before any kernel test: commit, push, and write down what is about to
  happen.** A crash ends the session and can lose unsaved work.
- `fbsd-ble` was uninstalled on 2026-12-25 (K174): `/boot/kernel`, the
  Bluetooth programs and `/etc/rc.d` are stock again. `/usr/src` still has
  `fbsd-ble`'s AX201 fix and is not a clean copy. Only `kernel.btupdate`'s
  `ng_ubt` has that fix. The normal kernel's stock `ng_ubt` still attached
  `ubt0` after a warm restart from `kernel.btupdate`, probably because the
  adapter kept its firmware (K244). After a start from power off it may
  not; that is unchecked.
- Device addresses and keys do not belong in the repository.

## Reference material, outside git

| What | Where |
| --- | --- |
| Specifications: Core v7.0, HOGP v1.2, HIDS v1.1, Assigned Numbers, DIS v1.2, DI V12r00, CSS v16, AVRCP v1.6.3, AVCTP V14, AV/C General 4.1, AV/C Panel Subunit 1.1 | `refs/`, ignored by git. Check them against the checksums in PROVENANCE.md, section 3 |
| FreeBSD source, `main` and `releng/15.1` | A clone beside this one, at the commits in section 3 |
| `fbsd-ble` | A clone beside this one, **including the branch `claude/quirky-maxwell-l69d71`** (docs/reuse.md) |
