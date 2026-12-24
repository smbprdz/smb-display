#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace smb {

// Half-open rectangles. A pixel (x,y) has its centre at (x+.5,y+.5).
struct Point {
    double x{}, y{};
    bool operator==(const Point&) const = default;
};
constexpr Point operator+(Point a, Point b) { return {a.x+b.x, a.y+b.y}; }
constexpr Point operator-(Point a, Point b) { return {a.x-b.x, a.y-b.y}; }
constexpr Point operator*(Point a, double k) { return {a.x*k, a.y*k}; }

struct Rect {
    double l{}, t{}, r{}, b{};
    double width() const { return r-l; }
    double height() const { return b-t; }
    Point centre() const { return {(l+r)/2, (t+b)/2}; }
    bool has(Point p) const { return p.x>=l && p.x<r && p.y>=t && p.y<b; }
    bool includes(Rect q) const { return q.l>=l && q.r<=r && q.t>=t && q.b<=b; }
    bool overlaps(Rect q) const { return l<q.r && q.l<r && t<q.b && q.t<b; }
    bool operator==(const Rect&) const = default;
};

enum class Edge : unsigned { Left, Right, Top, Bottom, None };
constexpr unsigned index(Edge e) { return static_cast<unsigned>(e); }
constexpr bool side(Edge e) { return e==Edge::Left || e==Edge::Right; }
constexpr std::size_t maxBlocks=16;

struct Tuning {
    std::array<bool,3> portals{true,true,true};
    double speed=1;         // rear-screen gain, including the remainder of a crossing
    double threshold=0;     // outward pressure required to enter, in source pixels
    double hysteresis=2;    // suppress immediate reversals in a narrow band
    bool operator==(const Tuning&) const = default;
};

struct Calibration {
    Rect face{.31,.46,.69,.80};  // usable projection, including the tangential ranges
    Rect frame{.30,.45,.70,.84};
    Rect base{.28,.84,.72,1};
    bool baseOn=true;
    std::vector<Rect> extra;
    bool operator==(const Calibration&) const = default;
};

// A virtual seam joins a visible interval on the host to the opposite
// edge of an extra monitor. Coordinates are physical desktop pixels.
struct Seam {
    Rect host, guest;
    Edge edge=Edge::None;
    double first{},last{};
    bool operator==(const Seam&) const = default;
};
constexpr Edge opposite(Edge e) {
    return e==Edge::None?e:Edge(index(e)^1u);
}
struct Layout {
    Rect rear, front, face, frame, base;
    bool baseOn{};
    std::vector<Rect> extra;
    Tuning tuning;
    std::vector<Seam> seams;
    const Seam* guestAt(Point p) const noexcept;
    bool hidden(Point p) const;
    bool visible(Point p) const;
};
enum class Issue { Ok, Screen, Rectangle, Containment, Portal, Block, Parameters, Docking };
Issue validate(Rect rear, Rect front, const Calibration& c, const Tuning& t);
Rect project(Rect host, Rect normalized);
Rect normalize(Rect host, Rect absolute);
Layout makeLayout(Rect rear, Rect front, const Calibration& c, const Tuning& t);

struct Motion {
    Edge lock=Edge::None;
    Edge pressing=Edge::None;
    double pressure=0, travelled=0;
    bool lockOnFront=false;
    void reset() { *this={}; }
};
struct Result {
    Point position{};
    Edge portal=Edge::None;
    int crossings=0;
    bool adjusted=false;
    bool stopped=false;
};
Point escape(const Layout& layout, Point p) noexcept;
Result move(const Layout& layout, Motion& state, Point p, Point delta) noexcept;
// Convert the native delta to desktop pixels, retaining fractional local gain.
Result advance(const Layout&,Motion&,Point origin,Point nativeDelta) noexcept;

} // namespace smb
