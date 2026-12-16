#pragma once
#include <string>
#include <vector>
#include "jalali.hpp"
namespace segah {
struct GeoPlace { const wchar_t* name; double latitude; double longitude; double utcOffsetHours; };
const std::vector<GeoPlace>& SunPlaces();
struct SunTimes { bool valid=false; int sunriseMinutes=0; int sunsetMinutes=0; int dayLengthMinutes=0; };
SunTimes ComputeSunTimes(const Date& gregorian,const GeoPlace& place);
std::wstring FormatClock(int minutesSinceMidnight);
}
