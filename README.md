# fbsd-bt-update

This is a work in progress, personal learning project. An alternative to
FreeBSD's Bluetooth system: one sandboxed daemon, `bluetoothd`, for pairing
and connections over both Bluetooth Classic and Bluetooth LE, and a small
kernel bridge, `/dev/bthid`, that lets Bluetooth keyboards, mice and game
controllers use FreeBSD's own HID drivers. It builds on the existing
Netgraph Bluetooth stack.

It installs alongside the base system's stack and does not replace it: the
normal kernel and the base Bluetooth programs stay as they were. You can
switch between the two stacks, or remove this one again with a script.

**Status: working, in daily use on one test laptop.** On FreeBSD 15.1 with
this project's kernel modules, `bluetoothd` pairs BLE mice and keyboards and
keeps them working through sleep and suspend, reads and writes other BLE
devices through `btctl`, and pairs Classic devices: a Classic game
controller works and reconnects by itself, and sound plays to a Classic
speaker and headset through the base system's `virtual_oss`. It is
installed beside the base system's stack and can be switched back
([docs/settings.md](docs/settings.md)). A device seen over both Classic
and LE pairs over Classic by default, and `btctl pair --classic` or
`--le` chooses. Classic devices that support Secure Connections pair with
it. Hardening is under way: the Classic encryption key size is checked, and
the code that reads outside input is being fuzzed. Not done yet: incoming
pairing for Classic, one bond shared by a device's Classic and LE sides
(dual-mode bonds), and the compatibility checks ([ROADMAP.md](ROADMAP.md),
section 4).

## Trying it

Used on FreeBSD 15.1 on the test laptop; the same steps have also run
on 16-CURRENT in a virtual machine, without a Bluetooth adapter. Nothing
in the kernel is rebuilt: the Bluetooth modules are built from the
running kernel's own source, with its own options (read from
`kern.conftxt`, or from a kernel build directory given in
`KERNBUILDDIR`), and installed beside an unchanged copy of it in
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

Not wanting a script to change your system? docs/settings.md has the
same steps as plain commands, "To install it by hand".

## Tested devices

Each was tried on one laptop, with FreeBSD 15.1 and an Intel AX201 adapter.
Other devices of the same kinds may work, but have not been tried.

| Type | Device | Connection | Result |
| --- | --- | --- | --- |
| Mouse | A low-cost, store-brand BLE mouse | LE | Works, and reconnects after sleep |
| Keyboard | Logitech K580 | LE | Works, and reconnects after sleep |
| Game controller | Xbox Wireless Controller | LE | Works; the triggers need the optional `xbox_btgp` driver |
| Game controller | PS5 DualSense | Classic | Works, and reconnects by itself; no lights, rumble, touchpad or motion |
| Speaker | UE Boom 2 | Classic | Plays music through `virtual_oss` |
| Headset | JBL TUNE750BTNC | Classic | Pairs; only a test tone has been played so far |
| Phone | An Android phone | Classic | Pairs, when started from the laptop |

Not tried: Classic keyboards and mice, and BLE sensors. Audio controls on
speakers and headsets (play, pause, volume) and headset microphones are not
yet supported.

## Patching by hand

[`patches/`](patches/) holds this project's kernel changes as patch files,
for FreeBSD 15.1, 15.2, and 16-CURRENT at a recent commit of `main`.
Each says at its top what it is against. Only 15.1's has been built and
run. 16-CURRENT's applies and builds in a virtual machine, without a
Bluetooth adapter; there, modules built the same way by `tools/build.sh`
also load, but the patched tree's own modules have not been loaded, and
the virtual machine's kernel is a slightly older `main` than the patch's.
15.2's is only checked to apply. In a source
tree of exactly the running kernel's version, such as `/usr/src`:

```sh
cd /usr/src
patch -p1 -V none --dry-run < ~/fbsd-bt-update/patches/bt-update-15.1.patch
patch -p1 -V none < ~/fbsd-bt-update/patches/bt-update-15.1.patch
```

`-V none` stops FreeBSD's `patch` keeping an `.orig` copy of each file;
`git apply` works too. Then build only the modules, as yourself, with
nothing in the kernel rebuilt, and install them as root in a kernel
folder of their own, made first with `cp -Rp /boot/kernel
/boot/kernel.btupdate`.

The modules must be built with the running kernel's options, through
`KERNBUILDDIR`, a kernel build directory. Without it they get almost none
of them, and on a kernel with `INVARIANTS`, such as 16-CURRENT's
`GENERIC`, they do not load. For a kernel you built yourself, use its
build directory, such as `/usr/obj/usr/src/amd64.amd64/sys/MYKERNEL`.
Otherwise make one from the kernel's own configuration, which `config`
writes without compiling anything:

```sh
mkdir -p $HOME/kconf
sysctl -n kern.conftxt > $HOME/kconf/KERNEL
(cd sys/amd64/conf && config -d $HOME/kconf/build $HOME/kconf/KERNEL)
export KERNBUILDDIR=$HOME/kconf/build
```

`kern.conftxt` is there when the kernel has `options
INCLUDE_CONFIG_FILE`, as every stock kernel does. Then:

```sh
export MAKEOBJDIRPREFIX=$HOME/obj
for m in sys/modules/netgraph/bluetooth sys/modules/hid/bthid; do
    make -C $m obj && make -C $m
done
# as root, with the same MAKEOBJDIRPREFIX and KERNBUILDDIR:
for m in sys/modules/netgraph/bluetooth sys/modules/hid/bthid; do
    make -C $m install KMODDIR=/boot/kernel.btupdate
done
```

The other way is to build the whole kernel from the patched tree, which
builds every module with that kernel's options and leaves the normal
kernel as it is: `make buildkernel KERNCONF=GENERIC` (or your own
configuration), then, as root, `make installkernel KERNCONF=GENERIC
KODIR=/boot/kernel.btupdate`.

Two optional gamepad drivers, separate from the rest, come as patches of
their own, applied after the main one: `patches/xbox_btgp.patch` for the
Xbox Wireless Controller over Bluetooth LE (its triggers, buttons and
d-pad), and `patches/ps5dsense_bt.patch` for the DualSense over Classic
Bluetooth (the layout of FreeBSD's other gamepad drivers). Build each from
`sys/modules/hid/xbox_btgp` or `sys/modules/hid/ps5dsense_bt` the same way,
and install it with a plain `make install`, which puts it in
`/boot/modules`; load them at boot by adding them to `kld_list` in
`/etc/rc.conf` (`sysrc kld_list+="xbox_btgp ps5dsense_bt"`). Without them the
controllers work through `hgame`, the Xbox controller without its
triggers.

- `make obj` must run on its own first. Run `make` inside the source tree
  without `-m`: it finds that tree's own `share/mk`, and with another
  tree's it builds that tree instead.
- Modules built from any other version's source can crash the kernel.
- `make install` without `KMODDIR` puts them in `/boot/kernel`, over the
  base system's. A FreeBSD update puts those back, and `bth` then does not
  start; there is also no kernel left without them.
- The programs (`bluetoothd`, `btctl`, `rc.d/bth`) are new files, not
  patches: build them with `tools/build.sh` and install them as in
  docs/settings.md, "To install it by hand".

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
- [docs/tasks.md](docs/tasks.md): the tasks, and how the work is done.
- [docs/checklists.md](docs/checklists.md): what must work before each phase
  counts as finished.
- [docs/testing.md](docs/testing.md): how it is tested on a laptop in daily
  use, and how to get back.
- [PROVENANCE.md](PROVENANCE.md): where the facts and code come from, and
  under which licences; which sources may be used, and which are excluded.
- [docs/log.md](docs/log.md): test results, laptop runs and the project's
  decisions.

## Credits

This project builds on FreeBSD's own Netgraph Bluetooth stack, and adapts
code from my other project
[`fbsd-ble`](https://github.com/njohncock/fbsd-ble), a proof of concept
for BLE. Its design was also inspired by three other FreeBSD-related
Bluetooth projects:

- [NextBSD](https://github.com/nextbsd/nextbsd-userland): separate Classic
  and LE engines, and one record for each paired device.
- [`blued`](https://git.lysator.liu.se/kempe/blued): a sandboxed Bluetooth
  daemon.
- [`freebsd-bthid`](https://github.com/majintosh/freebsd-bthid): passing
  Bluetooth input to FreeBSD's HID drivers.

Where code, or only ideas, came from, and under which licences, is in
[PROVENANCE.md](PROVENANCE.md). This project is under the BSD-2-Clause
licence. AI tools (large language models) are used to write much of it;
the rules they work under are in PROVENANCE.md.
