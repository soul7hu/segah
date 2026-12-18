#pragma once

#include "jalali.hpp"

namespace segah {

// The HTML reference uses twelve 30-day months followed by five Gatha days.
// Leap years have one additional epagomenal day.
struct ZoroastrianDate {
    int month = 0;  // 1-12; 13 is the Gatha days; 0 is invalid
    int day = 0;    // 1-30, or 1-6 for the Gatha days
};

inline bool IsJalaliLeapYear(int year) {
    if (year < 1) {
        return false;
    }
    // Esfand 30 falls in March of the following Gregorian year. Ask the
    // existing Jalali conversion for the four possible Nowruz-boundary days,
    // instead of duplicating its leap-year algorithm here.
    for (int day = 18; day <= 21; ++day) {
        const Date candidate = GregorianToJalali(year + 622, 3, day);
        if (candidate.year == year && candidate.month == 12 && candidate.day == 30) {
            return true;
        }
    }
    return false;
}

// Fasli-style seasonal mapping: count real days from 1 Farvardin, then place
// them into twelve 30-day months followed by the five Gatha days. A sixth
// epagomenal day exists only in a Jalali leap year.
inline ZoroastrianDate ToZoroastrian(int jalaliMonth, int jalaliDay, int jalaliYear) {
    if (jalaliYear < 1 || jalaliMonth < 1 || jalaliMonth > 12 || jalaliDay < 1 ||
        jalaliDay > 31 || (jalaliMonth >= 7 && jalaliDay > 30)) {
        return {};
    }

    // Jalali months 1-6 have 31 days; months 7-12 have 30. This ordinal is
    // the actual day count since Nowruz, which the Fasli months divide by 30.
    const int before = jalaliMonth <= 7
                           ? (jalaliMonth - 1) * 31
                           : 186 + (jalaliMonth - 7) * 30;
    const int dayOfYear = before + jalaliDay;
    if (dayOfYear > 365 && (dayOfYear != 366 || !IsJalaliLeapYear(jalaliYear))) {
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
