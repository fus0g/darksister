// SPDX-License-Identifier: MIT
// darksister.layout - a flexbox-style layout engine.
//
// A Tree of nodes with a Style each (direction, grow / shrink / basis, gap, padding, margin, alignment, min / max sizes, percentages,
// absolute positioning). `compute` assigns every node a rectangle. Sizes are border-box (padding is inside width / height), lengths are
// logical pixels, rectangles are relative to the parent's border box.
//
// It only does arithmetic: nothing here knows about drawing, windows or fonts. Leaves that have a content size of their own (text, images)
// give a MeasureFn. Nodes are cached: changing a style or a measure marks the node and its ancestors dirty, and `compute` redoes only the
// dirty branches whose size changed (a clean subtree given the same size keeps its result), so a frame in which nothing changed costs nothing.
export module darksister.layout;
import std;
import darksister.geometry;

export namespace darksister::layout {

using NodeId = std::uint32_t;
inline constexpr NodeId kNone = std::numeric_limits<NodeId>::max();

enum class Direction : std::uint8_t { Row, Column };
enum class Justify : std::uint8_t { Start, Center, End, SpaceBetween, SpaceAround, SpaceEvenly };
enum class Align : std::uint8_t { Start, Center, End, Stretch };
enum class Position : std::uint8_t { Relative, Absolute };   // Absolute: out of the flow, placed by `inset` in the parent's box

struct Length {
    enum class Kind : std::uint8_t { Auto, Px, Percent };
    Kind kind = Kind::Auto;
    float value = 0;
    static constexpr Length px(float v) { return {Kind::Px, v}; }
    static constexpr Length percent(float v) { return {Kind::Percent, v}; }   // percent(50) is half of the parent
    static constexpr Length autoLength() { return {}; }
    constexpr bool isAuto() const { return kind == Kind::Auto; }
    friend constexpr bool operator==(const Length&, const Length&) = default;
};

struct Edges {
    float left = 0, top = 0, right = 0, bottom = 0;
    static constexpr Edges all(float v) { return {v, v, v, v}; }
    static constexpr Edges xy(float x, float y) { return {x, y, x, y}; }
    constexpr float horizontal() const { return left + right; }
    constexpr float vertical() const { return top + bottom; }
    friend constexpr bool operator==(const Edges&, const Edges&) = default;
};

struct Size { float w = 0, h = 0; };

struct Style {
    Direction direction = Direction::Row;
    bool wrap = false;                       // start a new line when the items do not fit
    Justify justify = Justify::Start;        // along the main axis
    Align alignItems = Align::Stretch;       // across, for every item ...
    std::optional<Align> alignSelf;          // ... unless the item says otherwise
    float grow = 0, shrink = 1;
    Length basis;                            // the starting main size; auto: the width / height, else the content
    Length width, height;
    float minWidth = 0, minHeight = 0;
    float maxWidth = std::numeric_limits<float>::infinity(), maxHeight = std::numeric_limits<float>::infinity();
    Edges margin, padding;
    float columnGap = 0, rowGap = 0;         // between items in a row / between rows (and the reverse for columns)
    Position position = Position::Relative;
    Length left, top, right, bottom;         // for Absolute
    friend bool operator==(const Style&, const Style&) = default;
};

// The content size of a leaf. `availW` / `availH` are the room the leaf has (infinity: no limit, give the natural size).
// Text that wraps returns the width it used and the height that takes.
using MeasureFn = std::function<Size(float availW, float availH)>;

class Tree {
public:
    Tree();
    ~Tree();
    Tree(Tree&&) noexcept;
    Tree& operator=(Tree&&) noexcept;

    NodeId add(const Style& style = {}, NodeId parent = kNone, MeasureFn measure = {});
    void remove(NodeId node);                       // and its subtree
    void setStyle(NodeId node, const Style& style);   // the same style again changes nothing (set it every frame freely)
    const Style& style(NodeId node) const;
    void setMeasure(NodeId node, MeasureFn measure);
    void markDirty(NodeId node);                    // the content behind a MeasureFn changed
    void append(NodeId parent, NodeId child);       // moves `child` to the end of `parent`'s children
    NodeId parent(NodeId node) const;
    std::span<const NodeId> children(NodeId node) const;

    // Lays out the tree under `root`, which gets `availW` x `availH` (unless its own width / height say otherwise). Does nothing when
    // nothing changed since the last call with the same size.
    void compute(NodeId root, float availW, float availH);

    Rect rect(NodeId node) const;                   // relative to the parent
    Rect absolute(NodeId node) const;               // relative to the root
    // `absolute`, with edges on whole pixels at `scale`: neighbours share an edge instead of leaving a gap or overlapping.
    Rect pixels(NodeId node, float scale = 1.0f) const;
    bool dirty(NodeId node) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace darksister::layout
