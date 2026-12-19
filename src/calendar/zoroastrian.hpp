#pragma once

namespace segah {

// Jalali dates map into twelve 30-day months followed by five Gatha days.
// Esfand 30 is reserved for leap years.
struct ZoroastrianDate {
    int month = 0;  // 1-12; 13 is the Gatha days; 0 is invalid
    int day = 0;    // 1-30, or 1-6 for the Gatha days
};

inline ZoroastrianDate FromJalali(int month, int day) {
    if (month < 1 || month > 12 || day < 1 || day > (month <= 6 ? 31 : 30)) return {};
    const int index = (month - 1) * 30 + (month <= 6 ? month - 1 : 6) + day - 1;
    return {index / 30 + 1, index % 30 + 1};
}

inline const wchar_t* ZoroastrianMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"فروردین", L"اردیبهشت", L"خرداد", L"تیر", L"امرداد", L"شهریور",
        L"مهر", L"آبان", L"آذر", L"دی", L"بهمن", L"سپندارمذ", L"پنجه (گاهانی)"};
    return month >= 1 && month <= 13 ? kNames[month - 1] : L"";
}

// The Amesha Spenta a month belongs to, directly or as a helper (hamkar).
inline const wchar_t* MonthLink(int month) {
    static const wchar_t* const kLinks[] = {
        L"پیوند با سپندارمذ و اهورامزدا", L"اردیبهشت امشاسپند (راستی و نظم)",
        L"خرداد امشاسپند (رسایی و کمال)", L"پیوند با خرداد امشاسپند",
        L"امرداد امشاسپند (جاودانگی)", L"شهریور امشاسپند (شهریاری نیک)",
        L"پیوند با اردیبهشت و شهریور", L"پیوند با خرداد امشاسپند",
        L"پیوند با اردیبهشت امشاسپند", L"سرچشمه همه امشاسپندان",
        L"بهمن امشاسپند (اندیشه نیک)", L"سپندارمذ امشاسپند (فروتنی و مهر)",
        L"خرد و نورِ آغاز سال (اهورامزدا)"};
    return month >= 1 && month <= 13 ? kLinks[month - 1] : L"";
}

// Days known by two names carry both.
inline const wchar_t* ZoroastrianDayName(int day) {
    static const wchar_t* const kNames[] = {
        L"اورمزد (هرمزد)", L"بهمن", L"اردیبهشت", L"شهریور", L"سپندارمذ (اسفند)",
        L"خرداد", L"امرداد", L"دی‌به‌آذر", L"آذر", L"آبان",
        L"خور (خیر)", L"ماه", L"تیر (تشتر)", L"گوش", L"دی‌به‌مهر",
        L"مهر", L"سروش", L"رشن", L"فروردین", L"بهرام (ورهرام)",
        L"رام", L"باد", L"دی‌به‌دین", L"دین", L"ارد (اشیش‌ونگ)",
        L"اشتاد", L"آسمان", L"زامیاد", L"مانتره‌سپند (مهراسپند)", L"انارام (انیران)"};
    return day >= 1 && day <= 30 ? kNames[day - 1] : L"";
}

inline const wchar_t* GathaDayName(int day) {
    static const wchar_t* const kNames[] = {
        L"اهنودگاه", L"اشتودگاه", L"سپنتمدگاه",
        L"وهوخشترگاه", L"وهیشتوایش‌گاه (وَهیشتوایشت‌گاه)", L"اوردادسال‌گاه"};
    return day >= 1 && day <= 6 ? kNames[day - 1] : L"";
}

// The festival kept when the day bears the month's name (and Dey's four days).
inline const wchar_t* MonthlyFestival(const ZoroastrianDate& z) {
    if (z.month == 10) {
        switch (z.day) {
            case 1: return L"جشن دیگان (خرم‌روز)";
            case 8: return L"جشن دیگان";
            case 15: return L"جشن دیگان";
            case 23: return L"جشن دیگان";
            default: return nullptr;
        }
    }

    struct Entry {
        int day;
        const wchar_t* text;
    };
    static const Entry kEntries[] = {
        {19, L"جشن فروردینگان"}, {3, L"جشن اردیبهشتگان"}, {6, L"جشن خردادگان"},
        {13, L"جشن تیرگان"}, {7, L"جشن امردادگان"},
        {4, L"جشن شهریورگان"}, {16, L"جشن مهرگان"}, {10, L"جشن آبانگان"},
        {9, L"جشن آذرگان"}, {0, nullptr}, {2, L"جشن بهمنگان"},
        {5, L"جشن سپندارمذگان (اسفندگان)"}};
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
