# Changing a device's settings

**Status: works since tasks E6a, E6b and E9,** for the commands shown here;
starting at boot since task F1 (D136). The manual pages
`btctl(1)` and `bluetoothd(8)` carry these instructions too (task F7).

You need to be root or a member of the `bluetooth` group.

## Pairing a device

Put the device in pairing mode first, then either:

**Pair it by its name, in one command:**

```sh
btctl pair "KM BT5.0" -y
```

`btctl` scans for up to 30 seconds (`-t seconds` changes that), and pairs the
device once it is seen. If two devices nearby have that name, it pairs
neither and lists both with their IDs: pair one by its ID instead. `-y`
agrees in advance for a device that pairs without a code; without it,
`btctl` asks.

**A keyboard pairs with a code.** `btctl` prints, for example,
`Type 042917 on the device, then Enter.`: type those six digits on the
keyboard and press Enter. The code is new for each pairing. A program that
cannot show a code can still pair a keyboard, and is then warned that the
device calls itself a keyboard but used no code. A Classic keyboard pairs
the same way, or asks for a PIN, as below.

**A phone or computer paired over Classic compares a number.** `btctl` asks, for example,
`Does the device show 042917? Type y if it does, n if not:`. Type `y` only
if the device shows the same six digits, and confirm on the device too. A
different number means that something else is answering in its place. `-y`
does not answer this question.

**Or scan, then pair by ID:**

```sh
btctl scan 20
btctl pair 0123456789abcdef0123456789abcdef -y
```

**To choose Classic or LE** (K540), add `--classic` or `--le`. With
`scan`, only devices found that way are shown. With `pair`, that engine
pairs the device, and a device not found that way is refused with
`wrong-transport`. Without either, a device found by a Classic scan pairs
over Classic, unless it is saved as LE. Headphones such as AirPods show up
both ways while their case is open, and take no LE connection, so they
pair over Classic:

```sh
btctl scan 20 --classic
btctl pair "AirPods" --classic
```

A scan's devices are kept for a minute after it ends. A device in pairing
mode usually keeps its address for longer than that, until its pairing mode
is started again. If `pair` answers `no-device`, scan again, or pair by name.

To pair a known device again, `btctl forget` it first, then pair it as above:
a device often takes a new address when its pairing mode starts, and a
known device's name names its old record.

## Reconnecting automatically

A device with this setting on comes back by itself when it wakes or returns to
range. With it off, it connects only when you or a program asks.

| Device | To begin with |
| --- | --- |
| Mice, keyboards, gamepads and other input devices | On |
| Everything else, such as sensors | Off |

A device counts as an input device once its HID services have been set up,
just after pairing. If `bluetoothd` is restarted before that, the device
stays off: turn it on with `btctl set`, below.

*Why off for the rest: a connection uses a sensor's battery, and an adapter
can wait for only a limited number of devices.* Headphones and speakers are
decided in Phase 3: for Classic devices the setting has no effect yet, as they
connect to the computer themselves.

**To see the setting:** list the devices, and find the name or ID. A device
with the setting off shows `(reconnect off)`. A connected device that
reports its battery also shows it, such as `battery 85%` (task F6a);
`btctl watch` shows it as it changes.

```sh
btctl devices
```

**To turn it on for one device,** here a sensor called "Thermometer":

```sh
btctl set "Thermometer" reconnect on
```

**To turn it off:**

```sh
btctl set "Thermometer" reconnect off
```

- It takes effect at once and lasts across restarts.
- It stays as you set it, even if the device is paired again. Forgetting the
  device removes it.
- If two devices have the same name, `btctl` refuses and shows their IDs. Use
  the ID instead.
- Turning it off does not end a connection that is open. `btctl disconnect`
  does, and keeps the device away until you connect it again or `bluetoothd`
  restarts.

## Connecting and disconnecting

**To end a device's connection and keep it away:**

```sh
btctl disconnect "Mouse"
```

It stays away, even if it is set to reconnect, until you connect it again or
`bluetoothd` restarts. Its input device stays, as when it sleeps.

**To connect it:**

```sh
btctl connect "Mouse"
```

`btctl` waits until the connection is up and encrypted, and says `connected`.
A device that is asleep or out of range may need waking first; after about a
minute `btctl` gives up with `unreachable`. Ctrl-C stops waiting.

## Reading a device's services

**Status: listing and reading tested on the laptop (F6b1, K315), and
writing (F6b2a, K320).** Any
connected BLE device can be looked at, paired or not. A device
that is only found, such as a sensor that needs no pairing, is connected by
the ID `btctl scan` shows; nothing is saved for it, and it is forgotten a
minute after its link ends:

```sh
btctl scan 10
btctl connect 0123456789abcdef0123456789abcdef
```

**To list everything the device offers** (its GATT layout):

```sh
btctl gatt list "Mouse"
```

Each service is followed by its characteristics and their descriptors, with
handle, UUID, a name for the commonest ones, and what a characteristic allows
(`read`, `notify`, and so on). Those of a HID Service are marked `[closed]`:
nobody can read them through `bluetoothd`, root included, since a keyboard's
reports show everything typed.

A handle is given as `gatt list` shows it, `0x` and hex, or in decimal. A
number with a leading 0, such as `0030`, is refused, since it could mean
either: write `0x0030` or `30`.

**To read one value:**

```sh
btctl gatt read "Mouse" 0x0030
```

It is shown in hex, and as text if every byte is printable. A device can
refuse: `device-error` with its ATT error, or `needs-pairing` if it wants a
paired or encrypted link.

**To write one value,** as hex digits, two for each octet:

```sh
btctl gatt write "Sensor" 0x002a 0a1b
btctl gatt write "Sensor" 0x002a 01 --no-response
```

The first waits for the device to say it took the value; with
`--no-response` the value is sent and nothing comes back, as for a
characteristic marked `write-without-response`. `bluetoothd` refuses with
`not-allowed` a write the characteristic does not allow, one in a HID
Service, and the descriptors that turn notifications on and off (it keeps
those for itself). A value can be up to 20 octets on every device, and more
on one that agrees to a larger ATT_MTU; longer values are not yet sent.

## Watching a value

**Status: tested on simulated devices, with the K580's battery, and with
values a phone notified and indicated (F6b2b, K355, K376).** A characteristic
marked `notify` or `indicate` can send its value whenever it changes:

```sh
btctl gatt watch "Sensor" 0x002a
btctl gatt watch "Sensor" 0x002a -t 60
```

`btctl` says `watching`, then prints each value as it comes, in hex and as
text as `gatt read` does, after its handle. It stops at Ctrl-C, after `-t`
seconds, when the device's connection ends, or when the device's services
change (shown with a phone, K381), which it says; then list them again with `btctl gatt list`, since
handles may have moved. Several
programs can watch the same value at once: `bluetoothd` turns it on at the
device once, and off when the last one stops. A value inside a HID Service
cannot be watched (`not-allowed`).

## A name of your own

**To give a device a name** that `btctl devices` shows beside its own, and
that you can use in place of it:

```sh
btctl set "Mouse" alias "Desk mouse"
```

**To remove it:**

```sh
btctl set "Desk mouse" alias ""
```

- It lasts across restarts, and stays if the device is paired again.
- Control characters and invalid text are replaced, as in device names.
- An input device that is already there keeps its old name, even when the
  device sleeps and comes back; the new one is used when its input device is
  made again, the next time `bluetoothd` starts.

A graphical program can offer the same setting; it sends `device-set` with
`reconnect` ([client.md](client.md), section 5).

Please do not edit the files in `/var/db/bluetooth`: `bluetoothd` does not
notice, and may write over the change.

## The adapter

**To see it:**

```sh
btctl adapters
```

**To give it a name,** the one devices that connect to it are given:

```sh
btctl adapter name "Desk laptop"
```

- It is saved, and wins over `local_name` in `/etc/bluetooth`.
- `btctl adapter name ""` removes it: `local_name` is used again, or if
  there is none, the host name and the adapter, such as "laptop (ubt0)".
- Devices already connected keep the old name until they connect again.
- The name a Classic device sees is still the one `/etc/rc.d/bluetooth`
  sets from `local_name`.

**To turn Bluetooth off for now:**

```sh
btctl adapter off
btctl adapter on
```

- Off, the laptop connects to no device and ends every link: **Bluetooth
  keyboards and mice stop working.** Have another keyboard to hand.
- The adapter itself keeps its power; it is only left unused.
- It lasts until `btctl adapter on`, or until `bluetoothd` starts again,
  as after a reboot.
- **To keep Bluetooth off,** disable it in `/etc/rc.conf` instead, as root;
  then `bluetoothd` does not run at all.

**To pair Classic devices with a PIN** (task G2b2b): a device older than
Bluetooth 2.1, without Secure Simple Pairing, is asked for its PIN by
`btctl pair` as it is, with nothing to change. `bluetoothd` turns Secure
Simple Pairing on, so devices from Bluetooth 2.1 on pair without a PIN.
Only to have one of those asked for a PIN instead:

```sh
btctl adapter ssp off
service bluetooth restart ubt0      # as root: resets the adapter
btctl pair "Speaker" --pin 0000
btctl adapter ssp on                # and reset the adapter again
```

- It is saved, and takes effect at the next start of the Classic engine.
  The adapter keeps Secure Simple Pairing on until it is reset, which
  drops every link for a few seconds.
- Without `--pin`, `btctl pair` asks for the PIN when the device wants
  one; an empty answer refuses.

**To make `bluetoothd` check the adapter at once,** rather than within 5
seconds, for instance after plugging one in:

```sh
btctl refresh
```

## Playing sound

**Status: works since tasks G2b2a and G3 (K294, K295):** music plays,
and comes back by itself after the speaker drops out.
A Classic speaker or headphones, paired with `btctl pair`, play through
the base system's `virtual_oss(8)`, unmodified. Its Bluetooth backend is
not in the base system: install the package `virtual_oss_bluetooth`.

`virtual_oss` takes device names of at most 26 characters, so
`/dev/bluetooth/` followed by an address is too long (K290). Give the
device a name in `/etc/bluetooth/hosts` first, one line with its address
and the name, for example `ueboom2`. Then, as root:

```sh
virtual_oss -B -C 2 -c 2 -r 48000 -b 16 -s 4ms -R /dev/null \
    -P /dev/bluetooth/ueboom2 -d dsp.bt -D /var/run/virtual_oss.bt.pid
```

This makes `/dev/dsp.bt`, open to every user. Play to it, for example
`mpg123 -a /dev/dsp.bt song.mp3`. `bluetoothd` gives the speaker its link
key and encrypts the link, which the speaker requires (K293). Stop it with
`kill $(cat /var/run/virtual_oss.bt.pid)`. A program playing to
`/dev/dsp.bt` should set its sample format, as players do: sound written
without one may play far too fast (K494).

**With PulseAudio,** the device does not appear in the desktop's mixer by
itself: PulseAudio sets up its OSS devices when it starts, and
`/dev/dsp.bt` is made later (K494). Add it as your own user, no root:

```sh
pactl load-module module-oss device=/dev/dsp.bt sink_name=bt_headset \
    playback=1 record=0
```

It then shows as the output `bt_headset`. It lasts until PulseAudio
restarts or you log out; `pactl unload-module N`, with the number the
first command printed, removes it. When `virtual_oss` is stopped or
started again for another device, load it again.

## Starting at boot

Only one Bluetooth stack runs at a time: this one, or the base system's
`hcsecd` and `bthidd`. Both use the adapter set up by the base system's
`/etc/rc.d/bluetooth`, which `devd(8)` runs when the adapter appears. It
has no switch of its own in `rc.conf`.

**What it needs:** FreeBSD 15.1 with its standard `GENERIC` kernel, the
only one it is tested on. Nothing in the kernel is rebuilt: only the
Bluetooth modules are, and they go beside an unchanged copy of the kernel
you have. A kernel of your own works if it leaves the Bluetooth parts as
modules: one with `options NETGRAPH_BLUETOOTH` or the other Bluetooth
Netgraph options built in has its own copies, and these modules then do
not load. It also needs `device hid` and `device hidbus` built in, as
`GENERIC` has them, or their modules. Neither is checked yet.

The modules are built with the running kernel's own options (task F13),
read from `kern.conftxt`, the configuration a kernel built with `options
INCLUDE_CONFIG_FILE` carries, as every stock kernel does. `config(8)`
writes the option headers into `obj/kconf`, compiling nothing. For a
kernel of your own you can instead give its build directory, as
`KERNBUILDDIR=/usr/obj/usr/src/amd64.amd64/sys/MYKERNEL tools/build.sh`;
it must be the running kernel's. With neither, `tools/build.sh` builds
the programs but not the modules, says why, and fails; `install-bth.sh`
then installs everything but the modules and makes no kernel folder, and
the modules can be built and installed by hand (README.md, "Patching by
hand").

**To build it,** as an ordinary user, in this repository:

```sh
tools/build.sh
```

It first runs `tools/get-source.sh`, which finds the FreeBSD source of
the running kernel in `/usr/src` or beside this repository, or else
downloads only what is missing, after saying how large it is and why and
asking. `-s dir` names a source tree of your own, which must pass the same
checks, and `-F` uses it even if it does not. The comment at the top of
`get-source.sh` says where it looks. Then it builds the kernel modules
(`tools/build-modules.sh`, see docs/testing.md) and `bluetoothd` and
`btctl`, and stops at the first failure.

`make` compares file times to the second, so a file changed in the same
second as its object was built is not rebuilt. Only a script is that
quick: one that edits a file straight after a build, such as a test of a
deliberate fault, removes that file's object first, or waits a second
(K356).

**To install it,** from there, as root:

```sh
tools/install-bth.sh -n    # shows what it would do
tools/install-bth.sh
```

It puts this project's kernel modules (`ng_bluetooth`, `ng_hci`,
`ng_l2cap`, `ng_btsocket` and `bthid`) in a kernel folder of their own,
`/boot/kernel.btupdate`, made by copying `/boot/kernel` the first time. It
makes the user `_bluetooth` and the groups `_bluetooth` and `bluetooth` if
they are missing. It puts `bluetoothd` in `/usr/local/sbin`, `btctl` in
`/usr/local/bin`, the startup script `bth` in `/usr/local/etc/rc.d`, the
manual pages `btctl.1` and `bluetoothd.8`, and the log settings below. A
file it replaces is kept in `/var/backups/bth`.

- The folder keeps the stock `ng_ubt`. `-u` puts this project's in, whose
  one change is a fix for the Intel AX201 adapter.
- After a FreeBSD update, run `tools/build.sh` again, then
  `tools/install-bth.sh -r`, which makes the folder again from the new
  `/boot/kernel`. The script refuses modules built for another kernel.
- `KERNDIR=/boot/kernel.other` chooses another folder. `/boot/kernel`
  itself is refused unless `-K` is given: a FreeBSD update would put the
  stock modules back, and there would be no kernel without these to go
  back to.

**The gamepad drivers** are optional and installed apart from the rest,
by `tools/install-gamepads.sh`, as root (D490):

- `xbox_btgp`, for the Xbox Wireless Controller over Bluetooth LE (task
  G6b). Without it the controller works through `hgame`, with no triggers
  and its d-pad a step off.
- `ps5dsense_bt`, for the DualSense over Classic Bluetooth (task G7f).
  Through `hgame` the DualSense's right stick is reported as Z and Rz and
  its triggers as Rx and Ry, the names its own descriptor gives them, and
  its buttons get generic joystick codes. `ps5dsense_bt` gives it the
  layout of FreeBSD's other gamepad drivers: right stick on ABS_RX and
  ABS_RY, triggers on ABS_Z and ABS_RZ, and named buttons. It covers the
  controller's basic report only: no lights, rumble, touchpad or motion.

The script puts both in `/boot/modules`, which the kernel searches after
its own folder, so they are found whichever kernel folder is booted.
`-n` shows what it would do, a driver's name installs only that one, and
`-r` removes them. `bth` does not load them (D465); added to `kld_list`
in `/etc/rc.conf`, they load at boot, before any controller connects.
`+=` keeps the modules already listed there:

```sh
sysrc kld_list+="xbox_btgp ps5dsense_bt"
```

A driver loaded after `hgame` has taken the controller does not take it
over. Loaded by hand, it is used once the controller's input device is
made again, by `service bth restart` or a restart: a reconnection may
not do it, since `bluetoothd` can keep the device between connections
(K492).

An `xbox_btgp.ko` put in the kernel folder by an earlier version's
`install-bth.sh -x` is found before the one in `/boot/modules`; the
script says so, and it is removed by hand.

`bluetoothd`'s messages go to `/var/log/bluetoothd.log`, as well as to
`/var/log/daemon.log`, through `/usr/local/etc/syslog.d/bluetoothd.conf`.
The first time, the script says to run `service syslogd reload`. To stop
them going to `daemon.log` as well, add the line `!-bluetoothd` to
`/etc/syslog.conf` just before its `daemon.info` line: that is a change to
the base system's file, so it is left to you.

**To install it by hand,** without the script, from this repository as
root, after `tools/build.sh`. These are the steps `tools/install-bth.sh`
takes; it also checks first that the modules were built for this kernel
(`obj/modules/KERNEL` must appear in `/boot/kernel.btupdate/kernel`), and
keeps a copy of each file it replaces.

```sh
# A kernel folder of its own, the first time
cp -Rp /boot/kernel /boot/kernel.btupdate
# This project's modules (add ng_ubt.ko for the Intel AX201 fix)
for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket bthid; do
    install -o root -g wheel -m 555 obj/modules/$m.ko /boot/kernel.btupdate/
done
kldxref /boot/kernel.btupdate
# The user and groups, if missing
pw groupadd _bluetooth -g 27
pw useradd _bluetooth -u 27 -g 27 -d /var/empty -s /usr/sbin/nologin \
    -c "Bluetooth Daemon"
pw groupadd bluetooth -g 28
# The programs, startup script and manual pages
P=obj/prog$PWD/freebsd/$(uname -m).$(uname -p)/usr.sbin/bluetooth
B=obj/prog$PWD/freebsd/$(uname -m).$(uname -p)/usr.bin/bluetooth
S=freebsd/usr.sbin/bluetooth
install -o root -g wheel -m 555 $P/bluetoothd/bluetoothd /usr/local/sbin/
install -o root -g wheel -m 555 $B/btctl/btctl /usr/local/bin/
install -o root -g wheel -m 555 freebsd/libexec/rc/rc.d/bth /usr/local/etc/rc.d/
install -d /usr/local/share/man/man1 /usr/local/share/man/man8
install -o root -g wheel -m 444 freebsd/usr.bin/bluetooth/btctl/btctl.1 \
    /usr/local/share/man/man1/
install -o root -g wheel -m 444 $S/bluetoothd/bluetoothd.8 /usr/local/share/man/man8/
# The log settings, and the log file, which syslogd does not create
install -d /usr/local/etc/syslog.d /usr/local/etc/newsyslog.conf.d
install -o root -g wheel -m 444 $S/bluetoothd/bluetoothd.syslog.conf \
    /usr/local/etc/syslog.d/bluetoothd.conf
install -o root -g wheel -m 444 $S/bluetoothd/bluetoothd.newsyslog.conf \
    /usr/local/etc/newsyslog.conf.d/bluetoothd.conf
install -o root -g wheel -m 644 /dev/null /var/log/bluetoothd.log
service syslogd reload
```

To add someone to the group allowed to control it:
`pw groupmod bluetooth -m <user>`. After a FreeBSD update, build again
and make the kernel folder again from `/boot/kernel` before putting the
modules in.

**To use this one,** as root:

```sh
sysrc hcsecd_enable=NO bthidd_enable=NO bth_enable=YES
service hcsecd onestop
service bthidd onestop
service bth start
```

- `service bth start` refuses while `hcsecd` or `bthidd` is enabled, and
  says which.
- It loads `ng_hci` and `bthid` itself. They must be this
  project's, in `/boot/kernel.btupdate`: choose that kernel in the boot
  menu, under the kernel option, at each start, or start it every time
  with the line `kernel="kernel.btupdate"` in `/boot/loader.conf`. On the
  normal kernel `bth` does not start, and says that the `ng_hci` it found,
  such as `/boot/kernel/ng_hci.ko`, is the base system's.
- On 15.1, a laptop that suspends needs one line in `/etc/rc.resume`:
  `/bin/pkill -CONT -x bluetoothd`. 15.1's kernel stops `bluetoothd`'s
  periodic timers when they fall due during a suspend, and without it
  devices do not come back after a resume (D138). `CURRENT` has the fix.
- If `bluetoothd` and `btctl` are not in `/usr/local`, give their paths:
  `sysrc bth_bluetoothd=/path/to/bluetoothd bth_btctl=/path/to/btctl`.

**To go back to the base system's stack:**

```sh
service bth stop
sysrc bth_enable=NO hcsecd_enable=YES bthidd_enable=YES
service hcsecd start
service bthidd start
```

A restart into the normal kernel then leaves nothing of this stack running.
If `loader.conf` has `kernel="kernel.btupdate"`, take that line out first.

**To remove it,** after going back, as root:

```sh
tools/remove-bth.sh -n    # shows what it would do
tools/remove-bth.sh
service syslogd reload
```

- It removes the programs, the startup script, the manual pages, the log
  settings and the `bth_` lines in `rc.conf`. It stops if `bth` is still
  enabled or `bluetoothd` still running.
- `-k` also removes the kernel folder `/boot/kernel.btupdate`, but not
  while it is the kernel running or the one `loader.conf` names. `-U`
  also removes the user `_bluetooth` and the groups `_bluetooth` and
  `bluetooth`.
- Your saved devices and settings in `/var/db/bluetooth`, the log
  `/var/log/bluetoothd.log` and the copies in `/var/backups/bth` are kept.
- If it was installed with `KERNDIR=/boot/kernel` and `-K`, give the same
  to `remove-bth.sh`: it puts the stock modules back from
  `/var/backups/bth`.

**To remove it by hand,** after going back, as root (the steps
`tools/remove-bth.sh` takes, without its checks):

```sh
rm /usr/local/sbin/bluetoothd /usr/local/bin/btctl /usr/local/etc/rc.d/bth
rm /usr/local/share/man/man1/btctl.1 /usr/local/share/man/man8/bluetoothd.8
rm /usr/local/etc/syslog.d/bluetoothd.conf
rm /usr/local/etc/newsyslog.conf.d/bluetoothd.conf
service syslogd reload
sysrc -x bth_enable bth_bluetoothd bth_btctl
# Only when not running from it, and loader.conf does not name it
rm -r /boot/kernel.btupdate
# Only if nothing else uses them
pw userdel _bluetooth
pw groupdel bluetooth
```

`sysrc -x` says `unknown variable` for each of the three that was never
set, usually `bth_bluetoothd` and `bth_btctl`; that is harmless.
`pw userdel` removes the group `_bluetooth` with the user.

The log `/var/log/bluetoothd.log` and its rotated copies can be deleted
too.

The copies of replaced files in `/var/backups/bth` can be deleted as well.
Saved devices stay in `/var/db/bluetooth` until it is deleted too.

**Noticing an adapter at once (optional).** `bluetoothd` notices within 5
seconds when its adapter appears or goes, as after a resume or plugging one
in; nothing more is needed. To have it notice at once instead, a rule for
`devd(8)` can run `service bth quietrefresh` after the adapter is set up.
`devd` runs only the highest-priority rule that matches an event
(`devd.conf(5)`), so this rule takes the place of the base system's
`/etc/devd/bluetooth.conf` and must repeat its actions. Create
`/usr/local/etc/devd/bth.conf`, as root:

```
attach 110 {
	device-name "ubt[0-9]+";
	action "service bluetooth quietstart $device-name; service bth quietrefresh";
};
detach 110 {
	device-name "ubt[0-9]+";
	action "service bluetooth quietstop $device-name; service bth quietrefresh";
};
```

then run `service devd restart`. While the file is there, a change to the
base system's rule does not take effect: compare the two after each upgrade.
Deleting the file and restarting `devd` goes back to the base system's
rule. `service bth quietrefresh` does nothing while `bth` is not enabled or
not running, so the rule is harmless with the base system's stack.
