// SPDX-License-Identifier: MIT
// compose - implementation of module darksister.compose.
module;
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>
#include <cstdlib>
module darksister.compose;
import std;

namespace darksister {

std::string environmentLocale() {
    for (const char* name : {"LC_ALL", "LC_CTYPE", "LANG"})
        if (const char* v = std::getenv(name); v && *v) return v;
    return {};
}

Compose::Compose(const std::string& locale) {
    if (locale.empty() || locale == "C" || locale == "POSIX") return;
    ctx_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!ctx_) return;
    table_ = xkb_compose_table_new_from_locale(ctx_, locale.c_str(), XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (table_) state_ = xkb_compose_state_new(table_, XKB_COMPOSE_STATE_NO_FLAGS);
}

Compose::~Compose() {
    if (state_) xkb_compose_state_unref(state_);
    if (table_) xkb_compose_table_unref(table_);
    if (ctx_) xkb_context_unref(ctx_);
}

void Compose::reset() { if (state_) xkb_compose_state_reset(state_); }

Compose::Result Compose::feed(std::uint32_t keysym, std::string& text) {
    if (!state_) return Result::Pass;
    if (xkb_compose_state_feed(state_, keysym) != XKB_COMPOSE_FEED_ACCEPTED) return Result::Pass;   // modifiers and the like
    switch (xkb_compose_state_get_status(state_)) {
        case XKB_COMPOSE_COMPOSING: return Result::Swallow;
        case XKB_COMPOSE_CANCELLED: xkb_compose_state_reset(state_); return Result::Swallow;
        case XKB_COMPOSE_COMPOSED: {
            char buf[64];
            const int n = xkb_compose_state_get_utf8(state_, buf, sizeof buf);
            xkb_compose_state_reset(state_);
            if (n <= 0) return Result::Swallow;
            text.assign(buf, static_cast<std::size_t>(n));
            return Result::Text;
        }
        default: return Result::Pass;   // nothing in progress
    }
}

}  // namespace darksister
