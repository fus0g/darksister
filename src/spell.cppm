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
    // Replacements for a word, best first.
    std::vector<std::string> suggest(const std::string& word, std::size_t max = 8);
    // Remembers a word for good (appended to the personal file) or for this session only.
    void add(const std::string& word);
    void ignore(const std::string& word);
    // Drops what was learnt about lines (after add / ignore).
    void clearCache() { cache_.clear(); }

private:
    std::string query(const std::string& line);   // the raw answer to one line; empty when the child is gone
    bool readUntilBlank(std::string& out, int timeoutMs);

    std::unique_ptr<Process> proc_;
    std::string lang_, personal_;
    std::unordered_map<std::string, std::vector<Miss>> cache_;
};

}  // namespace darksister
