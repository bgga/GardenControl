// 128x64 one-bit image in the memory layout of the SH1106 and SSD1306: 8 pages of 128 bytes, each byte a column of 8
// pixels with the topmost one in bit 0 (ADR-061). Drawing outside the image is clipped.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace gc {

struct GlyphRange {
    uint16_t first;
    uint16_t count;
    uint16_t offset;  // index of the first glyph
};

// Fixed-width bitmap font (display_font.cpp). Rows are padded to whole bytes, leftmost pixel in the highest bit.
struct Font {
    uint8_t w;
    uint8_t h;
    uint8_t n_ranges;
    const GlyphRange* ranges;
    const uint8_t* bits;
};
extern const Font kFontSmall;   // 6x12, 21 characters per line
extern const Font kFontMedium;  // 8x17 bold, 16 characters per line
extern const Font kFontBig;     // 16x21 bold, digits and " %,-.:"
extern const Font kFontHuge;    // 22x29 bold, the same characters

class Canvas {
public:
    static constexpr int kWidth = 128;
    static constexpr int kHeight = 64;
    static constexpr int kPages = kHeight / 8;
    static constexpr size_t kBytes = static_cast<size_t>(kWidth) * kPages;
    using Frame = std::array<uint8_t, kBytes>;

    void clear() { frame_.fill(0); }
    void pixel(int x, int y, bool on = true);
    bool get(int x, int y) const;
    void hline(int x0, int x1, int y, bool on = true);
    void vline(int x, int y0, int y1, bool on = true);
    void rect(int x0, int y0, int x1, int y1);              // outline, corners included
    void fill(int x0, int y0, int x1, int y1, bool on = true);
    // UTF-8 text with its cell at (x, y). Characters missing in the font are drawn as '?'.
    void text(int x, int y, const std::string& s, const Font& f, bool on = true);
    void text_right(int x1, int y, const std::string& s, const Font& f, bool on = true);  // ends before x1
    void text_center(int y, const std::string& s, const Font& f, bool on = true);
    const Frame& frame() const { return frame_; }

private:
    Frame frame_{};
};

size_t text_length(const std::string& s);                 // characters, not bytes
int text_width(const std::string& s, const Font& f);
std::string text_fit(const std::string& s, size_t max_chars);  // cut at a character boundary, no trailing space

}  // namespace gc
