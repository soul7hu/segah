#include "clock_app.hpp"

#include <winreg.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string>

#include "app_messages.hpp"
#include "resource_ids.hpp"
#include "solar.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kMessageWindowClass[] = L"SegahMessageWindow";

// Run-at-logon entry that the tray menu toggles. It lives in the current user's
// own Run key, so it never needs elevation and is easy to remove again.
constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"Segah";

std::wstring QuotedExecutablePath() {
    wchar_t buffer[MAX_PATH * 2]{};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) {
        return {};
    }
    return L"\"" + std::wstring(buffer, length) + L"\"";
}

bool StartupEntryEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t value[1024]{};
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, kRunValueName, nullptr, &type,
                                         reinterpret_cast<BYTE*>(value), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_SZ) {
        return false;
    }
    const std::wstring command = QuotedExecutablePath();
    return !command.empty() && command == value;
}

bool SetStartupEntry(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG status = ERROR_SUCCESS;
    const std::wstring command = QuotedExecutablePath();
    if (!enabled) {
        status = RegDeleteValueW(key, kRunValueName);
        if (status == ERROR_FILE_NOT_FOUND) {
            status = ERROR_SUCCESS;
        }
    } else if (command.empty()) {
        status = ERROR_INVALID_PARAMETER;
    } else {
        status = RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(command.c_str()),
                                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

// Running at logon is on unless the user turns it off, so a fresh copy starts
// itself with Windows. The choice is remembered separately from the Run entry,
// otherwise an unchecked menu item would silently come back on the next launch.
constexpr wchar_t kSettingsKeyPath[] = L"Software\\AyubSoftware\\Segah";
constexpr wchar_t kStartAtLogonValue[] = L"StartAtLogon";

bool StartAtLogonPreferred() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKeyPath, 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS) {
        return true;
    }
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, kStartAtLogonValue, nullptr, &type,
                                         reinterpret_cast<BYTE*>(&value), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_DWORD || bytes != sizeof(value)) {
        return true;
    }
    return value != 0;
}

void RememberStartAtLogon(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    const DWORD value = enabled ? 1 : 0;
    RegSetValueExW(key, kStartAtLogonValue, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value),
                   sizeof(value));
    RegCloseKey(key);
}

struct DisplayFlag { const wchar_t* name; bool CalendarDisplayOptions::*field; bool fallback; };
const DisplayFlag kDisplayFlags[] = {
    {L"ShowHijri", &CalendarDisplayOptions::hijri, false},
    {L"AncientDate", &CalendarDisplayOptions::ancientDate, true},
    {L"AncientFestivals", &CalendarDisplayOptions::ancientFestivals, true},
    {L"StrictBastani", &CalendarDisplayOptions::strictBastani, false},
    {L"Gahambars", &CalendarDisplayOptions::gahambars, false},
    {L"SunTimes", &CalendarDisplayOptions::sun, true},
    {L"IranianOnly", &CalendarDisplayOptions::iranianOnly, true},
    {L"OfficialHolidays", &CalendarDisplayOptions::officialHolidays, true},
    {L"ShowJalali", &CalendarDisplayOptions::jalali, true},
    {L"ShowGregorian", &CalendarDisplayOptions::gregorian, false},
    {L"ShowDayMeaning", &CalendarDisplayOptions::dayMeaning, true},
    {L"ShowReflection", &CalendarDisplayOptions::reflection, false},
    {L"ShowDetails", &CalendarDisplayOptions::details, true},
    {L"ShowMonthLink", &CalendarDisplayOptions::monthLink, true},
    {L"ShowEvents", &CalendarDisplayOptions::events, true},
    {L"ShowSeason", &CalendarDisplayOptions::season, false},
    {L"ShowTwilight", &CalendarDisplayOptions::twilight, false},
    {L"SiteAncient", &CalendarDisplayOptions::siteAncient, true},
    {L"SitePahlavi", &CalendarDisplayOptions::sitePahlavi, true},
    {L"SiteWorld", &CalendarDisplayOptions::siteWorld, false},
    {L"SiteShia", &CalendarDisplayOptions::siteShia, false},
    {L"SiteUprising", &CalendarDisplayOptions::siteUprising, true},
    {L"SiteOther", &CalendarDisplayOptions::siteOther, false},
};
DWORD ReadNumberSetting(const wchar_t* name, DWORD fallback) {
    HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,kSettingsKeyPath,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return fallback;
    DWORD value=0,bytes=sizeof(value),type=0;
    const LONG status=RegQueryValueExW(key,name,nullptr,&type,reinterpret_cast<BYTE*>(&value),&bytes);
    RegCloseKey(key);
    return status==ERROR_SUCCESS&&type==REG_DWORD&&bytes==sizeof(value)?value:fallback;
}
bool ReadSetting(const wchar_t* name, DWORD fallback) {
    HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,kSettingsKeyPath,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return fallback!=0;
    DWORD value=0,bytes=sizeof(value),type=0;
    const LONG status=RegQueryValueExW(key,name,nullptr,&type,reinterpret_cast<BYTE*>(&value),&bytes);
    RegCloseKey(key);
    return status==ERROR_SUCCESS&&type==REG_DWORD&&bytes==sizeof(value)?value!=0:fallback!=0;
}
void WriteSetting(const wchar_t* name, DWORD value) {
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,kSettingsKeyPath,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return;
    RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<const BYTE*>(&value),sizeof(value));RegCloseKey(key);
}
CalendarDisplayOptions LoadDisplayOptions() {
    CalendarDisplayOptions o;
    for(const auto& f:kDisplayFlags)o.*(f.field)=ReadSetting(f.name,f.fallback?1:0);
    o.sunPlace=static_cast<int>(ReadNumberSetting(L"SunCity",0));

    // One-time migration for the Shahanshahi-first layout and the expanded
    // Iranian event catalogue. Keep the Jalali year visible, remove the
    // duplicate Gregorian row, and enable the newly bundled Iranian records.
    if (ReadNumberSetting(L"CalendarLayoutVersion", 0) < 2) {
        o.jalali = true;
        o.gregorian = false;
        o.siteAncient = true;
        o.sitePahlavi = true;
        o.siteUprising = true;
        WriteSetting(L"ShowJalali", 1);
        WriteSetting(L"ShowGregorian", 0);
        WriteSetting(L"SiteAncient", 1);
        WriteSetting(L"SitePahlavi", 1);
        WriteSetting(L"SiteUprising", 1);
        WriteSetting(L"CalendarLayoutVersion", 2);
    }
    return o;
}
void SaveDisplayOptions(const CalendarDisplayOptions& o) {
    for(const auto& f:kDisplayFlags)WriteSetting(f.name,o.*(f.field)?1:0);
    WriteSetting(L"SunCity",static_cast<DWORD>(std::max(0,o.sunPlace)));
}

bool SameOccasions(const std::vector<Occasion>& a, const std::vector<Occasion>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t index = 0; index < a.size(); ++index) {
        if (a[index].text != b[index].text || a[index].url != b[index].url ||
            a[index].holiday != b[index].holiday) {
            return false;
        }
    }
    return true;
}

bool SameDate(const Date& a, const Date& b);

bool SameContent(const PopoverContent& a, const PopoverContent& b) {
    return a.hasHijri == b.hasHijri && a.hasShahanshahi == b.hasShahanshahi &&
           a.holiday == b.holiday && a.holidayKnown == b.holidayKnown &&
           a.fromApi == b.fromApi && SameOccasions(a.occasions,b.occasions) &&
           SameDate(a.jalali,b.jalali) && SameDate(a.gregorian,b.gregorian) &&
           SameDate(a.hijri,b.hijri) && SameDate(a.shahanshahi,b.shahanshahi) &&
           a.jalaliMonthName==b.jalaliMonthName && a.gregorianMonthName==b.gregorianMonthName &&
           a.hijriMonthName==b.hijriMonthName && a.shahanshahiMonthName==b.shahanshahiMonthName &&
           a.weekday==b.weekday && a.ancientLine==b.ancientLine && a.sunLine==b.sunLine &&
           a.meaningLine==b.meaningLine && a.seasonLine==b.seasonLine &&
           a.reflectionLine==b.reflectionLine && a.showJalali==b.showJalali &&
           a.showGregorian==b.showGregorian && SameOccasions(a.details,b.details);
}

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

bool SameSnapshot(const CalendarSnapshot& a, const CalendarSnapshot& b) {
    return a.valid == b.valid && SameDate(a.jalali, b.jalali) &&
           SameDate(a.gregorian, b.gregorian) && SameDate(a.hijri, b.hijri) &&
           a.jalaliMonthName == b.jalaliMonthName && a.hijriMonthName == b.hijriMonthName &&
           a.holiday == b.holiday && SameOccasions(a.occasions, b.occasions);
}

bool IsNativeTooltipClass(const wchar_t* className) {
    static const wchar_t* const kTooltipClasses[] = {
        L"tooltips_class32",
        L"XamlExplorerHostIslandWindow",
        L"Xaml_WindowedPopupClass",
        L"Windows.UI.Core.CoreWindow",
        L"Microsoft.UI.Content.DesktopChildSiteBridge",
        L"DirectUIHWND",
    };
    return std::any_of(std::begin(kTooltipClasses), std::end(kTooltipClasses),
                       [&](const wchar_t* candidate) { return wcscmp(className, candidate) == 0; });
}

struct TooltipEnumContext {
    RECT zone{};
    RECT clock{};
};

BOOL CALLBACK HideNativeTooltipProc(HWND window, LPARAM lParam) {
    auto const* context = reinterpret_cast<TooltipEnumContext*>(lParam);
    if (context == nullptr || (IsWindowVisible(window) == 0)) {
        return TRUE;
    }
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId == GetCurrentProcessId()) {
        return TRUE;
    }
    wchar_t className[64]{};
    if (GetClassNameW(window, className, static_cast<int>(std::size(className))) == 0) {
        return TRUE;
    }
    if (!IsNativeTooltipClass(className)) {
        return TRUE;
    }
    RECT rect{};
    if (GetWindowRect(window, &rect) == 0) {
        return TRUE;
    }
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0 || width > 480 || height > 200) {
        return TRUE;
    }
    // Never hide a window that substantially covers the clock button itself;
    // that window is the clock host, not its transient tooltip.
    RECT overlap{};
    if (IntersectRect(&overlap, &rect, &context->clock) != 0) {
        const long long overlapArea =
            static_cast<long long>(overlap.right - overlap.left) * (overlap.bottom - overlap.top);
        const long long clockArea =
            static_cast<long long>(context->clock.right - context->clock.left) *
            (context->clock.bottom - context->clock.top);
        if (clockArea > 0 && overlapArea * 4 >= clockArea) {
            return TRUE;
        }
    }
    RECT intersection{};
    if (IntersectRect(&intersection, &rect, &context->zone) != 0) {
        ShowWindow(window, SW_HIDE);
    }
    return TRUE;
}

}  // namespace

ClockApp* ClockApp::mouseHookOwner_ = nullptr;

ClockApp::ClockApp(HINSTANCE instance) : instance_(instance) {}

ClockApp::~ClockApp() {
    Shutdown();
}

bool ClockApp::Initialize() {
    if (instance_ == nullptr) {
        return false;
    }

    icon_ = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    if (icon_ == nullptr) {
        icon_ = LoadIconW(nullptr, IDI_APPLICATION);
    }
    if (icon_ == nullptr) {
        return false;
    }

    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");

    if (!CreateMessageWindow()) {
        return false;
    }
    if (!graphics_.Initialize(instance_)) {
        return false;
    }
    if (!tooltip_.Create(graphics_, instance_)) {
        return false;
    }
    tooltip_.SetAboutHandler([this] { ShowAbout(); });
    if (!about_.Create(graphics_, instance_)) {
        return false;
    }

    display_ = LoadDisplayOptions();
    if (hijriForcedOn_) display_.hijri = true;

    // The tray toggle starts out checked, so a fresh copy registers itself for
    // logon; an earlier "off" choice is respected and never re-enabled here.
    if (StartAtLogonPreferred()) {
        SetStartupEntry(true);
    }

    locator_.Start();
    calendar_.Start();
    calendar_.RequestToday();
    AddTrayIcon();

    // Every click is checked at once against the cards, so a click on any other
    // window closes them immediately instead of waiting for the pointer to
    // wander away on its own. A failure here only loses that shortcut.
    mouseHookOwner_ = this;
    mouseHook_ = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, instance_, 0);

    pollTimerId_ = SetTimer(window_, kPollTimerId, kPollIntervalMs, nullptr);
    return pollTimerId_ != 0;
}

bool ClockApp::CreateMessageWindow() {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance_;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kMessageWindowClass;

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    // A 1x1 window gives the tray menu a real foreground owner. It is moved
    // completely off screen and is never shown to the user.
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, kMessageWindowClass, L"Segah",
                              WS_POPUP, -32000, -32000, 1, 1, nullptr, nullptr, instance_, this);
    if (window_ == nullptr) {
        return false;
    }
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    return true;
}

int ClockApp::Run() {
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    Shutdown();
    return static_cast<int>(message.wParam);
}

void ClockApp::Shutdown() {
    if (shuttingDown_) {
        return;
    }
    shuttingDown_ = true;

    if (mouseHook_ != nullptr) {
        UnhookWindowsHookEx(mouseHook_);
        mouseHook_ = nullptr;
    }
    if (mouseHookOwner_ == this) {
        mouseHookOwner_ = nullptr;
    }

    if (pollTimerId_ != 0 && window_ != nullptr) {
        KillTimer(window_, kPollTimerId);
        pollTimerId_ = 0;
    }

    tooltip_.Destroy();
    about_.Destroy();
    graphics_.Shutdown();
    calendar_.Stop();
    locator_.Stop();
    tray_.Remove();

    if (window_ != nullptr) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    UnregisterClassW(kMessageWindowClass, instance_);
}

LRESULT CALLBACK ClockApp::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    return WindowProcDispatch<ClockApp>(window, message, wParam, lParam, &ClockApp::HandleMessage);
}

LRESULT ClockApp::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kPollTimerId) {
                OnPoll();
                return 0;
            }
            break;
        case kTrayCallbackMessage:
            OnTrayEvent(lParam);
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case kTrayAboutCommand:
                    ShowAbout();
                    break;
                case kTrayExitCommand:
                    Shutdown();
                    break;
                default:
                    break;
            }
            return 0;
        case WM_CLOSE:
            Shutdown();
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam != 0) {
                Shutdown();
            }
            return 0;
        case WM_TIMECHANGE:
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_DPICHANGED:
            ResetHover();
            return 0;
        case WM_POWERBROADCAST:
            if (wParam == PBT_APMSUSPEND) {
                ResetHover();
            }
            return TRUE;
        default:
            break;
    }

    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_) {
        AddTrayIcon();
        ResetHover();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

const ClockPlacement& ClockApp::PreferredPlacement() const {
    if (placement_.valid) {
        return placement_;
    }
    for (const ClockPlacement& candidate : placements_) {
        if (candidate.valid) {
            return candidate;
        }
    }
    return placement_;
}

void ClockApp::OnPoll() {
    if (shuttingDown_ || menuOpen_) {
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (!tray_.IsAdded() && now - lastTrayRetryTick_ >= kTrayRetryIntervalMs) {
        AddTrayIcon();
    }
    calendar_.RequestToday();

    // Keep the cards above every other window, including other topmost ones
    // that appear later (taskbar flyouts, notifications, full-screen apps).
    if (now - lastTopMostTick_ >= kTopMostReassertIntervalMs) {
        lastTopMostTick_ = now;
        tooltip_.EnsureTopMost();
        about_.EnsureTopMost();
    }

    placements_ = locator_.Placements();

    POINT cursor{};
    const bool haveCursor = GetCursorPos(&cursor) != FALSE;

    // The active placement is the taskbar whose clock sits under the cursor.
    // While the pointer is elsewhere (on the popover, say) the previous one is
    // kept as long as its taskbar still exists, so the card does not jump.
    bool foundUnderCursor = false;
    if (haveCursor) {
        for (const ClockPlacement& candidate : placements_) {
            if (!candidate.valid) {
                continue;
            }
            RECT hit = candidate.clock;
            InflateRect(&hit, 1, 1);
            if (PtInRect(&hit, cursor) != FALSE) {
                placement_ = candidate;
                foundUnderCursor = true;
                break;
            }
        }
    }
    if (!foundUnderCursor) {
        bool stillThere = false;
        for (const ClockPlacement& candidate : placements_) {
            if (candidate.taskbarWindow == placement_.taskbarWindow && candidate.valid) {
                placement_ = candidate;
                stillThere = true;
                break;
            }
        }
        if (!stillThere) {
            placement_ = {};
            for (const ClockPlacement& candidate : placements_) {
                if (candidate.valid) {
                    placement_ = candidate;
                    break;
                }
            }
        }
    }

    RefreshPopoverContent(calendar_.Snapshot());

    // While the About card is up it owns the screen: the calendar popover goes
    // away at once, without its closing animation, and stays away until the user
    // comes back, instead of lingering beside or behind the About card.
    RECT aboutRect{};
    if (about_.ScreenRect(aboutRect)) {
        if (hovering_ || tooltip_.IsVisible()) {
            hovering_ = false;
            hasShownContent_ = false;
            tooltip_.HideNow();
        }
        return;
    }

    // The popup can outlive an auto-hidden taskbar and its placement.
    if (haveCursor && tooltip_.ContainsPoint(cursor) &&
        (!placement_.valid || !CursorOverClock(placement_, cursor))) {
        lastInsideTick_ = now;
        tooltip_.KeepOpen();
        hovering_ = true;
        return;
    }

    // Once the user explicitly expands the details, treat the popover like a
    // page rather than a hover tooltip. It stays open while the user reads or
    // moves the pointer; DismissForOutsideClick still closes it on outside
    // clicks, and the About card above retains its normal behaviour.
    if (tooltip_.IsVisible() && tooltip_.IsExpanded()) {
        return;
    }

    // First run after install: keep the popover on screen until the user
    // clicks outside or moves onto the clock, where normal hover takes over.
    if (revealOnStart_ && haveCursor && placement_.valid && CursorOverClock(placement_, cursor)) {
        revealOnStart_ = false;
    }
    if (revealOnStart_) {
        if (placement_.valid && placement_.taskbarVisible) {
            if (!tooltip_.IsVisible()) {
                if (tooltip_.Show(popoverContent_, placement_.clock, placement_.monitor,
                                  placement_.dpi)) {
                    shownContent_ = popoverContent_;
                    hasShownContent_ = true;
                    hovering_ = true;
                }
            } else if (hasShownContent_ && !SameContent(shownContent_, popoverContent_) &&
                       tooltip_.Update(popoverContent_, placement_.clock, placement_.monitor,
                                       placement_.dpi)) {
                shownContent_ = popoverContent_;
            }
            return;
        }
    }

    // Allow time to cross the gap before invalidating the shell anchor.
    if (haveCursor && placement_.valid && CursorOverClock(placement_, cursor)) {
        lastInsideTick_ = now;
    } else if (haveCursor && tooltip_.IsVisible() && now - lastInsideTick_ < 300) {
        return;
    }
    if (!haveCursor || !placement_.valid || !placement_.taskbarVisible) {
        ResetHover();
        return;
    }

    const PopoverContent& content = popoverContent_;
    const bool overClock = CursorOverClock(placement_, cursor);
    // The card stays open while the pointer travels from the clock to one of
    // the events, so its links can be clicked without the popover vanishing.
    // It also forgives a near miss: within a short distance of the card or of
    // the About card the popover waits, and only a clear move away closes it.
    const int dpi = placement_.dpi != 0 ? static_cast<int>(placement_.dpi) : 96;
    const int proximity = std::max(12, ((72 * dpi) + 48) / 96);
    const auto nearRect = [proximity](RECT rect, POINT point) {
        InflateRect(&rect, proximity, proximity);
        return PtInRect(&rect, point) != FALSE;
    };
    const bool overPopover = tooltip_.IsVisible() && tooltip_.ContainsPoint(cursor, proximity);
    const bool nearAbout = about_.ScreenRect(aboutRect) && nearRect(aboutRect, cursor);
    if (!overClock && !overPopover && !nearAbout) {
        clickSuppressed_ = false;
        ResetHover();
        return;
    }

    // A click on the clock belongs to Windows: it opens the calendar flyout.
    // Do not immediately cover that flyout with our own popover. Wait until
    // the pointer actually leaves the clock before offering the popover again.
    if (overClock) {
        if (GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0 ||
            GetAsyncKeyState(VK_MBUTTON) < 0) {
            clickSuppressed_ = true;
            ResetHover();
            return;
        }
        if (clickSuppressed_) {
            ResetHover();
            return;
        }
    }

    SuppressNativeClockTooltip(placement_);
    // Once the pointer has entered our own card, Windows may report the
    // card (rather than the taskbar) at the clock's screen point. Do not let
    // that transient hit-test result dismiss the card while it is being read.
    if (!TaskbarIsUnderClock(placement_) && !overPopover && !nearAbout) {
        ResetHover();
        return;
    }

    if (hoverSinceTick_ == 0) {
        hoverSinceTick_ = now;
    }

    // A click on the date belongs to Windows, so a pointer that is only passing
    // over it should not open the card. Require a short steady hover first.
    if (!tooltip_.IsVisible() && now - hoverSinceTick_ < kPopoverHoverDelayMs) {
        return;
    }

    // Do not open the popover with the local fallback while the first API
    // answer of the day is still on its way: when it lands a moment later the
    // card would visibly grow by a row (the Hijri date). A short wait keeps
    // the card stable; if the request takes longer, show the fallback anyway.
    if (!tooltip_.IsVisible() && !content.fromApi && calendar_.IsPending() &&
        now - hoverSinceTick_ < kPopoverDataWaitMs) {
        return;
    }

    if (!hovering_) {
        hovering_ = true;
        if (!tooltip_.IsVisible() &&
            tooltip_.Show(content, placement_.clock, placement_.monitor, placement_.dpi)) {
            shownContent_ = content;
            hasShownContent_ = true;
        }
        return;
    }

    if (!tooltip_.IsVisible()) {
        if (tooltip_.Show(content, placement_.clock, placement_.monitor, placement_.dpi)) {
            shownContent_ = content;
            hasShownContent_ = true;
        }
        return;
    }

    if (hasShownContent_ && !SameContent(shownContent_, content) &&
        tooltip_.Update(content, placement_.clock, placement_.monitor, placement_.dpi)) {
        shownContent_ = content;
    }
}

void ClockApp::RefreshPopoverContent(const CalendarSnapshot& snapshot) {
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    const Date today{
        static_cast<int>(localTime.wYear),
        static_cast<int>(localTime.wMonth),
        static_cast<int>(localTime.wDay),
    };
    if (contentDayValid_ && SameDate(contentDay_, today) &&
        SameSnapshot(contentSnapshot_, snapshot) && SameOptions(contentOptions_, display_)) {
        return;
    }
    popoverContent_ = MakePopoverContent(snapshot, display_);
    contentSnapshot_ = snapshot;
    contentOptions_ = display_;
    contentDay_ = today;
    contentDayValid_ = true;
}

void ClockApp::SuppressNativeClockTooltip(const ClockPlacement& placement) {
    TooltipEnumContext context;
    context.zone = placement.clock;
    context.clock = placement.clock;
    context.zone.left -= 24;
    context.zone.right += 24;
    context.zone.top -= 120;
    context.zone.bottom += 6;
    EnumWindows(HideNativeTooltipProc, reinterpret_cast<LPARAM>(&context));
}

void ClockApp::ResetHover() {
    lastInsideTick_ = 0;
    hoverSinceTick_ = 0;
    hovering_ = false;
    hasShownContent_ = false;
    tooltip_.Hide();
}

LRESULT CALLBACK ClockApp::MouseHookProc(int code, WPARAM wParam, LPARAM lParam) {
    ClockApp* const self = mouseHookOwner_;
    if (code == HC_ACTION && self != nullptr &&
        (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN || wParam == WM_MBUTTONDOWN ||
         wParam == WM_XBUTTONDOWN)) {
        const auto* const info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (info != nullptr) {
            self->DismissForOutsideClick(info->pt);
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

// A click outside every card closes them all at once: the popover leaves the
// screen without its closing animation and the About card is hidden, so the
// window that was just clicked is never left with a lingering topmost card in
// front of it. A click inside a card belongs to that card, so its links and
// buttons keep working.
void ClockApp::DismissForOutsideClick(POINT screenPoint) {
    if (shuttingDown_) {
        return;
    }
    const bool popoverOpen = tooltip_.IsVisible();
    RECT aboutRect{};
    const bool aboutOpen = about_.ScreenRect(aboutRect);
    if (!popoverOpen && !aboutOpen) {
        return;
    }
    if (popoverOpen && tooltip_.ContainsPoint(screenPoint)) {
        return;
    }
    if (aboutOpen && PtInRect(&aboutRect, screenPoint) != FALSE) {
        return;
    }
    tooltip_.HideNow();
    about_.Hide();
    revealOnStart_ = false;
    ResetHover();
}

bool ClockApp::CursorOverClock(const ClockPlacement& placement, POINT cursor) {
    RECT hit = placement.clock;
    InflateRect(&hit, 1, 1);
    return PtInRect(&hit, cursor) != FALSE;
}

bool ClockApp::TaskbarIsUnderClock(const ClockPlacement& placement) {
    if (placement.taskbarWindow == nullptr) {
        return false;
    }
    const POINT center{
        (placement.clock.left + placement.clock.right) / 2,
        (placement.clock.top + placement.clock.bottom) / 2,
    };
    HWND hit = WindowFromPoint(center);
    if (hit == nullptr) {
        return false;
    }
    wchar_t className[64]{};
    if ((GetClassNameW(hit, className, static_cast<int>(std::size(className))) > 0) &&
        (IsNativeTooltipClass(className) || wcscmp(className, L"SegahTooltipWindow") == 0)) {
        return true;
    }

    return GetAncestor(hit, GA_ROOT) == placement.taskbarWindow;
}

void ClockApp::OnTrayEvent(LPARAM lParam) {
    if (shuttingDown_) {
        return;
    }
    const UINT event = LOWORD(lParam);
    if (event == WM_CONTEXTMENU || event == NIN_SELECT || event == NIN_KEYSELECT) {
        ShowTrayMenu();
    }
}

void ClockApp::AddTrayIcon() {
    lastTrayRetryTick_ = GetTickCount64();
    if (tray_.IsAdded() || window_ == nullptr || icon_ == nullptr) {
        return;
    }
    tray_.Add(window_, icon_, L"سه‌گاه");
}

void ClockApp::ShowTrayMenu() {
    if (menuOpen_ || shuttingDown_ || window_ == nullptr) return;
    menuOpen_ = true;
    revealOnStart_ = false;
    ResetHover();
    tooltip_.HideNow();
    HMENU menu=CreatePopupMenu(), dates=CreatePopupMenu(), cities=CreatePopupMenu(), events=CreatePopupMenu();
    if(!menu||!dates||!cities||!events){if(menu)DestroyMenu(menu);if(dates)DestroyMenu(dates);if(cities)DestroyMenu(cities);if(events)DestroyMenu(events);menuOpen_=false;return;}
    AppendMenuW(dates,MF_STRING|(display_.hijri?MF_CHECKED:0),kTrayHijriCommand,L"تاریخ قمری");
    AppendMenuW(dates,MF_STRING|(display_.ancientDate?MF_CHECKED:0),kTrayAncientCommand,L"گاه‌شماری باستانی و نام روز");
    AppendMenuW(dates,MF_STRING|(display_.jalali?MF_CHECKED:0),kTrayJalaliCommand,L"نمایش سال خورشیدی کنار شاهنشاهی");
    AppendMenuW(dates,MF_STRING|(display_.gregorian?MF_CHECKED:0),kTrayGregorianCommand,L"تاریخ میلادی");
    AppendMenuW(dates,MF_STRING|(display_.dayMeaning?MF_CHECKED:0),kTrayDayMeaningCommand,L"معنای نام روز");
    AppendMenuW(dates,MF_STRING|(display_.reflection?MF_CHECKED:0),kTrayReflectionCommand,L"اندیشه روز");
    AppendMenuW(dates,MF_STRING|(display_.details?MF_CHECKED:0),kTrayDetailsCommand,L"بیشتر بخوانید");
    AppendMenuW(dates,MF_STRING|(display_.monthLink?MF_CHECKED:0),kTrayMonthLinkCommand,L"پیوند ماه با امشاسپندان");
    AppendMenuW(dates,MF_STRING|(display_.season?MF_CHECKED:0),kTraySeasonCommand,L"فصل و برج خورشید");
    AppendMenuW(dates,MF_STRING|(display_.twilight?MF_CHECKED:0),kTrayTwilightCommand,L"سپیده‌دم، ظهر و شفق");
    AppendMenuW(dates,MF_STRING|(display_.sun?MF_CHECKED:0),kTraySunCommand,L"طلوع و غروب خورشید");
    const auto& places=SunPlaces();
    for(size_t i=0;i<places.size();++i)AppendMenuW(cities,MF_STRING|(display_.sunPlace==static_cast<int>(i)?MF_CHECKED:0),kTrayCityBaseCommand+static_cast<UINT>(i),places[i].name);
    AppendMenuW(events,MF_STRING|(display_.iranianOnly?MF_CHECKED:0),kTrayIranianOnlyCommand,L"فقط مناسبت‌های ایرانی");
    AppendMenuW(events,MF_STRING|(display_.ancientFestivals?MF_CHECKED:0),kTrayFestivalsCommand,L"افزودن جشن‌های ایرانی");
    AppendMenuW(events,MF_STRING|(display_.strictBastani?MF_CHECKED:0),kTrayStrictCommand,L"جشن‌ها بر پایه گاه‌شماری باستانی");
    AppendMenuW(events,MF_STRING|(display_.gahambars?MF_CHECKED:0),kTrayGahambarCommand,L"گاهنبارها");
    AppendMenuW(events,MF_STRING|(display_.officialHolidays?MF_CHECKED:0),kTrayHolidaysCommand,L"نمایش تعطیلات رسمی");
    AppendMenuW(events,MF_STRING|(display_.events?MF_CHECKED:0),kTrayEventsCommand,L"مناسبت‌های time.ir");
    AppendMenuW(events,MF_STRING|(display_.siteAncient?MF_CHECKED:0),kTraySiteAncientCommand,L"منبع تقویم: باستانی");
    AppendMenuW(events,MF_STRING|(display_.sitePahlavi?MF_CHECKED:0),kTraySitePahlaviCommand,L"منبع تقویم: پهلوی");
    AppendMenuW(events,MF_STRING|(display_.siteWorld?MF_CHECKED:0),kTraySiteWorldCommand,L"منبع تقویم: جهانی");
    AppendMenuW(events,MF_STRING|(display_.siteShia?MF_CHECKED:0),kTraySiteShiaCommand,L"منبع تقویم: قمری (شیعه)");
    AppendMenuW(events,MF_STRING|(display_.siteUprising?MF_CHECKED:0),kTraySiteUprisingCommand,L"منبع تقویم: خیزش‌ها و سوگواری‌ها");
    AppendMenuW(events,MF_STRING|(display_.siteOther?MF_CHECKED:0),kTraySiteOtherCommand,L"منبع تقویم: سایر");
    AppendMenuW(menu,MF_STRING|(StartupEntryEnabled()?MF_CHECKED:0),kTrayStartupCommand,L"\u200EStart with Windows");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(dates),L"تاریخ‌ها");
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(cities),L"شهر (طلوع و غروب)");
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(events),L"مناسبت‌ها");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,kTrayAboutCommand,L"\u200EAbout");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,kTrayExitCommand,L"\u200EExit");
    POINT cursor{};GetCursorPos(&cursor);HWND previous=GetForegroundWindow();SetForegroundWindow(window_);
    const UINT command=static_cast<UINT>(TrackPopupMenu(menu,TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY,cursor.x,cursor.y,0,window_,nullptr));
    DestroyMenu(menu);PostMessageW(window_,WM_NULL,0,0);
    if(previous&&previous!=window_&&IsWindow(previous))SetForegroundWindow(previous);
    menuOpen_=false;
    if(command==kTrayStartupCommand){const bool enabled=!StartupEntryEnabled();SetStartupEntry(enabled);RememberStartAtLogon(enabled);return;}
    if(command==kTrayAboutCommand){ShowAbout();return;}
    if(command==kTrayExitCommand){Shutdown();return;}
    bool changed=true;
    if(command==kTrayHijriCommand)display_.hijri=!display_.hijri;
    else if(command==kTrayAncientCommand)display_.ancientDate=!display_.ancientDate;
    else if(command==kTraySunCommand)display_.sun=!display_.sun;
    else if(command==kTrayIranianOnlyCommand)display_.iranianOnly=!display_.iranianOnly;
    else if(command==kTrayFestivalsCommand)display_.ancientFestivals=!display_.ancientFestivals;
    else if(command==kTrayStrictCommand)display_.strictBastani=!display_.strictBastani;
    else if(command==kTrayGahambarCommand)display_.gahambars=!display_.gahambars;
    else if(command==kTrayHolidaysCommand)display_.officialHolidays=!display_.officialHolidays;
    else if(command==kTrayJalaliCommand)display_.jalali=!display_.jalali;
    else if(command==kTrayGregorianCommand)display_.gregorian=!display_.gregorian;
    else if(command==kTrayDayMeaningCommand)display_.dayMeaning=!display_.dayMeaning;
    else if(command==kTrayReflectionCommand)display_.reflection=!display_.reflection;
    else if(command==kTrayDetailsCommand)display_.details=!display_.details;
    else if(command==kTrayMonthLinkCommand)display_.monthLink=!display_.monthLink;
    else if(command==kTrayEventsCommand)display_.events=!display_.events;
    else if(command==kTraySiteAncientCommand)display_.siteAncient=!display_.siteAncient;
    else if(command==kTraySitePahlaviCommand)display_.sitePahlavi=!display_.sitePahlavi;
    else if(command==kTraySiteWorldCommand)display_.siteWorld=!display_.siteWorld;
    else if(command==kTraySiteShiaCommand)display_.siteShia=!display_.siteShia;
    else if(command==kTraySiteUprisingCommand)display_.siteUprising=!display_.siteUprising;
    else if(command==kTraySiteOtherCommand)display_.siteOther=!display_.siteOther;
    else if(command==kTraySeasonCommand)display_.season=!display_.season;
    else if(command==kTrayTwilightCommand)display_.twilight=!display_.twilight;
    else if(command>=kTrayCityBaseCommand&&command<kTrayCityBaseCommand+places.size())display_.sunPlace=static_cast<int>(command-kTrayCityBaseCommand);
    else changed=false;
    if(changed){SaveDisplayOptions(display_);contentDayValid_=false;RefreshPopoverContent(calendar_.Snapshot());}
}

void ClockApp::ShowAbout() {
    if (shuttingDown_ || window_ == nullptr) {
        return;
    }

    const ClockPlacement& placement = PreferredPlacement();
    RECT anchor = placement.clock;
    RECT monitor = placement.monitor;
    UINT dpi = placement.dpi;
    if (!placement.valid) {
        POINT cursor{};
        GetCursorPos(&cursor);
        HMONITOR handle = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (handle != nullptr && (GetMonitorInfoW(handle, &info) != 0)) {
            monitor = info.rcMonitor;
            anchor = RECT{
                info.rcWork.right - 200,
                info.rcWork.bottom - 40,
                info.rcWork.right,
                info.rcWork.bottom,
            };
        }
        dpi = GetDpiForSystem();
    }
    // Only replace the calendar card after the About page rendered and showed
    // successfully. A failed page render must not make the clicked card vanish.
    if (about_.Show(window_, anchor, monitor, dpi)) {
        hoverSinceTick_ = 0;
        hovering_ = false;
        hasShownContent_ = false;
        revealOnStart_ = false;
        tooltip_.HideNow();
    }
}

}  // namespace segah
