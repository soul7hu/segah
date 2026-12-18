#include "solar.hpp"
#include <cmath>
#include <cstdio>
namespace segah {
namespace {
constexpr double kDeg=3.14159265358979323846/180.0;
double JulianDay(int y,int m,int d){if(m<=2){--y;m+=12;}const int a=y/100,b=2-a+a/4;return std::floor(365.25*(y+4716))+std::floor(30.6001*(m+1))+d+b-1524.5;}
double Wrap(double x){x=std::fmod(x,360.0);return x<0?x+360.0:x;}
}
const std::vector<GeoPlace>& SunPlaces(){
 static const std::vector<GeoPlace> p={
 {L"تهران",35.6892,51.3890,3.5},{L"مشهد",36.2605,59.6168,3.5},
 {L"اصفهان",32.6546,51.6680,3.5},{L"شیراز",29.5918,52.5837,3.5},
 {L"تبریز",38.0962,46.2738,3.5},{L"اهواز",31.3183,48.6706,3.5},
 {L"کرمانشاه",34.3142,47.0650,3.5},{L"یزد",31.8974,54.3569,3.5},
 {L"رشت",37.2808,49.5832,3.5},{L"بندرعباس",27.1832,56.2666,3.5},
 {L"زاهدان",29.4963,60.8629,3.5},{L"ارومیه",37.5527,45.0761,3.5}};
 return p;
}
SunTimes ComputeSunTimes(const Date& date,const GeoPlace& place){
 SunTimes r;
 if(date.year<1600||date.month<1||date.month>12||date.day<1||date.day>31||
    place.latitude < -90||place.latitude>90||place.longitude < -180||place.longitude>180) return r;
 const double jd=JulianDay(date.year,date.month,date.day)+0.5-place.utcOffsetHours/24.0;
 const double t=(jd-2451545.0)/36525.0;
 const double l0=Wrap(280.46646+t*(36000.76983+t*0.0003032));
 const double m=357.52911+t*(35999.05029-0.0001537*t);
 const double e=0.016708634-t*(0.000042037+0.0000001267*t), mr=m*kDeg;
 const double c=std::sin(mr)*(1.914602-t*(0.004817+0.000014*t))+std::sin(2*mr)*(0.019993-0.000101*t)+std::sin(3*mr)*0.000289;
 const double omega=125.04-1934.136*t,lambda=l0+c-0.00569-0.00478*std::sin(omega*kDeg);
 const double eps=23.0+(26.0+((21.448-t*(46.815+t*(0.00059-t*0.001813)))/60.0))/60.0+0.00256*std::cos(omega*kDeg);
 const double dec=std::asin(std::sin(eps*kDeg)*std::sin(lambda*kDeg));
 const double y=std::pow(std::tan(eps*kDeg/2.0),2),l0r=l0*kDeg;
 const double eq=4.0*(y*std::sin(2*l0r)-2*e*std::sin(mr)+4*e*y*std::sin(mr)*std::cos(2*l0r)-0.5*y*y*std::sin(4*l0r)-1.25*e*e*std::sin(2*mr))/kDeg;
 const double lat=place.latitude*kDeg;
 const double cosH=std::cos(90.833*kDeg)/(std::cos(lat)*std::cos(dec))-std::tan(lat)*std::tan(dec);
 if(cosH < -1.0||cosH>1.0)return r;
 const double ha=std::acos(cosH)/kDeg,noon=720.0-4.0*place.longitude-eq,offset=place.utcOffsetHours*60.0;
 r.sunriseMinutes=static_cast<int>(std::lround(noon-4.0*ha+offset));
 r.sunsetMinutes=static_cast<int>(std::lround(noon+4.0*ha+offset));
 r.dayLengthMinutes=static_cast<int>(std::lround(8.0*ha));
 r.valid=true;
 r.noonMinutes=static_cast<int>(std::lround(noon+offset));
 // Civil twilight is defined by the Sun's centre at -6 degrees altitude.
 const double cosCivil=std::cos(96.0*kDeg)/(std::cos(lat)*std::cos(dec))-std::tan(lat)*std::tan(dec);
 if(cosCivil>=-1.0&&cosCivil<=1.0){
  const double civil=std::acos(cosCivil)/kDeg;
  r.dawnMinutes=static_cast<int>(std::lround(noon-4.0*civil+offset));
  r.duskMinutes=static_cast<int>(std::lround(noon+4.0*civil+offset));
  r.twilightValid=true;
 }
 return r;
}
std::wstring SolarSeasonLine(const Date& date){
 if(date.year<1600||date.month<1||date.month>12||date.day<1||date.day>31)return L"";
 const double t=(JulianDay(date.year,date.month,date.day)+0.5-2451545.0)/36525.0;
 const double l0=Wrap(280.46646+t*(36000.76983+t*0.0003032));
 const double m=(357.52911+t*(35999.05029-0.0001537*t))*kDeg;
 const double c=std::sin(m)*(1.914602-t*0.004817)+std::sin(2*m)*0.019993;
 const double longitude=Wrap(l0+c-0.00569);
 static const wchar_t* seasons[]={L"بهار",L"تابستان",L"پاییز",L"زمستان"};
 static const wchar_t* signs[]={L"حمل",L"ثور",L"جوزا",L"سرطان",L"اسد",L"سنبله",L"میزان",L"عقرب",L"قوس",L"جدی",L"دلو",L"حوت"};
 static const wchar_t* months[]={L"فروردین",L"اردیبهشت",L"خرداد",L"تیر",L"امرداد",L"شهریور",L"مهر",L"آبان",L"آذر",L"دی",L"بهمن",L"اسفند"};
 const int sign=static_cast<int>(longitude/30.0)%12;
 const int quarter=static_cast<int>(longitude/90.0)%4;
 const double into=std::fmod(longitude,90.0);
 const wchar_t* phase=into<30.0?L"آغازِ ":into<60.0?L"میانهٔ ":L"پایانِ ";
 return std::wstring(phase)+seasons[quarter]+L" · برجِ "+signs[sign]+L" ("+months[sign]+L")";
}
std::wstring FormatClock(int minutes){minutes%=1440;if(minutes<0)minutes+=1440;wchar_t b[16]{};swprintf_s(b,L"%02d:%02d",minutes/60,minutes%60);return ToPersianDigits(b);}
}
