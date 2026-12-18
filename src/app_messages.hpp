#pragma once

#include <windows.h>

namespace segah {

constexpr UINT kTrayCallbackMessage = WM_APP + 1;
constexpr UINT_PTR kPollTimerId = 1;
constexpr UINT kPollIntervalMs = 50;
constexpr ULONGLONG kTrayRetryIntervalMs = 5000;

// How long a hover may wait for the first API answer of the day before the
// popover is shown with the local fallback instead.
constexpr ULONGLONG kPopoverDataWaitMs = 1200;

// A pointer that only passes over the date on its way to a click must not
// flash the popover, so the card opens only after this much steady hover.
constexpr ULONGLONG kPopoverHoverDelayMs = 500;

// Other topmost windows can slip above the cards now and then; they are put
// back on top this often while visible.
constexpr ULONGLONG kTopMostReassertIntervalMs = 500;

constexpr UINT kTrayStartupCommand = 40002;
constexpr UINT kTrayExitCommand = 40003;
constexpr UINT kTrayAboutCommand = 40004;

constexpr UINT kTrayShahanshahiCommand = 40101;
constexpr UINT kTrayHijriCommand = 40102;
constexpr UINT kTrayAncientCommand = 40103;
constexpr UINT kTrayFestivalsCommand = 40104;
constexpr UINT kTrayStrictCommand = 40105;
constexpr UINT kTrayGahambarCommand = 40106;
constexpr UINT kTraySunCommand = 40107;
constexpr UINT kTrayIranianOnlyCommand = 40108;
constexpr UINT kTrayHolidaysCommand = 40109;
constexpr UINT kTrayJalaliCommand = 40110;
constexpr UINT kTrayGregorianCommand = 40111;
constexpr UINT kTrayDayMeaningCommand = 40112;
constexpr UINT kTrayReflectionCommand = 40113;
constexpr UINT kTrayDetailsCommand = 40114;
constexpr UINT kTrayMonthLinkCommand = 40115;
constexpr UINT kTrayEventsCommand = 40116;
constexpr UINT kTraySiteAncientCommand = 40117;
constexpr UINT kTraySitePahlaviCommand = 40118;
constexpr UINT kTraySiteWorldCommand = 40119;
constexpr UINT kTraySiteShiaCommand = 40120;
constexpr UINT kTraySiteUprisingCommand = 40121;
constexpr UINT kTraySiteOtherCommand = 40122;
constexpr UINT kTraySeasonCommand = 40123;
constexpr UINT kTrayTwilightCommand = 40124;
constexpr UINT kTrayCityBaseCommand = 41000;

constexpr wchar_t kInstanceMutexName[] = L"Local\\Segah.Instance";

}  // namespace segah
