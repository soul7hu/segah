#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "card_motion.hpp"
#include "composition_surface.hpp"
#include "graphics_device.hpp"
#include "native_calendar.hpp"

namespace segah {

// A compact milky-white popover that opens with the weekday, primary date,
// day number and event names. The single "بیشتر بخوانید" footer expands day/month
// explanations and the nested external-links dropdown. The full About page remains
// available from the tray menu. Rendering uses Direct2D and DirectComposition.
//class TooltipWindow {
public:
    TooltipWindow() = default;
    ~TooltipWindow();

    TooltipWindow(const TooltipWindow&) = delete;
    TooltipWindow& operator=(const TooltipWindow&) = delete;

    bool Create(GraphicsDevice& device, HINSTANCE instance);
    void Destroy();

    bool Show(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    bool Update(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    void Hide();
    void KeepOpen() { motion_.CancelHide(); }
    // Takes the card off the screen at once, with no closing animation, for the
    // moments when another window has to take over immediately.
    void HideNow();
    bool IsVisible() const { return motion_.IsVisible(); }
    // An expanded details view is an explicit page-like interaction, so it
    // remains open until an outside click dismisses it.
    bool IsExpanded() const { return expanded_; }
    // Puts the open card back at the top of the topmost band if another window
    // has slipped above it.
    void EnsureTopMost();

    // True while the popover itself is under the point, so the caller can keep
    // it open while the pointer travels from the clock to one of the links. A
    // positive tolerance also accepts points up to that many pixels outside the
    // card, so a near miss does not close it.
    bool ContainsPoint(POINT point, int tolerance = 0) const;

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool Render(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    void Refresh();
    int HitTestLink(POINT screenPoint) const;
    void HandleMouseMove(POINT screenPoint);
    void HandleClick(POINT screenPoint);
    void Animate();
    void StartAnimationTimer();
    void StopAnimationTimer();

    HWND window_ = nullptr;
    GraphicsDevice* device_ = nullptr;
    HINSTANCE instance_ = nullptr;
    bool classRegistered_ = false;
    CompositionSurface surface_;
    CardMotion motion_;

    int targetX_ = 0;
    int targetY_ = 0;
    int slideDistance_ = 6;
    bool above_ = true;

    int bodyLeft_ = 0;
    int bodyTop_ = 0;
    int bodyWidth_ = 0;
    int bodyHeight_ = 0;
    int arrowWidth_ = 0;
    int arrowHeight_ = 0;
    int arrowCenter_ = 0;
    float radius_ = 14.0F;
    float scale_ = 1.0F;

    // One clickable external link row inside the dedicated "پیوندها" menu.
    // Event titles and explanatory text are displayed separately and are not
    // treated as navigation targets.
    struct LinkHit {
        RECT rect{};
        std::wstring url;
        std::wstring text;
    };
    std::vector<LinkHit> links_;
    RECT detailsRect_{};
    RECT linksMenuRect_{};
    int hoveredLink_ = -1;

    // The single footer control expands the reading panel and its source links.
    bool expanded_ = false;
    bool linksExpanded_ = false;

    PopoverContent lastContent_;
    RECT lastClock_{};
    RECT lastMonitor_{};
    UINT lastDpi_ = 96;
};

}  // namespace segah
