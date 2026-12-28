# fbsd-bt-update

An update to FreeBSD's Bluetooth system: one sandboxed daemon,
`bluetoothd`, for pairing and connections over both Bluetooth Classic and
Bluetooth LE, and a small kernel bridge, `/dev/bthid`, that lets
Bluetooth keyboards and mice use FreeBSD's own HID drivers. It builds on
the existing Netgraph Bluetooth stack.

**Status: working, in daily use on one test laptop.** On FreeBSD 15.1 with
this project's kernel modules, `bluetoothd` pairs BLE mice and keyboards and
keeps them working through sleep and suspend, reads and writes other BLE
devices through `btctl`, and pairs Classic devices, playing sound to a
Classic speaker through the base system's `virtual_oss`. It is installed
beside the base system's stack and can be switched back
([docs/settings.md](docs/settings.md)). Not done yet: Classic keyboards,
mice and game controllers, the hardening and compatibility checks, and the
move into the base system ([ROADMAP.md](ROADMAP.md), section 4).

- [ROADMAP.md](ROADMAP.md): the design, the decisions behind it, and the
  order of work.
- [docs/client.md](docs/client.md): how `btctl`, or a GUI, talks to
  `bluetoothd`.
- [docs/casper.md](docs/casper.md): the few things the sandboxed
  `bluetoothd` can ask its privileged helper to do.
- [docs/bthid.md](docs/bthid.md): how `bluetoothd` and the kernel
  driver talk to each other.
- [docs/engine.md](docs/engine.md): how the daemon and its LE and Classic
  engines share the work.
- [docs/store.md](docs/store.md): how paired and known devices are saved.
- [docs/settings.md](docs/settings.md): how to change a device's settings.
- [docs/reuse.md](docs/reuse.md): what is taken from `fbsd-ble`, and what is
  not.
- [docs/tasks.md](docs/tasks.md): the first tasks, and how the work is done.
- [docs/checklists.md](docs/checklists.md): what must work before each phase
  counts as finished.
- [docs/testing.md](docs/testing.md): how it is tested on a laptop in daily
  use, and how to get back.
- [PROVENANCE.md](PROVENANCE.md): where the facts and code come from, and
  under which licences; which sources may be used, and which are excluded.
- [docs/log.md](docs/log.md): test results, laptop runs and the project's
  decisions.

It follows [`fbsd-ble`](https://github.com/njohncock/fbsd-ble), a proof of
concept that made an LE mouse and keyboard work on FreeBSD 15.1.

Original work is meant to be under the BSD-2-Clause licence, as FreeBSD's
base system is. AI tools are used to write much of this project, under the
rules in PROVENANCE.md.
