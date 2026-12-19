#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <dcomp.h>
#include <wrl/client.h>

#include <cstdint>

namespace segah {

// The fade/slide entrance and exit every card shares. It drives the opacity
// of the composition effect group and the vertical offset of the visual with
// the same cubic ease-out the popover and the About card always used; the
// owning window only supplies the animation timer.
class CardMotion {
public:
    enum class Phase : std::uint8_t {
        Hidden,
        Showing,
        Shown,
        Hiding,
    };

    CardMotion() = default;

    void Attach(IDCompositionDevice* device, IDCompositionVisual* visual,
                IDCompositionEffectGroup* effects);

    // direction is the sign applied to the slide offset: +1 slides downward,
    // -1 upward, matching whether the card sits above or below its anchor.
    void BeginShow(int slideDistance, int direction, double durationMs = 125.0);
    void BeginHide(int startAlpha, int slideDistance, int direction, double durationMs = 85.0);
    void HideNow();
    void CancelHide() {
        if (phase_ == Phase::Hiding) {
            phase_ = Phase::Shown;
            ApplyFrame(255, 0);
        }
    }

    bool IsVisible() const { return phase_ != Phase::Hidden; }
    bool IsAnimating() const { return phase_ == Phase::Showing || phase_ == Phase::Hiding; }
    Phase phase() const { return phase_; }
    int alpha() const { return alpha_; }

    // Re-applies the current opacity with a fresh offset (used when only the
    // hover state changed and the card must not restart its animation).
    void ApplyFrame(int alpha, int offset);

    // Advances the transition by the time elapsed since it began. Returns
    // true on the tick that finishes it.
    bool Tick();

private:
    IDCompositionDevice* device_ = nullptr;
    IDCompositionVisual* visual_ = nullptr;
    IDCompositionEffectGroup* effects_ = nullptr;

    Phase phase_ = Phase::Hidden;
    ULONGLONG startTick_ = 0;
    int hideStartAlpha_ = 255;
    int slideDistance_ = 6;
    int direction_ = 1;
    double showDurationMs_ = 125.0;
    double hideDurationMs_ = 85.0;
    int alpha_ = 0;
};

}  // namespace segah
