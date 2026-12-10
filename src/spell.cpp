// SPDX-License-Identifier: MIT
// spell - implementation of module darksister.spell.
module;
#include <poll.h>
module darksister.spell;
import std;
import darksister.util;

namespace fs = std::filesystem;

namespace darksister {

bool SpellChecker::installed() { return findExecutable("hunspell").has_value(); }

std::vector<std::string> SpellChecker::languages() {
    std::vector<std::string> out;
    if (!installed()) return out;
    ProcessOptions o;
    o.argv = {"hunspell", "-D"};
    o.mergeStderr = true;
    const auto r = Process::runCapture(o, 5000);
    std::istringstream in(r.output);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] != '/') continue;
        std::string name = fs::path(line).filename().string();
        if (name.empty() || name.find('.') != std::string::npos || name.starts_with("hyph")) continue;
        if (!std::ranges::contains(out, name)) out.push_back(std::move(name));
    }
    std::ranges::sort(out);
    return out;
}

std::string SpellChecker::defaultLanguage() {
    const auto langs = languages();
    if (const char* l = std::getenv("LANG"); l && *l) {
        std::string want(l);
        if (const auto dot = want.find('.'); dot != std::string::npos) want.resize(dot);
        if (std::ranges::contains(langs, want)) return want;
        if (const auto us = want.find('_'); us != std::string::npos) {
            const std::string base = want.substr(0, us);
            for (const auto& c : langs) if (c.starts_with(base + "_")) return c;
        }
    }
    if (std::ranges::contains(langs, std::string("en_US"))) return "en_US";
    return langs.empty() ? std::string() : langs.front();
}

bool SpellChecker::start(const std::string& lang, bool tex, const std::string& personalFile) {
    stop();
    if (!installed() || lang.empty()) return false;
    ProcessOptions o;
    o.argv = {"hunspell", "-a", "-i", "utf-8", "-d", lang};
    if (tex) o.argv.insert(o.argv.begin() + 2, "-t");
    o.pipeStdin = true;
    o.mergeStderr = false;
    auto p = std::make_unique<Process>();
    if (auto r = p->start(o); !r) return false;
    proc_ = std::move(p);
    lang_ = lang;
    personal_ = personalFile;
    std::string banner;
    if (!readUntilBlank(banner, 1500) && banner.find('\n') == std::string::npos) { stop(); return false; }
    if (!personal_.empty()) {   // the user's own words, known to this session
        if (auto words = readFile(personal_)) {
            std::istringstream in(*words);
            std::string w;
            while (std::getline(in, w)) if (!w.empty() && w.find('\n') == std::string::npos) proc_->write("*" + w + "\n");
        }
    }
    clearCache();
    {
        std::lock_guard lk(mu_);
        quit_ = false;
    }
    worker_ = std::thread([this] { work(); });
    return true;
}

void SpellChecker::stop() {
    {
        std::lock_guard lk(mu_);
        quit_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable() && worker_.get_id() != std::this_thread::get_id()) worker_.join();
    {
        std::lock_guard lk(procMu_);
        if (proc_) { proc_->closeStdin(); proc_->terminate(true); proc_.reset(); }
    }
    clearCache();
}

void SpellChecker::work() {
    for (;;) {
        std::string line;
        std::uint64_t epoch;
        {
            std::unique_lock lk(mu_);
            cv_.wait(lk, [&] { return quit_ || !queue_.empty(); });
            if (quit_) return;
            line = std::move(queue_.back());   // the newest request first: it is what the user is looking at
            queue_.pop_back();
            epoch = epoch_;
        }
        auto misses = compute(line);
        {
            std::lock_guard lk(mu_);
            if (epoch == epoch_) { cache_.emplace(line, std::move(misses)); pending_.erase(line); }
        }
        ++gen_;
    }
}

// An answer is a few lines and then an empty line. The banner is a single line without one: it ends at the first newline.
bool SpellChecker::readUntilBlank(std::string& out, int timeoutMs) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        std::string chunk;
        const long n = proc_->read(chunk);
        if (n > 0) {
            out += chunk;
            if (out.starts_with("@(#)") && out.find('\n') != std::string::npos && out.find("\n\n") == std::string::npos && out.find('\n') == out.size() - 1) return true;   // the banner
            if (out == "\n" || out.ends_with("\n\n")) return true;
            continue;
        }
        if (n == 0) return false;   // the child is gone
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        pollfd pf{proc_->outFd(), POLLIN, 0};
        ::poll(&pf, 1, static_cast<int>(std::min<long long>(left, 50)));
    }
}

std::string SpellChecker::query(const std::string& line) {
    if (!proc_) return {};
    std::string text = line;
    std::ranges::replace(text, '\n', ' ');
    std::ranges::replace(text, '\r', ' ');
    if (!proc_->write("^" + text + "\n")) { stop(); return {}; }
    std::string out;
    if (!readUntilBlank(out, 800)) { if (!proc_->running()) stop(); return out; }
    return out;
}

std::vector<SpellChecker::Miss> SpellChecker::compute(const std::string& line) {
    std::vector<Miss> misses;
    std::string answer;
    {
        std::lock_guard lk(procMu_);
        answer = query(line);
    }
    std::istringstream in(answer);
    std::string l;
    while (std::getline(in, l)) {
        if (l.size() < 3 || (l[0] != '&' && l[0] != '#')) continue;
        std::istringstream f(l.substr(2));
        std::string word;
        f >> word;
        int count = 0, off = 0;
        if (l[0] == '&') { f >> count; std::string o; f >> o; off = std::atoi(o.c_str()); }
        else f >> off;
        if (off >= 1) misses.push_back({off - 1, static_cast<int>(word.size())});   // offsets count the leading '^'
    }
    return misses;
}

static bool hasLetters(const std::string& line) { return line.find_first_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\x80") != std::string::npos; }

const std::vector<SpellChecker::Miss>& SpellChecker::check(const std::string& line) {
    static const std::vector<Miss> none;
    if (!proc_ || !hasLetters(line)) return none;
    {
        std::lock_guard lk(mu_);
        if (const auto it = cache_.find(line); it != cache_.end()) return it->second;
        if (cache_.size() > 6000) { cache_.clear(); ++epoch_; }
    }
    auto misses = compute(line);
    std::lock_guard lk(mu_);
    return cache_.emplace(line, std::move(misses)).first->second;
}

bool SpellChecker::lookup(const std::string& line, std::vector<Miss>& out) {
    out.clear();
    if (!proc_ || !hasLetters(line)) return true;
    std::lock_guard lk(mu_);
    if (const auto it = cache_.find(line); it != cache_.end()) { out = it->second; return true; }
    if (cache_.size() > 6000) { cache_.clear(); ++epoch_; }
    if (pending_.insert(line).second) {
        queue_.push_back(line);
        if (queue_.size() > 400) { pending_.erase(queue_.front()); queue_.pop_front(); }   // scrolled far past: the oldest are of no interest
        cv_.notify_one();
    }
    return false;
}

std::vector<std::string> SpellChecker::suggest(const std::string& word, std::size_t max) {
    std::vector<std::string> out;
    std::string answer;
    {
        std::lock_guard lk(procMu_);
        answer = query(word);
    }
    std::istringstream in(answer);
    std::string l;
    while (std::getline(in, l)) {
        if (l.empty() || l[0] != '&') continue;
        const auto colon = l.find(": ");
        if (colon == std::string::npos) continue;
        std::string_view rest = std::string_view(l).substr(colon + 2);
        while (!rest.empty() && out.size() < max) {
            const auto comma = rest.find(", ");
            out.emplace_back(rest.substr(0, comma));
            if (comma == std::string_view::npos) break;
            rest.remove_prefix(comma + 2);
        }
        break;
    }
    return out;
}

void SpellChecker::add(const std::string& word) {
    if (word.empty()) return;
    ignore(word);
    if (personal_.empty()) return;
    std::error_code ec;
    fs::create_directories(fs::path(personal_).parent_path(), ec);
    std::ofstream f(personal_, std::ios::app);
    f << word << '\n';
}

void SpellChecker::ignore(const std::string& word) {
    if (!proc_ || word.empty()) return;
    {
        std::lock_guard lk(procMu_);
        proc_->write("@" + word + "\n");   // '@' accepts the word for this session only
    }
    clearCache();
}

}  // namespace darksister
