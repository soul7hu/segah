#include "native_calendar.hpp"
#include <windows.h>

#include "jalali.hpp"
#include "solar.hpp"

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

}  // namespace

namespace {
void AddInfoLines(PopoverContent& content, const CalendarDisplayOptions& options) {
    if (options.ancientDate) {
        static const wchar_t* months[] = {L"فروردین",L"اردیبهشت",L"خرداد",L"تیر",L"امرداد",L"شهریور",L"مهر",L"آبان",L"آذر",L"دی",L"بهمن",L"اسفند"};
        static const wchar_t* days[] = {L"اورمزد",L"بهمن",L"اردیبهشت",L"شهریور",L"سپندارمذ",L"خرداد",L"امرداد",L"دی به آذر",L"آذر",L"آبان",L"خور",L"ماه",L"تیر",L"گوش",L"دی به مهر",L"مهر",L"سروش",L"رشن",L"فروردین",L"ورهرام",L"رام",L"باد",L"دی به دین",L"دین",L"ارد",L"اشتاد",L"آسمان",L"زامیاد",L"مانترسپند",L"انارام"};
        static const wchar_t* gatha[] = {L"اهنودگاه",L"اشتودگاه",L"سپنتمدگاه",L"وهوخشترگاه",L"وهیشتواشتگاه",L"اوردادگاه"};
        static const int lengths[] = {31,31,31,31,31,31,30,30,30,30,30,29};
        int doy=content.jalali.day;
        for(int i=0;i<content.jalali.month-1 && i<12;++i)doy+=lengths[i];
        if(doy>=1&&doy<=240){const int m=(doy-1)/30,d=(doy-1)%30;content.ancientLine=L"باستانی: "+ToPersianDigits(std::to_wstring(d+1))+L" "+months[m]+L"، روز "+days[d];}
        else if(doy>=241&&doy<=245)content.ancientLine=L"باستانی: "+std::wstring(gatha[doy-241]);
        else if(doy>=246&&doy<=365){const int q=doy-245,m=(q-1)/30+8,d=(q-1)%30;content.ancientLine=L"باستانی: "+ToPersianDigits(std::to_wstring(d+1))+L" "+months[m]+L"، روز "+days[d];}
        else if(doy==366)content.ancientLine=L"باستانی: "+std::wstring(gatha[5]);
    }
    if (options.ancientFestivals) {
        struct Festival { int month; int day; const wchar_t* text; };
        static const Festival festivals[] = {
            {1,1,L"جشن نوروز، آغاز سال نو ایرانی"},{1,6,L"روز امید و زادروز اشو زرتشت"},
            {1,10,L"جشن آبانگاه"},{1,13,L"جشن سیزده‌بدر"},{1,17,L"جشن سروشگان"},
            {1,19,L"جشن فروردینگان"},{2,3,L"جشن اردیبهشتگان"},{2,10,L"جشن چهلم نوروز"},
            {2,15,L"جشن بهاربد"},{3,6,L"جشن خردادگان"},{4,1,L"جشن آب‌پاشونک"},
            {4,13,L"جشن تیرگان، بزرگداشت آرش کمانگیر"},{5,7,L"جشن امردادگان"},
            {5,10,L"جشن چله تابستان"},{6,4,L"جشن شهریورگان"},{7,10,L"جشن مهرگان"},
            {7,15,L"جشن مهرگان بزرگ"},{8,7,L"سالروز ورود کوروش بزرگ به بابل"},
            {8,10,L"جشن آبانگان"},{8,15,L"جشن میانه پاییز"},{9,1,L"آذر جشن"},
            {9,9,L"جشن آذرگان"},{9,30,L"جشن شب یلدا، شب چله"},
            {10,1,L"خرم روز، نخستین جشن دیگان"},{10,5,L"سالروز درگذشت اشو زرتشت"},
            {10,8,L"دومین جشن دیگان"},{10,15,L"سومین جشن دیگان"},{10,23,L"چهارمین جشن دیگان"},
            {11,2,L"جشن بهمنگان"},{11,10,L"جشن سده"},{11,15,L"جشن میانه زمستان"},
            {11,29,L"جشن سپندارمذگان"},{12,25,L"پایان سرایش شاهنامه"}};
        for(const auto& f:festivals)if(!options.strictBastani&&content.jalali.month==f.month&&content.jalali.day==f.day){
            bool found=false;for(const auto& item:content.occasions)if(item.text.find(f.text)!=std::wstring::npos)found=true;
            if(!found)content.occasions.push_back({f.text,L"",false});
        }
        if(options.strictBastani){
            static const int lengths[]={31,31,31,31,31,31,30,30,30,30,30,29};
            static const int nameDays[]={19,3,6,13,7,4,16,10,9,1,2,5};
            static const wchar_t* names[]={L"فروردین",L"اردیبهشت",L"خرداد",L"تیر",L"امرداد",L"شهریور",L"مهر",L"آبان",L"آذر",L"دی",L"بهمن",L"اسفند"};
            int doy=content.jalali.day;for(int i=0;i<content.jalali.month-1&&i<12;++i)doy+=lengths[i];
            int ancientMonth=0,ancientDay=0;
            if(doy<=240){ancientMonth=(doy-1)/30;ancientDay=(doy-1)%30+1;}
            else if(doy>=246&&doy<=365){ancientMonth=(doy-246)/30+8;ancientDay=(doy-246)%30+1;}
            if(ancientMonth>=0&&ancientMonth<12&&ancientDay==nameDays[ancientMonth]){
                const std::wstring name=std::wstring(L"جشن ")+names[ancientMonth]+L"گان (گاه‌شماری باستانی)";
                content.occasions.push_back({name,L"",false});
            }
        }
    }
    if (options.gahambars) {
        static const int days[]={45,105,180,210,290};
        static const wchar_t* names[]={L"گاهنبار میدیوزریم",L"گاهنبار میدیوشیم",L"گاهنبار پته‌شهیم",L"گاهنبار ایاسرم",L"گاهنبار میدیارم"};
        int doy=content.jalali.day;static const int lengths[]={31,31,31,31,31,31,30,30,30,30,30,29};
        for(int i=0;i<content.jalali.month-1&&i<12;++i)doy+=lengths[i];
        for(size_t i=0;i<5;++i)if(doy==days[i])content.occasions.push_back({names[i],L"",false});
        if(doy==365||doy==366)content.occasions.push_back({L"گاهنبار همسپتمدم، آفرینش مردمان",L"",false});
    }
    if (!options.sun) return;
    const auto& places = SunPlaces();
    const int index = options.sunPlace >= 0 && options.sunPlace < static_cast<int>(places.size())
                          ? options.sunPlace : 0;
    const auto sun = ComputeSunTimes(content.gregorian, places[static_cast<size_t>(index)]);
    if (sun.valid) {
        content.sunLine = std::wstring(L"شهر: ") + places[static_cast<size_t>(index)].name +
                          L"\nطلوع خورشید: " + FormatClock(sun.sunriseMinutes) +
                          L"\nغروب خورشید: " + FormatClock(sun.sunsetMinutes);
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
    if (!options.iranianOnly) {
        content.occasions = snapshot.occasions;
    } else {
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
    content.holidayKnown = true;
    content.fromApi = true;
    return content;
}

}  // namespace segah
