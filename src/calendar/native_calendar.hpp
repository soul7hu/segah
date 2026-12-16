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
};

inline bool SameOptions(const CalendarDisplayOptions& a, const CalendarDisplayOptions& b) {
    return a.shahanshahi == b.shahanshahi && a.hijri == b.hijri &&
           a.ancientDate == b.ancientDate && a.ancientFestivals == b.ancientFestivals &&
           a.strictBastani == b.strictBastani && a.gahambars == b.gahambars &&
           a.sun == b.sun && a.sunPlace == b.sunPlace && a.iranianOnly == b.iranianOnly &&
           a.officialHolidays == b.officialHolidays;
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
