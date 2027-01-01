# Saved devices

**Status: version 0, built.** Sections 2 to 4, 6 (`forget`)
and 7 are in `device_store.c` (task B5, K129 to K132); the `adapter` file
since task E6b (section 2, D123); the cache for paired devices since task
F4b (section 5, D147); Classic link keys since task G2b2a (D158); import
from `hcsecd` (section 6) since task G12. Marks such as
**K54** refer to [PROVENANCE.md](../PROVENANCE.md) or [docs/log.md](log.md).

## 1. Where

```text
/var/db/bluetooth/
  001122aabbcc/              one directory for each adapter, by its address
    adapter                  the adapter's own settings
    5f0c...e1.device         one known device: name, settings, keys
    5f0c...e1.cache          its GATT layout; may be deleted at any time
    5f0c...e1.sdp            its Classic HID record; may be deleted at any time
```

- **The file name is the device's ID,** 128 random bits. The same ID is given
  to clients and `/dev/bthid`. It is not the Bluetooth address, which programs
  could then read from the input device.
- **Owner `_bluetooth`, directories 0700, files 0600.** `bluetoothd` runs as
  that user, so files that belong to root would be closed to it.
- **One file for each device,** so damage to one never costs the others.
- **The cache is separate** because it is rewritten more often and is worth
  little. A fault in writing it can never touch a key. The SDP record is
  separate for the same reason, and apart from the cache so that a device
  with both transports keeps both engines' layouts (D456).
- **Settings that a person edits** stay in `/etc/bluetooth`. What is here is
  written by `bluetoothd`. Where both name an adapter, a name set with
  `btctl` wins.

## 2. Format

Plain text, one `key value` on each line. An invented example, with keys cut
short:

```text
bluetooth-device 0
address c0:11:22:33:44:55 random-static
transport le
name MX%20Example
kind mouse
abilities pointer,keyboard
reconnect yes
hid 046d 0000 0001
key ltk 9f3a... size 16 authenticated no sc yes
key irk 71bc...
end
```

*Why text: it can be read when something goes wrong, `hcsecd` does the same,
and it needs no library. The parser is small and gets its own tests.*

| Line | Meaning |
| --- | --- |
| `bluetooth-device 0` | First line: what this is, and the format version |
| `address` | Identity address and its type: `public` or `random-static`. A Classic address is `public`: a device with both has one public address for them (K56) |
| `transport` | `le`, `classic` or `both` |
| `name`, `alias` | From the device; from the user. Everything except letters, digits and `-._` is written as `%xx`, so that a hostile name cannot add a line |
| `kind` | What it claimed to be |
| `last` | For `both`: the transport last used, `le` or `classic` |
| `abilities` | What it turned out to do, such as `pointer,keyboard`. Kept here and not in the cache, so that a change is still noticed when the cache is gone |
| `reconnect` | `yes` or `no`. Starts as `yes` if the device turns out to have a HID service, otherwise `no`; after that only the user changes it ([settings.md](settings.md)) |
| `hid` | Vendor, product, version, if issued by USB (K34) |
| `key ltk` | LE key, with `size`, `authenticated`, `sc`; for older devices also `ediv` and `rand` |
| `key irk` | Recognises the device behind changing addresses |
| `key link` | Classic key, with `authenticated`, `sc` |
| `key csrk` | Reserved |
| `end` | Last line. Without it, the file was cut off |

**The `adapter` file** (task E6b, D123) has the same form, written and read
the same way (sections 3 and 4), with a damaged one renamed
`adapter.damaged`:

```text
bluetooth-adapter 0
name Desk%20laptop
end
```

| Line | Meaning |
| --- | --- |
| `bluetooth-adapter 0` | First line: what this is, and the format version: 1 when `ssp off` is there, otherwise 0 (D165) |
| `name` | Optional: the name set with `btctl adapter name`, written as a device's |
| `ssp off` | Version 1 only: Secure Simple Pairing is not turned on, so Classic devices pair with a PIN (`btctl adapter ssp off`, task G2b2b). Without it, on |
| `end` | Last line |

A version 0 file is still written when nothing needs version 1, so a
`bluetoothd` from before task G2b2b keeps reading it.

Whether the adapter is on is not saved: off lasts until `bluetoothd`
restarts.

- **No keys at all is normal:** many sensors never pair.
- **Strength is always stated** for `ltk` and `link`. A missing word is an
  error, not a default. A stronger key is never replaced by a weaker derived
  one (K18).
- **An LE and a Classic key can be in one file,** if it is one device.

## 3. Writing safely

1. Write the whole new file under a temporary name in the same directory.
2. `fsync` it. *Why: otherwise a power cut can leave a new name on an empty
   file.*
3. `renameat` it over the old one. After a crash there is an old or a new
   file, never none (K55).
4. `fsync` the directory.

It is saved when something changes, not at exit, so a crash loses nothing that
was confirmed to the user. All of this is allowed in the sandbox through
directory descriptors opened at the start (K55).

## 4. Reading

| Found | Done |
| --- | --- |
| A temporary file | Deleted: it was never finished |
| A damaged device file | Renamed to `.damaged`, logged, the rest goes on |
| A newer format version | Left alone and not used, logged. *Why: going back to an older `bluetoothd` must not destroy pairings.* |
| A damaged or older cache | Deleted; the layout is read from the device again |
| A file with the wrong owner or open to others | Not used, logged |
| Two files with the same address | Both left, the newer used, logged |

A line that this version does not know counts as damage: the version number
says what may be there.

Limits: 4096 bytes for a device file, 65536 for a cache, 256 devices for each
adapter. First guesses.

## 5. The cache

The LE engine writes and reads it; the daemon only stores the bytes. It holds
the attributes, the HID descriptor and report list, and the Database Hash if
the device has one.

| Device | May the cache be used? |
| --- | --- |
| Paired | Yes, until the device says that its services changed |
| Known but not paired | Only after reading the Database Hash and finding it equal. *Not made yet: only paired devices are reconnected, so only they have a cache (D146, D147).* |
| Not paired, and has no hash | No |

It is saved as a device file is (section 3), through `<id>.cache.tmp`. The
engine's format starts with a version (2 since task F6a, which added the
Battery Level's handles) and ends with a checksum, and anything
it does not accept is deleted and the layout read again. It is also deleted
when the device is paired again, since a new bond may mean the device was
reset (D147).

**The hash does not cover everything.** It leaves out the *contents* of the
HID descriptor, and the entries that give each report its number and type
(K54). A mouse with new firmware could therefore keep its hash and speak
differently. So the engine starts at once from the cache, and once after each
start of `bluetoothd`, and each time the adapter comes back, it reads the
descriptor and report list again after the device is usable. If they differ,
the device's layout is read again and its input device made again.

**The SDP record** (task G7b, D456) is the Classic engine's counterpart:
`<id>.sdp`, a device's HID record as read over SDP (the Control and
Interrupt PSMs, the Report descriptor, the reconnect, battery and
supervision values). The engine's format starts with `BTSD` and a version
(1) and ends with a checksum (`sdp.h`); the daemon stores the bytes, with a
limit of 8192, and a damaged one is deleted as a damaged cache is. The
vendor and product from the PnP Information record are not in it: they go
in the device file's `hid` line, issued by USB only, as for LE. It is
read over SDP when the device is first connected after pairing; later
connections start from it, and once after each start of `bluetoothd`, and
each time the adapter comes back, SDP is read again after connecting: a
different descriptor is saved and the input device made again (HIDP has
no Database Hash). It is deleted with the device, and when the device is
paired again.

## 6. Changes

- **`forget`** deletes all its files, then removes the device from the adapter's
  list, closes its input device and lets go of its link, if it has one
  (K148). It succeeds even if the device is absent. A Classic HID device
  with a Virtual Cable is sent VIRTUAL_CABLE_UNPLUG first; one that sends
  it is forgotten the same way (G7d, HIDP 3.1.2.2.3).
- **Pairing again** keeps the ID and settings and replaces the keys.
- **Import** from `hcsecd` (task G12) writes ordinary device files, once for
  each adapter's folder: at its first attach, `bluetoothd.casper` reads
  `/etc/bluetooth/hcsecd.conf` and `/var/db/hcsecd.keys`, and `bluetoothd`
  parses them as `hcsecd` does (PROVENANCE K595). Each address with a link key
  and no device here becomes a Classic device with that key as `authenticated
  no sc no`, since `hcsecd` kept no key type, and its name. Devices already
  known, FreeBSD's shipped example entry (K599), entries with only a PIN (they pair again, with the PIN typed) and a
  configuration `hcsecd` would refuse are skipped, with counts in the log and
  no address or key. An empty file `imported-hcsecd` in the folder marks it
  done, so a device forgotten later does not come back; it is not made if the
  files could not be read, or a device not saved. The old files are only read.
  `fbsd-ble`'s LE keys are not imported.

## 7. Tests

None needs an adapter.

1. Every line written is read back the same, with names full of odd bytes.
2. Files cut off at every length, and random bytes: never a crash, never half
   a device.
3. Stopping at each step of section 3 leaves the old or the new file.
4. A full disk: the old file stays, and the client is told.
5. Every row of the table in section 4.
6. All of it inside the sandbox.

## 8. Which part comes when

| Stage | Parts |
| --- | --- |
| First working mouse | Device files, safe writing, `forget` |
| Phase 2a | Damage handling, all tests, adapter settings |
| Phase 2b | The cache |
| Phase 3 | Classic keys, the SDP record (G7b), import |
