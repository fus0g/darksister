// SPDX-License-Identifier: MIT
// pictures - implementation of module darksister.pictures.
module darksister.pictures;
import std;
import darksister.image;

namespace darksister {

void PictureCache::put(Key key, Image img) {
    erase(key);
    bytes_ += img.rgba.size();
    lru_.push_front(key);
    Item it;
    it.img = std::move(img);
    it.lruPos = lru_.begin();
    items_.emplace(key, std::move(it));
    trim();
}

void PictureCache::erase(Key key) {
    const auto f = items_.find(key);
    if (f == items_.end()) return;
    bytes_ -= f->second.img.rgba.size();
    lru_.erase(f->second.lruPos);
    items_.erase(f);
}

std::pair<int, int> PictureCache::size(Key key) const {
    const auto f = items_.find(key);
    return f == items_.end() ? std::pair{0, 0} : std::pair{f->second.img.w, f->second.img.h};
}

void PictureCache::touch(Item& it, Key key) {
    lru_.erase(it.lruPos);
    lru_.push_front(key);
    it.lruPos = lru_.begin();
}

void PictureCache::trim() {
    while (bytes_ > maxBytes_ && lru_.size() > 1) {
        const Key victim = lru_.back();
        if (items_.at(victim).used == frame_) break;   // never drop what this frame draws
        erase(victim);
    }
}

std::optional<ImageAtlas::Region> PictureCache::region(Key key) {
    const auto f = items_.find(key);
    if (f == items_.end()) return std::nullopt;
    Item& it = f->second;
    it.used = frame_;
    touch(it, key);
    if (it.region && it.epoch == atlas.epoch()) return it.region;
    it.region = atlas.add(it.img);
    it.epoch = atlas.epoch();
    if (!it.region) { overflow_ = true; return std::nullopt; }
    return it.region;
}

bool PictureCache::endFrame() {
    if (!overflow_) return false;
    atlas.clear();   // every region handed out before is void now; the next frame packs what it draws
    for (auto& [k, it] : items_) it.region.reset();
    overflow_ = false;
    return true;
}

}  // namespace darksister
