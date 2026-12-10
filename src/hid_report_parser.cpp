#include "hid_report_parser.h"

#include <string.h>

namespace hid {
namespace {

// Usage pages / usages (HID Usage Tables 1.4)
constexpr uint16_t PAGE_GENERIC_DESKTOP = 0x01;
constexpr uint16_t PAGE_KEYBOARD        = 0x07;
constexpr uint16_t PAGE_BUTTON          = 0x09;

constexpr uint16_t GD_POINTER  = 0x01;
constexpr uint16_t GD_MOUSE    = 0x02;
constexpr uint16_t GD_KEYBOARD = 0x06;
constexpr uint16_t GD_KEYPAD   = 0x07;
constexpr uint16_t GD_X        = 0x30;
constexpr uint16_t GD_Y        = 0x31;
constexpr uint16_t GD_WHEEL    = 0x38;

// Item types / tags
enum : uint8_t { TYPE_MAIN = 0, TYPE_GLOBAL = 1, TYPE_LOCAL = 2 };
enum : uint8_t {
  MAIN_INPUT = 0x8, MAIN_OUTPUT = 0x9, MAIN_COLLECTION = 0xA,
  MAIN_FEATURE = 0xB, MAIN_END_COLLECTION = 0xC,
};
enum : uint8_t {
  GLOBAL_USAGE_PAGE = 0x0, GLOBAL_LOGICAL_MIN = 0x1, GLOBAL_LOGICAL_MAX = 0x2,
  GLOBAL_REPORT_SIZE = 0x7, GLOBAL_REPORT_ID = 0x8, GLOBAL_REPORT_COUNT = 0x9,
  GLOBAL_PUSH = 0xA, GLOBAL_POP = 0xB,
};
enum : uint8_t { LOCAL_USAGE = 0x0, LOCAL_USAGE_MIN = 0x1, LOCAL_USAGE_MAX = 0x2 };

constexpr uint8_t COLLECTION_APPLICATION = 0x01;

constexpr uint8_t INPUT_CONSTANT = 0x01;
constexpr uint8_t INPUT_VARIABLE = 0x02;

enum class App : uint8_t { Other, Mouse, Keyboard };

struct GlobalState {
  uint16_t usage_page   = 0;
  int32_t  logical_min  = 0;
  uint8_t  report_size  = 0;
  uint8_t  report_id    = 0;
  uint16_t report_count = 0;
};

constexpr int MAX_LOCAL_USAGES = 16;

struct LocalState {
  uint32_t usages[MAX_LOCAL_USAGES];  // (page << 16) | id
  uint8_t  usage_count = 0;
  uint32_t usage_min = 0, usage_max = 0;
  bool     has_min = false, has_max = false;
  void clear() { usage_count = 0; has_min = has_max = false; usage_min = usage_max = 0; }

  // Usage for the i-th field of a main item.
  uint32_t usage_for(int i) const {
    if (has_min && has_max) {
      uint32_t u = usage_min + (uint32_t)i;
      return u > usage_max ? usage_max : u;
    }
    if (usage_count == 0) return 0;
    return usages[i < usage_count ? i : usage_count - 1];
  }
};

// Bit cursor per report ID. Parsing only runs on Core 1, one interface at a
// time, so a static buffer is safe and keeps 512 bytes off the stack.
uint16_t g_bitpos[256];

MouseLayout* mouse_for(InterfaceLayout& out, uint8_t report_id) {
  for (int i = 0; i < out.mouse_count; i++)
    if (out.mice[i].report_id == report_id) return &out.mice[i];
  if (out.mouse_count >= InterfaceLayout::MAX_MICE) return nullptr;
  MouseLayout* m = &out.mice[out.mouse_count++];
  *m = MouseLayout{};
  m->report_id = report_id;
  return m;
}

KeyboardLayout* keyboard_for(InterfaceLayout& out, uint8_t report_id) {
  for (int i = 0; i < out.keyboard_count; i++)
    if (out.keyboards[i].report_id == report_id) return &out.keyboards[i];
  if (out.keyboard_count >= InterfaceLayout::MAX_KEYBOARDS) return nullptr;
  KeyboardLayout* k = &out.keyboards[out.keyboard_count++];
  *k = KeyboardLayout{};
  k->report_id = report_id;
  return k;
}

// Add one 1-bit keyboard usage, merging into the previous range when contiguous.
void add_key_bit(KeyboardLayout& kb, uint16_t bit, uint8_t usage) {
  if (kb.range_count > 0) {
    auto& r = kb.ranges[kb.range_count - 1];
    if (r.bit_offset + r.count == bit && r.first_usage + r.count == usage) {
      r.count++;
      return;
    }
  }
  if (kb.range_count >= KeyboardLayout::MAX_RANGES) return;
  kb.ranges[kb.range_count++] = {bit, usage, 1};
}

void handle_input(const GlobalState& g, const LocalState& l, uint8_t flags,
                  App app, InterfaceLayout& out) {
  uint16_t& pos = g_bitpos[g.report_id];
  const uint16_t start = pos;
  const uint32_t total_bits = (uint32_t)g.report_size * g.report_count;
  pos = (uint16_t)(pos + total_bits);

  if ((flags & INPUT_CONSTANT) || g.report_size == 0 || app == App::Other) return;

  const bool variable = flags & INPUT_VARIABLE;

  if (app == App::Mouse && variable) {
    MouseLayout* m = nullptr;
    for (int i = 0; i < g.report_count; i++) {
      uint32_t usage = l.usage_for(i);
      uint16_t page = usage >> 16, id = usage & 0xFFFF;
      uint16_t bit = start + i * g.report_size;
      if (page == PAGE_BUTTON && id >= 1 && id <= MAX_MOUSE_BUTTONS && g.report_size == 1) {
        if (!m && !(m = mouse_for(out, g.report_id))) return;
        m->button_bit[id - 1] = bit;
        if (id > m->button_count) m->button_count = id;
        m->valid = true;
      } else if (page == PAGE_GENERIC_DESKTOP && (id == GD_X || id == GD_Y || id == GD_WHEEL)) {
        if (!m && !(m = mouse_for(out, g.report_id))) return;
        Field f;
        f.bit_offset = bit;
        f.bit_size   = g.report_size > 32 ? 32 : g.report_size;
        f.is_signed  = g.logical_min < 0;
        if (id == GD_X) m->x = f;
        else if (id == GD_Y) m->y = f;
        else m->wheel = f;
        m->valid = true;
      }
    }
    return;
  }

  if (app == App::Keyboard) {
    if (variable) {
      if (g.report_size != 1) return;
      KeyboardLayout* k = nullptr;
      for (int i = 0; i < g.report_count; i++) {
        uint32_t usage = l.usage_for(i);
        if ((usage >> 16) != PAGE_KEYBOARD || (usage & 0xFFFF) > 0xFF) continue;
        if (!k && !(k = keyboard_for(out, g.report_id))) return;
        add_key_bit(*k, start + i, (uint8_t)(usage & 0xFF));
        k->valid = true;
      }
    } else {
      // Array of key codes. Usage page comes from the usage min / global page.
      uint32_t umin = l.has_min ? l.usage_min : ((uint32_t)g.usage_page << 16);
      if ((umin >> 16) != PAGE_KEYBOARD || g.report_size > 16) return;
      KeyboardLayout* k = keyboard_for(out, g.report_id);
      if (!k || k->array_count >= KeyboardLayout::MAX_ARRAYS) return;
      k->arrays[k->array_count++] = {start, g.report_size,
                                     (uint8_t)(g.report_count > 255 ? 255 : g.report_count),
                                     (uint8_t)(umin & 0xFF)};
      k->valid = true;
    }
  }
}

}  // namespace

bool parse_report_descriptor(const uint8_t* desc, size_t len, InterfaceLayout& out) {
  out = InterfaceLayout{};
  memset(g_bitpos, 0, sizeof(g_bitpos));

  GlobalState g;
  GlobalState g_stack[4];
  int g_sp = 0;
  LocalState l;
  int depth = 0;
  App app = App::Other;

  size_t i = 0;
  while (i < len) {
    const uint8_t prefix = desc[i++];

    if (prefix == 0xFE) {  // long item: skip it
      if (i + 1 >= len) break;
      i += 2 + desc[i];
      continue;
    }

    uint8_t size = prefix & 0x03;
    if (size == 3) size = 4;
    const uint8_t type = (prefix >> 2) & 0x03;
    const uint8_t tag  = (prefix >> 4) & 0x0F;
    if (i + size > len) break;

    uint32_t u = 0;
    for (uint8_t b = 0; b < size; b++) u |= (uint32_t)desc[i + b] << (8 * b);
    int32_t s = (int32_t)u;
    if (size == 1) s = (int8_t)u;
    else if (size == 2) s = (int16_t)u;
    i += size;

    switch (type) {
      case TYPE_MAIN:
        switch (tag) {
          case MAIN_INPUT:
            handle_input(g, l, (uint8_t)u, app, out);
            break;
          case MAIN_OUTPUT:
          case MAIN_FEATURE:
            break;  // not needed; they have separate bit cursors per report type
          case MAIN_COLLECTION:
            if (depth == 0 && u == COLLECTION_APPLICATION) {
              uint32_t a = l.usage_for(0);
              uint16_t page = a >> 16, id = a & 0xFFFF;
              if (page == PAGE_GENERIC_DESKTOP && (id == GD_MOUSE || id == GD_POINTER)) app = App::Mouse;
              else if (page == PAGE_GENERIC_DESKTOP && (id == GD_KEYBOARD || id == GD_KEYPAD)) app = App::Keyboard;
              else app = App::Other;
            }
            depth++;
            break;
          case MAIN_END_COLLECTION:
            if (depth > 0) depth--;
            if (depth == 0) app = App::Other;
            break;
        }
        l.clear();
        break;

      case TYPE_GLOBAL:
        switch (tag) {
          case GLOBAL_USAGE_PAGE:   g.usage_page = (uint16_t)u; break;
          case GLOBAL_LOGICAL_MIN:  g.logical_min = s; break;
          case GLOBAL_LOGICAL_MAX:  break;
          case GLOBAL_REPORT_SIZE:  g.report_size = (uint8_t)u; break;
          case GLOBAL_REPORT_ID:    g.report_id = (uint8_t)u; out.uses_report_ids = true; break;
          case GLOBAL_REPORT_COUNT: g.report_count = (uint16_t)u; break;
          case GLOBAL_PUSH: if (g_sp < 4) g_stack[g_sp++] = g; break;
          case GLOBAL_POP:  if (g_sp > 0) g = g_stack[--g_sp]; break;
        }
        break;

      case TYPE_LOCAL: {
        // 4-byte usages carry their own page; shorter ones use the current page.
        uint32_t ext = (size == 4) ? u : (((uint32_t)g.usage_page << 16) | (u & 0xFFFF));
        switch (tag) {
          case LOCAL_USAGE:
            if (l.usage_count < MAX_LOCAL_USAGES) l.usages[l.usage_count++] = ext;
            break;
          case LOCAL_USAGE_MIN: l.usage_min = ext; l.has_min = true; break;
          case LOCAL_USAGE_MAX: l.usage_max = ext; l.has_max = true; break;
        }
        break;
      }
    }
  }

  // Drop layouts that turned out to be unusable (e.g. a "mouse" with no X/Y).
  int w = 0;
  for (int k = 0; k < out.mouse_count; k++)
    if (out.mice[k].valid && (out.mice[k].x.present() || out.mice[k].button_count))
      out.mice[w++] = out.mice[k];
  out.mouse_count = w;

  return out.mouse_count > 0 || out.keyboard_count > 0;
}

void make_boot_keyboard(InterfaceLayout& out) {
  out = InterfaceLayout{};
  KeyboardLayout& k = out.keyboards[0];
  k.valid = true;
  k.ranges[0] = {0, 0xE0, 8};          // byte 0: modifier bits
  k.range_count = 1;
  k.arrays[0] = {16, 8, 6, 0};         // bytes 2..7: six key codes (byte 1 reserved)
  k.array_count = 1;
  out.keyboard_count = 1;
}

void make_boot_mouse(InterfaceLayout& out) {
  out = InterfaceLayout{};
  MouseLayout& m = out.mice[0];
  m.valid = true;
  m.button_count = 5;                  // spec says 3, most mice send 5
  for (int b = 0; b < 5; b++) m.button_bit[b] = b;
  m.x     = {8, 8, true};
  m.y     = {16, 8, true};
  m.wheel = {24, 8, true};             // optional 4th byte, read_field() guards length
  out.mouse_count = 1;
}

uint32_t read_bits(const uint8_t* data, size_t len, uint16_t bit_offset, uint8_t bit_size) {
  if (bit_size == 0 || bit_size > 32) return 0;
  if ((size_t)bit_offset + bit_size > len * 8) return 0;
  uint64_t v = 0;
  const size_t first = bit_offset >> 3;
  const size_t last  = (bit_offset + bit_size - 1) >> 3;
  for (size_t b = first; b <= last; b++) v |= (uint64_t)data[b] << (8 * (b - first));
  v >>= (bit_offset & 7);
  if (bit_size < 32) v &= ((1ull << bit_size) - 1);
  return (uint32_t)v;
}

bool read_bit(const uint8_t* data, size_t len, uint16_t bit_offset) {
  return read_bits(data, len, bit_offset, 1) != 0;
}

int32_t read_field(const uint8_t* data, size_t len, const Field& f) {
  if (!f.present()) return 0;
  uint32_t v = read_bits(data, len, f.bit_offset, f.bit_size);
  if (f.is_signed && f.bit_size < 32 && (v & (1u << (f.bit_size - 1))))
    v |= ~((1u << f.bit_size) - 1);  // sign-extend
  return (int32_t)v;
}

}  // namespace hid
