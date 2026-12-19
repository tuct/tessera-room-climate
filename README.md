# Room Climate

A room's air and humidity on your wall: its air quality in the words of its source, its humidity and PM2.5,
and how its purifiers and humidifiers run. A purifier and a humidifier get a tile of their own too. A tap opens
a card with keys: on and off, the modes, the speed or the target.

Made for [Room Climate](https://github.com/tuct/room-climate-ha), the Home Assistant integration that runs a room's
purifiers and humidifiers together. The Purifier and Humidifier tiles also work with any purifier (a `fan` entity) and
any humidifier (a `humidifier` entity), without Room Climate.

## The tiles

They look like Tessera's own tiles: the icon in its disc at the left, the name and the state beside it. The modes
and levels are bars of keys, as Tessera's mode bar, and a level is a bar of four segments. A tap on a tile opens its
card; a tap on a key does what the key says.

- **Room**: a Room Climate room, from 1 x 1 to 4 x 4.
  - On one cell, the tile shows the air quality with its dot. The words come from the room's AQI source, never a
    number.
  - From two cells, the tile has one row for the purifiers and one row for the humidifiers. A line above each row
    shows the air quality and PM2.5, or the humidity.
  - Each row starts with the disc. A tap on the disc turns the room's control of these devices on or off.
  - Then comes the Auto bar: Quiet, Normal and Fast for the purifiers, or the target for the humidifiers. A key in the
    Auto bar sets Auto. The - and + keys change the target in steps of 5 %.
  - Then come the levels 1 to 4. A level key sets Manual at that level. The humidifier levels need the room's
    **Mist level** (Room Climate 0.6.3).
  - The key that you picked is lit. In Auto, the level that the devices run at is pale. When the devices are off,
    the row is faded.
  - The card has the same rows, with one block for each row.
  - All data comes from the room's own entities. The own modes of a device (Sleep), its levels (1 to 9 on some
    humidifiers) and its warm mist are on the tile of that device.
- **Purifier**: the mode in the state. The values are PM2.5, with the air quality as a word and its dot, the speed
  and the filter, which turns red under 10 %. The keys are its presets and its speeds: lit in Manual, pale where the
  purifier picks its speed itself. A tap on the disc turns it on and off.
- **Humidifier**: the mode and what it is doing in the state, or *Tank empty* in red. The values are the humidity,
  the target, the temperature and the mist level. The keys are its modes, and its mist levels where it has a fan for
  them (a Levoit on ESPHome). A tap on the disc turns it on and off. The card adds the target.

## Set up

1. In Home Assistant, give the screen the right to perform actions: Settings, Devices & services, ESPHome, the
   screen's **Configure**, then **Allow the device to perform Home Assistant actions**. Tessera turns this on for the
   screens it set up.
2. Add the plugin to a screen in Tessera. The screen builds once.
3. In Layout, place a **Room**, **Purifier** or **Humidifier** tile from the library's Plugins group.
4. For a Room: in the inspector, **Fill from a device** and choose the room's device (it has the room's name). That
   fills the air quality, the room's fan, humidifier and mist level, and its sensors. Room Climate 0.5.0 or newer
   (four levels); its 0.6.3 adds the **Mist level** that Manual's humidity keys set.
5. For a Purifier or a Humidifier: choose its fan or humidifier entity, then **Fill from a device** with the same
   device for its PM2.5, air quality and filter, or its tank, temperature and mist level.

## Good to know

- The tiles read Home Assistant's entities through the Tessera app and change them with Home Assistant's own actions
  (`fan.turn_on`, `fan.set_preset_mode`, `fan.set_percentage`, `humidifier.set_mode`, `humidifier.set_humidity`,
  `number.set_value` for a room's mist level, and so on). Nothing leaves your home.
- On and off and a humidifier's mode show at once. A preset, a speed and a target show at once too, and go back when
  Home Assistant does not take them within a few seconds.
- A purifier's AQI may be its level 1 to 4 (the Levoit units) or an index of 0 to 500. Without an AQI sensor the word
  comes from PM2.5: very good below 12, good below 35, moderate below 55, poor above.
