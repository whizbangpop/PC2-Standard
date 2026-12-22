// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// The small part of Unicode that PC2 depends on. The tables are built in, so
// every platform wraps and measures text identically.
#pragma once
#include <string>
#include <string_view>

namespace pc2 {

const char* unicodeVersion();

// Strict UTF-8 decoding: false for overlong forms, surrogates and truncation.
bool decodeUtf8(std::string_view in, std::u32string& out);
std::string encodeUtf8(std::u32string_view in);

std::u32string nfc(const std::u32string& in);

int cellWidth(char32_t c);              // SPEC 7.2: 0, 1 or 2
int cells(std::u32string_view text);
bool isForbiddenControl(char32_t c);    // SPEC 3.1: controls (not tab), U+2028, U+2029

}  // namespace pc2
