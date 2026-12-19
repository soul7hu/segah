#include "../src/calendar/zoroastrian.hpp"
#include "../src/calendar/zoroastrian_data.hpp"
#ifdef NDEBUG
#undef NDEBUG  // Keep runtime checks active in the Release CI build.
#endif
#include <cassert>
#include <iostream>
#include <locale>
#include <string>
#include <iterator>

// Run with a UTF-8 locale. Output is TSV for comparison with the daily table.
int main() {
    using namespace segah;
    static_assert(std::size(kDayMeanings) == 35 && std::size(kDayReflections) == 35);
    std::locale::global(std::locale(""));
    std::wcout.imbue(std::locale(""));
    const int festivals[] = {19,33,66,103,127,154,196,220,249,271,278,285,293,302,335};
    const int dual[] = {1,5,11,13,20,25,29,30};
    int n = 0, f = 0, a = 0;
    for (int m = 1; m <= 12; ++m) {
        for (int d = 1; d <= (m <= 6 ? 31 : m == 12 ? 29 : 30); ++d) {
            auto z = FromJalali(m,d);
            assert(z.month == n / 30 + 1 && z.day == n % 30 + 1);
            bool gatha = z.month == 13;
            std::wstring name = gatha ? GathaDayName(z.day) : ZoroastrianDayName(z.day);
            int idx = (gatha ? 30 : 0) + z.day - 1;
            assert(!name.empty() && *MonthLink(z.month) && *kDayMeanings[idx] && *kDayReflections[idx]);
            if (!gatha && name.find(L'(') != std::wstring::npos) {
                assert(z.day == dual[a % 8]); ++a;
            }
            auto festival = MonthlyFestival(z);
            if (festival) { assert(f < 15 && festivals[f] == n+1); ++f; }
            std::wcout << m << L'\t' << d << L'\t' << ZoroastrianMonthName(z.month) << L'\t'
                       << z.day << L'\t' << name << L'\t' << kDayMeanings[idx] << L'\t'
                       << MonthLink(z.month) << L'\t' << (festival ? festival : L"") << L'\t'
                       << kDayReflections[idx] << L'\n';
            ++n;
        }
    }
    assert(n == 365 && f == 15 && a == 96);
    assert(FromJalali(12,30).month == 13 && FromJalali(12,30).day == 6);
    assert(!FromJalali(7,31).month && !FromJalali(0,1).month && !FromJalali(1,0).month);
}
