// SPDX-License-Identifier: MIT
// Tests for darksister.compose: dead keys and Compose sequences from the system's tables. Skipped when the machine has no Compose table.
import std;
import darksister.compose;
#include "check.hpp"

using namespace darksister;

void runComposeTests() {
    // without a locale (or the C locale) nothing is composed and every key passes through
    {
        Compose c("");
        std::string t;
        CHECK(!c.available());
        CHECK(c.feed(0xfe51, t) == Compose::Result::Pass);   // dead_acute
    }
    Compose c("en_US.UTF-8");
    if (!c.available()) { std::println(std::cerr, "(no Compose table for en_US.UTF-8: the compose tests are skipped)"); return; }
    std::string t;
    CHECK(c.feed(0xfe51, t) == Compose::Result::Swallow);   // dead_acute starts a sequence
    CHECK(c.feed('e', t) == Compose::Result::Text);
    CHECK(t == "\xC3\xA9");                                  // é
    CHECK(c.feed(0xff20, t) == Compose::Result::Swallow);   // Multi_key
    CHECK(c.feed('o', t) == Compose::Result::Swallow);
    CHECK(c.feed('c', t) == Compose::Result::Text);
    CHECK(t == "\xC2\xA9");                                  // ©
    CHECK(c.feed('a', t) == Compose::Result::Pass);         // an ordinary key outside any sequence
    CHECK(c.feed(0xfe51, t) == Compose::Result::Swallow);
    CHECK(c.feed('x', t) == Compose::Result::Swallow);      // no such sequence: cancelled, the key is dropped
    CHECK(c.feed('x', t) == Compose::Result::Pass);         // and the next key is normal again
    CHECK(c.feed(0xffe1, t) == Compose::Result::Pass);      // Shift_L never takes part
}
