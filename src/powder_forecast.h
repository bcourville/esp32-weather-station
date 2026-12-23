#pragma once

#include <ArduinoJson.h>
#include <cmath>
#include <cstring>

struct PowderForecast {
  static constexpr int N_DAYS = 5;
  float snowCm[N_DAYS] = {NAN, NAN, NAN, NAN, NAN};
  char date[N_DAYS][11] = {};
  char modelTime[17] = {};

  bool available() const {
    for(float cm : snowCm) if(std::isfinite(cm)) return true;
    return false;
  }
  float totalCm() const {
    float total=0;
    for(float cm : snowCm) {
      if(!std::isfinite(cm)) return NAN;
      total+=cm;
    }
    return total;
  }
};

inline bool forecastHourMatches(const char *timestamp,const char *date,int hour) {
  return timestamp && date && std::strlen(timestamp)>=16 && std::strlen(date)>=10 &&
    std::strncmp(timestamp,date,10)==0 && timestamp[10]=='T' &&
    timestamp[11]=='0'+hour/10 && timestamp[12]=='0'+hour%10 &&
    std::strncmp(timestamp+13,":00",3)==0;
}

// Open-Meteo returns snowfall for the hour ending at each timestamp, in cm.
// A ski day is the 24 hours ending at 6 PM local time. The first five hours
// therefore end at 7-11 PM on the preceding date and belong to the next ski day.
inline bool parsePowderForecast(const JsonDocument &doc,PowderForecast &out) {
  out=PowderForecast();
  const char *modelTime=doc["current"]["time"] | "";
  const char *unit=doc["hourly_units"]["snowfall"] | "";
  if(std::strlen(modelTime)<16 || std::strcmp(unit,"cm")!=0) return false;

  JsonArrayConst times=doc["hourly"]["time"].as<JsonArrayConst>();
  JsonArrayConst snowfall=doc["hourly"]["snowfall"].as<JsonArrayConst>();
  if(times.size()!=snowfall.size()) return false;
  int today=24;  // the preceding local day is included in the request
  while(today<(int)times.size() && !forecastHourMatches(times[today] | "",modelTime,0)) today++;
  if(today>=(int)times.size()) return false;

  std::memcpy(out.modelTime,modelTime,16);
  out.modelTime[10]=' ';
  for(int day=0;day<PowderForecast::N_DAYS;day++) {
    int midnight=today+day*24;
    if(midnight>=(int)times.size()) break;
    const char *date=times[midnight] | "";
    const char *previous=times[midnight-24] | "";
    if(!forecastHourMatches(date,date,0) || !forecastHourMatches(previous,previous,0)) continue;
    std::memcpy(out.date[day],date,10);
    if(midnight+18>=(int)times.size()) continue;
    float total=0;
    bool complete=true;
    for(int offset=-5;offset<=18;offset++) {
      int hour=(offset+24)%24;
      JsonVariantConst value=snowfall[midnight+offset];
      float cm=value.as<float>();
      if(!forecastHourMatches(times[midnight+offset] | "",offset<0?previous:date,hour) ||
         !value.is<float>() || !std::isfinite(cm) || cm<0) {
        complete=false;
        break;
      }
      total+=cm;
    }
    if(complete && std::isfinite(total)) out.snowCm[day]=total;
  }
  return out.available();
}
