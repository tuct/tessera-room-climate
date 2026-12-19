# Changelog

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
