# fbsd-bt-update

This is a work in progress, personal learning project. An alternative to 
FreeBSD's Bluetooth system: one sandboxed daemon,`bluetoothd`,
for pairing and connections over both Bluetooth Classic and
Bluetooth LE, and a small kernel bridge, `/dev/bthid`, that lets
Bluetooth keyboards and mice use FreeBSD's own HID drivers. It builds on
the existing Netgraph Bluetooth stack.

It installs alongside the base system's stack, is switched to with one
setting, and serves as a testing ground for new Bluetooth work on FreeBSD. Whether it, or parts of it, ever join the base system is left
for later.

**Status: working, in daily use on one test laptop.** On FreeBSD 15.1 with
this project's kernel modules, `bluetoothd` pairs BLE mice and keyboards and
keeps them working through sleep and suspend, reads and writes other BLE
devices through `btctl`, and pairs Classic devices, playing sound to a
Classic speaker through the base system's `virtual_oss`. It is installed
beside the base system's stack and can be switched back
([docs/settings.md](docs/settings.md)). Not done yet: Classic keyboards,
mice and game controllers, and the hardening and compatibility checks
([ROADMAP.md](ROADMAP.md), section 4).

## Trying it

On FreeBSD 15.1 with the standard `GENERIC` kernel. Nothing in the kernel
is rebuilt: the Bluetooth modules are built from the running kernel's own
source, and installed beside an unchanged copy of it in
`/boot/kernel.btupdate`, so the normal kernel stays as it was.

```sh
tools/build.sh              # as yourself: finds or fetches the source, builds
tools/install-bth.sh -n     # as root: shows what it would install
tools/install-bth.sh        # as root: installs
```

Then restart, choose `kernel.btupdate` in the boot menu, and switch
stacks with `sysrc` and `service bth start`. Going back is one switch and
a restart into the normal kernel. `tools/remove-bth.sh` takes it all out
again. Each step, and what it changes, is in
[docs/settings.md](docs/settings.md), "Starting at boot".

## Documents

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

This project builds on FreeBSD's own Netgraph Bluetooth stack and adapts code from my other project
[`fbsd-ble`](https://github.com/njohncock/fbsd-ble), a proof of concept for BLE.

Its design was also inspired by other FreeBSD-related Bluetooth projects:
[NextBSD](https://github.com/nextbsd/nextbsd-userland) (separate Classic and LE engines,
and one record for each paired device),

[`blued`](https://git.lysator.liu.se/kempe/blued) (a sandboxed Bluetooth daemon), and

[`freebsd-bthid`](https://github.com/majintosh/freebsd-bthid) (passing Bluetooth input to
FreeBSD's HID drivers). Details of where code or just ideas has been used is in [PROVENANCE.md](PROVENANCE.md).

BSD-2-Clause licence. AI tools are used to write much of this project, see the
rules in PROVENANCE.md for further info.
