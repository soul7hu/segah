#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "card_motion.hpp"
#include "composition_surface.hpp"
#include "graphics_device.hpp"
#include "native_calendar.hpp"

namespace segah {

// A compact milky-white popover that opens with the weekday name (red on
// holidays, with a small "امروز تعطیل است" note below it), followed by the
// Jalali, Gregorian and Hijri dates and the day's events, and closes with an
// About row. Every event opens in the default browser: one with its own page
// goes to that page on time.ir, and one without a page is searched on Google.
// The day number is set large and centred in the free band on the left, and
// each event carries a bullet. Rendering is done entirely with Direct2D on a
// DirectComposition surface owned by the shared GraphicsDevice; the native
// taskbar is left completely untouched.
class TooltipWindow {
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

    // Invoked when the popover's About row is clicked.
    void SetAboutHandler(std::function<void()> handler) { aboutHandler_ = std::move(handler); }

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

    // The clickable "درباره سه‌گاه" row at the bottom of the card.
    RECT aboutRect_{};
    bool hoveredAbout_ = false;
    bool expanded_ = false;
    bool linksExpanded_ = false;
    std::function<void()> aboutHandler_;

    PopoverContent lastContent_;
    RECT lastClock_{};
    RECT lastMonitor_{};
    UINT lastDpi_ = 96;
};

}  // namespace segah
