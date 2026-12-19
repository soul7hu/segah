#pragma once

#include <string>
#include <vector>

#include "calendar_service.hpp"
#include "jalali.hpp"

namespace segah {

struct CalendarDisplayOptions {
    bool shahanshahi = true;
    bool hijri = false;
    bool ancientDate = true;
    bool ancientFestivals = true;
    bool strictBastani = false;
    bool gahambars = false;
    bool sun = true;
    int sunPlace = 0;
    bool iranianOnly = true;
    bool officialHolidays = true;
    bool jalali = true;
    bool gregorian = true;
    bool dayMeaning = true;
    bool reflection = false;
    bool monthLink = true;
    bool events = true;
    bool details = true;
    bool season = false;
    bool twilight = false;
    bool siteAncient = false;
    bool sitePahlavi = false;
    bool siteWorld = false;
    bool siteShia = false;
    bool siteUprising = false;
    bool siteOther = false;
};

inline bool SameOptions(const CalendarDisplayOptions& a, const CalendarDisplayOptions& b) {
    return a.shahanshahi == b.shahanshahi && a.hijri == b.hijri &&
           a.ancientDate == b.ancientDate && a.ancientFestivals == b.ancientFestivals &&
           a.strictBastani == b.strictBastani && a.gahambars == b.gahambars &&
           a.sun == b.sun && a.sunPlace == b.sunPlace && a.iranianOnly == b.iranianOnly &&
           a.officialHolidays == b.officialHolidays && a.jalali == b.jalali &&
           a.gregorian == b.gregorian && a.dayMeaning == b.dayMeaning &&
           a.reflection == b.reflection && a.monthLink == b.monthLink &&
           a.events == b.events && a.details == b.details && a.season == b.season &&
           a.twilight == b.twilight && a.siteAncient == b.siteAncient &&
           a.sitePahlavi == b.sitePahlavi && a.siteWorld == b.siteWorld &&
           a.siteShia == b.siteShia && a.siteUprising == b.siteUprising &&
           a.siteOther == b.siteOther;
}

struct PopoverContent {
    Date jalali{};
    Date gregorian{};
    Date hijri{};
    bool hasHijri = false;
    Date shahanshahi{};
    bool hasShahanshahi = false;
    std::wstring jalaliMonthName;
    std::wstring gregorianMonthName;
    std::wstring hijriMonthName;
    std::wstring shahanshahiMonthName;
    std::wstring weekday;
    std::wstring ancientLine;
    std::wstring sunLine;
    std::wstring meaningLine;
    std::wstring seasonLine;
    std::wstring reflectionLine;
    std::vector<Occasion> details;  // Persian explanations shown after "read more"
    std::vector<Occasion> links;     // external websites shown inside the "پیوندها" dropdown
    bool showJalali = true;
    bool showGregorian = true;
    std::vector<Occasion> occasions;
    bool holiday = false;
    bool holidayKnown = false;
    bool fromApi = false;
};

PopoverContent MakeLocalPopoverContent(
    const CalendarDisplayOptions& options = CalendarDisplayOptions{});
PopoverContent MakePopoverContent(
    const CalendarSnapshot& snapshot,
    const CalendarDisplayOptions& options = CalendarDisplayOptions{});

}  // namespace segah
