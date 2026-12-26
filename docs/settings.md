# Changing a device's settings

**Status: works since task E6a,** for the commands shown here. The manual page
`btctl(1)` will carry these instructions too, once there is one.

You need to be root or a member of the `bluetooth` group.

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
