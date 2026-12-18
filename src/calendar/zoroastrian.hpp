#pragma once

namespace segah {

// The HTML reference uses twelve 30-day months followed by five Gatha days.
// Leap years have one additional epagomenal day.
struct ZoroastrianDate {
    int month = 0;  // 1-12; 13 is the Gatha days; 0 is invalid
    int day = 0;    // 1-30, or 1-6 for the Gatha days
};

inline bool IsGregorianLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

inline int GregorianDayOfYear(int year, int month, int day) {
    static constexpr int kMonthDays[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
    };
    int result = day;
    for (int currentMonth = 1; currentMonth < month; ++currentMonth) {
        result += kMonthDays[currentMonth - 1];
    }
    if (month > 2 && IsGregorianLeapYear(year)) {
        ++result;
    }
    return result;
}

// Fasli calendar: the year begins on 21 March. It keeps twelve 30-day months
// and five Gatha days; a sixth Gatha day is added when the following February
// is a Gregorian leap February. The traditional 30 roj names are unchanged.
inline ZoroastrianDate ToZoroastrian(int gregorianYear, int gregorianMonth, int gregorianDay) {
    static constexpr int kMonthDays[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
    };
    if (gregorianYear < 1600 || gregorianMonth < 1 || gregorianMonth > 12 ||
        gregorianDay < 1) {
        return {};
    }

    int maximumDay = kMonthDays[gregorianMonth - 1];
    if (gregorianMonth == 2 && IsGregorianLeapYear(gregorianYear)) {
        ++maximumDay;
    }
    if (gregorianDay > maximumDay) {
        return {};
    }

    const bool onOrAfterNowruz =
        gregorianMonth > 3 || (gregorianMonth == 3 && gregorianDay >= 21);
    const int fasliStartYear = onOrAfterNowruz ? gregorianYear : gregorianYear - 1;
    const int startOrdinal =
        80 + (IsGregorianLeapYear(fasliStartYear) ? 1 : 0);  // 21 March in that year.
    const int currentOrdinal =
        GregorianDayOfYear(gregorianYear, gregorianMonth, gregorianDay);

    int dayOfYear = 0;
    if (gregorianYear == fasliStartYear) {
        dayOfYear = currentOrdinal - startOrdinal + 1;
    } else {
        const int startGregorianYearLength =
            IsGregorianLeapYear(fasliStartYear) ? 366 : 365;
        dayOfYear = startGregorianYearLength - startOrdinal + 1 + currentOrdinal;
    }

    const int fasliYearLength = IsGregorianLeapYear(fasliStartYear + 1) ? 366 : 365;
    if (dayOfYear < 1 || dayOfYear > fasliYearLength) {
        return {};
    }
    if (dayOfYear > 360) {
        return {13, dayOfYear - 360};
    }
    return {(dayOfYear - 1) / 30 + 1, (dayOfYear - 1) % 30 + 1};
}

inline const wchar_t* ZoroastrianMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"فروردین", L"اردیبهشت", L"خرداد", L"تیر", L"امرداد", L"شهریور",
        L"مهر", L"آبان", L"آذر", L"دی", L"بهمن", L"سپندارمذ"};
    return month >= 1 && month <= 12 ? kNames[month - 1] : L"";
}

// The Amesha Spenta a month belongs to, directly or as a helper (hamkar).
inline const wchar_t* MonthLink(int month) {
    static const wchar_t* const kLinks[] = {
        L"فروردین از همکاران امشاسپند خرداد", L"امشاسپند اردیبهشت (راستی و نظم)",
        L"امشاسپند خرداد (رسایی و کمال)", L"تیر از همکاران امشاسپند خرداد",
        L"امشاسپند امرداد (جاودانگی)", L"امشاسپند شهریور (شهریاری نیک)",
        L"مهر از همکاران امشاسپند شهریور", L"آبان از همکاران امشاسپند سپندارمذ",
        L"آذر از همکاران امشاسپند اردیبهشت", L"دی، نام دادار اورمزد",
        L"امشاسپند بهمن (اندیشه نیک)", L"امشاسپند سپندارمذ (فروتنی و مهر)"};
    return month >= 1 && month <= 12 ? kLinks[month - 1] : L"";
}

// Days known by two names carry both.
inline const wchar_t* ZoroastrianDayName(int day) {
    static const wchar_t* const kNames[] = {
        L"اورمزد (هرمزد)", L"بهمن", L"اردیبهشت", L"شهریور", L"سپندارمذ (اسفند)",
        L"خرداد", L"امرداد", L"دی به آذر", L"آذر", L"آبان",
        L"خور (خیر)", L"ماه", L"تیر (تشتر)", L"گوش", L"دی به مهر",
        L"مهر", L"سروش", L"رشن", L"فروردین", L"ورهرام (بهرام)",
        L"رام", L"باد", L"دی به دین", L"دین", L"ارد (اشیش‌ونگ)",
        L"اشتاد", L"آسمان", L"زامیاد", L"مانترسپند (مهراسپند)", L"انارام (انیران)"};
    return day >= 1 && day <= 30 ? kNames[day - 1] : L"";
}

inline const wchar_t* GathaDayName(int day) {
    static const wchar_t* const kNames[] = {
        L"اَهنودگاه", L"اُشتودگاه", L"سپنتمدگاه",
        L"وهوخشترگاه", L"وَهیشتوایشت‌گاه", L"اوردادسال‌گاه"};
    return day >= 1 && day <= 6 ? kNames[day - 1] : L"";
}

// The festival kept when the day bears the month's name (and Dey's four days).
inline const wchar_t* MonthlyFestival(const ZoroastrianDate& z) {
    if (z.month == 10) {
        switch (z.day) {
            case 1: return L"خرم‌روز، نخستین جشن دیگان";
            case 8: return L"دومین جشن دیگان";
            case 15: return L"سومین جشن دیگان";
            case 23: return L"چهارمین جشن دیگان";
            default: return nullptr;
        }
    }

    struct Entry {
        int day;
        const wchar_t* text;
    };
    static const Entry kEntries[] = {
        {19, L"جشن فروردینگان"}, {3, L"جشن اردیبهشتگان"}, {6, L"جشن خردادگان"},
        {13, L"جشن تیرگان، بزرگداشت آرش کمانگیر"}, {7, L"جشن امردادگان"},
        {4, L"جشن شهریورگان"}, {16, L"جشن مهرگان"}, {10, L"جشن آبانگان"},
        {9, L"جشن آذرگان"}, {0, nullptr}, {2, L"جشن بهمنگان"},
        {5, L"جشن سپندارمذگان"}};
    if (z.month < 1 || z.month > 12 || kEntries[z.month - 1].day != z.day) {
        return nullptr;
    }
    return kEntries[z.month - 1].text;
}

// Additional observances keyed to a day-name within a different month.
inline const wchar_t* AdditionalDayFestival(const ZoroastrianDate& z) {
    if (z.month == 7 && z.day == 13) return L"جشن تیرروزی";
    if (z.month == 7 && z.day == 21) return L"جشن رام‌روزی";
    if (z.month == 11 && z.day == 4) return L"جشن شهریورروز، آغاز پادشاهی داراب";
    if (z.month == 11 && z.day == 22) return L"جشن بادروزی";
    return nullptr;
}

}  // namespace segah
