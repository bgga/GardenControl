#include "gc/display_canvas.hpp"

#include <algorithm>

namespace gc {

// Next code point from UTF-8. Damaged input yields '?' and always advances.
static uint32_t next_char(const std::string& s, size_t& i) {
    const auto b = static_cast<uint8_t>(s[i++]);
    if (b < 0x80) return b;
    size_t more = 0;
    uint32_t c = 0;
    if ((b & 0xE0) == 0xC0) { more = 1; c = b & 0x1Fu; }
    else if ((b & 0xF0) == 0xE0) { more = 2; c = b & 0x0Fu; }
    else if ((b & 0xF8) == 0xF0) { more = 3; c = b & 0x07u; }
    else return '?';
    while (more--) {
        if (i >= s.size() || (static_cast<uint8_t>(s[i]) & 0xC0) != 0x80) return '?';
        c = c << 6 | (static_cast<uint8_t>(s[i++]) & 0x3Fu);
    }
    return c;
}

static const uint8_t* find_glyph(const Font& f, uint32_t c) {
    if (!f.bits) return nullptr;
    const size_t size = static_cast<size_t>(f.h) * ((f.w + 7u) / 8u);
    for (uint8_t i = 0; i < f.n_ranges; ++i) {
        const GlyphRange& r = f.ranges[i];
        if (c >= r.first && c < static_cast<uint32_t>(r.first) + r.count) return f.bits + (r.offset + (c - r.first)) * size;
    }
    return nullptr;
}

void Canvas::pixel(int x, int y, bool on) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    uint8_t& b = frame_[static_cast<size_t>(y / 8) * kWidth + static_cast<size_t>(x)];
    const auto m = static_cast<uint8_t>(1u << (y % 8));
    b = static_cast<uint8_t>(on ? b | m : b & ~m);
}

bool Canvas::get(int x, int y) const {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return false;
    return (frame_[static_cast<size_t>(y / 8) * kWidth + static_cast<size_t>(x)] >> (y % 8)) & 1u;
}

void Canvas::hline(int x0, int x1, int y, bool on) {
    for (int x = std::max(x0, 0); x <= std::min(x1, kWidth - 1); ++x) pixel(x, y, on);
}

void Canvas::vline(int x, int y0, int y1, bool on) {
    for (int y = std::max(y0, 0); y <= std::min(y1, kHeight - 1); ++y) pixel(x, y, on);
}

void Canvas::rect(int x0, int y0, int x1, int y1) {
    hline(x0, x1, y0);
    hline(x0, x1, y1);
    vline(x0, y0, y1);
    vline(x1, y0, y1);
}

void Canvas::fill(int x0, int y0, int x1, int y1, bool on) {
    for (int y = std::max(y0, 0); y <= std::min(y1, kHeight - 1); ++y) hline(x0, x1, y, on);
}

void Canvas::text(int x, int y, const std::string& s, const Font& f, bool on) {
    const int stride = (f.w + 7) / 8;
    for (size_t i = 0; i < s.size() && x < kWidth; x += f.w) {
        const uint8_t* g = find_glyph(f, next_char(s, i));
        if (!g) g = find_glyph(f, '?');
        if (!g) continue;  // the digit fonts have no '?'
        for (int gy = 0; gy < f.h; ++gy)
            for (int gx = 0; gx < f.w; ++gx)
                if (g[gy * stride + gx / 8] >> (7 - gx % 8) & 1) pixel(x + gx, y + gy, on);
    }
}

void Canvas::text_right(int x1, int y, const std::string& s, const Font& f, bool on) {
    text(x1 - text_width(s, f), y, s, f, on);
}

void Canvas::text_center(int y, const std::string& s, const Font& f, bool on) {
    text((kWidth - text_width(s, f)) / 2, y, s, f, on);
}

size_t text_length(const std::string& s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); ++n) next_char(s, i);
    return n;
}

int text_width(const std::string& s, const Font& f) { return static_cast<int>(text_length(s)) * f.w; }

std::string text_fit(const std::string& s, size_t max_chars) {
    size_t i = 0;
    for (size_t n = 0; i < s.size() && n < max_chars; ++n) next_char(s, i);
    std::string out = s.substr(0, i);
    while (i < s.size() && !out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace gc
