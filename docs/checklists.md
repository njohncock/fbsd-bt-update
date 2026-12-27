# When each phase is done

A phase is finished when every box is ticked, not when its code is written.
Nothing is ticked yet except the planning.

The [roadmap](../ROADMAP.md) says what each phase contains; this file only
says how we know that it works.

**How long a test runs is left open.** The lists say what a test must show, not
for how many hours, days or repeats. That is decided once the code runs and we
have seen how it behaves, just before the test starts, and is written down
with the result.

**Ticking a box.** Each tick is backed by an entry in the tests table of
[PROVENANCE.md](../PROVENANCE.md), with the date and the commit. "It should
work" is not a tick. If a later change breaks something, its box is unticked.
A box that turns out to be wrong is changed openly, in its own commit.

## Every phase

- [ ] It builds on 15.1 without new compiler warnings.
- [ ] All earlier unit tests still pass.
- [ ] The kernel part has run on the kernel with extra checks, with no
      complaints from it ([testing.md](testing.md), section 7).
- [ ] `CURRENT` has been compared with our copy, and relevant changes taken.
- [ ] PROVENANCE.md covers everything used, and adapted files keep their
      notices.
- [ ] The documents describe what was built, not what was planned.
- [ ] The owner has read the changes and can say what each part does.
- [ ] README.md says what works and what does not.

## Before the first kernel test

Loading `bthid` needs the dump device. Booting another kernel or
our Netgraph modules needs the rehearsal as well.

- [x] The testing routine is written.
- [x] Crash dumps are turned on.
- [x] `dumpon -l` names a device (K63).
- [x] Booting a test kernel once from the boot menu has been rehearsed, and
      the next restart came back to the normal kernel (D50, K64).

## Phase 1a: what the first mouse needs

**The kernel input driver**
- [ ] A fake mouse moves the pointer and a fake keyboard types.
- [ ] Tests 1 to 12 in [bthid.md](bthid.md) pass on 15.1.
- [ ] Creating and closing a device many times loses no memory.
- [ ] Killing the test program at any moment never harms the kernel.

**The Bluetooth modules**
- [ ] FreeBSD's source was imported unchanged, in a commit of its own.
- [ ] Each change after that is its own commit, with its reason and source.
- [ ] The modules boot from their own directory, and `ubt0` appears.
- [ ] `hcsecd` and `bthidd` from `fbsd-ble` still work the mouse on them, which
      shows that the old programs are not broken.
- [ ] The mouse reconnects by auto-connect after being switched off and on.
- [ ] An Encryption Change for a link that is gone is ignored (K57).

## Milestone: one working mouse

- [x] The mouse is found and paired with `btctl` (K150).
- [x] It moves the pointer, and its buttons and wheel work, through
      `/dev/bthid` (K150).
- [x] After its own sleep, a click brings it back without a delay that gets in
      the way (K151).
- [x] Its input device stays the same one through that sleep (K151).
- [x] It comes back after a restart without being paired again (K152, K155).
- [x] `btctl` can forget it, and it then no longer connects (K149).
- [x] The control socket is open to root only (K150; opened on purpose by E5).
- [x] Every privileged action goes through the one internal interface (K153).
- [x] The adapted pairing, GATT and HOGP tests pass (K156).
- [x] It has been used for a while without a fault (K198); done (D114).

**Not needed here:** sandbox, groups, GATT cache, several devices, startup
scripts. If one of these creeps in, it is moved to Phase 2a or 2b.

## Phase 1b: the rest of the kernel work

- [x] The event constants match the specification (D95).
- [x] LE data never exceeds the buffers that the adapter reports (K208,
      K210); done (D117).
- [x] The remaining SSP events no longer cause errors in the kernel (K211);
      done by reading (D118), shown on hardware in Phase 3.
- [x] Root can open ATT and SMP, an ordinary user cannot, and turning the
      `sysctl` off allows it again (K203); done (D116).

This may be done before or after the mouse, but before Phase 2b ends.

## Phase 2a: a safe daemon

- [x] `bluetoothd` runs as `_bluetooth`, inside the sandbox (K172, K228).
- [x] Every box of the first milestone still holds, except that the control
      socket is now open to all, with permissions checked (K228).
- [x] Tests 1 to 10 in [casper.md](casper.md) pass; test 11 waits for a
      second adapter (K165, K171, K187, K228). Phase 2a is done (D128).
- [x] Tests 1 to 7 and 9 in [client.md](client.md) pass. *For the requests
  that section 11 gives Phase 2a; later phases' requests are tested with
  them (D124).*
- [x] Damaged radio data, from the simulated device, never stops the daemon.
  *K225, K226 (D126). The kernel's parsing is not covered: a later task.*

## Phase 2b: complete LE support

**Devices**
- [ ] A mouse and a keyboard work at once, and sleep and wake separately.
- [ ] A keyboard is paired with a 6-digit code.
- [x] No key stays held down when a keyboard drops out while typing.
  *K257 (D143). The key stopped repeating about 2 s after the keyboard was switched off; the mouse's drag ended the same way.*
- [x] Both survive laptop suspend and resume.
  *K248, K250, K251 (D139). On 15.1 with the `/etc/rc.resume` line of D138; long runs stay with Phase 3.*
- [ ] The mouse stays smooth while another device is slow to answer, out of
      range, or being read by a program.
- [ ] Pulling out a USB adapter in use, and putting it back, needs no restart
      (needs a second adapter).
- [x] Waking does not read the GATT layout again.
  *K271 (D148): from the cache, only the notification writes.*
- [x] A device that changes its private address is still recognised.
  *K273, K275 (D151). On simulated tests only: neither device used changes its address (D149). On the laptop the adapter resolves, and a device with an IRK that keeps its own address still reconnects.*
- [x] `btctl` shows the battery level of a device that reports it.
      (K304: the K580, 90%. The mouse refuses the read and shows a level
      only once it notifies one.)
- [ ] A BLE device that is not HID can be read with `btctl`.
- [ ] Input devices reconnect by themselves, others do not, and
      `btctl set` changes this for one device and lasts across a restart.
- [ ] `btctl(1)` explains it, and following [settings.md](settings.md) word for
      word works.
- [ ] Tests 8, 10 and 11 in [client.md](client.md) pass, leaving out the
      questions that only Classic devices ask.

**Running it**
- [ ] `service bth start` and `stop` work, and it can start at boot.
- [ ] A Bluetooth keyboard works at the login prompt.
- [ ] It refuses to start beside `hcsecd` or `bthidd`.
- [ ] Killing `bluetoothd` brings everything back quickly, by itself.
- [ ] Removing it all leaves the laptop as it was.
- [ ] It has been used for normal work, on more than one day.

The test kernel is booted one start at a time, and Classic devices such as the
speaker do not work with it until Phase 3, so long unbroken use is not expected
here.

## Phase 3: Classic, audio and hardening

- [x] An older device pairs with a PIN.
      (K300: the UE BOOM 2, with Secure Simple Pairing set off, standing
      in for an older device; the PIN request itself was not seen.)
- [ ] A phone or computer pairs with matching numbers.
- [ ] During SSP pairing, `ng_ubt`'s input error count (`ngctl msg ubt0:
      get_stat`) stays still: D3's events are accepted (D118, K211).
- [ ] A Classic keyboard or mouse works through `/dev/bthid`.
- [x] Classic and LE devices work at the same time.
  *K295 (D160): the speaker playing while the K580 and the mouse were used.*
- [x] Unmodified `virtual_oss` plays music to paired headphones.
  *K295 (D160): the UE BOOM 2 standing in, a generated tune.*
- [ ] A device with both Classic and LE has one entry, one connection and one set
      of input devices (needs such a device).
- [ ] Play, pause and volume buttons work.
- [x] When headphones drop out, sound stays silent, and returns with them.
  *K295 (D160): the speaker switched off and on during play.*
- [ ] Two adapters each keep their own devices.
- [ ] Repeated suspends and resumes, with devices connected, never need a
      restart of the daemon.
- [ ] Everything in roadmap section 3.9 has been tried and works as it says.
- [ ] All of it has been built and run on `CURRENT`.
- [ ] It has been in daily use for some time, with nothing missing that
      `fbsd-ble` or the stock programs did.

## Equipment

**Available** (from the owner, 2026-12-23)

| Device | Used for |
| --- | --- |
| BLE mouse | The first working mouse, and everything after it |
| BLE keyboard | Phase 2b: pairing with a code, two devices at once, held keys |
| Xbox controllers, if they turn out to use BLE | A gamepad on `/dev/bthid`, and the stick question in [bthid.md](bthid.md), section 12 |
| UE Boom 2 speaker (Classic) | Phase 3: pairing with a PIN, music, silence when it drops out, and perhaps volume buttons |

**Missing.** These boxes stay open, and are listed so that they are not
skipped quietly:

| Box | Needs |
| --- | --- |
| Reading a device that is not HID | A sensor, or perhaps a phone app that plays one |
| Two adapters | A second adapter |
| Classic keyboard or mouse | One of either |
| Play and pause buttons | Headphones or a speaker that has them |
| `CURRENT` | A `CURRENT` system with an adapter |
