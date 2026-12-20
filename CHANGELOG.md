# Changelog

## 0.5.0 - 2026-12-20
- The Room card has a block for the purifiers and a block for the humidifiers. Each block shows the line of the Room
  tile, then the disc with the keys.
- Each block shows the devices of its kind under the keys. Each device has a power key, its name and what it does, for
  example "Auto · speed 1 · filter 64 %".
  - A warning shows in orange or red: "Replace filter (8 %)", "Offline", "Tank missing" and "Water empty".
  - A tap on the power key turns that device on or off.
  - When the block has no room for all devices, it shows the first devices and a row "+3 more". On a small screen,
    the block shows only the row "4 devices". A tap on this row shows all devices of that kind. Back returns to the
    room.
- A tall card shows the room's sensors above the blocks: each sensor type with its value, how many sensors it combines
  and their minimum and maximum. When some sensors have no room, a tap on the head of the sensors shows all
  of them. When no sensor has room, the card shows only the head of the sensors, if it has room for it.
- The Room tile has new options for the room's temperature, PM1, PM10, VOC, CO2, windows and presence. "Fill from a
  device" fills them.
- The warning for a humidifier with an empty tank is "Water empty".
- The devices on the card need Room Climate 0.6.6 or newer. With an older version, the card shows no devices.

## 0.4.0 - 2026-12-19
- The air quality line of the Room tile and the Room card shows PM2.5 and a bar of four segments. The segments are
  green, yellow, orange and red. The air quality word and its dot are removed.
- The Room tile and the Room card show warnings. A pill adjacent to the row's label tells what is wrong, and a badge
  shows on the row's disc.
  - Purifiers: "1 of 2 offline", "Offline" and "Replace filter".
  - Humidifiers: "Offline", "Tank missing" and "Tank empty".
- Orange means that some devices have a problem. Red means that no device of the row can run.
- When all devices of a row are offline, the row is grey and its keys do not operate.
- When no device of a row can run, the row does not show a pale level.
- A row that is off shows its lit key in grey.
- On one cell, the Room tile shows a disc for the purifiers and a disc for the humidifiers. Each disc has its mode and
  its speed adjacent to it. A tap on a disc turns these devices on or off.
- The warnings need Room Climate 0.6.5 or newer. With an older version, the tile shows no warnings.

## 0.3.0 - 2026-12-19
- The Room tile has no Temperature option and no Heating option.
- Each row of the Room tile and the Room card is one set of keys. The Manual and Auto keys are removed.
- The Auto bar comes first: the Auto modes of the purifiers, or the target of the humidifiers. A key in the Auto bar
  sets Auto.
- The levels 1 to 4 come next. A level key sets Manual at that level.
- A line above each row shows the air quality and PM2.5, or the humidity. The tile does not show the room's name line,
  and the card does not show pills.
- When the devices of a row are off, the row is faded.

## 0.2.0 - 2026-12-14
- The Room tile grows to 4 x 4, and from two cells it is a row each for the room's purifiers and humidifiers: the disc
  turns them on and off, then Manual / Auto and the keys (levels 1 to 4, Quiet / Normal / Fast, the target). In Auto
  the level they run at shows under Manual / Auto. The room's name and the values you picked stand on the top line.
- Auto goes back to the preset the room was last in (Normal the first time).
- The Room card has the same rows, a block each, with the temperature, humidity and PM2.5 as pills on top. It no
  longer shows the lowest and highest of the room's sensors.

## 0.1.0 - 2026-12-13
- First version: three tiles. Room shows a Room Climate room's air quality in its own words, with temperature,
  humidity, PM2.5 and how its purifiers and humidifiers run. Purifier shows a purifier's PM2.5, air quality, mode,
  speed and filter. Humidifier shows a humidifier's humidity, target, mode and tank.
- They look like Tessera's own tiles: an icon disc with the name and the state, values in the cells beside or under
  it, and the modes as keys on a tile of two rows or more. A tap on a device's disc turns it on and off.
- A tap on the tile opens a card laid out as Room Climate's room card: the name with the air quality as a pill, the
  values as tiles with tinted icons and the room's lowest and highest, a block per control with its level as a bar,
  power, the modes and levels as bars of keys, and the target.
- For Room Climate 0.5.0: air quality 0 to 3 in four words, levels 1 to 4. Manual's level for a room's air (its fan's
  speed) and humidity (its Mist level, Room Climate 0.6.3).
