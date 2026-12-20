![Room Climate icon: a house with a drop of water](images/icon.png)

# Room Climate for Tessera

**A room's air quality and humidity on your wall, at a glance.**\
Keys for its purifiers and humidifiers: on and off, Auto or Manual, the speed and the target.

![Room Climate on three Tessera screens: a room with its air quality, Auto in Quiet, the speeds 1 to 4 and a humidity target of 50 %](store.png)

A plugin for [Tessera](https://github.com/MaxGramser/homeassistant_espscreen), the ESP32 touch screens for Home
Assistant. It is made for [Room Climate](https://github.com/tuct/room-climate-ha), the Home Assistant integration
that runs the purifiers and humidifiers of a room together.

**Status: 0.5.0, beta: the Room card shows each purifier and humidifier of the room, and the room's sensors.** The
Room tile needs Room Climate 0.6.4 or newer, 0.6.5 or newer for the warnings, and 0.6.6 or newer for the devices on the
card. The Purifier and Humidifier tiles work with any purifier and any humidifier, also without Room Climate. [Changes, version by version](CHANGELOG.md)

[![Tessera plugin](https://img.shields.io/badge/Tessera-plugin-41BDF5)](https://github.com/MaxGramser/homeassistant_espscreen)
[![Room Climate 0.6.4 or newer](https://img.shields.io/badge/Room%20Climate-%E2%89%A5%200.6.4-18BCF2)](#requirements)
[![Version](https://img.shields.io/badge/dynamic/yaml?url=https%3A%2F%2Fraw.githubusercontent.com%2Ftuct%2Ftessera-room-climate%2Fmain%2Ftessera-plugin.yaml&query=%24.version&label=version&color=0E8F8A)](CHANGELOG.md)
[![License](https://img.shields.io/github/license/tuct/tessera-room-climate?color=6B7A83)](LICENSE)

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/P4P721ETB5)

[Features](#features) · [Requirements](#requirements) · [Set up](#set-up) · [Use](#use) ·
[Good to know](#good-to-know) · [Changelog](CHANGELOG.md)

The plugin adds three tiles to a Tessera screen:

- **[Room](#the-room-tile):** the air quality and the humidity of a Room Climate room, with keys for its purifiers
  and humidifiers.
- **[Purifier](#the-purifier-and-humidifier-tiles):** one purifier, with its PM2.5, speed, filter, modes and speeds.
- **[Humidifier](#the-purifier-and-humidifier-tiles):** one humidifier, with its humidity, target, modes and mist
  levels.

A tap on a key changes the device at once. A tap on a tile opens its card, with more space for the same keys.
Everything runs between the screen and Home Assistant, without a cloud.

## Features

### The Room tile

![Room tiles in four sizes on a 10-inch screen: 1 x 1 with a disc, a mode and a speed for the purifiers and for the humidifiers, 3 x 1 with the two rows side by side, and two larger tiles with the rows one above the other](images/room-tiles.png)

The Room tile shows one row for the air and one row for the humidity. It has sizes from 1 x 1 to 4 x 4.

- **1 x 1:** a disc for the purifiers and a disc for the humidifiers. Each disc has its mode and its speed adjacent to
  it. A tap on a disc turns these devices on or off.
- **Larger:** a row for the purifiers and a row for the humidifiers. A wide tile puts the rows side by side.
- **The air row:** PM2.5 and the air quality bar, then Auto with Quiet, Normal and Fast, then the speeds 1 to 4.
- **The humidity row:** the humidity, then Auto with the target and its - and + keys, then the mist levels 1 to 4.

The air quality bar has four segments: green, yellow, orange and red. The room's air quality lights them from the left:
*Good* lights one segment, *Moderate* two, *Unhealthy for sensitive groups* three and *Unhealthy* all four.

#### Warnings

![A Room tile with warnings: an orange pill "1 offline · filter" adjacent to Air quality, an orange pill "Tank empty" adjacent to Humidity, and an orange badge on each disc. Below it, a hall with its only purifier offline: a red pill "Offline" and a grey row](images/room-warnings.png)

When a device of the room has a problem, the row shows a pill adjacent to its label and a badge on its disc.

- **Purifiers:** "1 of 2 offline", "Offline" and "Replace filter".
- **Humidifiers:** "Offline", "Tank missing" and "Tank empty".
- When a row has more than one problem, the pill shows short words, for example "1 offline · filter".
- **Orange:** some devices of the row have a problem. The other devices continue to run.
- **Red:** no device of the row can run. The row does not show the pale level of Auto.
- When all devices of a row are offline, the row is grey and its keys do not operate.

The warnings need Room Climate 0.6.5 or newer. With an older version, the tile shows no warnings.

### The Room card

![The card of a living room on a 10-inch screen: the sensors at the top, then a block for the purifiers and a block for the humidifiers, each with its keys and its devices. Adjacent to it, the same card on a 4.3-inch screen, and the list of all purifiers](images/room-card.png)

A tap on a Room tile opens its card. The card has one block for the purifiers and one block for the humidifiers.

- **Each block** shows the line of the Room tile, then the disc with the keys.
- **The devices:** under the keys, each device of the block has a row. The row has a power key, the name and what the
  device does, for example "Auto · speed 1 · filter 64 %".
- **A warning** shows at the end of the row, in orange or red: "Replace filter (8 %)", "Offline", "Tank missing" or
  "Water empty".
- **Many devices:** when the block has no room for all devices, it shows the first devices and a row "+3 more". On a
  small screen, the block shows only the row "4 devices". A tap on this row shows all devices of the block.
- **The sensors:** a tall card shows the room's sensors above the blocks. Each sensor type has its value, the number
  of sensors that it combines, and their minimum and maximum. When some sensors have no room, a tap on the head of the
  sensors shows all of them. A medium card shows only the head of the sensors. A small card does not show the
  sensors.

The devices on the card need Room Climate 0.6.6 or newer. With an older version, the card shows no devices.

### The Purifier and Humidifier tiles

![Purifier and Humidifier tiles: a Core 300S in Auto at speed 2, a Vital 200S with its filter at 6 % in red, an office purifier in Manual at speed 3, and a Classic 300S humidifier in Auto](images/device-tiles.png)

- **Purifier:** its mode, PM2.5 with the air quality word, its speed and its filter. The filter turns red below 10 %.
  The keys are its presets and its speeds. Sizes from 1 x 1 to 3 x 3.
- **Humidifier:** its mode and what it does, or *Tank empty* in red. It shows the humidity, the target, the
  temperature and the mist level. The keys are its modes, and its mist levels when it has them. Sizes from 1 x 1 to
  3 x 3.

### On every screen

![The Room tile on a square 4-inch screen, in light mode and in dark mode](images/small-screen.png)

The tiles work on every Tessera screen, from the small square screens to the 10-inch screens, in light mode and in
dark mode.

## Requirements

- A Tessera screen with ESPHome 2026.6.2 or newer. The plugin uses approximately 55 KB of flash.
- For the Room tile: [Room Climate](https://github.com/tuct/room-climate-ha) 0.6.4 or newer in Home Assistant.
  - Room Climate 0.6.3 adds the **Mist level** that the humidity keys 1 to 4 set.
  - Room Climate 0.6.4 gives the speed that the room runs at. With an older version, the tile shows the level that
    the air quality asks for.
  - Room Climate 0.6.5 gives the problems of the devices: offline, filter, tank missing and tank empty. With an
    older version, the tile shows no warnings.
  - Room Climate 0.6.6 gives each device of the room: its name, its mode, its speed and its filter. With an older
    version, the card shows no devices.
- For the Purifier tile: a `fan` entity. For the Humidifier tile: a `humidifier` entity.
- The screen must have the right to perform Home Assistant actions. Tessera turns this on for the screens that it
  set up.

## Set up

1. For the Room tile, install [Room Climate](https://github.com/tuct/room-climate-ha) in Home Assistant.
2. In Room Climate, make a room and add its purifiers and humidifiers.
3. In Home Assistant, go to **Settings**, **Devices & services**, **ESPHome**.
4. On the screen's entry, select **Configure**.
5. Turn on **Allow the device to perform Home Assistant actions**.
6. In the Tessera app, add **Room Climate** to the screen.
7. Wait until the screen is built and installed. This occurs one time.
8. In **Layout**, open the **Plugins** group of the library.
9. Put a **Room**, **Purifier** or **Humidifier** tile on a page.
10. For a Room tile: in the inspector, select **Fill from a device**, then the room's device.
11. For a Purifier or a Humidifier tile: select its `fan` or `humidifier` entity first.
12. Then select **Fill from a device**, then the same device.

The room's device has the name of the room. **Fill from a device** fills all the options of the tile: the air
quality, the room's fan and humidifier, the mist level and the sensors. The sensors are the humidity, PM2.5, the
temperature, PM1, PM10, VOC, CO2, the windows and the presence.

## Use

### The Room tile and card

| You tap | Result |
|---------|--------|
| The disc at the start of a row | The room's control of these devices goes on or off. |
| **Quiet**, **Normal** or **Fast** | The purifiers go to Auto with this profile. |
| A speed **1** to **4** | The purifiers go to Manual at this speed. |
| **Auto** in the humidity row | The humidifiers go to Auto. |
| **-** or **+** | The target goes down or up by 5 %. In Manual, the humidifiers also go to Auto. |
| A mist level **1** to **4** | The humidifiers go to Manual at this mist level. |
| The tile, not on a key | The card opens. |
| The power key of a device, on the card | This device goes on or off. |
| **+3 more** or **all 4**, on the card | The card shows all devices of the block. Back returns to the room. |
| The head of the sensors, on the card | The card shows all sensors of the room. Back returns to the room. |

- **A lit key** is what you selected: the profile in Auto, or the speed in Manual.
- **A pale key** is the speed that the room runs at in Auto.
- **A faded row** shows that the devices of this row are off.

### The speed in Auto

In Auto, Room Climate gives the room a level from 1 to 4 for its air quality. The profile sets the highest speed:

| Level | Fast | Normal | Quiet |
|-------|------|--------|-------|
| 1 | 1 | 1 | 1 |
| 2 | 2 | 2 | 2 |
| 3 | 3 | 3 | 2 |
| 4 | 4 | 3 | 2 |

The tile shows this speed as a pale key. Each purifier then runs at the matching speed of its own range.

### The Purifier and Humidifier tiles

| You tap | Result |
|---------|--------|
| The disc | The device goes on or off. |
| A mode or a preset | The device goes to this mode. |
| A speed or a mist level | The device runs at this speed or mist level. |
| The tile, not on a key | The card opens. The Humidifier card also has the target. |

A speed key is lit in Manual. It is pale when the device selects its speed itself.

## Good to know

- The tiles read the entities of Home Assistant through the Tessera app. All data stays in your home.
- The keys use the actions of Home Assistant, for example `fan.turn_on`, `fan.set_preset_mode`,
  `fan.set_percentage`, `humidifier.set_mode`, `humidifier.set_humidity` and `number.set_value`.
- On, off and a humidifier's mode show at once. A preset, a speed and a target also show at once. They go back when
  Home Assistant does not accept them within a few seconds.
- The Room tile uses only the room's own entities. The modes of a device (for example Sleep), its own levels (1 to 9
  on some humidifiers) and its warm mist are on the tile of that device.
- A purifier's AQI can be a level from 1 to 4 (the Levoit units) or an index from 0 to 500. Without an AQI sensor,
  the word comes from PM2.5: *Very good* below 12, *Good* below 35, *Moderate* below 55, *Poor* above.

## Related projects

- [Room Climate](https://github.com/tuct/room-climate-ha): the Home Assistant integration that runs the rooms.
- [Levoit ESPHome](https://github.com/tuct/levoit-esphome-ha): Levoit purifiers and humidifiers on ESPHome.
- [Tessera](https://github.com/MaxGramser/homeassistant_espscreen): the ESP32 touch screens for Home Assistant.

## License

MIT. Refer to [LICENSE](LICENSE).
