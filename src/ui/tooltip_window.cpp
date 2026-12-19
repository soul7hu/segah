#include "tooltip_window.hpp"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

#include "d2d_paint.hpp"
#include "jalali.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kTooltipClass[] = L"SegahTooltipWindow";
constexpr UINT_PTR kAnimationTimerId = 1;

struct DateRow {
    std::wstring date;
    std::wstring month;
};

struct EventLayout {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    int height = 0;
    float firstLineCenter = 0.0F;
    bool holiday = false;
    std::wstring url;
    std::wstring text;
};

constexpr wchar_t kAboutRowText[] = L"بیشتر بدانید  ←";

// Shown when today's page was never downloaded or parsed, so the dates and the
// events come from the local conversion rather than from time.ir.
// clang-format off: Persian literals make clang-format's byte-based
// column count non-idempotent, so this block keeps its manual wrapping.
constexpr wchar_t kOfflineNote[] =
    L"داده‌های time.ir دریافت نشده است؛ تاریخ‌ها تقریبی و با دقت کمتر محاسبه "
    L"شده‌اند.";
// clang-format on

// An occasion that has no page of its own is searched on Google when it is
// clicked. The text is Persian, so it is percent-encoded from UTF-8; only the
// characters RFC 3986 leaves unreserved are kept as they are, and a space is
// written as the + that a search query expects.
std::wstring GoogleSearchUrl(const std::wstring& text) {
    static constexpr wchar_t kHexDigits[] = L"0123456789ABCDEF";
    std::wstring url = L"https://www.google.com/search?q=";
    const int length = static_cast<int>(text.size());
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return url;
    }
    std::string utf8(static_cast<size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, text.c_str(), length, utf8.data(), size, nullptr,
                            nullptr) <= 0) {
        return url;
    }
    for (const char raw : utf8) {
        const unsigned char byte = static_cast<unsigned char>(raw);
        if ((byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
            (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' || byte == '.' ||
            byte == '~') {
            url.push_back(static_cast<wchar_t>(byte));
        } else if (byte == ' ') {
            url.push_back(L'+');
        } else {
            url.push_back(L'%');
            url.push_back(kHexDigits[byte / 16]);
            url.push_back(kHexDigits[byte % 16]);
        }
    }
    return url;
}

}  // namespace

TooltipWindow::~TooltipWindow() {
    Destroy();
}

bool TooltipWindow::Create(GraphicsDevice& device, HINSTANCE instance) {
    if (window_ != nullptr) {
        return true;
    }
    device_ = &device;
    instance_ = instance;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = nullptr;
    windowClass.lpszClassName = kTooltipClass;

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Destroy();
        return false;
    }
    classRegistered_ = true;

    window_ = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kTooltipClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (window_ == nullptr || !surface_.Initialize(device) || !surface_.BindWindow(window_)) {
        Destroy();
        return false;
    }
    motion_.Attach(device.CompositionDevice(), surface_.Visual(), surface_.Effects());
    return true;
}

void TooltipWindow::Destroy() {
    StopAnimationTimer();
    if (window_ != nullptr && (IsWindow(window_) != 0)) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
    surface_.Shutdown();
    motion_.Attach(nullptr, nullptr, nullptr);
    if (classRegistered_ && instance_ != nullptr) {
        UnregisterClassW(kTooltipClass, instance_);
        classRegistered_ = false;
    }
    device_ = nullptr;
    links_.clear();
    detailsRect_ = {};
    linksMenuRect_ = {};
    hoveredLink_ = -1;
    hoveredAbout_ = false;
    linksExpanded_ = false;
}

bool TooltipWindow::Render(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                           UINT dpi) {
    ID2D1DeviceContext* const context = surface_.Context();
    ID2D1Factory1* const d2dFactory = device_->D2DFactory();
    IDWriteFactory5* const dwriteFactory = device_->TextFactory();
    if (context == nullptr || d2dFactory == nullptr || dwriteFactory == nullptr) {
        return false;
    }
    scale_ = static_cast<float>(dpi) / 96.0F;
    const float s = scale_;
    const int margin = std::max(8, static_cast<int>(std::lround(12.0F * s)));
    const int padding = std::max(11, static_cast<int>(std::lround(15.0F * s)));
    const int minimumBodyWidth = std::max(220, static_cast<int>(std::lround(248.0F * s)));
    const int rowHeight = std::max(21, static_cast<int>(std::lround(29.0F * s)));
    const int arrowWidth = std::max(10, static_cast<int>(std::lround(14.0F * s)));
    const int arrowHeight = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int radius = std::max(9, static_cast<int>(std::lround(15.0F * s)));
    const int gap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    const int separatorGap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    int headerHeight = std::max(19, static_cast<int>(std::lround(26.0F * s)));
    const int headerGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    const int holidayHeight = std::max(16, static_cast<int>(std::lround(21.0F * s)));
    const int holidayGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));

    // The primary date is deliberately a single visual unit: weekday above,
    // a large day number beside the month name, and the two year systems below.
    // The Shahanshahi and Jalali year phrases are drawn in separate RTL boxes;
    // this avoids the bidi reordering that occurred when both were one string.
    std::wstring primaryMonth;
    std::wstring shahanshahiYearText;
    std::wstring jalaliYearText;
    const bool hasPrimaryDate = content.hasShahanshahi || content.showJalali;
    if (content.hasShahanshahi) {
        primaryMonth = !content.shahanshahiMonthName.empty()
                           ? content.shahanshahiMonthName
                           : content.jalaliMonthName;
        shahanshahiYearText =
            ToPersianDigits(std::to_wstring(content.shahanshahi.year)) + L" شاهنشاهی";
    }
    if (content.showJalali) {
        if (primaryMonth.empty()) primaryMonth = content.jalaliMonthName;
        jalaliYearText = ToPersianDigits(std::to_wstring(content.jalali.year)) + L" ه.خ.";
    }

    std::vector<DateRow> rows;
    if (content.showGregorian) {
        rows.push_back({ToPersianDigits(FormatDate(content.gregorian)), content.gregorianMonthName});
    }
    if (content.hasHijri) {
        rows.push_back({ToPersianDigits(FormatDate(content.hijri)), content.hijriMonthName});
    }

    const int primaryLabelHeight = std::max(14, static_cast<int>(std::lround(15.0F * s)));
    const int primaryMonthHeight = std::max(30, static_cast<int>(std::lround(34.0F * s)));
    const int shahanshahiYearHeight = std::max(23, static_cast<int>(std::lround(26.0F * s)));
    const int jalaliYearHeight = std::max(18, static_cast<int>(std::lround(20.0F * s)));
    const int primaryMonthGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));
    const int primaryYearGap = std::max(1, static_cast<int>(std::lround(2.0F * s)));
    const int primaryDateHeight =
        hasPrimaryDate ? primaryLabelHeight + primaryMonthGap + primaryMonthHeight +
                            (shahanshahiYearText.empty() ? 0 : primaryYearGap + shahanshahiYearHeight) +
                            (jalaliYearText.empty() ? 0 : primaryYearGap + jalaliYearHeight)
                      : 0;

    const auto dateFormat = device_->CreateTextFormat(
        16.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto monthFormat = device_->CreateTextFormat(
        16.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto weekdayFormat = device_->CreateTextFormat(
        18.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto primaryLabelFormat = device_->CreateTextFormat(
        10.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto primaryMonthFormat = device_->CreateTextFormat(
        22.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_SEMI_BOLD);
    const auto shahanshahiYearFormat = device_->CreateTextFormat(
        17.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_SEMI_BOLD);
    const auto jalaliYearFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    // The project text-format helper creates normal-weight formats. The larger
    // 22px month heading supplies the visual emphasis without calling methods
    // that are not part of IDWriteTextFormat.
    const auto occasionFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto holidayFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    // The About row stays on the right, as the rest of the card reads right to
    // left, but is centred vertically in the band between the separator above it
    // and the card's bottom edge instead of resting on that edge.
    const auto aboutFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto dayNumberFormat = device_->CreateTextFormat(
        68.0F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    // The warning under the dates is deliberately quiet: small, brown, and
    // wrapped over as many lines as it needs.
    const auto noteFormat = device_->CreateTextFormat(
        11.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto infoFormat = device_->CreateTextFormat(
        13.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    if (dateFormat == nullptr || monthFormat == nullptr || weekdayFormat == nullptr ||
        primaryLabelFormat == nullptr || primaryMonthFormat == nullptr ||
        shahanshahiYearFormat == nullptr || jalaliYearFormat == nullptr ||
        occasionFormat == nullptr || holidayFormat == nullptr || aboutFormat == nullptr ||
        dayNumberFormat == nullptr || noteFormat == nullptr || infoFormat == nullptr) {
        return false;
    }
    // A proportional baseline of 0 puts the first baseline at the layout top,
    // which makes the first occasion glyphs overlap the separator above them.
    // A factor of 1.0 keeps the normal font baseline.
    occasionFormat->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_PROPORTIONAL, 1.05F, 1.0F);
    occasionFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

    // The header box is exactly as tall as the weekday line, so the empty band
    // above that line equals the padding that closes the card at the bottom.
    if (!content.weekday.empty()) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> weekdayLayout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                content.weekday.c_str(), static_cast<UINT32>(content.weekday.size()),
                weekdayFormat.Get(), 4096.0F, 4096.0F, weekdayLayout.ReleaseAndGetAddressOf()))) {
            DWRITE_TEXT_METRICS weekdayMetrics{};
            if (SUCCEEDED(weekdayLayout->GetMetrics(&weekdayMetrics)) &&
                weekdayMetrics.height > 0.0F) {
                headerHeight = static_cast<int>(std::ceil(weekdayMetrics.height));
            }
        }
    }

    // The card always keeps its full width, so a day without events (offline,
    // no answer from time.ir, nothing listed) does not turn it into a different
    // shape. Only a monitor too narrow for that width pulls it back.
    const int bulletSpace = std::max(9, static_cast<int>(std::lround(13.0F * s)));
    const bool showDetailsButton = !content.details.empty() || !content.links.empty();
    const bool showLinksMenu = expanded_ && !content.links.empty();
    const bool showLinkRows = showLinksMenu && linksExpanded_;
    std::vector<Occasion> events;
    events.reserve(content.occasions.size() + (expanded_ ? content.details.size() : 0));
    for (const Occasion& occasion : content.occasions) {
        if (!occasion.text.empty()) {
            events.push_back(occasion);
        }
    }
    if (expanded_) {
        events.insert(events.end(), content.details.begin(), content.details.end());
    }

    const int maximumBodyWidth = std::min(
        std::max(minimumBodyWidth, static_cast<int>(std::lround(420.0F * s))),
        std::max(minimumBodyWidth, static_cast<int>(monitor.right - monitor.left) - (margin * 4)));
    const int bodyWidth = maximumBodyWidth;

    // Without today's answer from time.ir the dates come from the local
    // conversion, which is only approximate; the card says so above the events
    // instead of presenting the fallback as the site's data.
    const int noteGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    int noteHeight = 0;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> noteLayout;
    if (!content.fromApi) {
        const float noteWidth = static_cast<float>(bodyWidth - (padding * 2));
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                kOfflineNote, static_cast<UINT32>(std::size(kOfflineNote) - 1), noteFormat.Get(),
                noteWidth, 4096.0F, noteLayout.ReleaseAndGetAddressOf())) &&
            noteLayout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(noteLayout->GetMetrics(&metrics))) {
                noteHeight = std::max(1, static_cast<int>(std::ceil(metrics.height + 1.0F)));
            }
        }
        if (noteHeight <= 0) {
            noteLayout.Reset();
        }
    }

    const int infoGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));
    std::vector<std::wstring> infoLines;
    if (!content.ancientLine.empty()) infoLines.push_back(content.ancientLine);
    if (!content.meaningLine.empty()) infoLines.push_back(content.meaningLine);
    if (!content.seasonLine.empty()) infoLines.push_back(content.seasonLine);
    if (!content.reflectionLine.empty()) infoLines.push_back(content.reflectionLine);
    if (!content.sunLine.empty()) infoLines.push_back(content.sunLine);
    std::vector<Microsoft::WRL::ComPtr<IDWriteTextLayout>> infoLayouts;
    std::vector<int> infoHeights;
    int infoHeight = 0;
    for (const std::wstring& line : infoLines) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                line.c_str(), static_cast<UINT32>(line.size()), infoFormat.Get(),
                static_cast<float>(bodyWidth - (padding * 2)), 4096.0F,
                layout.ReleaseAndGetAddressOf())) && layout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(layout->GetMetrics(&metrics))) {
                const int height = std::max(1, static_cast<int>(std::ceil(metrics.height + 1.0F)));
                infoHeight += height;
                infoHeights.push_back(height);
                infoLayouts.push_back(std::move(layout));
            }
        }
    }

    const int eventGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));
    std::vector<EventLayout> eventLayouts;
    int eventsHeight = 0;
    for (size_t eventIndex = 0; eventIndex < events.size(); ++eventIndex) {
        const Occasion& occasion = events[eventIndex];
        EventLayout event;
        event.url = occasion.url;
        event.text = occasion.text;
        event.holiday = occasion.holiday;
        const float layoutWidth = static_cast<float>(bodyWidth - (padding * 2) - bulletSpace);
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(occasion.text.c_str(),
                                                      static_cast<UINT32>(occasion.text.size()),
                                                      occasionFormat.Get(), layoutWidth, 4096.0F,
                                                      event.layout.ReleaseAndGetAddressOf())) &&
            event.layout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(event.layout->GetMetrics(&metrics))) {
                if (metrics.lineCount > 0) {
                    std::vector<DWRITE_LINE_METRICS> lines(metrics.lineCount);
                    UINT32 lineCount = 0;
                    if (SUCCEEDED(event.layout->GetLineMetrics(lines.data(), metrics.lineCount,
                                                               &lineCount)) &&
                        lineCount > 0) {
                        event.firstLineCenter = std::max(4.0F, lines[0].baseline - (4.2F * s));
                    }
                }
                event.height = std::max(1, static_cast<int>(std::ceil(metrics.height + 1.0F)));
            }
        }
        if (event.firstLineCenter <= 0.0F) {
            event.firstLineCenter = 8.0F * s;
        }
        if (event.height <= 0) {
            event.height = std::max(20, static_cast<int>(std::lround(24.0F * s)));
        }
        eventsHeight += event.height;
        eventLayouts.push_back(std::move(event));
    }
    if (eventLayouts.size() > 1) {
        eventsHeight += eventGap * static_cast<int>(eventLayouts.size() - 1);
    }

    const int dropdownButtonHeight =
        std::max(32, static_cast<int>(std::lround(38.0F * s)));
    const int detailsButtonHeight =
        showDetailsButton ? dropdownButtonHeight : 0;
    const int linksMenuButtonHeight = showLinksMenu ? dropdownButtonHeight : 0;

    std::vector<EventLayout> linkLayouts;
    int linkListHeight = 0;
    if (showLinkRows) {
        for (const Occasion& link : content.links) {
            if (link.url.empty() || link.text.empty()) {
                continue;
            }
            EventLayout layout;
            layout.url = link.url;
            layout.text = link.text;
            const float layoutWidth =
                static_cast<float>(bodyWidth - (padding * 2) - bulletSpace);
            if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                    link.text.c_str(), static_cast<UINT32>(link.text.size()),
                    occasionFormat.Get(), layoutWidth, 4096.0F,
                    layout.layout.ReleaseAndGetAddressOf())) && layout.layout != nullptr) {
                DWRITE_TEXT_METRICS metrics{};
                if (SUCCEEDED(layout.layout->GetMetrics(&metrics))) {
                    layout.height =
                        std::max(1, static_cast<int>(std::ceil(metrics.height + 1.0F)));
                    if (metrics.lineCount > 0) {
                        std::vector<DWRITE_LINE_METRICS> lines(metrics.lineCount);
                        UINT32 lineCount = 0;
                        if (SUCCEEDED(layout.layout->GetLineMetrics(
                                lines.data(), metrics.lineCount, &lineCount)) && lineCount > 0) {
                            layout.firstLineCenter =
                                std::max(4.0F, lines[0].baseline - (4.2F * s));
                        }
                    }
                }
            }
            if (layout.height <= 0) {
                layout.height = std::max(20, static_cast<int>(std::lround(24.0F * s)));
            }
            if (layout.firstLineCenter <= 0.0F) {
                layout.firstLineCenter = 8.0F * s;
            }
            linkListHeight += layout.height;
            linkLayouts.push_back(std::move(layout));
        }
    }
    if (linkLayouts.size() > 1) {
        linkListHeight += eventGap * static_cast<int>(linkLayouts.size() - 1);
    }

    // The expanded panel is ordered as: explanatory text, the optional
    // "پیوندها" dropdown, its link rows (when open), then the close-details row.
    int eventsSectionHeight = eventsHeight;
    if (showLinksMenu) {
        if (eventsSectionHeight > 0) {
            eventsSectionHeight += eventGap;
        }
        eventsSectionHeight += linksMenuButtonHeight;
        if (!linkLayouts.empty()) {
            eventsSectionHeight += eventGap + linkListHeight;
        }
    }
    if (showDetailsButton) {
        if (eventsSectionHeight > 0) {
            eventsSectionHeight += eventGap;
        }
        eventsSectionHeight += detailsButtonHeight;
    }

    const int aboutHeight = std::max(20, static_cast<int>(std::lround(26.0F * s)));
    // The About row closes the card, so it needs a quiet band around it: a wider
    // gap above its separator, a little air between the separator and the label,
    // and a real margin below the row instead of ending flush on the bottom edge.
    const int aboutGap = std::max(8, static_cast<int>(std::lround(14.0F * s)));
    const int aboutTopGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    const int aboutBottomGap = std::max(6, static_cast<int>(std::lround(12.0F * s)));

    int contentHeight =
        headerHeight + headerGap + primaryDateHeight + (static_cast<int>(rows.size()) * rowHeight);
    if (content.holiday) {
        contentHeight += holidayGap + holidayHeight;
    }
    if (noteLayout != nullptr) {
        contentHeight += noteGap + noteHeight;
    }
    if (!infoLayouts.empty()) {
        // Each rendered info line receives its own gap; include every one in
        // the measured card height so the final lines and footer cannot overlap.
        contentHeight += (infoGap * static_cast<int>(infoLayouts.size())) + infoHeight;
    }
    if (eventsSectionHeight > 0) {
        // Explanations, the links dropdown and the close-details row sit above
        // the footer. The measurement above accounts for every visible control.
        contentHeight += separatorGap + 1 + padding + eventsSectionHeight;
    }
    // The About row closes the card, with the same breathing room below it as
    // the rest of the card has at its sides.
    contentHeight += aboutGap + 1 + aboutTopGap + aboutHeight + aboutBottomGap;
    int bodyHeight = padding + contentHeight;
    bodyHeight = std::max(bodyHeight, (padding * 2) + rowHeight);

    bodyLeft_ = margin;
    bodyWidth_ = bodyWidth;
    bodyHeight_ = bodyHeight;
    arrowWidth_ = arrowWidth;
    arrowHeight_ = arrowHeight;
    radius_ = static_cast<float>(radius);

    const int width = bodyWidth + (margin * 2);
    const int aboveHeight = margin + bodyHeight + arrowHeight + margin;
    const int aboveTargetY = clock.top - gap - (margin + bodyHeight + arrowHeight);
    const int belowHeight = margin + arrowHeight + bodyHeight + margin;
    above_ = true;
    if (aboveTargetY < monitor.top + 2) {
        above_ = false;
    }
    if (!above_) {
        const int belowTargetY = clock.bottom + gap - margin;
        if (belowTargetY + belowHeight > monitor.bottom - 2) {
            above_ = true;
        }
    }

    const int clockCenter = (clock.left + clock.right) / 2;
    const int minimumX = monitor.left + 2;
    int maximumX = monitor.right - width - 2;
    maximumX = std::max(maximumX, minimumX);
    targetX_ = std::clamp(clockCenter - (width / 2), minimumX, maximumX);
    if (above_) {
        bodyTop_ = margin;
        targetY_ = std::max(static_cast<int>(monitor.top) + 2, aboveTargetY);
    } else {
        bodyTop_ = margin + arrowHeight;
        targetY_ = clock.bottom + gap - margin;
    }
    const int leftArrowLimit = bodyLeft_ + radius + (arrowWidth / 2);
    const int rightArrowLimit = bodyLeft_ + bodyWidth - radius - (arrowWidth / 2);
    arrowCenter_ = std::clamp(clockCenter - targetX_, leftArrowLimit, rightArrowLimit);
    slideDistance_ = std::max(4, static_cast<int>(std::lround(6.0F * s)));

    const int windowHeight = above_ ? aboveHeight : belowHeight;
    if (window_ != nullptr) {
        SetWindowPos(window_, HWND_TOPMOST, targetX_, targetY_, width, windowHeight,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    if (!surface_.EnsureSurface(width, windowHeight)) {
        return false;
    }

    context->BeginDraw();
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->Clear(D2D1::ColorF(0.0F, 0.0F, 0.0F, 0.0F));

    const D2D1_RECT_F bodyRect = D2D1::RectF(
        static_cast<float>(bodyLeft_), static_cast<float>(bodyTop_),
        static_cast<float>(bodyLeft_ + bodyWidth), static_cast<float>(bodyTop_ + bodyHeight));
    const D2D1_ROUNDED_RECT bodyShape = D2D1::RoundedRect(bodyRect, radius_, radius_);

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> const bodyBrush =
        CreateCardBrush(context, bodyRect);
    if (bodyBrush == nullptr) {
        context->EndDraw();
        return false;
    }
    context->FillRoundedRectangle(bodyShape, bodyBrush.Get());

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> occasionBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> holidayBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> separatorBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> linkBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> dayNumberBrush;
    if (FAILED(context->CreateSolidColorBrush(Color(221, 211, 196),
                                              borderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(37, 33, 28),
                                              textBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(63, 57, 49),
                                              occasionBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(190, 43, 43),
                                              holidayBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(231, 223, 211),
                                              separatorBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(150, 94, 42),
                                              linkBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(168, 128, 80),
                                              dayNumberBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }
    context->DrawRoundedRectangle(bodyShape, borderBrush.Get(), 1.0F);

    // The arrow fill starts one pixel inside the body so it does not paint over
    // the border seam; its two slanted edges are stroked to continue the line.
    const float baseY = above_ ? bodyRect.bottom - 1.0F : bodyRect.top + 1.0F;
    const float tipY = above_ ? bodyRect.bottom + static_cast<float>(arrowHeight)
                              : bodyRect.top - static_cast<float>(arrowHeight);
    const D2D1_POINT_2F arrowPoints[3] = {
        D2D1::Point2F(static_cast<float>(arrowCenter_) - (static_cast<float>(arrowWidth) / 2.0F),
                      baseY),
        D2D1::Point2F(static_cast<float>(arrowCenter_) + (static_cast<float>(arrowWidth) / 2.0F),
                      baseY),
        D2D1::Point2F(static_cast<float>(arrowCenter_), tipY),
    };
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> arrowBrush;
    const D2D1_COLOR_F arrowColor = above_ ? Color(246, 240, 229) : Color(255, 253, 248);
    if (FAILED(context->CreateSolidColorBrush(arrowColor, arrowBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> arrowGeometry;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> arrowSink;
    if (SUCCEEDED(d2dFactory->CreatePathGeometry(arrowGeometry.ReleaseAndGetAddressOf())) &&
        SUCCEEDED(arrowGeometry->Open(arrowSink.ReleaseAndGetAddressOf()))) {
        arrowSink->BeginFigure(arrowPoints[0], D2D1_FIGURE_BEGIN_FILLED);
        arrowSink->AddLine(arrowPoints[1]);
        arrowSink->AddLine(arrowPoints[2]);
        arrowSink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(arrowSink->Close())) {
            context->FillGeometry(arrowGeometry.Get(), arrowBrush.Get());
            context->DrawLine(arrowPoints[0], arrowPoints[2], borderBrush.Get(), 1.0F);
            context->DrawLine(arrowPoints[1], arrowPoints[2], borderBrush.Get(), 1.0F);
        }
    }

    const float right = static_cast<float>(bodyLeft_ + bodyWidth - padding);
    const float left = static_cast<float>(bodyLeft_ + padding);

    // The day number lives in the free column on the left, so the weekday and
    // the three date rows start where that column ends. The column is measured
    // from the number itself, so a one digit day takes a narrower column than a
    // two digit one, and the number is centred in whatever space that leaves.
    wchar_t dayBuffer[8]{};
    swprintf_s(dayBuffer, L"%d", content.jalali.day);
    const std::wstring dayText = ToPersianDigits(dayBuffer);
    float dayTextWidth = 0.0F;
    float dayTextHeight = 0.0F;
    {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> probe;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                dayText.c_str(), static_cast<UINT32>(dayText.size()), dayNumberFormat.Get(),
                4096.0F, 4096.0F, probe.ReleaseAndGetAddressOf())) &&
            probe != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(probe->GetMetrics(&metrics))) {
                dayTextWidth =
                    std::ceil(std::max(metrics.widthIncludingTrailingWhitespace, metrics.width));
                dayTextHeight = std::ceil(metrics.height);
            }
        }
    }
    const float dayColumnGap = std::max(7.0F, 10.0F * s);
    const float dayColumnWidth = (dayTextWidth > 0.0F ? dayTextWidth : 24.0F * s) + dayColumnGap;
    const float contentLeft = left + dayColumnWidth;
    const float dateColumnWidth = 136.0F * s;
    const float columnGap = 8.0F * s;
    const float dateLeft = right - dateColumnWidth;
    const float monthRight = dateLeft - columnGap;
    const float monthLeft = contentLeft;
    const float blockTop = static_cast<float>(bodyTop_ + padding);
    float rowTop = blockTop;
    if (!content.weekday.empty()) {
        const D2D1_RECT_F weekdayRect =
            D2D1::RectF(contentLeft, rowTop, right, rowTop + static_cast<float>(headerHeight));
        context->DrawText(content.weekday.c_str(), static_cast<UINT32>(content.weekday.size()),
                          weekdayFormat.Get(), weekdayRect,
                          content.holiday ? holidayBrush.Get() : textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
    }
    rowTop += static_cast<float>(headerHeight);
    if (content.holiday) {
        rowTop += static_cast<float>(holidayGap);
        const D2D1_RECT_F holidayRect =
            D2D1::RectF(contentLeft, rowTop, right, rowTop + static_cast<float>(holidayHeight));
        const wchar_t* const kHolidayNote = L"امروز تعطیل است";
        context->DrawText(kHolidayNote, static_cast<UINT32>(std::size(L"امروز تعطیل است") - 1),
                          holidayFormat.Get(), holidayRect, holidayBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(holidayHeight);
    }
    rowTop += static_cast<float>(headerGap);
    if (hasPrimaryDate) {
        const D2D1_RECT_F labelRect =
            D2D1::RectF(contentLeft, rowTop, right,
                        rowTop + static_cast<float>(primaryLabelHeight));
        const wchar_t* const labelText = content.showJalali ? L"تقویم جلالی"
                                                              : L"گاه‌شماری شاهنشاهی";
        context->DrawText(labelText, static_cast<UINT32>(wcslen(labelText)),
                          primaryLabelFormat.Get(), labelRect, linkBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(primaryLabelHeight + primaryMonthGap);

        const D2D1_RECT_F monthHeroRect =
            D2D1::RectF(contentLeft, rowTop, right,
                        rowTop + static_cast<float>(primaryMonthHeight));
        context->DrawText(primaryMonth.c_str(), static_cast<UINT32>(primaryMonth.size()),
                          primaryMonthFormat.Get(), monthHeroRect, textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(primaryMonthHeight + primaryYearGap);

        // Stack the year systems instead of squeezing them into opposing
        // ends of one RTL line. Shahanshahi is the visual primary; Jalali is
        // a quieter secondary reference directly beneath it.
        if (!shahanshahiYearText.empty()) {
            const D2D1_RECT_F shahanshahiRect =
                D2D1::RectF(contentLeft, rowTop, right,
                            rowTop + static_cast<float>(shahanshahiYearHeight));
            context->DrawText(shahanshahiYearText.c_str(),
                              static_cast<UINT32>(shahanshahiYearText.size()),
                              shahanshahiYearFormat.Get(), shahanshahiRect, textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            rowTop += static_cast<float>(shahanshahiYearHeight);
        }
        if (!jalaliYearText.empty()) {
            rowTop += static_cast<float>(primaryYearGap);
            const D2D1_RECT_F jalaliRect =
                D2D1::RectF(contentLeft, rowTop, right,
                            rowTop + static_cast<float>(jalaliYearHeight));
            context->DrawText(jalaliYearText.c_str(),
                              static_cast<UINT32>(jalaliYearText.size()),
                              jalaliYearFormat.Get(), jalaliRect, occasionBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            rowTop += static_cast<float>(jalaliYearHeight);
        }
    }
    for (const DateRow& row : rows) {
        const D2D1_RECT_F dateRect =
            D2D1::RectF(dateLeft, rowTop, right, rowTop + static_cast<float>(rowHeight));
        const D2D1_RECT_F monthRect =
            D2D1::RectF(monthLeft, rowTop, monthRight, rowTop + static_cast<float>(rowHeight));
        context->DrawText(row.date.c_str(), static_cast<UINT32>(row.date.size()), dateFormat.Get(),
                          dateRect, textBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE,
                          DWRITE_MEASURING_MODE_NATURAL);
        context->DrawText(row.month.c_str(), static_cast<UINT32>(row.month.size()),
                          monthFormat.Get(), monthRect, textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(rowHeight);
    }

    // The warning closes the date block, right under the last date row.
    if (noteLayout != nullptr) {
        rowTop += static_cast<float>(noteGap);
        context->DrawTextLayout(D2D1::Point2F(left, rowTop), noteLayout.Get(), linkBrush.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_NONE);
        rowTop += static_cast<float>(noteHeight);
    }
    for (size_t i = 0; i < infoLayouts.size(); ++i) {
        rowTop += static_cast<float>(infoGap);
        context->DrawTextLayout(D2D1::Point2F(left, rowTop), infoLayouts[i].Get(),
                                occasionBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
        rowTop += static_cast<float>(infoHeights[i]);
    }

    // Keep a dedicated, measured column for the large day number. The month
    // and both year labels now share the wider panel to its right.
    const float dayBandWidth = dayColumnWidth;

    // The day number is the quiet counterweight to the date column: large, low
    // contrast, and centred both ways in the free band on the left, whatever
    // the number of digits.
    Microsoft::WRL::ComPtr<IDWriteTextLayout> dayLayout;
    if (SUCCEEDED(dwriteFactory->CreateTextLayout(
            dayText.c_str(), static_cast<UINT32>(dayText.size()), dayNumberFormat.Get(),
            dayBandWidth, std::max(dayTextHeight, 1.0F), dayLayout.ReleaseAndGetAddressOf())) &&
        dayLayout != nullptr) {
        // Centre the large day number only alongside the weekday/date
        // header. Do not centre it over the daily sentence or event list below.
        const float dateBlockHeight = static_cast<float>(
            headerHeight + (content.holiday ? holidayGap + holidayHeight : 0) +
            headerGap + primaryDateHeight);
        const float dayTop = blockTop +
            std::max(0.0F, (dateBlockHeight - dayTextHeight) * 0.5F);
        context->DrawTextLayout(D2D1::Point2F(left, dayTop), dayLayout.Get(),
                                content.holiday ? holidayBrush.Get() : dayNumberBrush.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_NONE);
    }

    links_.clear();
    detailsRect_ = {};
    linksMenuRect_ = {};
    if (eventsSectionHeight > 0) {
        rowTop += static_cast<float>(separatorGap);
        const float separatorTop = rowTop;
        context->DrawLine(D2D1::Point2F(left, separatorTop), D2D1::Point2F(right, separatorTop),
                          separatorBrush.Get(), 1.0F);
        rowTop += 1.0F + static_cast<float>(padding);
        for (size_t eventIndex = 0; eventIndex < eventLayouts.size(); ++eventIndex) {
            const EventLayout& event = eventLayouts[eventIndex];
            ID2D1Brush* const eventBrush =
                event.holiday ? holidayBrush.Get() : occasionBrush.Get();
            context->DrawTextLayout(D2D1::Point2F(left, rowTop), event.layout.Get(),
                                    eventBrush, D2D1_DRAW_TEXT_OPTIONS_NONE);
            const float bulletRadius = std::max(1.5F, 1.9F * s);
            const float bulletX = right - bulletRadius - (2.0F * s);
            context->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(bulletX, rowTop + event.firstLineCenter),
                              bulletRadius, bulletRadius), eventBrush);
            rowTop += static_cast<float>(event.height);
            if (eventIndex + 1 < eventLayouts.size() || showLinksMenu || showDetailsButton) {
                rowTop += static_cast<float>(eventGap);
            }
        }

        // The link list is a real dropdown nested inside the expanded details.
        if (showLinksMenu) {
            const bool menuHovered = hoveredLink_ == -3;
            const D2D1_RECT_F menuRect =
                D2D1::RectF(left + (3.0F * s), rowTop,
                            right - (3.0F * s),
                            rowTop + static_cast<float>(linksMenuButtonHeight));
            const D2D1_ROUNDED_RECT menuShape =
                D2D1::RoundedRect(menuRect, 7.0F * s, 7.0F * s);
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> menuBrush;
            if (SUCCEEDED(context->CreateSolidColorBrush(
                    menuHovered ? Color(235, 222, 203) : Color(246, 239, 228),
                    menuBrush.ReleaseAndGetAddressOf()))) {
                context->FillRoundedRectangle(menuShape, menuBrush.Get());
            }
            linksMenuRect_.left = static_cast<LONG>(left);
            linksMenuRect_.right = static_cast<LONG>(right);
            linksMenuRect_.top = static_cast<LONG>(rowTop);
            linksMenuRect_.bottom = static_cast<LONG>(rowTop + linksMenuButtonHeight);
            const wchar_t* const menuLabel =
                linksExpanded_ ? L"پیوندها  ▴" : L"پیوندها  ▾";
            const D2D1_RECT_F menuLabelRect =
                D2D1::RectF(left + (8.0F * s), rowTop,
                            right - (8.0F * s),
                            rowTop + static_cast<float>(linksMenuButtonHeight));
            context->DrawText(menuLabel, static_cast<UINT32>(wcslen(menuLabel)),
                              aboutFormat.Get(), menuLabelRect,
                              menuHovered ? holidayBrush.Get() : linkBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            rowTop += static_cast<float>(linksMenuButtonHeight);

            if (!linkLayouts.empty()) {
                rowTop += static_cast<float>(eventGap);
                for (size_t linkIndex = 0; linkIndex < linkLayouts.size(); ++linkIndex) {
                    const EventLayout& link = linkLayouts[linkIndex];
                    const bool linkHovered = static_cast<int>(linkIndex) == hoveredLink_;
                    ID2D1Brush* const linkBrushForRow =
                        linkHovered ? holidayBrush.Get() : linkBrush.Get();
                    context->DrawTextLayout(D2D1::Point2F(left, rowTop), link.layout.Get(),
                                            linkBrushForRow, D2D1_DRAW_TEXT_OPTIONS_NONE);
                    const float bulletRadius = std::max(1.5F, 1.9F * s);
                    const float bulletX = right - bulletRadius - (2.0F * s);
                    context->FillEllipse(
                        D2D1::Ellipse(D2D1::Point2F(bulletX, rowTop + link.firstLineCenter),
                                      bulletRadius, bulletRadius), linkBrushForRow);

                    LinkHit hit;
                    hit.rect.left = static_cast<LONG>(left);
                    hit.rect.right = static_cast<LONG>(right);
                    hit.rect.top = static_cast<LONG>(rowTop);
                    hit.rect.bottom = static_cast<LONG>(rowTop + static_cast<float>(link.height));
                    hit.url = link.url;
                    hit.text = link.text;
                    links_.push_back(std::move(hit));

                    rowTop += static_cast<float>(link.height);
                    if (linkIndex + 1 < linkLayouts.size()) {
                        rowTop += static_cast<float>(eventGap);
                    }
                }
            }
            if (showDetailsButton) {
                rowTop += static_cast<float>(eventGap);
            }
        }

        // Keep the main information expander separate from the nested links menu.
        if (showDetailsButton) {
            const bool detailsHovered = hoveredLink_ == -2;
            const D2D1_RECT_F buttonRect =
                D2D1::RectF(left + (3.0F * s), rowTop,
                            right - (3.0F * s),
                            rowTop + static_cast<float>(detailsButtonHeight));
            const D2D1_ROUNDED_RECT buttonShape =
                D2D1::RoundedRect(buttonRect, 7.0F * s, 7.0F * s);
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> buttonBrush;
            if (SUCCEEDED(context->CreateSolidColorBrush(
                    detailsHovered ? Color(235, 222, 203) : Color(246, 239, 228),
                    buttonBrush.ReleaseAndGetAddressOf()))) {
                context->FillRoundedRectangle(buttonShape, buttonBrush.Get());
            }
            detailsRect_.left = static_cast<LONG>(left);
            detailsRect_.right = static_cast<LONG>(right);
            detailsRect_.top = static_cast<LONG>(rowTop);
            detailsRect_.bottom = static_cast<LONG>(rowTop + detailsButtonHeight);
            const wchar_t* const buttonLabel =
                expanded_ ? L"بستن جزئیات  ▴" : L"بیشتر بخوانید  ▾";
            const D2D1_RECT_F labelRect =
                D2D1::RectF(left + (8.0F * s), rowTop,
                            right - (8.0F * s),
                            rowTop + static_cast<float>(detailsButtonHeight));
            context->DrawText(buttonLabel, static_cast<UINT32>(wcslen(buttonLabel)),
                              aboutFormat.Get(), labelRect,
                              detailsHovered ? holidayBrush.Get() : linkBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            rowTop += static_cast<float>(detailsButtonHeight);
        }
    }

    rowTop += static_cast<float>(aboutGap);
    context->DrawLine(D2D1::Point2F(left, rowTop), D2D1::Point2F(right, rowTop),
                      separatorBrush.Get(), 1.0F);
    rowTop += 1.0F;
    rowTop += static_cast<float>(aboutTopGap);
    // Make the whole footer band the hit target, not only the glyphs. This is
    // a much easier target to discover and click with a trackpad or touchpad.
    aboutRect_.left = static_cast<LONG>(left);
    aboutRect_.right = static_cast<LONG>(right);
    aboutRect_.top = static_cast<LONG>(rowTop);
    aboutRect_.bottom = static_cast<LONG>(rowTop + static_cast<float>(aboutHeight));
    const D2D1_RECT_F aboutTextRect =
        D2D1::RectF(left, rowTop, right, rowTop + static_cast<float>(aboutHeight));
    context->DrawText(kAboutRowText, static_cast<UINT32>(std::size(kAboutRowText) - 1),
                      aboutFormat.Get(), aboutTextRect,
                      hoveredAbout_ ? holidayBrush.Get() : linkBrush.Get(),
                      D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);

    if (hoveredLink_ >= static_cast<int>(links_.size())) {
        hoveredLink_ = -1;
    }

    const HRESULT drawResult = context->EndDraw();
    if (FAILED(drawResult)) {
        return false;
    }
    return surface_.Present();
}

void TooltipWindow::Refresh() {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return;
    }
    if (!Render(lastContent_, lastClock_, lastMonitor_, lastDpi_)) {
        return;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    motion_.ApplyFrame(motion_.alpha(), 0);
}

int TooltipWindow::HitTestLink(POINT screenPoint) const {
    if (window_ == nullptr) {
        return -1;
    }
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == 0) {
        return -1;
    }
    // Test the independent details control before inspecting occasion links.
    if (detailsRect_.right > detailsRect_.left &&
        PtInRect(&detailsRect_, point) != FALSE) {
        return -2;
    }
    if (linksMenuRect_.right > linksMenuRect_.left &&
        PtInRect(&linksMenuRect_, point) != FALSE) {
        return -3;
    }
    if (links_.empty()) {
        return -1;
    }
    for (size_t index = 0; index < links_.size(); ++index) {
        if (PtInRect(&links_[index].rect, point) != 0) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void TooltipWindow::HandleMouseMove(POINT screenPoint) {
    KeepOpen();
    const int hit = HitTestLink(screenPoint);
    POINT point = screenPoint;
    const bool overAbout = window_ != nullptr && ScreenToClient(window_, &point) != FALSE &&
                           PtInRect(&aboutRect_, point) != FALSE;
    if (hit != hoveredLink_ || overAbout != hoveredAbout_) {
        hoveredLink_ = hit;
        hoveredAbout_ = overAbout;
        Refresh();
    }

    SetCursor(LoadCursorW(nullptr,
                          (hit >= 0 || hit == -2 || hit == -3 || overAbout) ? IDC_HAND : IDC_ARROW));
}

void TooltipWindow::HandleClick(POINT screenPoint) {
    KeepOpen();
    if (window_ != nullptr) {
        POINT point = screenPoint;
        if (ScreenToClient(window_, &point) != FALSE && PtInRect(&aboutRect_, point) != FALSE) {
            if (aboutHandler_) {
                aboutHandler_();
            }
            return;
        }
    }
    const int hit = HitTestLink(screenPoint);
    if (hit == -2) {
        expanded_ = !expanded_;
        if (!expanded_) {
            linksExpanded_ = false;
        }
        hoveredLink_ = -1;
        Refresh();
        return;
    }
    if (hit == -3) {
        linksExpanded_ = !linksExpanded_;
        hoveredLink_ = -1;
        Refresh();
        return;
    }
    if (hit < 0 || static_cast<size_t>(hit) >= links_.size()) {
        return;
    }
    const LinkHit& link = links_[static_cast<size_t>(hit)];
    if (link.url.empty()) {
        return;
    }
    const std::wstring url = link.url;
    if (!url.empty()) {
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

bool TooltipWindow::ContainsPoint(POINT point, int tolerance) const {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return false;
    }
    RECT rect{};
    if (GetWindowRect(window_, &rect) == 0) {
        return false;
    }
    // A small tolerance keeps the card open while the pointer just grazes its
    // edge, so a slip of the mouse no longer makes the whole popover vanish.
    if (tolerance > 0) {
        InflateRect(&rect, tolerance, tolerance);
    }
    return PtInRect(&rect, point) != FALSE;
}

LRESULT CALLBACK TooltipWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                           LPARAM lParam) {
    return WindowProcDispatch<TooltipWindow>(window, message, wParam, lParam,
                                             &TooltipWindow::HandleMessage);
}

LRESULT TooltipWindow::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_NCHITTEST: {
            const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            RECT rect{};
            if (GetWindowRect(window_, &rect) == 0) {
                return HTTRANSPARENT;
            }
            const RECT body{
                rect.left + bodyLeft_,
                rect.top + bodyTop_,
                rect.left + bodyLeft_ + bodyWidth_,
                rect.top + bodyTop_ + bodyHeight_,
            };
            return (PtInRect(&body, point) != 0) ? HTCLIENT : HTTRANSPARENT;
        }
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = window;
            TrackMouseEvent(&track);
            POINT point{};
            GetCursorPos(&point);
            HandleMouseMove(point);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT point{};
            GetCursorPos(&point);
            HandleClick(point);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            return 0;
        case WM_MOUSELEAVE:
            if (hoveredLink_ != -1 || hoveredAbout_) {
                hoveredLink_ = -1;
                hoveredAbout_ = false;
                Refresh();
            }
            return 0;
        case WM_SETCURSOR:
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        case WM_TIMER:
            if (wParam == kAnimationTimerId) {
                Animate();
                return 0;
            }
            break;
        case WM_DESTROY:
            KillTimer(window, kAnimationTimerId);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool TooltipWindow::Show(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                         UINT dpi) {
    if (window_ == nullptr || content.jalali.year == 0) {
        return false;
    }
    lastContent_ = content;
    lastClock_ = clock;
    lastMonitor_ = monitor;
    lastDpi_ = dpi;
    hoveredLink_ = -1;
    hoveredAbout_ = false;
    expanded_ = false;
    linksExpanded_ = false;
    if (!Render(content, clock, monitor, dpi)) {
        return false;
    }

    motion_.BeginShow(slideDistance_, above_ ? 1 : -1);
    StartAnimationTimer();

    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    if (IsWindowVisible(window_) == 0) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
    return true;
}

bool TooltipWindow::Update(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                           UINT dpi) {
    if (window_ == nullptr || content.jalali.year == 0 || !motion_.IsVisible()) {
        return false;
    }
    lastContent_ = content;
    lastClock_ = clock;
    lastMonitor_ = monitor;
    lastDpi_ = dpi;
    if (!Render(content, clock, monitor, dpi)) {
        return false;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    motion_.ApplyFrame(motion_.alpha(), 0);
    if (IsWindowVisible(window_) == 0) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
    return true;
}

void TooltipWindow::Hide() {
    if (!motion_.IsVisible() || motion_.phase() == CardMotion::Phase::Hiding) {
        return;
    }
    hoveredLink_ = -1;
    hoveredAbout_ = false;
    motion_.BeginHide(motion_.alpha(), slideDistance_, above_ ? 1 : -1);
    StartAnimationTimer();
}

void TooltipWindow::HideNow() {
    StopAnimationTimer();
    hoveredLink_ = -1;
    hoveredAbout_ = false;
    motion_.HideNow();
    if (window_ != nullptr) {
        ShowWindow(window_, SW_HIDE);
    }
}

void TooltipWindow::EnsureTopMost() {
    if (window_ == nullptr || !motion_.IsVisible() || (IsWindowVisible(window_) == 0)) {
        return;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void TooltipWindow::Animate() {
    if (!motion_.IsAnimating()) {
        StopAnimationTimer();
        return;
    }
    if (motion_.Tick()) {
        if (motion_.phase() == CardMotion::Phase::Hidden) {
            ShowWindow(window_, SW_HIDE);
        }
        StopAnimationTimer();
    }
}

void TooltipWindow::StartAnimationTimer() {
    if (window_ == nullptr) {
        return;
    }
    KillTimer(window_, kAnimationTimerId);
    SetTimer(window_, kAnimationTimerId, 15, nullptr);
}

void TooltipWindow::StopAnimationTimer() {
    if (window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
    }
}

}  // namespace segah
