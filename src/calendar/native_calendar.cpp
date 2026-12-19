#include "native_calendar.hpp"
#include <windows.h>

#include <algorithm>
#include <cwctype>

#include "jalali.hpp"
#include "solar.hpp"
#include <utility>
#include "zoroastrian.hpp"
#include "zoroastrian_data.hpp"

namespace segah {
namespace {

std::wstring JalaliMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"فروردین", L"اردیبهشت", L"خرداد", L"تیر", L"مرداد", L"شهریور",
        L"مهر",     L"آبان",     L"آذر",   L"دی",  L"بهمن",  L"اسفند",
    };
    if (month < 1 || month > 12) {
        return {};
    }
    return kNames[month - 1];
}

std::wstring GregorianMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"ژانویه", L"فوریه", L"مارس",    L"آوریل", L"مه",     L"ژوئن",
        L"ژوئیه",  L"اوت",   L"سپتامبر", L"اکتبر", L"نوامبر", L"دسامبر",
    };
    if (month < 1 || month > 12) {
        return {};
    }
    return kNames[month - 1];
}

std::wstring HijriMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"محرم",
        L"صفر",
        L"ربیع‌الاول",
        L"ربیع‌الثانی",
        L"جمادی‌الاول",
        L"جمادی‌الثانی",
        L"رجب",
        L"شعبان",
        L"رمضان",
        L"شوال",
        L"ذی‌القعده",
        L"ذی‌الحجه",
    };
    if (month < 1 || month > 12) {
        return {};
    }
    return kNames[month - 1];
}

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

// Sakamoto's day-of-week; 0 is Sunday.
int DayOfWeek(const Date& date) {
    if (date.month < 1 || date.month > 12 || date.day < 1 || date.day > 31) {
        return -1;
    }
    static const int kMonthOffsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int year = date.year;
    if (date.month < 3) {
        --year;
    }
    return (year + (year / 4) - (year / 100) + (year / 400) + kMonthOffsets[date.month - 1] +
            date.day) %
           7;
}

std::wstring WeekdayName(const Date& date) {
    static const wchar_t* const kNames[] = {
        L"یک‌شنبه",
        L"دوشنبه",
        L"سه‌شنبه",
        L"چهارشنبه",
        L"پنج‌شنبه",
        L"جمعه",
        L"شنبه",
    };
    const int index = DayOfWeek(date);
    if (index < 0 || index > 6) {
        return {};
    }
    return kNames[index];
}

Date LocalGregorian() {
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    return Date{
        static_cast<int>(localTime.wYear),
        static_cast<int>(localTime.wMonth),
        static_cast<int>(localTime.wDay),
    };
}


bool IsEventIgnorable(wchar_t ch) {
    if (std::iswspace(static_cast<wint_t>(ch)) != 0) return true;
    if (ch == 0x00A0 || (ch >= 0x2000 && ch <= 0x200A) || ch == 0x202F ||
        ch == 0x200B || ch == 0x200C || ch == 0x200D || ch == 0x0640 ||
        (ch >= 0x064B && ch <= 0x065F) || ch == 0x0670) return true;
    switch (ch) {
        case L',': case 0x060C: case L';': case 0x061B: case L':':
        case L'.': case 0x06D4: case L'!': case 0x061F: case L'?':
        case L'-': case 0x2013: case 0x2014: case L'/': case L'\\':
        case L'(': case L')': case L'[': case L']': case L'{': case L'}':
        case L'\'': case L'"': case 0x00AB: case 0x00BB:
            return true;
        default:
            return false;
    }
}

std::wstring NormalizeEventTitle(const std::wstring& title) {
    std::wstring normalized;
    normalized.reserve(title.size());
    for (wchar_t ch : title) {
        if (IsEventIgnorable(ch)) continue;
        if (ch == 0x064A) ch = 0x06CC;  // Arabic yeh -> Persian yeh
        if (ch == 0x0643) ch = 0x06A9;  // Arabic kaf -> Persian kaf
        if (ch >= 0x0660 && ch <= 0x0669) ch = L'0' + (ch - 0x0660);
        if (ch >= 0x06F0 && ch <= 0x06F9) ch = L'0' + (ch - 0x06F0);
        if (ch >= L'A' && ch <= L'Z') ch = ch - L'A' + L'a';
        normalized.push_back(ch);
    }
    return normalized;
}

bool SameEventTitle(const std::wstring& left, const std::wstring& right) {
    const std::wstring a = NormalizeEventTitle(left);
    const std::wstring b = NormalizeEventTitle(right);
    if (a.empty() || b.empty()) return false;
    if (a == b) return true;
    // Allow one title to carry a longer descriptive suffix, but avoid matching
    // short common words such as "روز" or "جشن".
    return std::min(a.size(), b.size()) >= 7 &&
           (a.find(b) != std::wstring::npos || b.find(a) != std::wstring::npos);
}

}  // namespace

namespace {
void AddInfoLines(PopoverContent& content, const CalendarDisplayOptions& options) {
    const auto zoro = FromJalali(content.jalali.month, content.jalali.day);

    content.ancientLine.clear();
    if (options.ancientDate && zoro.month) {
        const auto month = content.jalali.month == 5 ? std::wstring(L"امرداد") : JalaliMonthName(content.jalali.month);
        const auto name = zoro.month == 13 ? GathaDayName(zoro.day) : ZoroastrianDayName(zoro.day);
        content.ancientLine = ToPersianDigits(std::to_wstring(content.jalali.day)) + L" " + month + L" · روز " + name;
    }

    content.showJalali = options.jalali;
    content.showGregorian = options.gregorian;
    content.meaningLine.clear();
    content.reflectionLine.clear();
    content.details.clear();
    content.links.clear();

    if (zoro.month != 0) {
        // The 30 day names repeat in each of the twelve months. The sixth leap
        // epagomenal day has no supplied reading.
        const int entry =
            zoro.month == 13 ? 30 + (zoro.day > 5 ? 4 : zoro.day - 1) : zoro.day - 1;
        const bool sixthEpagomenalDay = zoro.month == 13 && zoro.day == 6;
        if (options.dayMeaning && !sixthEpagomenalDay) {
            content.meaningLine = kDayMeanings[entry];
        }
        if (options.reflection && !sixthEpagomenalDay) {
            content.reflectionLine = kDayReflections[entry];
        }

        if (options.details) {
            const std::wstring dayName =
                zoro.month == 13 ? GathaDayName(zoro.day) : ZoroastrianDayName(zoro.day);
            content.details.push_back(
                {std::wstring(zoro.month == 13 ? L"نام روز گاهانی: " : L"نام روز زرتشتی: ") +
                     dayName,
                 L"", false});

            if (options.dayMeaning && !sixthEpagomenalDay) {
                content.details.push_back(
                    {std::wstring(L"معنای نام روز: ") + kDayMeanings[entry], L"", false});
            } else if (sixthEpagomenalDay) {
                content.details.push_back(
                    {L"اوردادسال‌گاه: روز ششمِ افزوده به پنجه در سال کبیسه", L"", false});
            }

            if (options.monthLink) {
                if (zoro.month == 13) {
                    content.details.push_back(
                        {L"پنجه گاهانی: پنج روز پایانی سال", L"", false});
                    content.details.push_back(
                        {std::wstring(L"پیوند معنایی پنجه: ") + MonthLink(13), L"", false});
                } else {
                    content.details.push_back(
                        {std::wstring(L"نام ماه زرتشتی: ") + ZoroastrianMonthName(zoro.month),
                         L"", false});
                    content.details.push_back(
                        {std::wstring(L"همراهی امشاسپندی ماه: ") + MonthLink(zoro.month),
                         L"", false});
                }
            }

            // Source websites stay available, but are kept out of the
            // explanatory text and collected in the dedicated links menu.
            content.links.push_back(
                {L"دانشنامه ایرانیکا: گاه‌شماری‌های پیشااسلامی",
                 L"https://www.iranicaonline.org/articles/calendars/calendars-i-pre-islamic-calendars/",
                 false});
            content.links.push_back(
                {L"Avesta.org: گاه‌شمار زرتشتی", L"https://www.avesta.org/zcal.html", false});
            content.links.push_back(
                {L"گاه‌شمار باستانی پارسی (zamaan.net)", L"https://zamaan.net", false});
            content.links.push_back(
                {L"ویکی‌پدیا: سی روز ماه",
                 L"https://fa.wikipedia.org/wiki/%D8%B3%DB%8C_%D8%B1%D9%88%D8%B2_%D9%85%D8%A7%D9%87",
                 false});
            content.links.push_back(
                {L"انجمن زرتشتیان آلمان: تقویم زرتشتی",
                 L"https://zoroastrian.de/fa/%D8%AA%D9%82%D9%88%DB%8C%D9%85-%D8%B2%D8%B1%D8%AA%D8%B4%D8%AA%DB%8C/",
                 false});
        }
    }

    auto appendUnique = [&content](const std::wstring& text) {
        if (text.empty()) {
            return;
        }
        for (const Occasion& item : content.occasions) {
            if (SameEventTitle(item.text, text)) {
                return;
            }
        }
        content.occasions.push_back({text, L"", false});
    };

    if (options.ancientFestivals) {
        // Fixed Jalali-date observances that are not name-day coincidences.
        struct Festival {
            int month;
            int day;
            const wchar_t* text;
        };
        static const Festival festivals[] = {
            {1, 1, L"جشن نوروز، آغاز سال نو ایرانی"},
            {1, 6, L"روز امید و زادروز اشو زرتشت"},
            {1, 10, L"جشن آبانگاه"},
            {1, 13, L"جشن سیزده‌بدر"},
            {1, 17, L"جشن سروشگان"},
            {2, 10, L"جشن چهلم نوروز"},
            {2, 15, L"جشن بهاربد"},
            {4, 1, L"جشن آب‌پاشونک"},
            {5, 10, L"جشن چله تابستان"},
            {7, 15, L"جشن مهرگان بزرگ"},
            {8, 7, L"سالروز ورود کوروش بزرگ به بابل"},
            {8, 15, L"جشن میانه پاییز"},
            {9, 1, L"آذر جشن"},
            {9, 30, L"جشن شب یلدا، شب چله"},
            {10, 5, L"سالروز درگذشت اشو زرتشت"},
            {11, 10, L"جشن سده"},
            {11, 15, L"جشن میانه زمستان"},
            {12, 25, L"پایان سرایش شاهنامه"}};

        if (!options.strictBastani) {
            for (const Festival& festival : festivals) {
                if (content.jalali.month == festival.month &&
                    content.jalali.day == festival.day) {
                    appendUnique(festival.text);
                }
            }
        }

        if (const wchar_t* festival = MonthlyFestival(zoro)) {
            appendUnique(festival);
        }
        if (const wchar_t* festival = AdditionalDayFestival(zoro)) {
            appendUnique(festival);
        }
    }

    if (options.gahambars) {
        struct Gahambar {
            int month;
            int firstDay;
            const wchar_t* name;
        };
        static const Gahambar gahambars[] = {
            {2, 11, L"گاهنبار میدیوزَرِم"},
            {4, 11, L"گاهنبار میدیوشِم"},
            {6, 26, L"گاهنبار پَیتیشَهیم"},
            {7, 26, L"گاهنبار اَیاثرِم"},
            {10, 16, L"گاهنبار میدیارِم"}};
        for (const Gahambar& gahambar : gahambars) {
            if (zoro.month == gahambar.month && zoro.day >= gahambar.firstDay &&
                zoro.day < gahambar.firstDay + 5) {
                appendUnique(gahambar.name);
            }
        }
        if (zoro.month == 13 && zoro.day >= 1 && zoro.day <= 5) {
            appendUnique(L"پنجه / گاهنبار همسپثمیدیه");
        }
    }

    content.seasonLine = options.season ? SolarSeasonLine(content.gregorian) : std::wstring();
    content.sunLine.clear();
    if (options.sun) {
        const auto& places = SunPlaces();
        const int index = options.sunPlace >= 0 &&
                                  options.sunPlace < static_cast<int>(places.size())
                              ? options.sunPlace
                              : 0;
        const GeoPlace& place = places[static_cast<size_t>(index)];
        const SunTimes sun = ComputeSunTimes(content.gregorian, place);
        if (sun.valid) {
            content.sunLine = std::wstring(L"شهر: ") + place.name;
            if (options.twilight && sun.twilightValid) {
                content.sunLine += L"\nسپیده‌دم: " + FormatClock(sun.dawnMinutes);
            }
            content.sunLine += L"\nطلوع خورشید: " + FormatClock(sun.sunriseMinutes);
            if (options.twilight) {
                content.sunLine += L"\nظهر حقیقی: " + FormatClock(sun.noonMinutes);
            }
            content.sunLine += L"\nغروب خورشید: " + FormatClock(sun.sunsetMinutes);
            if (options.twilight && sun.twilightValid) {
                content.sunLine += L"\nشفق: " + FormatClock(sun.duskMinutes);
            }
        }
    }

    // Embedded offline events supplement the online time.ir event list.
    const bool wanted[] = {options.siteAncient, options.sitePahlavi, options.siteWorld,
                           options.siteShia, options.siteUprising, options.siteOther};
    bool anySiteEvents = false;
    for (bool enabled : wanted) {
        anySiteEvents = anySiteEvents || enabled;
    }
    if (anySiteEvents) {
        for (std::size_t i = 0; i < kSiteEventCount; ++i) {
            const SiteEvent& event = kSiteEvents[i];
            if (event.month == 0 || event.type > 5 || !wanted[event.type]) {
                continue;
            }
            const Date& eventDate = event.system == 's'
                                        ? content.jalali
                                        : event.system == 'g' ? content.gregorian : content.hijri;
            if (event.month != eventDate.month || event.day != eventDate.day) {
                continue;
            }

            bool duplicate = false;
            for (const Occasion& item : content.occasions) {
                if (SameEventTitle(item.text, event.title)) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                // Display the event title only; category and calendar-system
                // fields remain metadata used for filtering and date matching.
                content.occasions.push_back({event.title, L"", false});
            }
        }
    }

    // Collapse duplicate names across time.ir, fixed observances and embedded data.
    std::vector<Occasion> uniqueOccasions;
    uniqueOccasions.reserve(content.occasions.size());
    for (const Occasion& candidate : content.occasions) {
        if (candidate.text.empty()) {
            continue;
        }
        bool duplicate = false;
        for (const Occasion& accepted : uniqueOccasions) {
            if (SameEventTitle(accepted.text, candidate.text)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            uniqueOccasions.push_back(candidate);
        }
    }

    content.occasions.clear();
    constexpr std::size_t kVisibleEventLimit = 3;
    const std::size_t visibleCount = std::min(kVisibleEventLimit, uniqueOccasions.size());
    for (std::size_t i = 0; i < visibleCount; ++i) {
        content.occasions.push_back(uniqueOccasions[i]);
    }
    if (options.details) {
        for (std::size_t i = visibleCount; i < uniqueOccasions.size(); ++i) {
            bool duplicate = false;
            for (const Occasion& detail : content.details) {
                if (SameEventTitle(detail.text, uniqueOccasions[i].text)) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                content.details.push_back(
                    {uniqueOccasions[i].text, uniqueOccasions[i].url, uniqueOccasions[i].holiday});
            }
        }
    }
}
}  // namespace

PopoverContent MakeLocalPopoverContent(const CalendarDisplayOptions& options) {
    PopoverContent content;
    content.gregorian = LocalGregorian();
    content.jalali =
        GregorianToJalali(content.gregorian.year, content.gregorian.month, content.gregorian.day);
    content.jalaliMonthName = JalaliMonthName(content.jalali.month);
    content.gregorianMonthName = GregorianMonthName(content.gregorian.month);
    content.weekday = WeekdayName(content.gregorian);
    content.hijri =
        GregorianToHijri(content.gregorian.year, content.gregorian.month, content.gregorian.day);
    content.hasHijri = options.hijri && content.hijri.year > 0;
    content.shahanshahi = JalaliToShahanshahi(content.jalali);
    content.shahanshahiMonthName = content.jalaliMonthName;
    content.hasShahanshahi = options.shahanshahi && content.shahanshahi.year > 0;
    AddInfoLines(content, options);
    content.hijriMonthName = HijriMonthName(content.hijri.month);
    return content;
}

PopoverContent MakePopoverContent(const CalendarSnapshot& snapshot,
                                 const CalendarDisplayOptions& options) {
    PopoverContent content = MakeLocalPopoverContent(options);
    // Trust the snapshot only when it describes today's physical day. The
    // Gregorian date is the reliable anchor; the Jalali conversion is local.
    if (!snapshot.valid || !SameDate(snapshot.gregorian, content.gregorian)) {
        return content;
    }
    content.jalali = snapshot.jalali;
    content.gregorian = snapshot.gregorian;
    content.jalaliMonthName = snapshot.jalaliMonthName.empty()
                                  ? JalaliMonthName(snapshot.jalali.month)
                                  : snapshot.jalaliMonthName;
    content.gregorianMonthName = GregorianMonthName(snapshot.gregorian.month);
    content.shahanshahi = JalaliToShahanshahi(content.jalali);
    content.shahanshahiMonthName = content.jalaliMonthName;
    content.hasShahanshahi = options.shahanshahi && content.shahanshahi.year > 0;
    // The API sometimes has no moon block for a day; keep the locally
    // calculated Hijri date in that case instead of hiding the row.
    if (snapshot.hijri.year > 0) {
        content.hijri = snapshot.hijri;
        content.hasHijri = options.hijri;
        content.hijriMonthName = snapshot.hijriMonthName.empty()
                                     ? HijriMonthName(snapshot.hijri.month)
                                     : snapshot.hijriMonthName;
    }
    content.weekday = WeekdayName(content.gregorian);
    content.occasions.clear();
    if (options.events && !options.iranianOnly) {
        content.occasions = snapshot.occasions;
    } else if (options.events) {
        for (const Occasion& item : snapshot.occasions) {
            static const wchar_t* const iranianTerms[] = {
                L"نوروز",L"یلدا",L"چله",L"مهرگان",L"تیرگان",L"سده",L"سپندارمذ",
                L"اسفندگان",L"آبانگان",L"آذرگان",L"بهمنگان",L"امردادگان",L"خردادگان",
                L"شهریورگان",L"فروردینگان",L"اردیبهشتگان",L"سروشگان",L"آبانگاه",
                L"دیگان",L"خرم روز",L"سیزده",L"پاشونک",L"گاهنبار",L"بهاربد",
                L"میانه",L"کوروش",L"زرتشت",L"آرش",L"بابک",L"شاهنامه",L"روز امید",
                L"فردوسی",L"سعدی",L"حافظ",L"خیام",L"مولوی",L"بیرونی",L"ابوعلی سینا",
                L"رازی",L"خوارزمی",L"عطار",L"شهریار",L"پروین",L"سهروردی",L"ملاصدرا",
                L"امیرکبیر",L"ستارخان",L"مشروط",L"یعقوب لیث",L"مصدق",L"خلیج فارس",
                L"مازندران",L"آذربایجان",L"بیهقی"};
            bool isIranian=false;
            for(const wchar_t* term:iranianTerms)if(item.text.find(term)!=std::wstring::npos){isIranian=true;break;}
            if (isIranian) {
                content.occasions.push_back(item);
            }
        }
    }
    content.holiday = options.officialHolidays && snapshot.holiday;
    AddInfoLines(content, options);

    // Every event title remains in the daily list, but its external page is
    // collected in the same dropdown as the reference sources.
    for (Occasion& occasion : content.occasions) {
        if (occasion.url.empty()) {
            continue;
        }
        const bool duplicate = std::any_of(
            content.links.begin(), content.links.end(),
            [&occasion](const Occasion& link) { return link.url == occasion.url; });
        if (!duplicate) {
            content.links.push_back({occasion.text, occasion.url, occasion.holiday});
        }
        occasion.url.clear();
    }

    content.holidayKnown = true;
    content.fromApi = true;
    return content;
}

}  // namespace segah
