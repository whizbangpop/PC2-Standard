// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "unicode.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <utility>

namespace pc2 {
namespace {

struct Range { uint32_t first, last; };
struct ClassRange { uint32_t first, last, cls; };
struct Decomposition { uint32_t code, a, b, composes; };

#include "unicode_tables.inc"

template <class T, size_t N>
const T* findRange(const T (&table)[N], uint32_t c) {
    auto it = std::upper_bound(std::begin(table), std::end(table), c,
                               [](uint32_t v, const T& r) { return v < r.first; });
    if (it == std::begin(table)) return nullptr;
    --it;
    return c <= it->last ? it : nullptr;
}

int combiningClass(char32_t c) {
    const ClassRange* r = findRange(kCombining, c);
    return r ? int(r->cls) : 0;
}

constexpr uint32_t SBase = 0xAC00, LBase = 0x1100, VBase = 0x1161, TBase = 0x11A7;
constexpr uint32_t LCount = 19, VCount = 21, TCount = 28, NCount = VCount * TCount, SCount = LCount * NCount;

void decompose(char32_t c, std::u32string& out) {
    if (c - SBase < SCount) {
        uint32_t s = c - SBase;
        out += char32_t(LBase + s / NCount);
        out += char32_t(VBase + s % NCount / TCount);
        if (s % TCount) out += char32_t(TBase + s % TCount);
        return;
    }
    auto it = std::lower_bound(std::begin(kDecompositions), std::end(kDecompositions), uint32_t(c),
                               [](const Decomposition& d, uint32_t v) { return d.code < v; });
    if (it == std::end(kDecompositions) || it->code != c) {
        out += c;
        return;
    }
    decompose(it->a, out);
    if (it->b) decompose(it->b, out);
}

char32_t compose(char32_t a, char32_t b) {
    if (a - LBase < LCount && b - VBase < VCount)
        return SBase + ((a - LBase) * VCount + (b - VBase)) * TCount;
    if (a - SBase < SCount && (a - SBase) % TCount == 0 && b > TBase && b < TBase + TCount)
        return a + (b - TBase);
    static const auto pairs = [] {
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> m;
        for (const Decomposition& d : kDecompositions)
            if (d.composes) m[{d.a, d.b}] = d.code;
        return m;
    }();
    auto it = pairs.find({a, b});
    return it == pairs.end() ? 0 : it->second;
}

}  // namespace

const char* unicodeVersion() { return PC2_UNICODE_VERSION; }

bool decodeUtf8(std::string_view in, std::u32string& out) {
    out.clear();
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        unsigned char b = in[i];
        int extra = b < 0x80 ? 0 : (b >> 5) == 6 ? 1 : (b >> 4) == 14 ? 2 : (b >> 3) == 30 ? 3 : -1;
        if (extra < 0 || i + extra >= in.size()) return false;
        char32_t c = extra == 0 ? b : b & (0x3F >> extra);
        for (int k = 1; k <= extra; ++k) {
            unsigned char n = in[i + k];
            if ((n >> 6) != 2) return false;
            c = (c << 6) | (n & 0x3F);
        }
        static const char32_t lowest[] = {0, 0x80, 0x800, 0x10000};
        if (c < lowest[extra] || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return false;
        out += c;
        i += extra + 1;
    }
    return true;
}

std::string encodeUtf8(std::u32string_view in) {
    std::string out;
    out.reserve(in.size());
    for (char32_t c : in) {
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xC0 | c >> 6);
            out += char(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += char(0xE0 | c >> 12);
            out += char(0x80 | (c >> 6 & 0x3F));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xF0 | c >> 18);
            out += char(0x80 | (c >> 12 & 0x3F));
            out += char(0x80 | (c >> 6 & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

std::u32string nfc(const std::u32string& in) {
    // Nothing below U+0300 combines or decomposes differently under NFC.
    if (std::all_of(in.begin(), in.end(), [](char32_t c) { return c < 0x300; })) return in;
    std::u32string d;
    d.reserve(in.size());
    for (char32_t c : in) decompose(c, d);
    // Canonical ordering of each run of combining marks.
    for (size_t i = 0; i < d.size();) {
        if (!combiningClass(d[i])) { ++i; continue; }
        size_t j = i;
        while (j < d.size() && combiningClass(d[j])) ++j;
        std::stable_sort(d.begin() + i, d.begin() + j,
                         [](char32_t a, char32_t b) { return combiningClass(a) < combiningClass(b); });
        i = j;
    }
    std::u32string out;
    out.reserve(d.size());
    size_t starter = std::u32string::npos;
    int last = -1;   // class of the previous character kept since the starter; -1 = none
    for (char32_t c : d) {
        int cls = combiningClass(c);
        if (starter != std::u32string::npos && last < cls) {
            if (char32_t joined = compose(out[starter], c)) {
                out[starter] = joined;
                continue;
            }
        }
        if (cls == 0) {
            starter = out.size();
            last = -1;
        } else {
            last = cls;
        }
        out += c;
    }
    return out;
}

int cellWidth(char32_t c) {
    if (c >= 0x20 && c < 0x7F) return 1;
    if (findRange(kZeroWidth, c)) return 0;
    return findRange(kWide, c) ? 2 : 1;
}

int cells(std::u32string_view text) {
    int n = 0;
    for (char32_t c : text) n += cellWidth(c);
    return n;
}

bool isForbiddenControl(char32_t c) {
    return (c < 0x20 && c != '\t') || (c >= 0x7F && c < 0xA0) || c == 0x2028 || c == 0x2029;
}

}  // namespace pc2
