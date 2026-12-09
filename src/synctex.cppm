// SPDX-License-Identifier: MIT
// darksister.synctex - reads the `.synctex` / `.synctex.gz` file a TeX engine writes next to a PDF and answers the two questions an
// editor asks: which place in the PDF belongs to this source line (forward), and which source line is under this point of the PDF
// (backward). Positions are in PDF points (1/72 in) from the top-left corner of the page.
export module darksister.synctex;
import std;

export namespace darksister {

struct SyncRecord {
    int file = 0, line = 0, page = 1;
    float x = 0, y = 0, w = 0, h = 0;   // points
};

struct SyncPlace { int page = 1; float x = 0, y = 0, w = 0, h = 0; };
struct SyncSource { std::string file; int line = 0; };

class SyncTeX {
public:
    // Loads a .synctex or .synctex.gz file; false when it cannot be read or holds no records.
    bool load(const std::string& path);
    void clear() { records_.clear(); files_.clear(); loaded_.clear(); }
    bool empty() const { return records_.empty(); }
    const std::string& loadedPath() const { return loaded_; }
    // Parses the text of a synctex file (used by load, and by tests).
    void parse(std::string_view text);
    // The record on `line` of `file` (or the nearest line with one); `file` is matched by its name.
    std::optional<SyncPlace> forward(const std::string& file, int line) const;
    // The source line nearest to a point of a page.
    std::optional<SyncSource> backward(int page, float x, float y) const;

private:
    std::vector<SyncRecord> records_;
    std::unordered_map<int, std::string> files_;
    std::string loaded_;
    double unit_ = 1, mag_ = 1;
    // The input files of one document: map of tag -> path as the engine wrote it.
};

}  // namespace darksister
