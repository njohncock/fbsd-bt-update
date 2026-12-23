# Changing a device's settings

**Status: a plan.** `btctl` does not exist yet. This page is the first version
of its instructions, so that the settings are explained from the start; the
manual page `btctl(1)` will carry them too.

You need to be root or a member of the `bluetooth` group.

## Reconnecting automatically

A device with this setting on comes back by itself when it wakes or returns to
range. With it off, it connects only when you or a program asks.

| Device | To begin with |
| --- | --- |
| Mice, keyboards, gamepads and other input devices | On |
| Everything else, such as sensors | Off |

*Why off for the rest: a connection uses a sensor's battery, and an adapter
can wait for only a limited number of devices.* Headphones and speakers are
decided in Phase 3.

**To see the setting:** list the devices, and find the name or ID.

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

A graphical program can offer the same setting; it sends `device-set` with
`reconnect` ([client.md](client.md), section 5).

Please do not edit the files in `/var/db/bluetooth`: `bluetoothd` does not
notice, and may write over the change.
