// SPDX-License-Identifier: MIT
// darksister.compose - compose and dead keys.
//
// "dead acute, e" -> é, "Compose, o, c" -> ©. The sequences come from the system's Compose tables for the user's locale, read by
// libxkbcommon; without a table (or in the C locale) every key passes through unchanged. Both windowing backends use it, so a
// keyboard behaves the same on Wayland and X11.
module;
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>
export module darksister.compose;
import std;

export namespace darksister {

class Compose {
public:
    enum class Result {
        Pass,      // not part of a sequence: handle the key as usual
        Swallow,   // part of a sequence in progress (or one that was cancelled): the key produces nothing
        Text,      // the sequence is complete: `text` holds the result
    };
    // `locale` is what LC_ALL / LC_CTYPE / LANG say ("" means the C locale).
    explicit Compose(const std::string& locale);
    ~Compose();
    Compose(const Compose&) = delete;
    Compose& operator=(const Compose&) = delete;

    bool available() const { return state_ != nullptr; }
    // Feed the keysym of a key that was pressed (before any other interpretation of it).
    Result feed(std::uint32_t keysym, std::string& text);
    void reset();

private:
    xkb_context* ctx_ = nullptr;
    xkb_compose_table* table_ = nullptr;
    xkb_compose_state* state_ = nullptr;
};

// The locale name from the environment, as setlocale would pick it.
std::string environmentLocale();

}  // namespace darksister
