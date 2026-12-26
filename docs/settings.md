# Changing a device's settings

**Status: works since tasks E6a, E6b and E9,** for the commands shown here. The manual page
`btctl(1)` will carry these instructions too, once there is one.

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

**Or scan, then pair by ID:**

```sh
btctl scan 20
btctl pair 0123456789abcdef0123456789abcdef -y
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

*For now every device you pair starts with it on: sensors, and the rest of
this table, arrive with Phase 2b.*

*Why off for the rest: a connection uses a sensor's battery, and an adapter
can wait for only a limited number of devices.* Headphones and speakers are
decided in Phase 3.

**To see the setting:** list the devices, and find the name or ID. A device
with the setting off shows `(reconnect off)`.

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

**To make `bluetoothd` check the adapter at once,** rather than within 5
seconds, for instance after plugging one in:

```sh
btctl refresh
```
