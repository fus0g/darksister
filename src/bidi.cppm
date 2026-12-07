// SPDX-License-Identifier: MIT
// darksister.bidi - the Unicode Bidirectional Algorithm (UAX #9, Unicode 18): which parts of a line of text run right to left, and
// in what order its characters appear on screen. Pure functions on UTF-32 text; the text shaper builds on them.
export module darksister.bidi;
import std;

export namespace darksister {

enum class BidiClass : std::uint8_t { L, R, AL, EN, ES, ET, AN, CS, NSM, BN, B, S, WS, ON, LRE, LRO, RLE, RLO, PDF, LRI, RLI, FSI, PDI };

BidiClass bidiClass(char32_t cp);

// The paragraph direction: Auto takes it from the first strong character (rules P2 and P3).
enum class BidiBase { Auto, LeftToRight, RightToLeft };

struct BidiResult {
    int paragraphLevel = 0;               // 0: left to right, 1: right to left (of the first paragraph)
    std::vector<std::uint8_t> levels;     // the embedding level of each character, after rule L1; even = LTR, odd = RTL
    std::vector<bool> removed;            // characters the algorithm removes (explicit embeddings and overrides, PDF, BN): they have no level of their own
};

// Resolves the levels of `text` (one or more paragraphs; a paragraph separator ends a paragraph, the rest of the text is another).
BidiResult resolveBidi(std::span<const char32_t> text, BidiBase base = BidiBase::Auto);

// True when `text` can need more than left-to-right layout: it holds a right-to-left or Arabic letter, an Arabic number, or an
// explicit formatting character. Everything else is one left-to-right run (a quick test before the full algorithm).
bool needsBidi(std::span<const char32_t> text);

// Rule L2 for one line: the indices of its characters in display order (leftmost first), given their levels.
std::vector<int> visualOrder(std::span<const std::uint8_t> levels);

}  // namespace darksister
