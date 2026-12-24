#pragma once

#include <ArduinoJson.h>
#include <cmath>
#include <cstring>

struct PowderForecast {
  static constexpr int N_DAYS = 5;
  float last24Cm = NAN;
  float snowCm[N_DAYS] = {NAN, NAN, NAN, NAN, NAN};
  char date[N_DAYS][11] = {};
  char modelTime[17] = {};

  bool available() const {
    if(std::isfinite(last24Cm)) return true;
    for(float cm : snowCm) if(std::isfinite(cm)) return true;
    return false;
  }
};

inline bool forecastHourMatches(const char *timestamp,const char *date,int hour) {
  return timestamp && date && std::strlen(timestamp)>=16 && std::strlen(date)>=10 &&
    std::strncmp(timestamp,date,10)==0 && timestamp[10]=='T' &&
    timestamp[11]=='0'+hour/10 && timestamp[12]=='0'+hour%10 &&
    std::strncmp(timestamp+13,":00",3)==0;
}

inline float snowfallCm(JsonVariantConst value) {
  float cm=value.as<float>();
  return value.is<float>() && std::isfinite(cm) && cm>=0 ? cm : NAN;
}

// Hourly snowfall covers the preceding hour. Stop at the last completed
// local hour and keep the separate daily forecast anchored to tomorrow.
inline bool parsePowderForecast(const JsonDocument &doc,PowderForecast &out) {
  out=PowderForecast();
  const char *modelTime=doc["current"]["time"] | "";
  if(std::strlen(modelTime)<16 || modelTime[10]!='T' || modelTime[13]!=':' ||
     modelTime[11]<'0' || modelTime[11]>'2' || modelTime[12]<'0' || modelTime[12]>'9') return false;
  int hour=(modelTime[11]-'0')*10+modelTime[12]-'0';
  if(hour>23) return false;
  std::memcpy(out.modelTime,modelTime,16);
  out.modelTime[10]=' ';

  JsonArrayConst dates=doc["daily"]["time"].as<JsonArrayConst>();
  JsonArrayConst daily=doc["daily"]["snowfall_sum"].as<JsonArrayConst>();
  int today=0;
  while(today<(int)dates.size() && std::strncmp(dates[today] | "",modelTime,10)!=0) today++;
  if(today==(int)dates.size()) return false;
  if(std::strcmp(doc["daily_units"]["snowfall_sum"] | "","cm")==0) {
    for(int day=0;day<PowderForecast::N_DAYS;day++) {
      int index=today+1+day;
      const char *date=dates[index] | "";
      if(std::strlen(date)!=10) continue;
      std::memcpy(out.date[day],date,10);
      out.snowCm[day]=snowfallCm(daily[index]);
    }
  }

  JsonArrayConst times=doc["hourly"]["time"].as<JsonArrayConst>();
  JsonArrayConst snowfall=doc["hourly"]["snowfall"].as<JsonArrayConst>();
  if(today>0 && times.size()==snowfall.size() && std::strcmp(doc["hourly_units"]["snowfall"] | "","cm")==0) {
    const char *yesterday=dates[today-1] | "";
    for(int end=23;end<(int)times.size();end++) {
      if(!forecastHourMatches(times[end] | "",modelTime,hour)) continue;
      float total=0;
      for(int ago=0;ago<24;ago++) {
        int localHour=hour-ago;
        if(!forecastHourMatches(times[end-ago] | "",localHour<0?yesterday:modelTime,(localHour+24)%24)) {
          total=NAN;
          break;
        }
        total+=snowfallCm(snowfall[end-ago]);
      }
      if(std::isfinite(total)) out.last24Cm=total;
      break;
    }
  }
  return out.available();
}
