#include "room_climate.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <strings.h>
#include "esphome/core/hal.h"

// Room Climate on a Tessera screen: a room, a purifier and a humidifier as tiles, each with a card of keys.
//
// Every tile type has a model: what the app sent, read into plain fields (read), said as a tile (tile) and as a card
// (card), and what a key on the card does (act). One Face draws every tile and one Panel every card, so the three look
// alike and lay out the same way on every size, from one cell of a 3 x 3 screen to the whole page.

namespace esphome::room_climate {

using tessera::CardColor;
using tessera::Font;
using tessera::Tone;
using tessera::Wish;
namespace ui = tessera::ui;

// ---------------------------------------------------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------------------------------------------------

static const uint32_t ICON_POWER = 0xF0425, ICON_MINUS = 0xF0374, ICON_PLUS = 0xF0415;

static int lh(Font f) { return ui::line_height(f); }

static void show(lv_obj_t *o, bool on) {
  if (!o || on == !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void box(lv_obj_t *o, int x, int y, int w, int h) {
  if (!o) return;
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, std::max(1, w), std::max(1, h));
}
static void fill(lv_obj_t *o, lv_color_t c) {
  if (o && !lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}
static void ink(lv_obj_t *l, lv_color_t c) {
  if (l && !lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), c)) lv_obj_set_style_text_color(l, c, 0);
}
static void opaque(lv_obj_t *o, bool on) {
  const lv_opa_t want = on ? LV_OPA_COVER : LV_OPA_TRANSP;
  if (o && lv_obj_get_style_bg_opa(o, LV_PART_MAIN) != want) lv_obj_set_style_bg_opa(o, want, 0);
}
static lv_obj_t *round_block(lv_obj_t *parent, theme::Role role) {
  lv_obj_t *b = ui::block(parent, role);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  return b;
}
// A label that ends in dots where it does not fit, for a word that has to stay put (a pill, a range).
static lv_obj_t *dotted(lv_obj_t *parent, Font font, theme::Role role) {
  lv_obj_t *l = ui::label(parent, font, role);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  return l;
}
// How far a small label goes down beside a large one to stand on its baseline.
static int drop(Font large, Font small) {
  const lv_font_t *a = ui::font(large), *b = ui::font(small);
  return a && b ? (a->line_height - a->base_line) - (b->line_height - b->base_line) : 0;
}

template <size_t N> static void copy(char (&to)[N], const char *from) { snprintf(to, N, "%s", from ? from : ""); }
template <size_t N> static void copy(char (&to)[N], const std::string &from) { copy(to, from.c_str()); }

// A state or an attribute as a number: "21.4" or 21.4; NAN for "unavailable", "unknown" and nothing.
static float number(JsonVariantConst v) {
  if (v.isNull()) return NAN;
  if (v.is<float>()) return v.as<float>();
  const char *s = v.as<const char *>();
  if (!s || !*s) return NAN;
  char *end = nullptr;
  const float f = strtof(s, &end);
  return end == s ? NAN : f;
}
static bool usable(JsonObjectConst e) {
  if (e.isNull()) return false;
  const char *s = e["state"] | "";
  return *s && strcmp(s, "unavailable") != 0 && strcmp(s, "unknown") != 0;
}
static std::string fixed(float v, int decimals) {
  char b[16];
  snprintf(b, sizeof(b), "%.*f", decimals, v);
  return b;
}
static bool now_past(uint32_t since, uint32_t ms) { return esphome::millis() - since >= ms; }

// The words between two facts on a line, and the unit of a particle count, in what the screen's fonts have.
static std::string sep() { return ui::covers("\xC2\xB7", Font::BODY) ? "  \xC2\xB7  " : "   "; }
static std::string pm_unit(const char *given) {
  const std::string u = given && *given ? given : "\xC2\xB5g/m\xC2\xB3";
  return ui::covers(u, Font::BODY) ? u : "ug/m3";
}
static void join(std::string &line, const std::string &part) {
  if (part.empty()) return;
  if (!line.empty()) line += sep();
  line += part;
}

// A word Home Assistant gives in English (an air quality, a preset, a mode) in the screen's language; a word this
// plugin does not know stays as Home Assistant has it.
struct WordKey {
  const char *word, *key;
};
static const WordKey WORDS[] = {
    {"Very good", "q_very_good"}, {"Good", "q_good"}, {"Moderate", "q_moderate"},
    {"Unhealthy for sensitive groups", "q_sensitive"}, {"Unhealthy", "q_unhealthy"},
    {"Very unhealthy", "q_unhealthy"}, {"Hazardous", "q_unhealthy"}, {"Poor", "q_poor"},
    {"Manual", "mode_manual"}, {"Quiet", "mode_quiet"}, {"Normal", "mode_normal"}, {"Fast", "mode_fast"},
    {"Auto", "mode_auto"}, {"Sleep", "mode_sleep"}, {"Humidity", "mode_humidity"}, {"Turbo", "mode_turbo"},
    {"Pet", "mode_pet"}, {"Boost", "mode_boost"}, {"Eco", "mode_eco"}, {"Comfort", "mode_comfort"},
    {"Baby", "mode_baby"}, {"Home", "mode_home"}, {"Away", "mode_away"},
};
static std::string say(const tessera::Plugin *p, const char *word) {
  if (!word || !*word) return "";
  for (const WordKey &w : WORDS)
    if (strcasecmp(w.word, word) == 0) {
      const char *t = p->text(w.key);
      if (t && *t) return t;
    }
  return word;
}
static std::string fill(const tessera::Plugin *p, const char *key, const char *name, const std::string &value) {
  return tessera::fill(p->text(key), name, value);
}

// ---------------------------------------------------------------------------------------------------------------------
// Air quality: 0 the best to 3 the worst (Room Climate 0.5.0), in its colours: green, yellow, orange, red
// ---------------------------------------------------------------------------------------------------------------------

// A room's air quality without its word: the calculated AQI's first four words (its worse ones count as Unhealthy).
static const char *const CALCULATED[4] = {"q_good", "q_moderate", "q_sensitive", "q_unhealthy"};
// A purifier's own AQI in four words, never a number.
static const char *const INDEX[4] = {"q_very_good", "q_good", "q_moderate", "q_poor"};
// A room's levels, 1 to 4: what its purifiers or humidifiers run at; the room's fan says 25 % a level.
static const int LEVELS = 4;

// Orange: between the screen's busy colour (an amber on some looks, too close to yellow) and its alert red.
static lv_color_t orange() {
  return lv_color_mix(ui::tone_color(Tone::ALERT, theme::MUTED), ui::tone_color(Tone::BUSY, theme::MUTED), 110);
}
// The dot beside a word, and a segment of the air quality: green, yellow, orange, red.
static lv_color_t level_color(int level) {
  switch (level) {
    case 0: return ui::tone_color(Tone::GOOD, theme::MUTED);
    case 1: return ui::color(theme::MARK_AMBER);
    case 2: return orange();
    default: return ui::tone_color(Tone::ALERT, theme::MUTED);
  }
}
// A purifier's AQI, 0-3: its level 1-4 as the Levoit units give it, or an index of 0-500.
static int index_level(float v) {
  if (!std::isfinite(v)) return -1;
  if (v == floorf(v) && v >= 1 && v <= 4) return static_cast<int>(v) - 1;
  return v <= 50 ? 0 : v <= 100 ? 1 : v <= 150 ? 2 : 3;
}
// PM2.5 in the same four steps, as Room Climate's thresholds: very good below 12, good below 35, moderate below 55.
static int pm25_level(float v) {
  if (!std::isfinite(v)) return -1;
  return v < 12 ? 0 : v < 35 ? 1 : v < 55 ? 2 : 3;
}

// ---------------------------------------------------------------------------------------------------------------------
// What a tile and a card show: the views the models fill in, and the face and panel that draw them
// ---------------------------------------------------------------------------------------------------------------------

static const int MAX_CHIPS = 6, MAX_STATS = 6, MAX_SPEEDS = 10, MAX_VALUES = 3, MAX_BARS = 2;

static const uint32_t ICON_HOME = 0xF02DC, ICON_PURIFIER = 0xF0D44, ICON_HUMIDIFIER = 0xF1099,
                      ICON_HUMIDIFIER_OFF = 0xF1466, ICON_THERMOMETER = 0xF050F, ICON_WATER = 0xF058E,
                      ICON_AIR_FILTER = 0xF0D43;

struct Chip {
  char label[24] = "";
  bool on = false;
  bool soft = false;   // the level a device runs at in a mode that sets it itself: shown, not chosen
};
// The speeds 1 to n as keys: the one it runs at lit in Manual, soft in the other modes (as the Levoit cards).
static int speed_keys(Chip *keys, int n, int at, bool on, bool manual) {
  n = std::min(n, MAX_SPEEDS);
  for (int k = 0; k < n; ++k) {
    copy(keys[k].label, std::to_string(k + 1));
    keys[k].on = on && manual && at == k + 1;
    keys[k].soft = on && !manual && at == k + 1;
  }
  return n;
}

// One value of a tile, as a Room Climate card shows it: the number large, its unit beside it, what it is under it.
// A level (a room's, a speed of a few) is a bar of segments in place of the number.
struct Stat {
  char value[24] = "", unit[16] = "", label[48] = "";
  Tone tone = Tone::NORMAL;   // the value in the screen's alert colour: a filter at its end
  int dot = -1;               // a dot in the colour of this air quality level before the label
  int bar = -1, bar_of = 0;   // a level: bar of bar_of segments lit
};

// How the disc at the head of a tile is painted: as a device that is on or off (Home Assistant's tile).
enum class Disc : uint8_t { NONE, OFF, ON };

// The colours of a disc and its icon: a device on in the screen's pale blue, off in grey.
static void disc_colors(Disc disc, lv_color_t &ground, lv_color_t &glyph) {
  const lv_color_t card = ui::card_color();
  ground = ui::color(theme::TRACK), glyph = ui::color(theme::MUTED);
  if (disc == Disc::ON) {
    ground = ui::color(theme::ACCENT_TINT);
    glyph = ui::color(theme::ACCENT_ICON);
  } else if (disc == Disc::OFF) {
    ground = lv_color_mix(ui::color(theme::OFF), card, 40);
    glyph = lv_color_mix(ui::color(theme::OFF), ui::color(theme::INK), 150);
  }
}

struct TileView {
  char title[48] = "";
  uint32_t icon = 0;
  Disc disc = Disc::NONE;
  char state[72] = "";     // the line under the name
  int state_dot = -1;      // a dot in the colour of this air quality level before it: the room's AQI
  char brief[72] = "";     // that line where the tile has no room for its values (one cell); empty: the state
  char alert[48] = "";     // in the alert colour in place of the state: always, or where the values have no room
  bool alert_always = false;
  Stat stats[MAX_STATS];   // the most important first: the last ones go where the tile has no room
  int n = 0;
  Chip chips[MAX_CHIPS];   // the modes, as keys on a tile of two rows or more
  int chips_n = 0;
  Chip speeds[MAX_SPEEDS]; // the speeds (a purifier's, a humidifier's mist level), as keys under the modes
  int speeds_n = 0;
  bool manual = false;     // in Manual: the speeds go first where only one row of keys fits
  char note[64] = "";      // nothing chosen yet: this sentence alone
  Stat &stat(const std::string &value, const std::string &unit, const std::string &label, Tone tone = Tone::NORMAL,
             int dot = -1) {
    static Stat spare;
    if (value.empty() || n >= MAX_STATS) return spare = Stat();
    Stat &s = stats[n++];
    copy(s.value, value), copy(s.unit, unit), copy(s.label, label);
    s.tone = tone, s.dot = dot;
    return s;
  }
  // A level as a bar: `of` segments, `lit` of them on; its number in words where a tile does not draw bars.
  void level(int lit, int of, const std::string &label) {
    Stat &s = stat(std::to_string(std::max(0, lit)), "/ " + std::to_string(of), label);
    s.bar = std::max(0, lit), s.bar_of = of;
  }
};

// A value tile of a card, as on Room Climate's room card: the type's tinted icon, the value with its unit, what it is,
// and the lowest and highest of the room's sensors.
enum class Tint : uint8_t { TEMPERATURE, HUMIDITY, LEVEL, PLAIN, ALERT };
struct ValueView {
  uint32_t icon = 0;
  Tint tint = Tint::PLAIN;
  int dot = -1;   // Tint::LEVEL: the air quality level of the value
  char value[16] = "", unit[16] = "", label[32] = "", range[48] = "", range_short[24] = "";
};
static lv_color_t tint_color(Tint t, int dot) {
  switch (t) {
    case Tint::TEMPERATURE: return ui::tone_color(Tone::BUSY, theme::MUTED);
    case Tint::HUMIDITY: return ui::color(theme::ACCENT);
    case Tint::LEVEL: return dot >= 0 ? level_color(dot) : ui::color(theme::MUTED);
    case Tint::ALERT: return ui::tone_color(Tone::ALERT, theme::MUTED);
    default: return ui::color(theme::MUTED);
  }
}

struct SectionView {
  bool shown = false;
  char title[24] = "";
  int bar = -1;            // the level it runs at, as a bar of LEVELS segments at the title's right; -1: none
  char note[64] = "";
  bool power = false, on = false;
  Chip chips[MAX_CHIPS];
  int n = 0;
  Chip speeds[MAX_SPEEDS];
  int speeds_n = 0;
  bool stepper = false;
  char value[16] = "";
};
struct CardView {
  uint32_t icon = 0;
  Disc disc = Disc::NONE;
  char hero[48] = "";
  char facts[96] = "";
  char pill[40] = "";    // at the head's right, with its dot: the air quality in its words, an empty tank
  int pill_dot = -1;
  ValueView values[MAX_VALUES];
  int values_n = 0;
  SectionView s[2];
  ValueView &value(uint32_t icon, Tint tint, const std::string &value, const std::string &unit,
                   const std::string &label, int dot = -1) {
    static ValueView spare;
    if (value.empty() || values_n >= MAX_VALUES) return spare = ValueView();
    ValueView &v = values[values_n++];
    v.icon = icon, v.tint = tint, v.dot = dot;
    copy(v.value, value), copy(v.unit, unit), copy(v.label, label);
    return v;
  }
};
enum Control { POWER, CHIP, MINUS, PLUS, SPEED };   // SPEED: index is the speed, 1 to n

// A key of a tile or a card: a block with a word or an icon on it, and where it is, for the tap.
struct Key {
  lv_obj_t *block{}, *label{};
  int x = 0, y = 0, w = 0, h = 0;
  int ox = 0, oy = 0;   // where its parent stands, for the tap: a key in a card's block
  void make(lv_obj_t *parent, Font font, bool round = false) {
    block = round ? round_block(parent, theme::BUTTON) : ui::block(parent, theme::BUTTON);
    ui::takes_taps(block);
    label = ui::label(block, font, theme::INK);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  }
  void place(int x_, int y_, int w_, int h_, Font font) {
    x = x_, y = y_, w = w_, h = h_;
    show(block, true);
    box(block, x, y, w, h);
    ui::set_font(label, font);
    box(label, ui::px(4), (h - lh(font)) / 2, w - 2 * ui::px(4), lh(font));
  }
  void hide() {
    show(block, false);
    w = h = 0;
  }
  bool hit(tessera::Point p) const {
    return w && p.x - ox >= x && p.x - ox < x + w && p.y - oy >= y && p.y - oy < y + h;
  }
  void paint(bool on, theme::Role off_fill = theme::BUTTON) {
    opaque(block, true);
    fill(block, ui::color(on ? theme::ACCENT : off_fill));
    ui::set_color(label, on ? theme::ON_ACCENT : theme::INK);
  }
  // A segment of a bar of modes or speeds, as Tessera's mode bar: the chosen one filled in the accent, the level a
  // device runs at by itself in its pale tint, the others the bar's own grey.
  void paint(const Chip &c) {
    opaque(block, c.on || c.soft);
    if (c.on || c.soft) fill(block, ui::color(c.on ? theme::ACCENT : theme::ACCENT_TINT));
    ui::set_color(label, c.on ? theme::ON_ACCENT : theme::INK);
  }
};

// A bar of keys, as Tessera's mode bar: one grey track, a segment per key inside its inset, in `rows` rows of
// `per_row`. (x, y, w) is the track; a row is `kh` high. Returns the track's height.
static int seg_inset() { return std::max(2, ui::px(3)); }
static int seg_height(int rows, int kh) { return rows * (kh - seg_inset()) + seg_inset(); }
static int seg_width(int w, int per_row) {
  const int in = seg_inset();
  return (w - 2 * in - (per_row - 1) * in) / std::max(1, per_row);
}
// The font the words of `n` keys fit in, in segments `sw` wide; false where none does.
static bool seg_font(const Chip *chips, int n, int sw, Font &font) {
  const int pad = 2 * ui::px(5);
  for (Font f : {Font::BODY_LARGE, Font::BODY}) {
    bool fits = true;
    for (int k = 0; k < n && fits; ++k) fits = ui::text_width(chips[k].label, f) + pad <= sw;
    if (fits) return font = f, true;
  }
  return false;
}
// The keys are the track's own parts: (x, y) is the track in its parent, which stands at (ox, oy) for the tap.
static int segments(lv_obj_t *track, Key *keys, const Chip *chips, int n, int per_row, int x, int y, int w, int kh,
                    Font font, int ox = 0, int oy = 0) {
  const int in = seg_inset(), rows = (n + per_row - 1) / per_row, sw = seg_width(w, per_row), sh = kh - 2 * in;
  const int th = seg_height(rows, kh);
  show(track, true);
  box(track, x, y, w, th);
  fill(track, ui::color(theme::TRACK));   // in the theme of now: a tile outlives a change of it
  for (int k = 0; k < n; ++k) {
    keys[k].ox = ox + x, keys[k].oy = oy + y;
    keys[k].place(in + (k % per_row) * (sw + in), in + (k / per_row) * (sh + in), sw, sh, font);
    ui::set_text(keys[k].label, chips[k].label);
    keys[k].paint(chips[k]);
  }
  return th;
}

// A level as a bar of short segments, lit in the accent from the left, as Room Climate's cards show a room's level.
struct Bar {
  lv_obj_t *seg[LEVELS]{};
  void make(lv_obj_t *parent) {
    for (auto &s : seg) {
      s = ui::block(parent, theme::TRACK);
      lv_obj_set_style_radius(s, std::max(1, ui::px(2)), 0);
    }
  }
  static int seg_w() { return ui::px(ui::large() ? 9 : 7); }
  static int seg_h() { return std::max(3, ui::px(ui::large() ? 5 : 4)); }
  static int gap() { return std::max(2, ui::px(2)); }
  static int width(int of, int sw = seg_w()) { return of * sw + (of - 1) * gap(); }
  void hide() {
    for (auto *s : seg) show(s, false);
  }
  // `lit` of `of` segments `sw` x `sh` from (x, y), the bar's middle at y + h / 2.
  void place(int x, int y, int h, int lit, int of, int sw = seg_w(), int sh = seg_h()) {
    of = std::clamp(of, 1, LEVELS);
    for (int k = 0; k < LEVELS; ++k) {
      show(seg[k], k < of);
      if (k >= of) continue;
      box(seg[k], x + k * (sw + gap()), y + (h - sh) / 2, sw, sh);
      fill(seg[k], k < lit ? ui::color(theme::ACCENT) : lv_color_mix(ui::color(theme::INK), ui::color(theme::TRACK), 40));
    }
  }
  // An air quality 0-3 as four segments, each lit in its own colour (green, yellow, orange, red) up to `quality`.
  static int aq_w() { return ui::px(ui::large() ? 16 : 12); }
  static int aq_h() { return std::max(4, ui::px(ui::large() ? 6 : 5)); }
  static int aq_width() { return width(LEVELS, aq_w()); }
  void place_aq(int x, int y, int h, int quality) {
    const int sw = aq_w(), sh = aq_h();
    for (int k = 0; k < LEVELS; ++k) {
      show(seg[k], true);
      box(seg[k], x + k * (sw + gap()), y + (h - sh) / 2, sw, sh);
      fill(seg[k], k <= quality ? level_color(k) : lv_color_mix(ui::color(theme::INK), ui::color(theme::TRACK), 40));
    }
  }
};

// What is wrong with a kind of device, as a room shows it: nothing; orange for some of them or a thing to do soon (some
// offline, a filter to replace); red where none of them can run (all offline, no tank, no water).
enum class Alarm : uint8_t { NONE, SOME, ALL };
static lv_color_t alarm_color(Alarm a) {
  return a == Alarm::ALL ? ui::tone_color(Tone::ALERT, theme::MUTED) : orange();
}

// A "!" in a small circle in the colour of an alarm: on a disc's corner (its badge), and in a warning's pill.
struct Bang {
  lv_obj_t *dot{}, *mark{};
  void make(lv_obj_t *parent) {
    dot = round_block(parent, theme::TRACK);
    mark = ui::label(dot, Font::BODY, theme::ON_ACCENT);
    lv_obj_set_style_text_align(mark, LV_TEXT_ALIGN_CENTER, 0);
    ui::set_text(mark, "!");
  }
  void hide() { show(dot, false); }
  // `d` across at (x, y); `ring` a border in the card's colour, for a badge over a disc.
  void place(int x, int y, int d, Alarm a, bool ring) {
    show(dot, a != Alarm::NONE);
    if (a == Alarm::NONE) return;
    box(dot, x, y, d, d);
    fill(dot, alarm_color(a));
    lv_obj_set_style_border_width(dot, ring ? std::max(1, ui::px(2)) : 0, 0);
    if (ring) lv_obj_set_style_border_color(dot, ui::card_color(), 0);
    // Black on a light ground (orange), white on a dark one (red): readable on both.
    ink(mark, lv_color_luminance(alarm_color(a)) > 150 ? lv_color_black() : lv_color_white());
    box(mark, 0, (d - lh(Font::BODY)) / 2 - (ring ? std::max(1, ui::px(2)) : 0), d - (ring ? 2 * std::max(1, ui::px(2)) : 0),
        lh(Font::BODY));
  }
};
// A disc's icon: a label as large as the disc, the glyph in its middle, so a badge can stand in its corner as its own
// child (a part inside its parent is not over another one).
static void disc_icon(lv_obj_t *icon, int d, uint32_t glyph) {
  const Font f = lh(Font::ICON) <= d - ui::px(10) ? Font::ICON : Font::ICON_SMALL;
  ui::set_font(icon, f);
  box(icon, 0, 0, d, d);
  lv_obj_set_style_pad_top(icon, std::max(0, (d - lh(f)) / 2), 0);
  ui::set_text(icon, ui::icon(glyph));
}
// The badge in the top right corner of a disc `d` across, made in its icon.
static int badge_d(int d) {
  const int lo = std::max(12, ui::px(14)), hi = std::max(lo, lh(Font::BODY) + ui::px(2));
  return std::min(std::clamp(d * 2 / 5, lo, hi), d / 2);
}
static void badge(Bang &b, int d, Alarm a) {
  const int bd = badge_d(d);
  b.place(d - bd, 0, bd, a, true);
}

// One face for every tile, in the shape of Tessera's own: the icon in its disc at the left, the name and the state
// beside it. A tile of one row keeps that head in its first cell and puts its values in the cells beside it; a taller
// tile has the head at the top, its values under it and its modes as bars of keys at the bottom. A tap on the disc of
// a device turns it on and off, as on Home Assistant's tile.
class Face {
 public:
  void build(lv_obj_t *parent, const tessera::TileContext &c, bool toggles) {
    w_ = c.width, h_ = c.height;
    cols_ = std::max(1, static_cast<int>(c.columns));
    rows_ = c.full ? std::max(3, static_cast<int>(c.rows)) : std::max(1, static_cast<int>(c.rows));
    toggles_ = toggles;
    g_ = ui::px(ui::large() ? 10 : 6);
    disc_ = round_block(parent, theme::TRACK);
    if (toggles_) ui::takes_taps(disc_);
    icon_ = ui::label(disc_, Font::ICON, theme::MUTED);
    lv_obj_set_style_text_align(icon_, LV_TEXT_ALIGN_CENTER, 0);
    name_ = ui::label(parent, Font::TITLE, theme::INK);
    sdot_ = round_block(parent, theme::TRACK);
    state_ = ui::label(parent, Font::BODY, theme::MUTED);
    ui::marquee(name_);
    ui::marquee(state_);
    for (int i = 0; i < MAX_STATS; ++i) {
      value_[i] = ui::label(parent, Font::VALUE, theme::INK);
      unit_[i] = ui::label(parent, Font::BODY, theme::MUTED);
      label_[i] = ui::label(parent, Font::BODY, theme::MUTED);
      dot_[i] = round_block(parent, theme::TRACK);
    }
    for (auto &b : bar_) b.make(parent);
    // The tracks first, so the keys stand on them.
    for (auto &t : track_) t = ui::block(parent, theme::TRACK);
    for (auto &k : chip_) k.make(track_[0], Font::BODY_LARGE);
    for (auto &k : speed_) k.make(track_[1], Font::BODY_LARGE);
    note_ = ui::text(parent, Font::BODY, theme::MUTED);
    lv_obj_set_style_text_align(note_, LV_TEXT_ALIGN_CENTER, 0);
  }

  bool on_disc(tessera::Point p) const {
    // The disc and a little around it: a finger is larger than the glyph.
    const int m = g_;
    return toggles_ && !lv_obj_has_flag(disc_, LV_OBJ_FLAG_HIDDEN) && p.x >= dx_ - m && p.x < dx_ + d_ + m &&
           p.y >= dy_ - m && p.y < dy_ + d_ + m;
  }
  int chip_at(tessera::Point p) const {
    for (int k = 0; k < MAX_CHIPS; ++k)
      if (chip_[k].hit(p)) return k;
    return -1;
  }
  // The speed under the finger, 1 to n; 0 for none.
  int speed_at(tessera::Point p) const {
    for (int k = 0; k < MAX_SPEEDS; ++k)
      if (speed_[k].hit(p)) return k + 1;
    return 0;
  }

  // Nothing of it shows: the tile draws with another face (a room's rows).
  void hide() {
    for (lv_obj_t *o : {disc_, name_, sdot_, state_, note_}) show(o, false);
    for (int i = 0; i < MAX_STATS; ++i) hide_stat(i);
    for (auto &b : bar_) b.hide();
    for (auto *t : track_) show(t, false);
    for (auto &k : chip_) k.hide();
    for (auto &k : speed_) k.hide();
  }

  void paint(const TileView &v) {
    ui::set_card_color(CardColor::NONE);
    const bool noted = v.note[0] != 0;
    show(note_, noted);
    for (lv_obj_t *o : {disc_, name_, state_}) show(o, !noted);
    show(sdot_, false);
    for (int i = 0; i < MAX_STATS; ++i) hide_stat(i);
    for (auto &b : bar_) b.hide();
    for (auto *t : track_) show(t, false);
    for (auto &k : chip_) k.hide();
    for (auto &k : speed_) k.hide();
    if (noted) {
      box(note_, 0, std::max(0, (h_ - 2 * lh(Font::BODY)) / 2), w_, 2 * lh(Font::BODY));
      ui::set_text(note_, v.note);
      ui::set_color(note_, theme::MUTED);
      return;
    }

    // The head: in the first cell of a tile of one row, across the top of a taller one.
    const bool one_row = rows_ == 1;
    const int lines = lh(Font::TITLE) + ui::px(2) + lh(Font::BODY);
    const int cell_w = w_ / cols_, cell_h = h_ / rows_;
    d_ = std::max(lines, lh(Font::ICON) + 2 * ui::px(ui::large() ? 14 : 10));
    d_ = std::min({d_, one_row ? h_ : cell_h - g_, cell_w * 2 / 5});
    const int head_w = one_row && cols_ > 1 ? cell_w - g_ : w_;
    const int head_h = one_row ? h_ : std::max(d_, lines);
    dx_ = 0, dy_ = (head_h - d_) / 2;

    // What is under the head (or beside it): the modes at the bottom, the values in what is left.
    int ax = 0, ay = head_h + g_, aw = w_, ah = h_ - head_h - g_;
    if (one_row) ax = cols_ > 1 ? cell_w + g_ : w_, ay = 0, aw = w_ - ax, ah = h_;
    if (!one_row && (v.chips_n || v.speeds_n)) {
      // Bars of keys at the bottom where the tile has room for them and for one row of values above them: the speeds
      // under the modes. Where one fits, the speeds in Manual and the modes in the others. A tile with no room for a
      // bar keeps its values; its card has the keys.
      const int kh = std::max(ui::mm(6), lh(Font::BODY_LARGE) + ui::px(14));
      int rows = std::max(0, (ah - lh(Font::HEADLINE) - lh(Font::BODY)) / (kh + g_));
      bool speeds = v.speeds_n > 0, modes = v.chips_n > 0;
      if (rows < 2 && speeds && modes) (v.manual ? modes : speeds) = false;
      int y = h_;
      if (rows > 0 && speeds && keys(v.speeds, v.speeds_n, speed_, track_[1], 0, y - kh, w_, kh))
        y -= kh + g_, ah -= kh + g_, --rows;
      if (rows > 0 && modes && keys(v.chips, v.chips_n, chip_, track_[0], 0, y - kh, w_, kh)) ah -= kh + g_;
    }
    const int shown = aw > 0 && ah > 0 ? stats(v, ax, ay, aw, ah) : 0;

    // The disc and its icon.
    d_ = std::max(d_, 1);
    box(disc_, dx_, dy_, d_, d_);
    lv_color_t ground, glyph;
    disc_colors(v.disc, ground, glyph);
    fill(disc_, ground);
    ink(icon_, glyph);
    const Font icon_font = lh(Font::ICON) <= d_ - ui::px(6) && ui::covers(ui::icon(v.icon), Font::ICON) ? Font::ICON
                                                                                                        : Font::ICON_SMALL;
    ui::set_font(icon_, icon_font);
    box(icon_, 0, (d_ - lh(icon_font)) / 2, d_, lh(icon_font));
    ui::set_text(icon_, ui::icon(v.icon));

    // The name and the state beside it, the two lines in the middle of the head; the room's AQI with its dot.
    const bool alert = v.alert[0] && (v.alert_always || shown == 0);
    const char *state = alert ? v.alert : shown == 0 && v.brief[0] ? v.brief : v.state;
    const int tx = d_ + ui::px(ui::large() ? 10 : 12), tw = std::max(1, head_w - tx);
    const int block = *state ? lines : lh(Font::TITLE);
    const int ty = std::max(0, (head_h - block) / 2);
    box(name_, tx, ty, tw, lh(Font::TITLE));
    ui::set_text(name_, v.title);
    ui::set_color(name_, theme::INK);
    show(state_, *state != 0);
    const int sy = ty + lh(Font::TITLE) + ui::px(2), lb = lh(Font::BODY);
    int sx = tx;
    if (!alert && *state && v.state_dot >= 0) {
      const int d = std::max(6, lb * 2 / 5);
      show(sdot_, true);
      box(sdot_, tx, sy + (lb - d) / 2, d, d);
      fill(sdot_, level_color(v.state_dot));
      sx += d + g_ / 2 + 1;
    }
    box(state_, sx, sy, std::max(1, tw - (sx - tx)), lb);
    ui::set_text(state_, state);
    if (alert) ui::set_tone(state_, Tone::ALERT, theme::MUTED);
    else ui::set_color(state_, theme::MUTED);
  }

 private:
  void hide_stat(int i) {
    for (lv_obj_t *o : {value_[i], unit_[i], label_[i], dot_[i]}) show(o, false);
  }

  // One bar of keys (the modes, the speeds) in (x, y, w, h); false where their words do not fit.
  bool keys(const Chip *chips, int n, Key *keys, lv_obj_t *track, int x, int y, int w, int h) {
    Font font;
    if (!seg_font(chips, n, seg_width(w, n), font)) return false;
    segments(track, keys, chips, n, n, x, y, w, h, font);
    return true;
  }

  // How wide a value stands in face `f`: its number and unit, or its bar.
  // A level's bar in face `f`: segments as wide as a third of its line, as high as an eighth.
  static int bar_w(Font f) { return std::max(Bar::seg_w(), lh(f) / 3); }
  static int bar_h(Font f) { return std::max(Bar::seg_h(), lh(f) / 8); }
  static int value_w(const Stat &s, Font f) {
    if (s.bar >= 0) return Bar::width(s.bar_of, bar_w(f));
    const int uw = s.unit[0] ? ui::text_width(s.unit, Font::BODY) + ui::px(3) : 0;
    return ui::text_width(s.value, f) + uw;
  }

  // The values in a grid in (x, y, w, h): as many columns as their room takes, as many as fit, in the largest font
  // they all fit in. A level is a bar, the first MAX_BARS of them. Returns how many it showed.
  int stats(const TileView &v, int x, int y, int w, int h) {
    const int lb = lh(Font::BODY), apart = g_ * 2;
    if (!v.n || h < lh(Font::TITLE) + lb) return 0;
    // Which values are bars: the levels, while there are bars for them.
    bool barred[MAX_STATS] = {};
    for (int i = 0, b = 0; i < v.n; ++i)
      if (v.stats[i].bar >= 0 && v.stats[i].bar_of <= LEVELS && b < MAX_BARS) barred[i] = true, ++b;
    auto as_shown = [&](int i) {
      Stat s = v.stats[i];
      if (!barred[i]) s.bar = -1;
      return s;
    };
    // As many columns as fit, each as wide as the widest of the values that show in the smallest face, or its label:
    // the first ones; the last ones go.
    static const Font FONTS[] = {Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::TITLE};
    auto rows_fit = [&](Font f) { return std::max(0, (h + g_) / (lh(f) + lb + g_)); };
    int cols = 1, count = 0;
    for (int c = v.n; c >= 1; --c) {
      const int k = std::min(v.n, c * rows_fit(Font::TITLE));
      int need = 1;
      for (int i = 0; i < k; ++i) {
        const Stat s = as_shown(i);
        const int dw = s.dot >= 0 ? std::max(6, lb * 2 / 5) + g_ / 2 + 1 : 0;
        need = std::max({need, value_w(s, Font::TITLE), dw + ui::text_width(s.label, Font::BODY)});
      }
      if (c == 1 || c * need + (c - 1) * apart <= w) {
        cols = c, count = k;
        break;
      }
    }
    const int col_w = (w - (cols - 1) * apart) / cols;
    if (!count) return 0;
    const int rows = (count + cols - 1) / cols;
    Font face = Font::TITLE;
    for (Font f : FONTS) {
      if (rows_fit(f) < rows) continue;
      bool fits = true;
      for (int i = 0; i < count && fits; ++i) {
        const Stat s = as_shown(i);
        fits = (s.bar >= 0 || f != Font::DIGITS || ui::covers(s.value, f)) && value_w(s, f) <= col_w;
      }
      if (fits) {
        face = f;
        break;
      }
    }
    const int row_h = lh(face) + lb, block = rows * row_h + (rows - 1) * g_;
    const int top = y + std::max(0, (h - block) / 2);
    for (int i = 0, b = 0; i < count; ++i) {
      const Stat s = as_shown(i);
      const int sx = x + (i % cols) * (col_w + apart), sy = top + (i / cols) * (row_h + g_);
      if (s.bar >= 0) {
        // The bar on the number's line, in the middle of where its digits stand.
        bar_[b++].place(sx, sy + lh(face) * 11 / 20 - lh(face) / 4, lh(face) / 2, s.bar, s.bar_of, bar_w(face),
                        bar_h(face));
      } else {
        const int vw = std::min(col_w, ui::text_width(s.value, face) + 2);
        show(value_[i], true);
        ui::set_font(value_[i], face);
        box(value_[i], sx, sy, vw, lh(face));
        ui::set_text(value_[i], s.value);
        if (s.tone == Tone::NORMAL) ui::set_color(value_[i], theme::INK);
        else ui::set_tone(value_[i], s.tone, theme::INK);
        show(unit_[i], s.unit[0] != 0);
        if (s.unit[0]) {
          box(unit_[i], sx + vw + ui::px(3), sy + drop(face, Font::BODY), std::max(1, col_w - vw - ui::px(3)), lb);
          ui::set_text(unit_[i], s.unit);
          ui::set_color(unit_[i], theme::MUTED);
        }
      }
      int lx = sx;
      show(dot_[i], s.dot >= 0);
      if (s.dot >= 0) {
        const int d = std::max(6, lb * 2 / 5);
        box(dot_[i], lx, sy + lh(face) + (lb - d) / 2, d, d);
        fill(dot_[i], level_color(s.dot));
        lx += d + g_ / 2 + 1;
      }
      show(label_[i], true);
      box(label_[i], lx, sy + lh(face), col_w - (lx - sx), lb);
      ui::set_text(label_[i], s.label);
      ui::set_color(label_[i], theme::MUTED);
    }
    return count;
  }

  int w_ = 0, h_ = 0, cols_ = 1, rows_ = 1, g_ = 0, d_ = 0, dx_ = 0, dy_ = 0;
  bool toggles_ = false;
  lv_obj_t *disc_{}, *icon_{}, *name_{}, *sdot_{}, *state_{}, *note_{};
  lv_obj_t *value_[MAX_STATS]{}, *unit_[MAX_STATS]{}, *label_[MAX_STATS]{}, *dot_[MAX_STATS]{};
  lv_obj_t *track_[2]{};
  Bar bar_[MAX_BARS];
  Key chip_[MAX_CHIPS], speed_[MAX_SPEEDS];
};

struct SectionParts {
  lv_obj_t *ground{}, *title{}, *note{}, *value{}, *modes{}, *levels{};
  Bar bar;
  Key power, chips[MAX_CHIPS], speeds[MAX_SPEEDS], minus, plus;
};
struct ValueParts {
  lv_obj_t *ground{}, *disc{}, *icon{}, *value{}, *unit{}, *label{}, *range{};
};

// One panel for every card, in white blocks on the page as Room Climate's room card and Tessera's own cards: on top
// the disc with the name and a line of facts beside it, and the air quality (or an empty tank) as a pill at the right;
// then the values as tiles, each with its tinted icon, what it is and the room's lowest and highest; then one or two
// blocks of keys, each with its title, the level it runs at as a bar and a power key at its right, a line of what goes
// on, the modes and the levels as bars of keys, and a stepper for a target. Side by side on a wide card, one under the
// other on a narrow one. Where the card is too low for all of it (a CYD), the keys get lower, the values lose their
// lines, the lines of what goes on go, and last the values.
class Panel {
 public:
  void build(lv_obj_t *parent, int w, int h) {
    w_ = w, h_ = h;
    head_ = ui::block(parent, theme::CARD);
    disc_ = round_block(head_, theme::TRACK);
    icon_ = ui::label(disc_, Font::ICON, theme::MUTED);
    lv_obj_set_style_text_align(icon_, LV_TEXT_ALIGN_CENTER, 0);
    hero_ = ui::label(head_, Font::HEADLINE, theme::INK);
    ui::marquee(hero_);
    facts_ = ui::label(head_, Font::BODY, theme::MUTED);
    ui::marquee(facts_);
    pill_ = round_block(head_, theme::TRACK);
    pill_dot_ = round_block(pill_, theme::TRACK);
    pill_text_ = dotted(pill_, Font::BODY, theme::INK);
    for (auto &v : v_) {
      lv_obj_t *g = v.ground = ui::block(parent, theme::CARD);
      v.disc = ui::block(g, theme::TRACK);
      v.icon = ui::label(v.disc, Font::ICON_SMALL, theme::MUTED);
      lv_obj_set_style_text_align(v.icon, LV_TEXT_ALIGN_CENTER, 0);
      v.value = ui::label(g, Font::VALUE, theme::INK);
      v.unit = ui::label(g, Font::BODY, theme::MUTED);
      v.label = dotted(g, Font::BODY, theme::MUTED);
      v.range = dotted(g, Font::BODY, theme::MUTED);
    }
    for (auto &s : s_) {
      lv_obj_t *g = s.ground = ui::block(parent, theme::CARD);
      s.title = ui::label(g, Font::TITLE, theme::INK);
      s.bar.make(g);
      s.note = ui::label(g, Font::BODY, theme::MUTED);
      ui::marquee(s.note);
      s.value = ui::label(g, Font::VALUE, theme::INK);
      lv_obj_set_style_text_align(s.value, LV_TEXT_ALIGN_CENTER, 0);
      s.power.make(g, Font::ICON_SMALL, true);
      ui::set_text(s.power.label, ui::icon(ICON_POWER));
      // The tracks first, so the keys stand on them.
      s.modes = ui::block(g, theme::TRACK);
      s.levels = ui::block(g, theme::TRACK);
      for (auto &c : s.chips) c.make(s.modes, Font::BODY_LARGE);
      for (auto &c : s.speeds) c.make(s.levels, Font::BODY_LARGE);
      s.minus.make(g, Font::ICON_SMALL);
      s.plus.make(g, Font::ICON_SMALL);
      ui::set_text(s.minus.label, ui::icon(ICON_MINUS));
      ui::set_text(s.plus.label, ui::icon(ICON_PLUS));
    }
  }

  void paint(const CardView &v) {
    int shown = 0;
    for (const auto &s : v.s) shown += s.shown;
    const bool side = shown == 2 && w_ >= ui::px(520);
    const int col = side ? (w_ - g_) / 2 : w_;
    ranged_ = false;
    for (int i = 0; i < v.values_n; ++i) ranged_ = ranged_ || v.values[i].range[0];
    // The roomiest layout that fits: 0 as drawn, 1 lower keys and no lines of what goes on, 2 the values without their
    // range, 3 the values on one line, 4 without the values, 5 without the head (the card's top bar has the name), 6
    // the modes on the title's row in place of the title. The bars of keys take one font, the largest all fit in.
    for (tight_ = 0;; ++tight_) {
      metrics();
      small_ = false;
      int total = head_h(v) + values_h(v), stack = 0, tallest = 0;
      for (const auto &s : v.s)
        if (s.shown) {
          const int sh = section(nullptr, s, 0, 0, col);
          stack += sh + g_, tallest = std::max(tallest, sh + g_);
        }
      total += side ? tallest : stack;   // the gap under the head stands for the one the last section has not
      if (total <= h_ || tight_ == 6) break;
    }

    // The head: the disc, the name and the facts, the pill at the right.
    const int hh = head_h(v), dsz = disc_size();
    show(head_, hh > 0);
    box(head_, 0, 0, w_, hh);
    box(disc_, pad_, (hh - dsz) / 2, dsz, dsz);
    lv_color_t ground, glyph;
    disc_colors(v.disc, ground, glyph);
    fill(disc_, ground);
    ink(icon_, glyph);
    const Font icon_font = lh(Font::ICON) <= dsz - ui::px(6) ? Font::ICON : Font::ICON_SMALL;
    ui::set_font(icon_, icon_font);
    box(icon_, 0, (dsz - lh(icon_font)) / 2, dsz, lh(icon_font));
    ui::set_text(icon_, ui::icon(v.icon));
    const int tx = pad_ + dsz + ui::px(ui::large() ? 12 : 10), hl = lh(Font::HEADLINE), lb = lh(Font::BODY);
    const int ty = (hh - hl - (v.facts[0] ? lb : 0)) / 2;
    int right = w_ - pad_;
    show(pill_, v.pill[0] != 0);
    if (v.pill[0]) {
      const int ph = lb + 2 * ui::px(4), in = ui::px(ui::large() ? 12 : 9), d = v.pill_dot >= 0 ? std::max(6, lb * 2 / 5) : 0;
      const int dg = d ? d + ui::px(6) : 0;
      const int pw = std::min(2 * in + dg + ui::text_width(v.pill, Font::BODY) + 2, (w_ - 2 * pad_) / 2);
      box(pill_, right - pw, (hh - ph) / 2, pw, ph);
      fill(pill_, ui::color(theme::TRACK));
      show(pill_dot_, d > 0);
      if (d) {
        box(pill_dot_, in, (ph - d) / 2, d, d);
        fill(pill_dot_, level_color(v.pill_dot));
      }
      box(pill_text_, in + dg, (ph - lb) / 2, pw - 2 * in - dg, lb);
      ui::set_text(pill_text_, v.pill);
      ui::set_color(pill_text_, theme::INK);
      right -= pw + g_;
    }
    box(hero_, tx, ty, right - tx, hl);
    ui::set_text(hero_, v.hero);
    ui::set_color(hero_, theme::INK);
    show(facts_, v.facts[0] != 0);
    box(facts_, tx, ty + hl, right - tx, lb);
    ui::set_text(facts_, v.facts);
    ui::set_color(facts_, theme::MUTED);

    // The values.
    int y0 = hh ? hh + g_ : 0;
    const int vh = values_h(v) - (values_h(v) ? g_ : 0);
    for (int i = 0; i < MAX_VALUES; ++i) {
      const bool on = vh > 0 && i < v.values_n;
      if (!on) {
        for (lv_obj_t *o : {v_[i].ground}) show(o, false);
        continue;
      }
      const int n = v.values_n, vw = (w_ - (n - 1) * g_) / n;
      value(v_[i], v.values[i], i * (vw + g_), y0, vw, vh);
    }
    if (vh > 0) y0 += vh + g_;

    // The sections.
    int y = y0;
    for (int i = 0; i < 2; ++i) {
      if (!v.s[i].shown) {
        hide(s_[i]);
        continue;
      }
      const int x = side && i == 1 ? col + g_ : 0;
      const int sh = section(&s_[i], v.s[i], x, side ? y0 : y, col);
      if (!side) y += sh + g_;
    }
  }

  bool hit(tessera::Point p, int &section, int &control, int &index) const {
    for (int i = 0; i < 2; ++i) {
      const SectionParts &s = s_[i];
      section = i, index = 0;
      if (s.power.hit(p)) return control = POWER, true;
      if (s.minus.hit(p)) return control = MINUS, true;
      if (s.plus.hit(p)) return control = PLUS, true;
      for (int k = 0; k < MAX_CHIPS; ++k)
        if (s.chips[k].hit(p)) return control = CHIP, index = k, true;
      for (int k = 0; k < MAX_SPEEDS; ++k)
        if (s.speeds[k].hit(p)) return control = SPEED, index = k + 1, true;
    }
    return false;
  }
  // Fast taps on - and + all count.
  bool repeats(tessera::Point p) const {
    for (const auto &s : s_)
      if (s.minus.hit(p) || s.plus.hit(p)) return true;
    return false;
  }

 private:
  void metrics() {
    const bool tight = tight_ > 0;
    g_ = ui::px(ui::large() ? (tight ? 6 : 8) : (tight ? 3 : 5));
    pad_ = ui::px(ui::large() ? (tight ? 8 : 12) : (tight ? 5 : 8));
    kh_ = tight ? std::max(lh(Font::BODY_LARGE) + ui::px(10), lh(Font::ICON_SMALL) + ui::px(6))
                : std::max(ui::mm(6), lh(Font::BODY_LARGE) + ui::px(16));
    vlines_ = tight_ <= 1 ? (ranged_ ? 3 : 2) : tight_ == 2 ? 2 : tight_ == 3 ? 1 : 0;
  }
  int disc_size() const {
    return tight_ ? lh(Font::ICON_SMALL) + ui::px(8) : lh(Font::HEADLINE) + lh(Font::BODY);
  }
  int head_h(const CardView &v) const {
    if (tight_ >= 5) return 0;
    return 2 * pad_ + std::max(disc_size(), lh(Font::HEADLINE) + (v.facts[0] ? lh(Font::BODY) : 0));
  }
  // The values' row with the gap under it; 0 where there are none or no room for them.
  int values_h(const CardView &v) const {
    if (!v.values_n || !vlines_) return 0;
    return 2 * pad_ + lh(Font::VALUE) + (vlines_ - 1) * lh(Font::BODY) + g_;
  }

  // One value tile in (x, y, w, h): the tinted icon and the value on the first line, what it is and its range under it.
  void value(ValueParts &p, const ValueView &v, int x, int y, int w, int h) {
    show(p.ground, true);
    box(p.ground, x, y, w, h);
    const int ix = pad_, iw = w - 2 * pad_, lb = lh(Font::BODY);
    // The largest face the value and its unit fit in beside the icon; without the icon where they do not.
    const int dsz = lh(Font::ICON_SMALL) + ui::px(6), uw = v.unit[0] ? ui::text_width(v.unit, Font::BODY) + ui::px(3) : 0;
    Font face = Font::BODY_LARGE;
    bool icon = false;
    for (bool with : {true, false}) {
      bool found = false;
      for (Font f : {Font::VALUE, Font::HEADLINE, Font::TITLE, Font::BODY_LARGE})
        if (lh(f) <= lh(Font::VALUE) && (with ? dsz + g_ : 0) + ui::text_width(v.value, f) + uw <= iw) {
          face = f, found = true;
          break;
        }
      if (found) {
        icon = with;
        break;
      }
    }
    const int line = lh(Font::VALUE), top = pad_;
    show(p.disc, icon);
    int vx = ix;
    if (icon) {
      const lv_color_t c = tint_color(v.tint, v.dot);
      box(p.disc, ix, top + (line - dsz) / 2, dsz, dsz);
      lv_obj_set_style_radius(p.disc, ui::px(ui::large() ? 8 : 6), 0);
      fill(p.disc, lv_color_mix(c, ui::card_color(), 50));
      ink(p.icon, lv_color_mix(c, ui::color(theme::INK), 150));
      box(p.icon, 0, (dsz - lh(Font::ICON_SMALL)) / 2, dsz, lh(Font::ICON_SMALL));
      ui::set_text(p.icon, ui::icon(v.icon));
      vx += dsz + g_;
    }
    const int vw = std::min(iw - (vx - ix), ui::text_width(v.value, face) + 2);
    const int vy = top + (line - lh(face)) / 2;
    ui::set_font(p.value, face);
    box(p.value, vx, vy, vw, lh(face));
    ui::set_text(p.value, v.value);
    if (v.tint == Tint::ALERT) ui::set_tone(p.value, Tone::ALERT, theme::INK);
    else ui::set_color(p.value, theme::INK);
    show(p.unit, v.unit[0] != 0);
    if (v.unit[0]) {
      box(p.unit, vx + vw + ui::px(3), vy + drop(face, Font::BODY), std::max(1, iw - (vx + vw + ui::px(3) - ix)), lb);
      ui::set_text(p.unit, v.unit);
      ui::set_color(p.unit, theme::MUTED);
    }
    show(p.label, vlines_ >= 2);
    if (vlines_ >= 2) {
      box(p.label, ix, top + line, iw, lb);
      ui::set_text(p.label, v.label);
      ui::set_color(p.label, theme::MUTED);
    }
    const char *range = ui::text_width(v.range, Font::BODY) <= iw ? v.range : v.range_short;
    show(p.range, vlines_ >= 3 && *range);
    if (vlines_ >= 3 && *range) {
      box(p.range, ix, top + line + lb, iw, lb);
      ui::set_text(p.range, range);
      ui::set_color(p.range, theme::MUTED);
    }
  }

  static void hide(SectionParts &s) {
    for (lv_obj_t *o : {s.ground, s.title, s.note, s.value, s.modes, s.levels}) show(o, false);
    s.bar.hide();
    s.power.hide(), s.minus.hide(), s.plus.hide();
    for (auto &c : s.chips) c.hide();
    for (auto &c : s.speeds) c.hide();
  }

  // The modes per row of their bar: all in one, or in two where a word does not fit its segment.
  int per_row(const SectionView &v, int w) const {
    const int n = std::min(v.n, MAX_CHIPS);
    Font f;
    return n && !seg_font(v.chips, n, seg_width(w, n), f) ? (n + 1) / 2 : std::max(1, n);
  }

  // Lays one section out in its block from (x, y), `w` wide, and returns the block's height. With no parts it only
  // measures.
  int section(SectionParts *s, const SectionView &v, int x, int y, int w) {
    // The parts stand in the block, from its top left.
    const int bx = x, by = y, ix = pad_, iw = w - 2 * pad_;
    y = pad_;
    const bool note = v.note[0] && tight_ < 1;
    // The title; the level it runs at as a bar and the power key at its right.
    const int row = std::max(kh_, lh(Font::TITLE));
    const int pw = v.power ? kh_ + g_ : 0, bw = v.bar >= 0 ? Bar::width(LEVELS) + g_ : 0;
    const int n = std::min(v.n, MAX_CHIPS);
    // The lowest card: the modes in the title's place, where they fit in one row there.
    const bool merged = tight_ >= 6 && n && per_row(v, iw - pw - bw) == n;
    if (s) {
      show(s->ground, true);
      show(s->title, !merged);
      box(s->title, ix, y + (row - lh(Font::TITLE)) / 2, iw - pw - bw, lh(Font::TITLE));
      ui::set_text(s->title, v.title);
      ui::set_color(s->title, theme::INK);
      if (v.bar >= 0) s->bar.place(ix + iw - pw - bw + g_ / 2, y, row, v.bar, LEVELS);
      else s->bar.hide();
      if (v.power) {
        s->power.place(ix + iw - kh_, y + (row - kh_) / 2, kh_, kh_, Font::ICON_SMALL);
        fill(s->power.block, ui::color(v.on ? theme::KEY_ON : theme::BUTTON));
        ui::set_color(s->power.label, v.on ? theme::KEY_ON_ICON : theme::MUTED);
      } else {
        s->power.hide();
      }
      show(s->note, note);
    }
    if (merged) {
      Font font = Font::BODY;
      if (!seg_font(v.chips, n, seg_width(iw - pw - bw, n), font) || font != Font::BODY_LARGE) small_ = true;
      if (small_) font = Font::BODY;
      if (s) segments(s->modes, s->chips, v.chips, n, n, ix, y + (row - kh_) / 2, iw - pw - bw, kh_, font, bx, by);
    }
    y += row;
    // What goes on.
    if (note) {
      if (s) {
        box(s->note, ix, y, iw, lh(Font::BODY));
        ui::set_text(s->note, v.note);
        ui::set_color(s->note, theme::MUTED);
      }
      y += lh(Font::BODY);
    }
    // The modes, in one bar; a target's stepper at their right, on the same row, where both fit.
    const int step_w = v.stepper ? 2 * kh_ + 2 * g_ + ui::text_width(v.value, Font::TITLE) : 0;
    const bool beside = !merged && v.stepper && n && !v.speeds_n && step_w < iw / 2 && per_row(v, iw - step_w - g_) == n;
    const int mw = beside ? iw - step_w - g_ : iw;
    const int row_y = y + g_;
    if (n && !merged) {
      const int pr = per_row(v, mw);
      y += g_;
      Font font = Font::BODY;
      if (!seg_font(v.chips, n, seg_width(mw, pr), font) || font != Font::BODY_LARGE) small_ = true;
      if (small_) font = Font::BODY;
      if (s) y += segments(s->modes, s->chips, v.chips, n, pr, ix, y, mw, kh_, font, bx, by);
      else y += seg_height((n + pr - 1) / pr, kh_);
    } else if (s && !merged) {
      show(s->modes, false);
    }
    if (s)
      for (int k = n; k < MAX_CHIPS; ++k) s->chips[k].hide();
    // The levels: one bar of keys 1 to n.
    const int sn = std::min(v.speeds_n, MAX_SPEEDS);
    if (sn) {
      y += g_;
      Font font = Font::BODY;
      if (!seg_font(v.speeds, sn, seg_width(iw, sn), font) || font != Font::BODY_LARGE) small_ = true;
      if (small_) font = Font::BODY;
      if (s) y += segments(s->levels, s->speeds, v.speeds, sn, sn, ix, y, iw, kh_, font, bx, by);
      else y += seg_height(1, kh_);
    } else if (s) {
      show(s->levels, false);
    }
    if (s)
      for (int k = sn; k < MAX_SPEEDS; ++k) s->speeds[k].hide();
    // The stepper: - the value +.
    if (v.stepper) {
      const int sx = beside ? ix + iw - step_w : ix, sw = beside ? step_w : iw;
      if (beside) y = row_y;
      else y += g_;
      if (s) {
        show(s->value, true);
        s->minus.place(sx, y, kh_, kh_, Font::ICON_SMALL);
        s->plus.place(sx + sw - kh_, y, kh_, kh_, Font::ICON_SMALL);
        s->minus.paint(false, theme::STEPPER_KEY);
        s->plus.paint(false, theme::STEPPER_KEY);
        Font f = Font::TITLE;
        for (Font c : {Font::DIGITS, Font::VALUE, Font::TITLE})
          if ((c != Font::DIGITS || ui::covers(v.value, c)) && lh(c) <= kh_ + ui::px(8) &&
              ui::text_width(v.value, c) <= sw - 2 * kh_ - 2 * g_) {
            f = c;
            break;
          }
        ui::set_font(s->value, f);
        box(s->value, sx + kh_ + g_, y + (kh_ - lh(f)) / 2, sw - 2 * kh_ - 2 * g_, lh(f));
        ui::set_text(s->value, v.value);
        ui::set_color(s->value, theme::INK);
      }
      y += kh_;
    } else if (s) {
      show(s->value, false);
      s->minus.hide(), s->plus.hide();
    }
    y += pad_;
    if (s) {
      box(s->ground, bx, by, w, y);
      for (Key *k : {&s->power, &s->minus, &s->plus}) k->ox = bx, k->oy = by;
    }
    return y;
  }

  int w_ = 0, h_ = 0, g_ = 0, pad_ = 0, kh_ = 0, tight_ = 0, vlines_ = 0;
  bool ranged_ = false, small_ = false;   // small_: a bar of keys of the card takes the smaller font, so all do
  lv_obj_t *head_{}, *disc_{}, *icon_{}, *hero_{}, *facts_{}, *pill_{}, *pill_dot_{}, *pill_text_{};
  ValueParts v_[MAX_VALUES];
  SectionParts s_[2];
};

// ---------------------------------------------------------------------------------------------------------------------
// A room as rows: its purifiers and its humidifiers, a row each, on the Room tile from two cells and on its card
// ---------------------------------------------------------------------------------------------------------------------

enum RowControl { ROW_POWER, ROW_AUTO, ROW_SPEED, ROW_MINUS, ROW_PLUS };   // ROW_AUTO: an Auto mode, or the target

// What a row is about, on the line over it: "Air quality" with what is wrong beside it, then "PM2.5 87 µg/m³" and the
// air quality as four coloured segments; "Humidity", then "43 %".
struct ReadView {
  char label[24] = "", value[40] = "", pre[16] = "", value2[16] = "", unit2[16] = "";
  int bar = -1;                      // the air quality 0-3 as four segments, -1 for none
  char warn[48] = "";                // what is wrong: "1 of 2 offline", "Tank missing"
  Alarm alarm = Alarm::NONE;
  bool has() const { return value[0] || value2[0] || bar >= 0 || warn[0]; }
};

// One kind of device of a room as one set of keys, with no Manual / Auto switch. Its disc turns the room's control of
// them on and off. Auto's bar, labelled Auto inside it, holds the purifiers' Auto modes or the humidifiers' target: a key
// there picks Auto. The levels 1 to 4 follow: a key there picks Manual. Lit: what was picked; pale: the level Auto runs
// them at.
struct RowView {
  bool shown = false, on = false;
  bool usable = true;          // false where none of them is online: the row greyed, its keys take no tap
  Alarm alarm = Alarm::NONE;   // the badge on its disc
  uint32_t icon = 0;
  char title[32] = "";         // the card's block: what they are
  ReadView read;
  char tag[16] = "";           // "Auto", at the start of Auto's bar
  Chip autos[MAX_CHIPS];
  int autos_n = 0;
  bool stepper = false;        // the target in place of Auto's modes
  Chip target;                 // its value, lit in Auto: "55 %"
  char target_long[32] = "";   // "Target 55 %"
  Chip speeds[LEVELS];
  int speeds_n = 0;
  bool auto_part() const { return autos_n > 0 || stepper; }
};

struct RoomView {
  RowView rows[2];   // the purifiers, the humidifiers
};

// A row that is off: its bars faded, its keys still there (a key turns the room's control on).
static void fade(lv_obj_t *o, bool on) {
  const lv_opa_t want = on ? LV_OPA_COVER : LV_OPA_40;
  if (o && lv_obj_get_style_opa(o, LV_PART_MAIN) != want) lv_obj_set_style_opa(o, want, 0);
}
// A key that stays lit on a row that is off: what was picked, in grey in place of the accent.
static void grey_out(Key &k) { fill(k.block, ui::color(theme::OFF)); }
// The keys of a bar in its track, `w` x `kh`, after `lead` (its tag); (ox, oy) is where the track stands, for the tap.
// On a row that is off (`on` false), the lit key is grey.
static void keys_in(Key *keys, const Chip *chips, int n, int lead, int w, int kh, Font font, int ox, int oy, bool on) {
  const int in = seg_inset(), sh = kh - 2 * in, start = lead ? lead : in;
  const int sw = (w - start - in - (n - 1) * in) / std::max(1, n);
  for (int k = 0; k < n; ++k) {
    keys[k].ox = ox, keys[k].oy = oy;
    keys[k].place(start + k * (sw + in), in, sw, sh, font);
    ui::set_text(keys[k].label, chips[k].label);
    keys[k].paint(chips[k]);
    if (!on && chips[k].on) grey_out(keys[k]);
  }
}

// Where the parts of a row stand: each width 0 for a part it does not show.
struct RowLayout {
  bool shown = false;
  int kh = 0, g = 0;                   // the keys' height, the gap between parts
  Font font = Font::BODY_LARGE;        // the words on the keys
  int dx = 0, dy = 0, d = 0;           // the disc
  int tx = 0, ty = 0, tw = 0;          // the title (the card's)
  int rx = 0, ry = 0, rw = 0;          // the reading's line
  bool apart = true;                   // its label at the left and its values at the right; else together at the right
  int ax = 0, ay = 0, aw = 0;          // Auto's bar
  bool long_value = false;             // the target says "Target 55 %"
  int sx = 0, sy = 0, sw = 0;          // the levels
};

// The parts of a row, made once; the tile's face and the card's panel say where they stand.
class Row {
 public:
  void make(lv_obj_t *parent) {
    disc_ = round_block(parent, theme::TRACK);
    ui::takes_taps(disc_);
    icon_ = ui::label(disc_, Font::ICON, theme::MUTED);
    lv_obj_set_style_text_align(icon_, LV_TEXT_ALIGN_CENTER, 0);
    badge_.make(icon_);
    title_ = dotted(parent, Font::TITLE, theme::INK);
    label_ = ui::label(parent, Font::BODY, theme::MUTED);
    pill_ = round_block(parent, theme::TRACK);
    pill_bang_.make(pill_);
    warn_ = ui::label(pill_, Font::BODY, theme::INK);
    value_ = ui::label(parent, Font::BODY_LARGE, theme::INK);
    pre_ = ui::label(parent, Font::BODY, theme::MUTED);
    value2_ = ui::label(parent, Font::BODY_LARGE, theme::INK);
    unit_ = ui::label(parent, Font::BODY, theme::MUTED);
    aq_.make(parent);
    // The tracks first, so the keys stand on them.
    auto_ = ui::block(parent, theme::TRACK);
    tag_ = ui::label(auto_, Font::BODY, theme::MUTED);
    lv_obj_set_style_text_align(tag_, LV_TEXT_ALIGN_CENTER, 0);
    for (auto &k : auto_key_) k.make(auto_, Font::BODY_LARGE);
    minus_.make(auto_, Font::ICON_SMALL, true);
    plus_.make(auto_, Font::ICON_SMALL, true);
    ui::set_text(minus_.label, ui::icon(ICON_MINUS));
    ui::set_text(plus_.label, ui::icon(ICON_PLUS));
    target_.make(auto_, Font::BODY_LARGE);
    speeds_ = ui::block(parent, theme::TRACK);
    for (auto &k : speed_key_) k.make(speeds_, Font::BODY_LARGE);
  }

  // What the parts of a row need across, their keys `kh` high: Auto's bar (its tag, then its modes, or the target
  // between - and +), the levels, and both side by side.
  static int tag_w(const RowView &v) {
    return v.tag[0] ? ui::text_width(v.tag, Font::BODY) + 2 * ui::px(ui::large() ? 8 : 6) : 0;
  }
  static int key_w(const char *label, Font f) { return ui::text_width(label, f) + 2 * ui::px(5); }
  static int auto_w(const RowView &v, Font f, int kh, bool long_value = false) {
    const int in = seg_inset();
    if (v.stepper) return tag_w(v) + 2 * (kh - 2 * in) + 4 * in + key_w(long_value ? v.target_long : v.target.label, f);
    if (!v.autos_n) return 0;
    int w = 0;
    for (int k = 0; k < v.autos_n; ++k) w = std::max(w, key_w(v.autos[k].label, f));
    return tag_w(v) + v.autos_n * w + (v.autos_n + 1) * in;
  }
  static int speeds_w(const RowView &v, Font f, int kh) {
    if (!v.speeds_n) return 0;
    int w = kh * 3 / 4;
    for (int k = 0; k < v.speeds_n; ++k) w = std::max(w, key_w(v.speeds[k].label, f));
    return v.speeds_n * w + (v.speeds_n + 1) * seg_inset();
  }
  static int keys_w(const RowView &v, Font f, int kh, int g) {
    const int a = auto_w(v, f, kh), s = speeds_w(v, f, kh);
    return a + s + (a && s ? g : 0);
  }

  // Where the row's parent stands in the tile or the card, for the taps: a card's block.
  void origin(int x, int y) { ox_ = x, oy_ = y; }

  void paint(const RowView &v, const RowLayout &l) {
    shown_ = l.shown, usable_ = v.usable;
    const bool on = v.on && v.usable;
    // The disc: on in the screen's pale blue, off in grey; a badge on its corner where something is wrong.
    const bool disc = l.shown && l.d > 0;
    show(disc_, disc);
    d_ = disc ? l.d : 0, dx_ = ox_ + l.dx, dy_ = oy_ + l.dy;
    if (disc) {
      box(disc_, l.dx, l.dy, l.d, l.d);
      lv_color_t ground, glyph;
      disc_colors(on ? Disc::ON : Disc::OFF, ground, glyph);
      fill(disc_, ground);
      ink(icon_, glyph);
      disc_icon(icon_, l.d, v.icon);
      badge(badge_, l.d, v.alarm);
    }
    const bool title = l.shown && l.tw > 0;
    show(title_, title);
    if (title) {
      box(title_, l.tx, l.ty, l.tw, lh(Font::TITLE));
      ui::set_text(title_, v.title);
      ui::set_color(title_, theme::INK);
    }
    reading(v.read, l.rx, l.ry, l.rw, l.apart, l.shown && l.rw > 0);
    // Auto's bar: its tag, then its modes or the target.
    const int in = seg_inset(), kb = l.kh - 2 * in;
    const bool bar = l.shown && l.aw > 0 && v.auto_part();
    show(auto_, bar);
    int lead = 0;
    if (bar) {
      box(auto_, l.ax, l.ay, l.aw, l.kh);
      fill(auto_, ui::color(theme::TRACK));   // in the theme of now: a tile outlives a change of it
      fade(auto_, on);
      lead = tag_w(v);
      show(tag_, lead > 0);
      if (lead) {
        box(tag_, 0, (l.kh - lh(Font::BODY)) / 2, lead, lh(Font::BODY));
        ui::set_text(tag_, v.tag);
        ui::set_color(tag_, theme::MUTED);
      }
    }
    const int na = bar && !v.stepper ? std::min(v.autos_n, MAX_CHIPS) : 0;
    if (na) keys_in(auto_key_, v.autos, na, lead, l.aw, l.kh, l.font, ox_ + l.ax, oy_ + l.ay, on);
    for (int k = na; k < MAX_CHIPS; ++k) auto_key_[k].hide();
    if (bar && v.stepper) {
      const int x0 = lead ? lead : in, tx = x0 + kb + in;
      minus_.place(x0, in, kb, kb, Font::ICON_SMALL);
      plus_.place(l.aw - in - kb, in, kb, kb, Font::ICON_SMALL);
      target_.place(tx, in, std::max(1, l.aw - 2 * in - kb - tx), kb, l.font);
      ui::set_text(target_.label, l.long_value ? v.target_long : v.target.label);
      for (Key *k : {&minus_, &plus_, &target_}) k->ox = ox_ + l.ax, k->oy = oy_ + l.ay;
      minus_.paint(false, theme::STEPPER_KEY);
      plus_.paint(false, theme::STEPPER_KEY);
      target_.paint(v.target);
      if (!on && v.target.on) grey_out(target_);
    } else {
      minus_.hide(), plus_.hide(), target_.hide();
    }
    // The levels.
    const int ns = l.shown && l.sw > 0 ? std::min(v.speeds_n, LEVELS) : 0;
    show(speeds_, ns > 0);
    if (ns) {
      box(speeds_, l.sx, l.sy, l.sw, l.kh);
      fill(speeds_, ui::color(theme::TRACK));
      fade(speeds_, on);
      keys_in(speed_key_, v.speeds, ns, 0, l.sw, l.kh, l.font, ox_ + l.sx, oy_ + l.sy, on);
    }
    for (int k = ns; k < LEVELS; ++k) speed_key_[k].hide();
  }

  // A row with none of its devices online takes no tap: the tap opens the card.
  bool hit(tessera::Point p, int &control, int &index) const {
    if (!shown_ || !usable_) return false;
    index = 0;
    // The disc and a little around it: a finger is larger than the glyph.
    const int m = ui::px(4);
    if (d_ && p.x >= dx_ - m && p.x < dx_ + d_ + m && p.y >= dy_ - m && p.y < dy_ + d_ + m)
      return control = ROW_POWER, true;
    for (int k = 0; k < MAX_CHIPS; ++k)
      if (auto_key_[k].hit(p)) return control = ROW_AUTO, index = k, true;
    if (minus_.hit(p)) return control = ROW_MINUS, true;
    if (plus_.hit(p)) return control = ROW_PLUS, true;
    if (target_.hit(p)) return control = ROW_AUTO, true;
    for (int k = 0; k < LEVELS; ++k)
      if (speed_key_[k].hit(p)) return control = ROW_SPEED, index = k, true;
    return false;
  }
  bool repeats(tessera::Point p) const { return shown_ && usable_ && (minus_.hit(p) || plus_.hit(p)); }

 private:
  // The reading in (x, y, w): at the left the label and the pill of what is wrong, at the right the value, PM2.5 and
  // the air quality's segments. As much of it as fits: the unit goes first, then "PM2.5", the pill (the disc keeps its
  // badge), the label, and the second value.
  void reading(const ReadView &r, int x, int y, int w, bool apart, bool shown) {
    const int sp = ui::px(ui::large() ? 14 : 10), ll = lh(Font::BODY_LARGE), lb = lh(Font::BODY);
    const int sy = y + drop(Font::BODY_LARGE, Font::BODY);
    const int pin = std::max(2, ui::px(2)), ph = lb + 2 * pin, pd = ph - 2 * pin;
    const int wl = r.label[0] ? ui::text_width(r.label, Font::BODY) + 2 : 0;
    const int wt = r.warn[0] ? ui::text_width(r.warn, Font::BODY) + 2 : 0;
    const int wp = wt && r.alarm != Alarm::NONE ? pin + pd + ui::px(5) + wt + ui::px(8) : 0;
    const int wv = r.value[0] ? ui::text_width(r.value, Font::BODY_LARGE) + 2 : 0;
    const int wr = r.pre[0] ? ui::text_width(r.pre, Font::BODY) + ui::px(4) : 0;
    const int w2 = r.value2[0] ? ui::text_width(r.value2, Font::BODY_LARGE) + 2 : 0;
    const int wu = r.unit2[0] ? ui::px(3) + ui::text_width(r.unit2, Font::BODY) : 0;
    const int wb = r.bar >= 0 ? Bar::aq_width() : 0, bg = ui::px(ui::large() ? 10 : 8);
    // What is left out, one more each try: the unit, "PM2.5", the pill, the label, the second value.
    bool l = false, p = false, v = false, pr = false, v2 = false, u = false, b = false;
    for (int drop_n = 0; drop_n <= 5 && shown && r.has(); ++drop_n) {
      const bool tu = drop_n < 1 && wu, tr = drop_n < 2 && wr, tp = drop_n < 3 && wp, tl = drop_n < 4 && wl;
      const bool t2 = drop_n < 5 && w2, tv = wv > 0, tb = wb > 0;
      if (!tv && !t2 && !tb && !tp) continue;
      const int left = (tl ? wl : 0) + (tl && tp ? ui::px(8) : 0) + (tp ? wp : 0);
      const int group2 = t2 ? (tr ? wr : 0) + w2 + (tu ? wu : 0) : 0;
      const int right = (tv ? wv : 0) + (tv && t2 ? sp : 0) + group2 + (tb ? ((tv || t2) ? bg : 0) + wb : 0);
      if (left + (left && right ? sp : 0) + right <= w) {
        l = tl, p = tp, v = tv, pr = t2 && tr, v2 = t2, u = t2 && tu, b = tb;
        break;
      }
    }
    show(label_, l);
    show(pill_, p);
    show(value_, v);
    show(pre_, pr);
    show(value2_, v2);
    show(unit_, u);
    if (!b) aq_.hide();
    if (!l && !p && !v && !v2 && !b) return;
    const int group2 = v2 ? (pr ? wr : 0) + w2 + (u ? wu : 0) : 0;
    const int right = (v ? wv : 0) + (v && v2 ? sp : 0) + group2 + (b ? ((v || v2) ? bg : 0) + wb : 0);
    int cx = x + w - right;
    // The left part: at the tile's left edge, or (on a card's first line) just before the values.
    const int left = (l ? wl : 0) + (l && p ? ui::px(8) : 0) + (p ? wp : 0);
    int lx = apart ? x : cx - (right ? sp : 0) - left;
    if (l) {
      box(label_, lx, sy, wl, lb);
      ui::set_text(label_, r.label);
      ui::set_color(label_, theme::MUTED);
      lx += wl + ui::px(8);
    }
    if (p) {
      const lv_color_t tone = alarm_color(r.alarm);
      box(pill_, lx, y + (ll - ph) / 2, wp, ph);
      fill(pill_, lv_color_mix(tone, ui::card_color(), 60));
      pill_bang_.place(pin, pin, pd, r.alarm, false);
      box(warn_, pin + pd + ui::px(5), pin, wt, lb);
      ui::set_text(warn_, r.warn);
      ink(warn_, lv_color_mix(tone, ui::color(theme::INK), 110));
    }
    if (v) {
      box(value_, cx, y, wv, ll);
      ui::set_text(value_, r.value);
      ui::set_color(value_, theme::INK);
      cx += wv + (v2 ? sp : 0);
    }
    if (v2) {
      if (pr) {
        box(pre_, cx, sy, wr, lb);
        ui::set_text(pre_, r.pre);
        ui::set_color(pre_, theme::MUTED);
        cx += wr;
      }
      box(value2_, cx, y, w2, ll);
      ui::set_text(value2_, r.value2);
      ui::set_color(value2_, theme::INK);
      cx += w2;
      if (u) {
        box(unit_, cx + ui::px(3), sy, wu - ui::px(3), lb);
        ui::set_text(unit_, r.unit2);
        ui::set_color(unit_, theme::MUTED);
        cx += wu;
      }
    }
    if (b) aq_.place_aq(cx + ((v || v2) ? bg : 0), y, ll, r.bar);
  }

  bool shown_ = false, usable_ = true;
  int ox_ = 0, oy_ = 0, dx_ = 0, dy_ = 0, d_ = 0;
  lv_obj_t *disc_{}, *icon_{}, *title_{}, *label_{}, *pill_{}, *warn_{}, *value_{}, *pre_{}, *value2_{}, *unit_{},
      *auto_{}, *tag_{}, *speeds_{};
  Bang pill_bang_, badge_;
  Bar aq_;
  Key auto_key_[MAX_CHIPS], minus_, plus_, target_, speed_key_[LEVELS];
};

// Where Auto's bar and the levels stand in (x, y), `w` across: side by side, Auto's bar about half; or with `two`
// lines, the levels under Auto's bar.
static void place_keys(RowLayout &l, const RowView &r, int x, int y, int w, bool two) {
  const int aw = Row::auto_w(r, l.font, l.kh), sw = Row::speeds_w(r, l.font, l.kh), g = l.g;
  if (two && aw && sw) {
    l.ax = x, l.ay = y, l.aw = w;
    l.sx = x, l.sy = y + l.kh + g, l.sw = w;
  } else if (aw && sw) {
    const int a = std::max(aw, std::min(w - g - sw, (w - g) * 47 / 100));
    l.ax = x, l.ay = y, l.aw = a;
    l.sx = x + a + g, l.sy = y, l.sw = w - a - g;
  } else if (aw) {
    l.ax = x, l.ay = y, l.aw = w;
  } else {
    l.sx = x, l.sy = y, l.sw = w;
  }
  l.long_value = r.stepper && Row::auto_w(r, l.font, l.kh, true) <= l.aw;
}

// The Room tile from two cells: a row per kind of device, one under the other (side by side on a tile of one row),
// each under the line of what it is about. Where that line has no room it goes, then Auto's bar goes over the levels;
// a tile too small for the rows keeps the face of every tile.
class RoomFace {
 public:
  void build(lv_obj_t *parent, const tessera::TileContext &c) {
    w_ = c.width, h_ = c.height;
    rows_ = std::max(1, static_cast<int>(c.rows));
    small_ = c.columns <= 1 && c.rows <= 1 && !c.full;
    g_ = ui::px(ui::large() ? 10 : 6);
    for (auto &r : row_) r.make(parent);
  }

  // Paints the rows; false (and nothing shown) where the tile has none or no room for them.
  bool paint(const RoomView &v) {
    RowLayout lay[2];
    const bool ok = !small_ && layout(v, lay);
    if (!ok) lay[0] = lay[1] = RowLayout();
    for (int i = 0; i < 2; ++i) row_[i].paint(v.rows[i], lay[i]);
    return ok;
  }

  bool hit(tessera::Point p, int &row, int &control, int &index) const {
    for (int i = 0; i < 2; ++i)
      if (row_[i].hit(p, control, index)) return row = i, true;
    return false;
  }
  bool repeats(tessera::Point p) const { return row_[0].repeats(p) || row_[1].repeats(p); }

 private:
  bool layout(const RoomView &v, RowLayout *lay) {
    int n = 0;
    bool any_read = false;
    for (const RowView &r : v.rows)
      if (r.shown) ++n, any_read = any_read || r.read.has();
    if (!n) return false;
    const bool side = rows_ == 1 && n == 2;
    const int rw = side ? (w_ - 2 * g_) / 2 : w_;
    const int ph = side || n == 1 ? h_ : (h_ - (n - 1) * g_) / n;   // what one row may take, its line included
    const int kmin = std::max(ui::mm(5), lh(Font::BODY_LARGE) + ui::px(10));
    // The roomiest way every row fits: with the lines over them, without; the keys on one line, on two; large words,
    // small. The keys about two thirds of their room, never smaller than a finger, smaller where none fits.
    struct Try {
      bool read, two;
      Font font;
    };
    static const Try TRIES[] = {
        {true, false, Font::BODY_LARGE},  {true, false, Font::BODY},  {true, true, Font::BODY_LARGE},
        {true, true, Font::BODY},         {false, false, Font::BODY_LARGE}, {false, false, Font::BODY},
        {false, true, Font::BODY_LARGE},  {false, true, Font::BODY}};
    for (const Try &t : TRIES) {
      if (t.read && !any_read) continue;
      const int lines = t.two ? 2 : 1;
      const int per = (ph - (t.read ? lh(Font::BODY_LARGE) + g_ : 0) - (lines - 1) * g_) / lines;
      if (per < kmin) continue;
      for (int kh = std::min(per, std::clamp(per * 2 / 3, kmin, 2 * kmin));; kh = std::max(kmin, kh * 4 / 5)) {
        bool fits = true;
        for (const RowView &r : v.rows)
          if (r.shown && fits) {
            const int across = t.two ? std::max(Row::auto_w(r, t.font, kh), Row::speeds_w(r, t.font, kh))
                                     : Row::keys_w(r, t.font, kh, g_);
            fits = kh + g_ + across <= rw;
          }
        if (fits) {
          place(v, lay, t.read, t.two, t.font, kh, side, rw);
          return true;
        }
        if (kh == kmin) break;
      }
    }
    return false;
  }

  // The rows spread evenly down the tile, or side by side with their keys on one line.
  void place(const RoomView &v, RowLayout *lay, bool read, bool two, Font font, int kh, bool side, int rw) {
    const int lt = lh(Font::BODY_LARGE);
    int hs[2] = {0, 0}, total = 0, most = 0, n = 0;
    for (int i = 0; i < 2; ++i) {
      const RowView &r = v.rows[i];
      if (!r.shown) continue;
      const bool lines = two && r.auto_part() && r.speeds_n;
      hs[i] = (read && r.read.has() ? lt + g_ : 0) + (lines ? 2 * kh + g_ : kh);
      total += hs[i], most = std::max(most, hs[i]), ++n;
    }
    const int spare = h_ - total;
    for (int i = 0, k = 0, above = 0; i < 2; ++i) {
      const RowView &r = v.rows[i];
      if (!r.shown) continue;
      RowLayout &l = lay[i];
      const bool lines = two && r.auto_part() && r.speeds_n;
      const int rowh = lines ? 2 * kh + g_ : kh;
      const int x = side ? k * (rw + 2 * g_) : 0;
      const int bottom = side ? (h_ - most) / 2 + most : spare * (k + 1) / (n + 1) + above + hs[i];
      const int ky = bottom - rowh;
      above += hs[i];
      l.shown = true, l.kh = kh, l.g = g_, l.font = font;
      if (read && r.read.has()) l.rx = x, l.ry = ky - g_ - lt, l.rw = rw, l.apart = true;
      l.dx = x, l.dy = ky, l.d = kh;
      place_keys(l, r, x + kh + g_, ky, rw - kh - g_, lines);
      ++k;
    }
  }

  int w_ = 0, h_ = 0, rows_ = 1, g_ = 0;
  bool small_ = false;
  Row row_[2];
};

// The Room tile on one cell: a disc for the purifiers and one for the humidifiers, each with its mode and its speed
// beside it ("Normal", "Speed 2"), centred. A tap on a disc turns that kind on or off. Where the words do not fit, the
// discs alone; where those do not, the face of every tile.
struct MiniView {
  bool shown = false, on = false, usable = true;
  Alarm alarm = Alarm::NONE;
  uint32_t icon = 0;
  char mode[32] = "", speed[24] = "";
};
class RoomMini {
 public:
  void build(lv_obj_t *parent, const tessera::TileContext &c) {
    w_ = c.width, h_ = c.height;
    for (Item &it : item_) {
      it.disc = round_block(parent, theme::TRACK);
      ui::takes_taps(it.disc);
      it.icon = ui::label(it.disc, Font::ICON, theme::MUTED);
      lv_obj_set_style_text_align(it.icon, LV_TEXT_ALIGN_CENTER, 0);
      it.badge.make(it.icon);
      it.mode = ui::label(parent, Font::TITLE, theme::INK);
      it.speed = ui::label(parent, Font::BODY, theme::MUTED);
    }
  }

  // Paints the discs; false (and nothing shown) where there are none or no room for them.
  bool paint(const MiniView *v) {
    int n = 0;
    for (int i = 0; v && i < 2; ++i) n += v[i].shown;
    const int pad = ui::px(6), g = ui::px(ui::large() ? 8 : 5);
    const int dlo = std::max(ui::mm(5), lh(Font::ICON_SMALL) + ui::px(8)), dhi = std::max(dlo, lh(Font::ICON) + ui::px(24));
    // The first that fits: a large disc with the mode in bold, a smaller disc with smaller words, the discs alone.
    struct Try {
      int d;
      Font mode;
      bool words;
    };
    const int big = std::clamp(h_ * 2 / 5, dlo, dhi), small = std::max(dlo, big * 4 / 5);
    const Try tries[] = {{big, Font::TITLE, true}, {small, Font::TITLE, true}, {small, Font::BODY, true}, {big, Font::BODY, false},
                         {small, Font::BODY, false}};
    int d = big, gap = 0, across = 0, tw[2] = {0, 0};
    bool words = false, ok = false;
    for (const Try &t : tries) {
      if (!n) break;
      d = t.d, words = t.words, mode_font_ = t.mode;
      gap = words ? ui::px(ui::large() ? 14 : 10) : ui::px(ui::large() ? 16 : 10);
      across = (n - 1) * gap;
      for (int i = 0; i < 2; ++i) {
        tw[i] = 0;
        if (!v[i].shown) continue;
        if (words)
          tw[i] = std::max(ui::text_width(v[i].mode, t.mode), v[i].speed[0] ? ui::text_width(v[i].speed, Font::BODY) : 0) + 2;
        across += d + (words ? g + tw[i] : 0);
      }
      const int th = words ? lh(t.mode) + lh(Font::BODY) : 0;
      if (d <= h_ - 2 * pad && th <= h_ - 2 * pad && across <= w_ - 2 * pad) {
        ok = true;
        break;
      }
    }
    int x = (w_ - across) / 2;
    const int dy = (h_ - d) / 2;
    for (int i = 0; i < 2; ++i) {
      Item &it = item_[i];
      const bool here = ok && v[i].shown;
      show(it.disc, here);
      show(it.mode, here && words);
      show(it.speed, here && words && v[i].speed[0]);
      it.d = here ? d : 0;
      if (!here) continue;
      const MiniView &m = v[i];
      it.x = x, it.y = dy;
      box(it.disc, x, dy, d, d);
      lv_color_t ground, glyph;
      disc_colors(m.on && m.usable ? Disc::ON : Disc::OFF, ground, glyph);
      fill(it.disc, ground);
      ink(it.icon, glyph);
      disc_icon(it.icon, d, m.icon);
      badge(it.badge, d, m.alarm);
      x += d;
      if (words) {
        const int mh = lh(mode_font_), th = mh + (m.speed[0] ? lh(Font::BODY) : 0), ty = (h_ - th) / 2;
        ui::set_font(it.mode, mode_font_);
        box(it.mode, x + g, ty, tw[i], mh);
        ui::set_text(it.mode, m.mode);
        ui::set_color(it.mode, theme::INK);
        if (m.speed[0]) {
          box(it.speed, x + g, ty + mh, tw[i], lh(Font::BODY));
          ui::set_text(it.speed, m.speed);
          ui::set_color(it.speed, theme::MUTED);
        }
        x += g + tw[i];
      }
      x += gap;
      usable_[i] = m.usable;
    }
    return ok;
  }

  // The disc under the finger, and a little around it: 0 the purifiers, 1 the humidifiers.
  bool hit(tessera::Point p, int &row) const {
    const int m = ui::px(6);
    for (int i = 0; i < 2; ++i) {
      const Item &it = item_[i];
      if (it.d && usable_[i] && p.x >= it.x - m && p.x < it.x + it.d + m && p.y >= it.y - m && p.y < it.y + it.d + m)
        return row = i, true;
    }
    return false;
  }

 private:
  struct Item {
    lv_obj_t *disc{}, *icon{}, *mode{}, *speed{};
    Bang badge;
    int x = 0, y = 0, d = 0;
  };
  int w_ = 0, h_ = 0;
  Font mode_font_ = Font::TITLE;
  bool usable_[2] = {true, true};
  Item item_[2];
};

// The Room card: a block per kind of device, side by side on a wide card, one under the other on a narrow one. Its
// first line has the disc, what they are and the line of what they are about; Auto's bar and the levels follow, side by
// side where they fit, else one under the other. Where the card is low (a CYD), the first line goes and the disc stands
// beside the keys.
class RoomPanel {
 public:
  void build(lv_obj_t *parent, int w, int h) {
    w_ = w, h_ = h;
    for (int i = 0; i < 2; ++i) {
      block_[i] = ui::block(parent, theme::CARD);
      row_[i].make(block_[i]);
    }
  }

  void paint(const RoomView &v) {
    const bool large = ui::large();
    g_ = ui::px(large ? 8 : 5), pad_ = ui::px(large ? 12 : 8);
    int n = 0;
    for (const RowView &r : v.rows) n += r.shown;
    const bool side = n == 2 && w_ >= ui::px(560);
    const int bw = side ? (w_ - g_) / 2 : w_, iw = bw - 2 * pad_;
    const int kn = std::max(ui::mm(6), lh(Font::BODY_LARGE) + ui::px(16));
    const int kt = std::max(lh(Font::BODY_LARGE) + ui::px(10), lh(Font::ICON_SMALL) + ui::px(6));
    // The first way that fits, with the keys as large as the card has room for, up to a half more.
    struct Try {
      bool tight;
      int kh;
    };
    const Try tries[] = {{false, kn}, {false, kt}, {true, kt}};
    bool tight = true;
    int kh = kt;
    for (const Try &t : tries) {
      bool found = false;
      for (int k = t.tight ? t.kh : t.kh * 3 / 2; k >= t.kh && !found; k -= std::max(1, ui::px(2))) {
        int need = 0, most = 0;
        for (const RowView &r : v.rows)
          if (r.shown) {
            const int bh = height(r, t.tight, k, iw);
            need += bh, most = std::max(most, bh);
          }
        if ((side || n <= 1 ? most : need + (n - 1) * g_) <= h_) found = true, tight = t.tight, kh = k;
      }
      if (found) break;
    }
    int most = 0;
    for (const RowView &r : v.rows)
      if (r.shown) most = std::max(most, height(r, tight, kh, iw));
    for (int i = 0, k = 0, y = 0; i < 2; ++i) {
      const RowView &r = v.rows[i];
      show(block_[i], r.shown);
      RowLayout l;
      if (r.shown) {
        const int bh = side ? most : height(r, tight, kh, iw), bx = side ? k * (bw + g_) : 0;
        box(block_[i], bx, y, bw, bh);
        row_[i].origin(bx, y);
        l = block(r, tight, kh, iw);
        if (!side) y += bh + g_;
        ++k;
      }
      row_[i].paint(r, l);
    }
  }

  bool hit(tessera::Point p, int &row, int &control, int &index) const {
    for (int i = 0; i < 2; ++i)
      if (row_[i].hit(p, control, index)) return row = i, true;
    return false;
  }
  bool repeats(tessera::Point p) const { return row_[0].repeats(p) || row_[1].repeats(p); }

 private:
  // The words on the keys and their lines in `iw` across, beside the disc where `tight`: one line in large words, one
  // in small, two in large, two in small.
  struct Fit {
    Font font;
    int lines;
  };
  Fit fit(const RowView &r, bool tight, int kh, int iw) const {
    const int kw = tight ? iw - kh - g_ : iw;
    for (Font f : {Font::BODY_LARGE, Font::BODY})
      if (Row::keys_w(r, f, kh, g_) <= kw) return {f, 1};
    if (!r.auto_part() || !r.speeds_n) return {Font::BODY, 1};
    for (Font f : {Font::BODY_LARGE, Font::BODY})
      if (std::max(Row::auto_w(r, f, kh), Row::speeds_w(r, f, kh)) <= kw) return {f, 2};
    return {Font::BODY, 2};
  }
  int height(const RowView &r, bool tight, int kh, int iw) const {
    const int lines = fit(r, tight, kh, iw).lines + (tight ? 0 : 1);
    return 2 * pad_ + lines * kh + (lines - 1) * g_;
  }

  RowLayout block(const RowView &r, bool tight, int kh, int iw) const {
    RowLayout l;
    l.shown = true, l.kh = kh, l.g = g_;
    const Fit f = fit(r, tight, kh, iw);
    l.font = f.font;
    const int ix = pad_, after = ix + kh + g_;
    int y = pad_;
    l.dx = ix, l.dy = y, l.d = kh;
    if (tight) {
      place_keys(l, r, after, y, iw - kh - g_, f.lines == 2);
      return l;
    }
    const int tw = std::min(ui::text_width(r.title, Font::TITLE) + 2, std::max(0, ix + iw - after));
    l.tx = after, l.ty = y + (kh - lh(Font::TITLE)) / 2, l.tw = tw;
    l.rx = after + tw + 2 * g_, l.ry = y + (kh - lh(Font::BODY_LARGE)) / 2, l.rw = std::max(0, ix + iw - l.rx);
    l.apart = false;
    place_keys(l, r, ix, y + kh + g_, iw, f.lines == 2);
    return l;
  }

  int w_ = 0, h_ = 0, g_ = 0, pad_ = 0;
  lv_obj_t *block_[2]{};
  Row row_[2];
};

// ---------------------------------------------------------------------------------------------------------------------
// Models
// ---------------------------------------------------------------------------------------------------------------------

// A list of modes or presets as Home Assistant gives them.
struct Modes {
  char v[MAX_CHIPS][20] = {};
  int n = 0;
  void read(JsonVariantConst list) {
    n = 0;
    for (JsonVariantConst m : list.as<JsonArrayConst>()) {
      if (n >= MAX_CHIPS) break;
      copy(v[n++], m.as<const char *>());
    }
  }
};

// A value a key changed through an action Home Assistant answers with the new state (a preset, a speed, a target):
// shown at once and kept until Home Assistant says the same, or for a few seconds when it does not.
struct Pending {
  char value[24] = "";
  uint32_t at = 0;
  bool live() const { return at && !now_past(at, 8000); }
  void set(const char *v) {
    copy(value, v);
    at = esphome::millis() | 1;
  }
  void settle(const char *actual) {
    if (at && actual && strcmp(actual, value) == 0) at = 0;
  }
  // Forgotten at once: a key changed what it stood for (Manual's level, once Auto runs them).
  void clear() { at = 0; }
  // Gone stale since the last paint: paint again.
  bool expired() {
    if (at && now_past(at, 8000)) {
      at = 0;
      return true;
    }
    return false;
  }
  const char *or_(const char *actual) const { return live() ? value : actual; }
};

static void power(const char *entity, bool on) {
  if (*entity) tessera::wish(entity, Wish::ON_OFF, on ? "off" : "on");
}
static void act_preset(const char *entity, const char *preset, Pending &p) {
  if (!*entity || !*preset) return;
  JsonDocument d;
  d["preset_mode"] = preset;
  if (tessera::action("fan.set_preset_mode", entity, d.as<JsonVariantConst>())) p.set(preset);
}
static void act_target(const char *entity, int target, Pending &p) {
  if (!*entity) return;
  JsonDocument d;
  d["humidity"] = target;
  if (tessera::action("humidifier.set_humidity", entity, d.as<JsonVariantConst>())) p.set(std::to_string(target).c_str());
}

// ---- A room of Room Climate ----

// A room's value: its sensors combined, and its unit.
struct Reading {
  float v = NAN;
  char unit[12] = "";
  void read(JsonObjectConst e, const char *fallback_unit) {
    v = usable(e) ? number(e["state"]) : NAN;
    copy(unit, e["attributes"]["unit_of_measurement"] | fallback_unit);
  }
  bool has() const { return std::isfinite(v); }
};
// The level of a room's fan, 1 to 4 at 25 % each; 0 for none, -1 while it has no percentage (Manual without a level).
static int room_level(float pct) {
  if (!std::isfinite(pct)) return -1;
  return pct <= 0 ? 0 : std::clamp(static_cast<int>(ceilf(pct * LEVELS / 100 - 0.01f)), 1, LEVELS);
}
// How many a list of Home Assistant has: 0 for none, or for what is not a list.
static int count(JsonVariantConst v) { return v.is<JsonArrayConst>() ? static_cast<int>(v.as<JsonArrayConst>().size()) : 0; }

static uint32_t pm_icon() {
  static const uint32_t MOLECULE = 0xF0BAC;
  return ui::covers(ui::icon(MOLECULE), Font::ICON_SMALL) ? MOLECULE : ICON_AIR_FILTER;
}

struct RoomModel : public tessera::InPsram {
  char title[48] = "";   // the tile's name, which its card shows too
  char air_id[64] = "", hum_id[64] = "", mist_id[64] = "";
  bool chosen = false;
  char name[48] = "";
  int quality = -1;
  char word[40] = "";
  bool air = false, air_on = false;
  char air_mode[20] = "";
  float air_pct = NAN;
  Modes presets;
  bool hum = false, hum_on = false;
  char hum_mode[20] = "", action[16] = "";
  int hum_level = 0;
  Modes modes;
  float target = NAN, current = NAN, hmin = 30, hmax = 80;
  Reading humidity, pm25;
  Pending preset_p, target_p, pct_p, mist_p;
  // What is wrong, from the lists of the room's fan and humidifier (Room Climate 0.6.5): how many devices each kind
  // has, and how many are offline, need a filter, have no tank or no water. All 0 with an older Room Climate.
  struct Trouble {
    int all = 0, offline = 0, filter = 0, no_tank = 0, no_water = 0;
    int stopped() const { return offline + no_tank + no_water; }   // can not run
    bool any() const { return stopped() + filter > 0; }
  } air_t, hum_t;

  void options(const tessera::TileContext &c) {
    copy(title, c.name);
    copy(air_id, c.options["air"] | "");
    copy(hum_id, c.options["humidifier"] | "");
    copy(mist_id, c.options["mist_level"] | "");
    chosen = false;
    for (const char *o : {"quality", "air", "humidifier", "humidity", "pm25"})
      if (*(c.options[o] | "")) chosen = true;
  }
  const char *entity() const { return ""; }
  bool keys() const { return false; }
  void toggle() {}

  void read(JsonObjectConst data) {
    JsonObjectConst e = data["entities"].as<JsonObjectConst>();
    name[0] = 0;
    JsonObjectConst q = e["quality"].as<JsonObjectConst>();
    quality = -1, word[0] = 0;
    const float qv = usable(q) ? number(q["state"]) : NAN;
    // 0-3 since Room Climate 0.5.0; an older one's 4 counts as the worst.
    if (std::isfinite(qv) && qv >= 0 && qv <= 4) {
      quality = std::min(static_cast<int>(lroundf(qv)), 3);
      copy(word, q["attributes"]["quality"] | "");
    }
    JsonObjectConst a = e["air"].as<JsonObjectConst>();
    air = usable(a);
    air_t = Trouble();
    if (air) {
      JsonObjectConst at = a["attributes"].as<JsonObjectConst>();
      air_t.all = count(at["purifiers"]);
      air_t.offline = count(at["offline"]);
      air_t.filter = count(at["filter_low"]);
      copy(name, a["name"] | "");
      air_on = strcmp(a["state"] | "", "on") == 0;
      copy(air_mode, a["attributes"]["preset_mode"] | "");
      presets.read(a["attributes"]["preset_modes"]);
      air_pct = number(a["attributes"]["percentage"]);
      preset_p.settle(air_mode);
      if (std::isfinite(air_pct)) pct_p.settle(std::to_string(static_cast<int>(lroundf(air_pct))).c_str());
    }
    JsonObjectConst h = e["humidifier"].as<JsonObjectConst>();
    hum = usable(h);
    hum_t = Trouble();
    if (hum) {
      if (!name[0]) copy(name, h["name"] | "");
      hum_on = strcmp(h["state"] | "", "on") == 0;
      JsonObjectConst at = h["attributes"].as<JsonObjectConst>();
      hum_t.all = count(at["humidifiers"]);
      hum_t.offline = count(at["offline"]);
      hum_t.no_tank = count(at["no_tank"]);
      hum_t.no_water = count(at["no_water"]);
      copy(hum_mode, at["mode"] | "");
      copy(action, at["action"] | "");
      modes.read(at["available_modes"]);
      target = number(at["humidity"]);
      current = number(at["current_humidity"]);
      hum_level = at["level"] | 0;
      hmin = std::isfinite(number(at["min_humidity"])) ? number(at["min_humidity"]) : 30;
      hmax = std::isfinite(number(at["max_humidity"])) ? number(at["max_humidity"]) : 80;
      if (std::isfinite(target)) target_p.settle(std::to_string(static_cast<int>(lroundf(target))).c_str());
      mist_p.settle(std::to_string(hum_level).c_str());
    }
    humidity.read(e["humidity"].as<JsonObjectConst>(), "%");
    if (!humidity.has()) humidity.v = current;
    pm25.read(e["pm25"].as<JsonObjectConst>(), "");
  }
  bool expired() { return preset_p.expired() | target_p.expired() | pct_p.expired() | mist_p.expired(); }

  // The air: its mode, and the level its purifiers run at.
  const char *preset() const { return preset_p.or_(air_mode); }
  bool air_manual() const { return strcasecmp(preset(), "manual") == 0; }
  int level() const { return room_level(pct_p.live() ? strtof(pct_p.value, nullptr) : air_pct); }
  // The humidity: Manual (at a level) or Auto (to a target), and the level its humidifiers run at.
  bool hum_manual() const { return strcasecmp(hum_mode, "manual") == 0; }
  int mist() const { return mist_p.live() ? atoi(mist_p.value) : hum_level; }
  float wanted() const { return target_p.live() ? strtof(target_p.value, nullptr) : target; }
  bool running() const { return (air && air_on) || (hum && hum_on); }

  std::string quality_word(const tessera::Plugin *p) const {
    if (quality < 0) return "";
    if (word[0]) return say(p, word);
    return p->text(CALCULATED[quality]);
  }
  std::string facts(const tessera::Plugin *p) const {
    std::string line;
    if (humidity.has()) join(line, fixed(humidity.v, 0) + " %");
    if (pm25.has()) join(line, fill(p, "pm25_value", "n", fixed(pm25.v, 0) + " " + pm_unit(pm25.unit)));
    return line;
  }
  void presets_as(Chip *chips, int &n, const tessera::Plugin *p) const {
    for (int k = 0; k < presets.n; ++k) {
      copy(chips[k].label, say(p, presets.v[k]));
      chips[k].on = air_on && strcmp(presets.v[k], preset()) == 0;
    }
    n = presets.n;
  }

  // The face of every tile, where the tile has no room for the rows (one cell).
  void tile(TileView &v, const tessera::Plugin *p, const char *title) const {
    if (!chosen) return copy(v.note, p->text("choose_room"));
    copy(v.title, *title ? title : name);
    v.icon = ICON_HOME;
    v.disc = air || hum ? (running() ? Disc::ON : Disc::OFF) : Disc::NONE;
    // The air quality in its words with its dot under the name; without it, the humidity and PM2.5.
    std::string state = quality_word(p);
    v.state_dot = state.empty() ? -1 : quality;
    if (state.empty()) state = facts(p);
    copy(v.state, state);
    std::string brief = state;
    if (quality >= 0 && humidity.has()) join(brief, fixed(humidity.v, 0) + " %");
    copy(v.brief, brief);
    if (humidity.has()) v.stat(fixed(humidity.v, 0), "%", p->text("humidity"));
    if (pm25.has()) v.stat(fixed(pm25.v, 0), pm_unit(pm25.unit), p->text("pm25"), Tone::NORMAL, pm25_level(pm25.v));
    if (air && air_on) v.level(level(), LEVELS, fill(p, "air_mode", "mode", say(p, preset())));
    else if (air) v.stat(p->text("off"), "", p->text("air"));
    if (hum && hum_on && hum_manual()) v.level(mist(), LEVELS, fill(p, "humidity_mode", "mode", say(p, hum_mode)));
    else if (hum && hum_on && std::isfinite(wanted()))
      v.stat(fixed(wanted(), 0), "%", fill(p, "humidity_mode", "mode", say(p, hum_mode)));
    // The air's modes, and in Manual its levels.
    if (air) {
      presets_as(v.chips, v.chips_n, p);
      v.manual = air_manual();
      if (v.manual) v.speeds_n = speed_keys(v.speeds, LEVELS, level(), air_on, true);
    }
  }

  // The room as rows (the tile from two cells, the card): the purifiers' row and the humidifiers', each with the line
  // of what it is about. What was picked stays lit while they are off; the level Auto runs them at is pale.
  void room(RoomView &v, const tessera::Plugin *p) const {
    if (air) {
      RowView &r = v.rows[0];
      r.shown = true, r.on = air_on, r.icon = ICON_PURIFIER;
      copy(r.title, p->text("purifiers"));
      copy(r.read.label, p->text("quality"));
      r.read.bar = quality;
      if (pm25.has()) {
        copy(r.read.pre, p->text("pm25"));
        copy(r.read.value2, fixed(pm25.v, 0));
        copy(r.read.unit2, pm_unit(pm25.unit));
      }
      copy(r.tag, p->text("mode_auto"));
      const bool manual = air_manual();
      for (int k = 0; k < presets.n && r.autos_n < MAX_CHIPS; ++k) {
        if (strcasecmp(presets.v[k], "manual") == 0) continue;
        Chip &c = r.autos[r.autos_n++];
        copy(c.label, say(p, presets.v[k]));
        c.on = !manual && strcmp(presets.v[k], preset()) == 0;
      }
      trouble(air_t, r, p);
      levels(r, level(), manual);
    }
    if (hum) {
      RowView &r = v.rows[1];
      r.shown = true, r.on = hum_on;
      r.icon = hum_on || !ui::covers(ui::icon(ICON_HUMIDIFIER_OFF), Font::ICON) ? ICON_HUMIDIFIER : ICON_HUMIDIFIER_OFF;
      copy(r.title, p->text("humidifiers"));
      if (humidity.has()) copy(r.read.label, p->text("humidity")), copy(r.read.value, fixed(humidity.v, 0) + " %");
      copy(r.tag, p->text("mode_auto"));
      const bool manual = hum_manual();
      r.stepper = std::isfinite(wanted());
      if (r.stepper) {
        copy(r.target.label, fixed(wanted(), 0) + " %");
        copy(r.target_long, fill(p, "target_n", "n", fixed(wanted(), 0)));
        r.target.on = !manual;
      }
      trouble(hum_t, r, p);
      // Manual's levels are the room's Mist level: without it, no keys for them.
      if (*mist_id) levels(r, mist(), manual);
    }
  }
  // The room on one cell: each kind's disc with its mode and its speed ("Normal", "Speed 2"; "Off").
  void mini(MiniView *v, const tessera::Plugin *p) const {
    RoomView rows;
    room(rows, p);
    for (int i = 0; i < 2; ++i) {
      const RowView &r = rows.rows[i];
      MiniView &m = v[i];
      m.shown = r.shown, m.on = r.on, m.usable = r.usable, m.alarm = r.alarm, m.icon = r.icon;
      if (!r.shown) continue;
      const int at = i == 0 ? level() : mist();
      if (!r.usable) copy(m.mode, p->text("warn_offline"));
      else if (!r.on) copy(m.mode, p->text("off"));
      else copy(m.mode, say(p, i == 0 ? preset() : hum_mode));
      if (r.usable && r.on && r.alarm != Alarm::ALL && at > 0) copy(m.speed, fill(p, "speed_n", "n", std::to_string(at)));
    }
  }
  // What is wrong with a kind of device, on its row: red where none of them can run (the row greyed and its keys
  // still where all are offline), orange for the rest. One kind of trouble in full words ("1 of 2 offline", "Tank
  // missing"), several in short ones ("1 offline · filter").
  static void trouble(const Trouble &t, RowView &r, const tessera::Plugin *p) {
    if (!t.all || !t.any()) return;
    const bool all = t.stopped() >= t.all;
    r.alarm = r.read.alarm = all ? Alarm::ALL : Alarm::SOME;
    if (t.offline >= t.all) r.usable = false;
    std::string w;
    const int kinds = (t.offline > 0) + (t.filter > 0) + (t.no_tank > 0) + (t.no_water > 0);
    if (all && t.offline >= t.all) {
      w = p->text("warn_offline");
    } else if (kinds == 1) {
      if (t.offline)
        w = tessera::fill(fill(p, "warn_some_offline", "n", std::to_string(t.offline)).c_str(), "total",
                          std::to_string(t.all));
      else if (t.filter) w = p->text("warn_filter");
      else if (t.no_tank) w = p->text("warn_no_tank");
      else w = p->text("tank_empty");
    } else {
      const std::string dot = ui::covers("\xC2\xB7", Font::BODY) ? " \xC2\xB7 " : ", ";
      auto add = [&](const std::string &part) { w += (w.empty() ? "" : dot) + part; };
      if (t.no_tank) add(p->text("warn_s_no_tank"));
      if (t.no_water) add(p->text("warn_s_no_water"));
      if (t.offline) add(fill(p, "warn_n_offline", "n", std::to_string(t.offline)));
      if (t.filter) add(p->text("warn_s_filter"));
    }
    copy(r.read.warn, w);
  }
  // The levels 1 to 4 of a row: lit where Manual was picked at one, pale where Auto runs them at one.
  // No pale level where none of them runs (none online, no tank, no water).
  static void levels(RowView &r, int at, bool manual) {
    r.speeds_n = LEVELS;
    const bool runs = r.on && r.alarm != Alarm::ALL;
    for (int k = 0; k < LEVELS; ++k) {
      copy(r.speeds[k].label, std::to_string(k + 1));
      r.speeds[k].on = manual && at == k + 1;
      r.speeds[k].soft = runs && !manual && at == k + 1;
    }
  }

  // The presets of the room's fan by what they are: Manual, Auto's k-th.
  const char *preset_named(const char *word) const {
    for (int k = 0; k < presets.n; ++k)
      if (strcasecmp(presets.v[k], word) == 0) return presets.v[k];
    return "";
  }
  const char *auto_at(int index) const {
    for (int k = 0, i = 0; k < presets.n; ++k)
      if (strcasecmp(presets.v[k], "manual") != 0 && i++ == index) return presets.v[k];
    return "";
  }
  // The humidifier's mode by what it is ("manual", "auto"), as Home Assistant names it.
  const char *mode_named(const char *word) const {
    for (int k = 0; k < modes.n; ++k)
      if (strcasecmp(modes.v[k], word) == 0) return modes.v[k];
    return strcasecmp(word, "manual") == 0 ? "Manual" : "Auto";
  }

  // Manual's level of the purifiers: Room Climate takes the room fan's speed in Manual as it.
  void set_level(int level) {
    JsonDocument d;
    d["percentage"] = level * 100 / LEVELS;
    if (tessera::action("fan.set_percentage", air_id, d.as<JsonVariantConst>()))
      pct_p.set(std::to_string(level * 100 / LEVELS).c_str());
  }
  // Manual at a level: in Auto, the preset and the speed in one action, as a speed alone holds only for a while there.
  void manual_at(int level) {
    const char *manual = preset_named("manual");
    if (air_manual() || !*manual) return set_level(level);
    JsonDocument d;
    d["preset_mode"] = manual;
    d["percentage"] = level * 100 / LEVELS;
    if (tessera::action("fan.turn_on", air_id, d.as<JsonVariantConst>())) {
      preset_p.set(manual);
      pct_p.set(std::to_string(level * 100 / LEVELS).c_str());
    }
  }
  // Auto: the level shown is Auto's from now on, never the Manual level a key just set.
  void to_auto() {
    tessera::wish(hum_id, Wish::HUMIDIFIER_MODE, mode_named("auto"));
    mist_p.clear();
  }
  // Manual's level of the humidifiers: the room's Mist level (Room Climate 0.6.3).
  void set_mist(int level) {
    JsonDocument d;
    d["value"] = level;
    if (tessera::action("number.set_value", mist_id, d.as<JsonVariantConst>())) mist_p.set(std::to_string(level).c_str());
  }

  // A key of a row: 0 the purifiers, 1 the humidifiers. An Auto mode or the target picks Auto, a level picks Manual.
  void act(int row, int control, int index) {
    if (row == 0 && air) {
      if (control == ROW_POWER) power(air_id, air_on);
      else if (control == ROW_AUTO) act_preset(air_id, auto_at(index), preset_p), pct_p.clear();
      else if (control == ROW_SPEED && index < LEVELS) manual_at(index + 1);
    } else if (row == 1 && hum) {
      if (control == ROW_POWER) {
        power(hum_id, hum_on);
      } else if (control == ROW_AUTO) {
        if (hum_manual() || !hum_on) to_auto();
      } else if (control == ROW_MINUS || control == ROW_PLUS) {
        if (hum_manual()) to_auto();
        step_target(control == ROW_PLUS ? 1 : -1);
      } else if (control == ROW_SPEED && *mist_id && index < LEVELS) {
        set_mist(index + 1);   // the room's Mist level: Room Climate goes to Manual at it
      }
    }
  }
  // A key of the face of every tile, where a tile is too small for the rows: the air's presets and Manual's levels.
  void act_face(int control, int index) {
    if (!air) return;
    if (control == CHIP && index < presets.n) {
      act_preset(air_id, presets.v[index], preset_p);
      if (strcasecmp(presets.v[index], "manual") != 0) pct_p.clear();
    }
    else if (control == SPEED && index >= 1 && index <= LEVELS) manual_at(index);
  }
  void step_target(int dir) {
    const float now = wanted();
    if (!std::isfinite(now)) return;
    // Steps of 5 %, on the fives, within the room's range.
    int next = static_cast<int>(lroundf(now / 5)) * 5 + dir * 5;
    next = std::clamp(next, static_cast<int>(ceilf(hmin)), static_cast<int>(floorf(hmax)));
    act_target(hum_id, next, target_p);
  }
};

// ---- A purifier: its fan entity, with the sensors of its device ----

struct PurifierModel : public tessera::InPsram {
  char id[64] = "", title[48] = "";
  bool there = false, on = false;
  char name[48] = "", mode[20] = "";
  Modes presets;
  float pct = NAN, step = NAN, pm25 = NAN, aqi = NAN, filter = NAN;
  char pm_unit_[12] = "";
  Pending preset_p, pct_p;

  void options(const tessera::TileContext &c) {
    copy(id, c.entity);
    copy(title, c.name);
  }
  const char *entity() const { return id; }
  bool keys() const { return true; }
  void toggle() { power(id, on); }

  void read(JsonObjectConst data) {
    there = data["state"].is<const char *>();
    const char *state = data["state"] | "";
    on = strcmp(state, "on") == 0;
    copy(name, data["name"] | "");
    JsonObjectConst at = data["attributes"].as<JsonObjectConst>();
    copy(mode, at["preset_mode"] | "");
    presets.read(at["preset_modes"]);
    pct = number(at["percentage"]);
    step = number(at["percentage_step"]);
    preset_p.settle(mode);
    if (std::isfinite(pct)) pct_p.settle(std::to_string(static_cast<int>(lroundf(pct))).c_str());
    JsonObjectConst e = data["entities"].as<JsonObjectConst>();
    JsonObjectConst p = e["pm25"].as<JsonObjectConst>();
    pm25 = usable(p) ? number(p["state"]) : NAN;
    copy(pm_unit_, p["attributes"]["unit_of_measurement"] | "");
    JsonObjectConst a = e["aqi"].as<JsonObjectConst>();
    aqi = usable(a) ? number(a["state"]) : NAN;
    JsonObjectConst f = e["filter"].as<JsonObjectConst>();
    filter = usable(f) ? number(f["state"]) : NAN;
  }
  bool expired() { return preset_p.expired() | pct_p.expired(); }

  int speeds() const {
    return std::isfinite(step) && step > 0 ? std::clamp(static_cast<int>(lroundf(100 / step)), 1, 10) : 0;
  }
  float percent() const { return pct_p.live() ? strtof(pct_p.value, nullptr) : pct; }
  int speed() const {
    const int n = speeds();
    const float p = percent();
    return n && std::isfinite(p) && p > 0 ? std::clamp(static_cast<int>(lroundf(p * n / 100)), 1, n) : 0;
  }
  int level() const { return std::isfinite(aqi) ? index_level(aqi) : pm25_level(pm25); }
  // Manual: the speed is the one it was given. A fan without presets is always in it.
  bool manual() const {
    const char *m = preset_p.or_(mode);
    return !*m || strcasecmp(m, "manual") == 0;
  }
  std::string word(const tessera::Plugin *p) const {
    const int l = level();
    return l >= 0 ? p->text(INDEX[l]) : "";
  }
  std::string status(const tessera::Plugin *p) const {
    if (!on) return p->text("off");
    std::string line = say(p, preset_p.or_(mode));
    if (speed()) join(line, fill(p, "speed_n", "n", std::to_string(speed())));
    return line;
  }
  std::string filter_line(const tessera::Plugin *p) const {
    return std::isfinite(filter) ? fill(p, "filter_n", "n", fixed(filter, 0)) : "";
  }

  void tile(TileView &v, const tessera::Plugin *p, const char *title) const {
    if (!there) return copy(v.note, p->text("choose_purifier"));
    copy(v.title, *title ? title : name);
    v.icon = ICON_PURIFIER;
    v.disc = on ? Disc::ON : Disc::OFF;
    copy(v.state, on ? say(p, preset_p.or_(mode)) : std::string(p->text("off")));
    const int l = level();
    // One cell: the mode and the speed, and the PM2.5 or the air's word.
    std::string brief = status(p);
    if (std::isfinite(pm25)) join(brief, fixed(pm25, 0) + " " + pm_unit(pm_unit_));
    else join(brief, word(p));
    copy(v.brief, brief);
    const int dot = l;
    if (std::isfinite(pm25)) {
      std::string label = p->text("pm25");
      if (l >= 0) join(label, word(p));
      v.stat(fixed(pm25, 0), pm_unit(pm_unit_), label, Tone::NORMAL, dot);
    } else if (l >= 0) {
      v.stat(word(p), "", p->text("quality"), Tone::NORMAL, dot);
    }
    if (speeds()) v.level(on ? speed() : 0, speeds(), p->text("speed"));
    const bool worn = std::isfinite(filter) && filter < 10;
    if (std::isfinite(filter)) v.stat(fixed(filter, 0), "%", p->text("filter"), worn ? Tone::ALERT : Tone::NORMAL);
    if (worn) copy(v.alert, filter_line(p));
    const char *chosen = preset_p.or_(mode);
    for (int k = 0; k < presets.n; ++k) {
      copy(v.chips[k].label, say(p, presets.v[k]));
      v.chips[k].on = on && strcmp(presets.v[k], chosen) == 0;
    }
    v.chips_n = presets.n;
    v.speeds_n = speed_keys(v.speeds, speeds(), speed(), on, manual());
    v.manual = manual();
  }

  void card(CardView &v, const tessera::Plugin *p) const {
    const int l = level();
    v.icon = ICON_PURIFIER;
    v.disc = on ? Disc::ON : Disc::OFF;
    copy(v.hero, title[0] ? title : name);
    copy(v.facts, status(p));
    if (l >= 0) copy(v.pill, word(p)), v.pill_dot = l;
    if (std::isfinite(pm25)) v.value(pm_icon(), Tint::LEVEL, fixed(pm25, 0), pm_unit(pm_unit_), p->text("pm25"), l);
    if (std::isfinite(filter))
      v.value(ICON_AIR_FILTER, filter < 10 ? Tint::ALERT : Tint::PLAIN, fixed(filter, 0), "%", p->text("filter"));
    SectionView &s = v.s[0];
    s.shown = true, s.power = true, s.on = on;
    copy(s.title, p->text(on ? "on" : "off"));
    const char *chosen = preset_p.or_(mode);
    for (int k = 0; k < presets.n; ++k) {
      copy(s.chips[k].label, say(p, presets.v[k]));
      s.chips[k].on = on && strcmp(presets.v[k], chosen) == 0;
    }
    s.n = presets.n;
    s.speeds_n = speed_keys(s.speeds, speeds(), speed(), on, manual());
  }

  void act(int section, int control, int index) {
    if (section != 0 || !*id) return;
    if (control == POWER) {
      power(id, on);
    } else if (control == CHIP && index < presets.n) {
      act_preset(id, presets.v[index], preset_p);
    } else if (control == SPEED) {
      const int n = speeds();
      if (!n || index < 1 || index > n) return;
      // The lowest percentage of that speed, as the Levoit cards send it.
      const int percentage = index * 100 / n;
      JsonDocument d;
      d["percentage"] = percentage;
      if (tessera::action("fan.set_percentage", id, d.as<JsonVariantConst>()))
        pct_p.set(std::to_string(percentage).c_str());
    }
  }
};

// ---- A humidifier: its humidifier entity, with the tank, temperature and mist of its device ----

struct HumidifierModel : public tessera::InPsram {
  char id[64] = "", fan_id[64] = "", title[48] = "";
  float fan_pct = NAN, fan_step = NAN;   // the device's own fan (a Levoit on ESPHome): its speed is the mist level
  Pending fan_p;
  bool there = false, on = false, empty = false;
  char name[48] = "", mode[20] = "", action[16] = "", temp_unit[8] = "";
  Modes modes;
  float target = NAN, current = NAN, hmin = 30, hmax = 80, temp = NAN, mist = NAN;
  Pending target_p;

  void options(const tessera::TileContext &c) {
    copy(id, c.entity);
    copy(title, c.name);
    copy(fan_id, c.options["fan"] | "");
  }
  const char *entity() const { return id; }
  bool keys() const { return true; }
  void toggle() { power(id, on); }

  void read(JsonObjectConst data) {
    there = data["state"].is<const char *>();
    on = strcmp(data["state"] | "", "on") == 0;
    JsonObjectConst fan = data["entities"]["fan"].as<JsonObjectConst>();
    fan_pct = usable(fan) ? number(fan["attributes"]["percentage"]) : NAN;
    fan_step = usable(fan) ? number(fan["attributes"]["percentage_step"]) : NAN;
    if (std::isfinite(fan_pct)) fan_p.settle(std::to_string(static_cast<int>(lroundf(fan_pct))).c_str());
    copy(name, data["name"] | "");
    JsonObjectConst at = data["attributes"].as<JsonObjectConst>();
    copy(mode, at["mode"] | "");
    copy(action, at["action"] | "");
    modes.read(at["available_modes"]);
    target = number(at["humidity"]);
    current = number(at["current_humidity"]);
    hmin = std::isfinite(number(at["min_humidity"])) ? number(at["min_humidity"]) : 30;
    hmax = std::isfinite(number(at["max_humidity"])) ? number(at["max_humidity"]) : 80;
    if (std::isfinite(target)) target_p.settle(std::to_string(static_cast<int>(lroundf(target))).c_str());
    JsonObjectConst e = data["entities"].as<JsonObjectConst>();
    JsonObjectConst tank = e["tank"].as<JsonObjectConst>();
    empty = (at["out_of_water"] | false) || (usable(tank) && strcmp(tank["state"] | "", "on") == 0);
    JsonObjectConst t = e["temperature"].as<JsonObjectConst>();
    temp = usable(t) ? number(t["state"]) : NAN;
    copy(temp_unit, t["attributes"]["unit_of_measurement"] | "\xC2\xB0" "C");
    JsonObjectConst m = e["mist"].as<JsonObjectConst>();
    mist = usable(m) ? number(m["state"]) : NAN;
  }
  bool expired() { return target_p.expired() | fan_p.expired(); }

  // The mist levels: the fan's speeds, 1 to n, and the one it runs at (0 for none).
  int levels() const {
    return *fan_id && std::isfinite(fan_step) && fan_step > 0 ? std::clamp(static_cast<int>(lroundf(100 / fan_step)), 1, MAX_SPEEDS) : 0;
  }
  int mist_level() const {
    const int n = levels();
    const float pct = fan_p.live() ? strtof(fan_p.value, nullptr) : fan_pct;
    return n && std::isfinite(pct) && pct > 0 ? std::clamp(static_cast<int>(ceilf(pct * n / 100 - 0.01f)), 1, n) : 0;
  }
  bool manual() const { return strcasecmp(mode, "manual") == 0; }

  float wanted() const { return target_p.live() ? strtof(target_p.value, nullptr) : target; }
  std::string status(const tessera::Plugin *p) const {
    if (!on) return p->text("off");
    std::string line = say(p, mode);
    if (action[0]) join(line, p->text((std::string("action_") + action).c_str()));
    return line;
  }

  void tile(TileView &v, const tessera::Plugin *p, const char *title) const {
    if (!there) return copy(v.note, p->text("choose_humidifier"));
    copy(v.title, *title ? title : name);
    v.icon = on || !ui::covers(ui::icon(ICON_HUMIDIFIER_OFF), Font::ICON) ? ICON_HUMIDIFIER : ICON_HUMIDIFIER_OFF;
    v.disc = on ? Disc::ON : Disc::OFF;
    copy(v.state, status(p));
    std::string brief = std::isfinite(current) ? fixed(current, 0) + " %" : "";
    join(brief, status(p));
    copy(v.brief, brief);
    if (empty) copy(v.alert, p->text("tank_empty")), v.alert_always = true;
    if (std::isfinite(current)) v.stat(fixed(current, 0), "%", p->text("humidity"));
    if (std::isfinite(wanted())) v.stat(fixed(wanted(), 0), "%", p->text("target"));
    if (std::isfinite(temp)) v.stat(fixed(temp, 1), temp_unit, p->text("temperature"));
    if (std::isfinite(mist) && on) v.stat(fixed(mist, 0), "", p->text("mist"));
    for (int k = 0; k < modes.n; ++k) {
      copy(v.chips[k].label, say(p, modes.v[k]));
      v.chips[k].on = on && strcmp(modes.v[k], mode) == 0;
    }
    v.chips_n = modes.n;
    v.speeds_n = speed_keys(v.speeds, levels(), mist_level(), on, manual());
    v.manual = manual();
  }

  void card(CardView &v, const tessera::Plugin *p) const {
    v.icon = on || !ui::covers(ui::icon(ICON_HUMIDIFIER_OFF), Font::ICON) ? ICON_HUMIDIFIER : ICON_HUMIDIFIER_OFF;
    v.disc = on ? Disc::ON : Disc::OFF;
    copy(v.hero, title[0] ? title : name);
    copy(v.facts, status(p));
    if (empty) copy(v.pill, p->text("tank_empty")), v.pill_dot = 3;
    if (std::isfinite(current)) v.value(ICON_WATER, Tint::HUMIDITY, fixed(current, 0), "%", p->text("humidity"));
    if (std::isfinite(temp)) v.value(ICON_THERMOMETER, Tint::TEMPERATURE, fixed(temp, 1), temp_unit, p->text("temperature"));
    if (std::isfinite(mist) && !levels()) v.value(ICON_HUMIDIFIER, Tint::PLAIN, fixed(mist, 0), "", p->text("mist"));
    SectionView &s = v.s[0];
    s.shown = true, s.power = true, s.on = on;
    copy(s.title, p->text(on ? "on" : "off"));
    for (int k = 0; k < modes.n; ++k) {
      copy(s.chips[k].label, say(p, modes.v[k]));
      s.chips[k].on = on && strcmp(modes.v[k], mode) == 0;
    }
    s.n = modes.n;
    s.speeds_n = speed_keys(s.speeds, levels(), mist_level(), on, manual());
    s.stepper = std::isfinite(wanted());
    if (s.stepper) copy(s.value, fixed(wanted(), 0) + " %");
  }

  void act(int section, int control, int index) {
    if (section != 0 || !*id) return;
    if (control == POWER) {
      power(id, on);
    } else if (control == CHIP && index < modes.n) {
      tessera::wish(id, Wish::HUMIDIFIER_MODE, modes.v[index]);
    } else if (control == SPEED) {
      const int n = levels();
      if (!n || index < 1 || index > n) return;
      JsonDocument d;
      d["percentage"] = index * 100 / n;
      if (tessera::action("fan.set_percentage", fan_id, d.as<JsonVariantConst>()))
        fan_p.set(std::to_string(index * 100 / n).c_str());
    } else if (control == MINUS || control == PLUS) {
      const float now = wanted();
      if (!std::isfinite(now)) return;
      int next = static_cast<int>(lroundf(now / 5)) * 5 + (control == PLUS ? 5 : -5);
      next = std::clamp(next, static_cast<int>(ceilf(hmin)), static_cast<int>(floorf(hmax)));
      act_target(id, next, target_p);
    }
  }
};

// ---------------------------------------------------------------------------------------------------------------------
// The tiles and their cards: one of each per model
// ---------------------------------------------------------------------------------------------------------------------

// What a card opens with: the model of the tile that was tapped (its entities, for the keys), until the card's own
// first data comes, which is the same tile's.
static RoomModel *seed_room = nullptr;
static PurifierModel *seed_purifier = nullptr;
static HumidifierModel *seed_humidifier = nullptr;
template <class M> static M *&seed();
template <> RoomModel *&seed<RoomModel>() { return seed_room; }
template <> PurifierModel *&seed<PurifierModel>() { return seed_purifier; }
template <> HumidifierModel *&seed<HumidifierModel>() { return seed_humidifier; }

template <class M> class ModelTile : public tessera::Tile {
 public:
  ModelTile(const tessera::Plugin *plugin, const char *card) : plugin_(plugin), card_(card) {}

  void create(const tessera::TileContext &c) override {
    tile_ = c.tile;
    copy(title_, c.name);
    model_.options(c);
    face_.build(c.parent, c, model_.keys());
  }
  void on_state(JsonObjectConst data) override {
    model_.read(data);
    paint();
  }
  void on_tick(uint32_t epoch) override {
    if (model_.expired()) paint();
  }
  void on_theme() override { paint(); }
  void on_tap() override {
    const tessera::Point at = tessera::tap_point();
    if (face_.on_disc(at)) return model_.toggle();
    const int speed = face_.speed_at(at);
    if (speed) {
      model_.act(0, SPEED, speed);
      return paint();   // the speed shows at once
    }
    const int chip = face_.chip_at(at);
    if (chip >= 0) {
      model_.act(0, CHIP, chip);
      return paint();   // a preset shows at once; a mode comes back through on_state
    }
    M *&s = seed<M>();
    if (!s) s = new M();   // in PSRAM where there is some (InPsram)
    *s = model_;
    tessera::open_card(plugin_->plugin_id(), card_, model_.entity(), tile_);
  }

 private:
  void paint() {
    TileView v;
    model_.tile(v, plugin_, title_);
    face_.paint(v);
  }

  const tessera::Plugin *plugin_;
  const char *card_;
  int tile_ = -1;
  char title_[48] = "";
  M model_;
  Face face_;
};

template <class M> class ModelCard : public tessera::Card {
 public:
  explicit ModelCard(const tessera::Plugin *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    if (seed<M>()) model_ = *seed<M>();
    panel_.build(c.parent, c.width, c.height);
    paint();
  }
  void on_state(JsonObjectConst data) override {
    model_.read(data);
    paint();
  }
  void on_tick(uint32_t epoch) override {
    if (model_.expired()) paint();
  }
  void on_theme() override { paint(); }
  bool tap_repeats() override { return panel_.repeats(tessera::tap_point()); }
  void on_tap() override {
    int section = 0, control = 0, index = 0;
    if (!panel_.hit(tessera::tap_point(), section, control, index)) return;
    model_.act(section, control, index);
    paint();   // a preset, a speed or a target shows at once; on and off and a mode come back through on_state
  }

 private:
  void paint() {
    CardView v;
    model_.card(v, plugin_);
    panel_.paint(v);
  }

  const tessera::Plugin *plugin_;
  M model_;
  Panel panel_;
};

// The Room tile: from two cells a row per kind of device with its keys, where they fit; else (one cell) a disc per kind
// with its mode and speed; the face of every tile where neither fits, or with nothing chosen.
class RoomTile : public tessera::Tile {
 public:
  explicit RoomTile(const tessera::Plugin *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    tile_ = c.tile;
    copy(title_, c.name);
    model_.options(c);
    face_.build(c.parent, c, false);
    rows_.build(c.parent, c);
    mini_.build(c.parent, c);
  }
  void on_state(JsonObjectConst data) override {
    model_.read(data);
    paint();
  }
  void on_tick(uint32_t epoch) override {
    if (model_.expired()) paint();
  }
  void on_theme() override { paint(); }
  void on_tap() override {
    const tessera::Point at = tessera::tap_point();
    int row = 0, control = 0, index = 0;
    if (in_rows_ && rows_.hit(at, row, control, index)) {
      model_.act(row, control, index);
      return paint();   // a preset or a level shows at once; on and off and a mode come back through on_state
    }
    if (in_mini_ && mini_.hit(at, row)) return model_.act(row, ROW_POWER, 0);
    if (!in_rows_ && !in_mini_) {
      const int speed = face_.speed_at(at), chip = face_.chip_at(at);
      if (speed || chip >= 0) {
        model_.act_face(speed ? SPEED : CHIP, speed ? speed : chip);
        return paint();
      }
    }
    RoomModel *&s = seed<RoomModel>();
    if (!s) s = new RoomModel();   // in PSRAM where there is some (InPsram)
    *s = model_;
    tessera::open_card(plugin_->plugin_id(), "room", "", tile_);
  }
  bool tap_repeats() override { return in_rows_ && rows_.repeats(tessera::tap_point()); }

 private:
  void paint() {
    ui::set_card_color(CardColor::NONE);
    RoomView v;
    if (model_.chosen) model_.room(v, plugin_);
    in_rows_ = rows_.paint(v);   // with nothing chosen it has no rows: it hides its parts
    // Where the rows do not fit (one cell): the discs with their modes and speeds.
    MiniView m[2];
    const bool mini = !in_rows_ && model_.chosen;
    if (mini) model_.mini(m, plugin_);
    in_mini_ = mini_.paint(mini ? m : nullptr);   // with no MiniView it hides its parts
    if (in_rows_ || in_mini_) return face_.hide();
    TileView t;
    model_.tile(t, plugin_, title_);
    face_.paint(t);
  }

  const tessera::Plugin *plugin_;
  int tile_ = -1;
  char title_[48] = "";
  bool in_rows_ = false, in_mini_ = false;
  RoomModel model_;
  Face face_;
  RoomFace rows_;
  RoomMini mini_;
};

class RoomCard : public tessera::Card {
 public:
  explicit RoomCard(const tessera::Plugin *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    if (seed<RoomModel>()) model_ = *seed<RoomModel>();
    panel_.build(c.parent, c.width, c.height);
    paint();
  }
  void on_state(JsonObjectConst data) override {
    model_.read(data);
    paint();
  }
  void on_tick(uint32_t epoch) override {
    if (model_.expired()) paint();
  }
  void on_theme() override { paint(); }
  bool tap_repeats() override { return panel_.repeats(tessera::tap_point()); }
  void on_tap() override {
    int row = 0, control = 0, index = 0;
    if (!panel_.hit(tessera::tap_point(), row, control, index)) return;
    model_.act(row, control, index);
    paint();
  }

 private:
  void paint() {
    RoomView v;
    model_.room(v, plugin_);
    panel_.paint(v);
  }

  const tessera::Plugin *plugin_;
  RoomModel model_;
  RoomPanel panel_;
};

void RoomClimate::setup() {
  add_tile("room", [this]() { return new RoomTile(this); });
  add_tile("purifier", [this]() { return new ModelTile<PurifierModel>(this, "purifier"); });
  add_tile("humidifier", [this]() { return new ModelTile<HumidifierModel>(this, "humidifier"); });
  add_card("room", [this]() { return new RoomCard(this); }, true);
  add_card("purifier", [this]() { return new ModelCard<PurifierModel>(this); });
  add_card("humidifier", [this]() { return new ModelCard<HumidifierModel>(this); });
}

}  // namespace esphome::room_climate
