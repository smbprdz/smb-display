#pragma once
#include "config.hpp"
#include <optional>

namespace smb {
enum Layer : int { Notebook=0, Extra=1 };
enum Handle : int { Pan=0, West=1, North=2, East=4, South=8, Outside=16, Draw=32 };
struct Selection {
    Settings settings;
    int layer=Notebook;
};
// A sandbox driven only by movements in the drawing. No system cursor calls.
class Preview {
    Layout layout_;
    Motion state_;
    Point previous_{};
public:
    Point position{};
    int crossings=0;
    bool blocked=false;
    explicit Preview(Layout layout);
    bool onFront() const {return layout_.front.has(position);}
    const Seam* onExtra() const {return layout_.guestAt(position);}
    Point unit() const;
    void start(Point point);
    void drag(Point point);
    void step(Point delta);
};
class Editor {
    std::vector<Selection> past_, future_;
    std::optional<Selection> initial_;
    void remember(Selection before);
    void transfer(Rect updated);
    int handle_=Outside;
    Point start_{};
public:
    Settings draft;
    Screens monitors;
    int layer=Notebook;
    bool drawing=false,redrawing=false;
    void cancelDrawing() {drawing=redrawing=false;}
    bool dragging() const {return initial_.has_value();}
    explicit Editor(Settings settings,Screens screens);
    Rect rear() const;
    Rect front() const;
    Rect area(int what) const;
    Rect selected() const {return area(layer);}
    Issue issueNow() const {return issue(draft,monitors);}
    bool canUndo() const {return !past_.empty();}
    bool canRedo() const {return !future_.empty();}
    int hit(Point unit, Point slop) const;
    void select(int id);
    void cycleLayer();
    void begin(Point unit,int handle);
    void track(Point unit,bool free=false);
    void finish(bool commit=true);
    void nudge(int handle,int dx,int dy);
    void change(Settings settings,int selection=-1);
    void erase();
    void switchScreen(bool rearScreen);
    void restore();
    void undo();
    void redo();
};
} // namespace smb
