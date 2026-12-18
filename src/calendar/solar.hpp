#pragma once
#include <string>
#include <vector>
#include "jalali.hpp"
namespace segah {
struct GeoPlace { const wchar_t* name; double latitude; double longitude; double utcOffsetHours; };
const std::vector<GeoPlace>& SunPlaces();
struct SunTimes { bool valid=false; int sunriseMinutes=0; int sunsetMinutes=0; int dayLengthMinutes=0; int noonMinutes=0; int dawnMinutes=0; int duskMinutes=0; bool twilightValid=false; };
// Season and zodiac sign from the Sun's ecliptic longitude (northern hemisphere).
std::wstring SolarSeasonLine(const Date& gregorian);
SunTimes ComputeSunTimes(const Date& gregorian,const GeoPlace& place);
std::wstring FormatClock(int minutesSinceMidnight);
}
