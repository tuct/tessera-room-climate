# Room Climate

A room's air and humidity on your wall: its air quality in the words of its source, its temperature, humidity and
PM2.5, and how its purifiers and humidifiers run. A purifier and a humidifier get a tile of their own too. A tap opens
a card with keys: on and off, the modes, the speed or the target.

Made for [Room Climate](https://github.com/tuct/room-climate-ha), the Home Assistant integration that runs a room's
purifiers and humidifiers together. The Purifier and Humidifier tiles also work with any purifier (a `fan` entity) and
any humidifier (a `humidifier` entity), without Room Climate.

## The tiles

They look like Tessera's own tiles: the icon in its disc at the left, the name and the state beside it. On a tile of
one row the values fill the cells beside it. On a taller tile they stand under the head, and the modes and levels are
bars of keys at the bottom, as Tessera's mode bar. A level is a bar of four segments. A tap on the tile opens its card,
laid out as Room Climate's room card: the name with the air quality as a pill, the values as tiles with their tinted
icons, then a block of keys per control with its level as a bar and a power key.

- **Room**: a Room Climate room. The state says its air quality with its dot, in the words of the room's AQI source:
  the calculated AQI's four or the AQI index's four, never a number. The values are the temperature, the humidity,
  PM2.5, the air's level, the humidity's target (Auto) or level (Manual) and the heating. The keys are the air's modes
  (Manual, Quiet, Normal, Fast), and in Manual its levels 1 to 4. On the card the values show the lowest and highest
  of the room's sensors. The air's block has its modes and Manual's level, the humidity's its modes and Auto's target in
  steps of 5 % or Manual's level (with the room's **Mist level**, Room Climate 0.6.3).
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
