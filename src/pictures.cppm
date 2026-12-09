// SPDX-License-Identifier: MIT
// darksister.pictures - a keyed cache of pictures on top of the colour image atlas. Programs put decoded pictures in under
// their own keys and ask for the atlas region of the ones they draw this frame; a picture that is not resident yet is packed into
// the atlas on demand, the least recently used decoded pictures are dropped when the memory limit is hit. When a frame needs more
// than the atlas holds, the atlas is emptied at the end of the frame and the next frame packs just what it draws.
export module darksister.pictures;
import std;
import darksister.image;
export namespace darksister {

class PictureCache {
public:
    using Key = std::uint64_t;
    ImageAtlas atlas;   // hand `&cache.atlas` to Renderer::setPictures

    explicit PictureCache(std::size_t maxBytes = 256u << 20) : maxBytes_(maxBytes) {}

    // Stores (or replaces) the picture under `key`.
    void put(Key key, Image img);
    bool has(Key key) const { return items_.contains(key); }
    void erase(Key key);
    void clear() { items_.clear(); lru_.clear(); bytes_ = 0; atlas.clear(); resident_ = 0; }
    // Size of a stored picture in pixels ({0, 0} when unknown).
    std::pair<int, int> size(Key key) const;

    // Call at the start of a frame, before the first region().
    void beginFrame() { ++frame_; overflow_ = false; }
    // The atlas region of the picture, packing it first when needed. nullopt when there is no such picture or the atlas is full
    // for this frame (it is then emptied by endFrame() and the frame must be drawn again: see endFrame()).
    std::optional<ImageAtlas::Region> region(Key key);
    // Call after drawing. True when the atlas ran full: pictures drawn this frame are missing, redraw at once.
    bool endFrame();

private:
    struct Item {
        Image img;
        std::optional<ImageAtlas::Region> region;
        std::uint64_t epoch = 0, used = 0;
        std::list<Key>::iterator lruPos;
    };
    void touch(Item& it, Key key);
    void trim();
    std::unordered_map<Key, Item> items_;
    std::list<Key> lru_;   // front: most recently used
    std::size_t bytes_ = 0, maxBytes_;
    std::uint64_t frame_ = 0;
    std::uint64_t resident_ = 0;
    bool overflow_ = false;
};

}  // namespace darksister
