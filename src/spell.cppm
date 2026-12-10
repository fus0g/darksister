// SPDX-License-Identifier: MIT
// darksister.spell — spell checking through a persistent `hunspell -a` child process (the Ispell pipe protocol). No library is
// linked: if hunspell is missing, `available()` is false and nothing is flagged. TeX mode (`-t`) makes it skip commands.
export module darksister.spell;
import std;
import darksister.process;

export namespace darksister {

class SpellChecker {
public:
    struct Miss { int col = 0, len = 0; };   // byte range in the line

    SpellChecker() = default;
    ~SpellChecker() { stop(); }
    SpellChecker(const SpellChecker&) = delete;
    SpellChecker& operator=(const SpellChecker&) = delete;

    static bool installed();
    // Language codes of the installed hunspell dictionaries ("en_US", "de_DE", ...).
    static std::vector<std::string> languages();
    // The dictionary that matches $LANG when there is one, otherwise en_US, otherwise the first installed.
    static std::string defaultLanguage();

    // Starts (or restarts) the checker. `tex` skips LaTeX commands. `personalFile` holds the words the user added, one per line.
    bool start(const std::string& lang, bool tex, const std::string& personalFile = {});
    void stop();
    bool available() const { return proc_ != nullptr; }
    const std::string& language() const { return lang_; }

    // The misspelled words of a line. Results are cached per line text, so calling it for every visible line each frame is cheap.
    const std::vector<Miss>& check(const std::string& line);
    // Like check() but never waits for hunspell: true with the answer when the line is known, false when it is not (yet). An unknown
    // line is queued (newest first) and answered by a worker thread; generation() changes whenever answers arrive, so redraw then.
    bool lookup(const std::string& line, std::vector<Miss>& out);
    std::uint64_t generation() const { return gen_.load(); }
    // Replacements for a word, best first.
    std::vector<std::string> suggest(const std::string& word, std::size_t max = 8);
    // Remembers a word for good (appended to the personal file) or for this session only.
    void add(const std::string& word);
    void ignore(const std::string& word);
    // Drops what was learnt about lines (after add / ignore).
    void clearCache() { std::lock_guard lk(mu_); cache_.clear(); pending_.clear(); queue_.clear(); ++epoch_; }

private:
    std::string query(const std::string& line);   // the raw answer to one line; empty when the child is gone
    bool readUntilBlank(std::string& out, int timeoutMs);

    std::vector<Miss> compute(const std::string& line);   // asks hunspell (waits); the process lock is taken inside
    void work();

    std::unique_ptr<Process> proc_;
    std::string lang_, personal_;
    std::unordered_map<std::string, std::vector<Miss>> cache_;
    std::mutex mu_;                  // cache_, pending_, queue_, quit_, epoch_
    std::recursive_mutex procMu_;    // the hunspell child
    std::condition_variable cv_;
    std::thread worker_;
    std::deque<std::string> queue_;
    std::unordered_set<std::string> pending_;
    bool quit_ = false;
    std::uint64_t epoch_ = 0;
    std::atomic<std::uint64_t> gen_{0};
};

}  // namespace darksister
