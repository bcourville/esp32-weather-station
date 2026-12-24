#include "../src/powder_forecast.h"
#include <cassert>
#include <cstdio>
#include <string>

// Run on a host with ArduinoJson's headers (available after a PlatformIO build).
int main() {
  JsonDocument doc;
  doc["current"]["time"]="2026-12-31T09:15";
  doc["hourly_units"]["snowfall"]="cm";
  doc["daily_units"]["snowfall_sum"]="cm";
  JsonArray datesDaily=doc["daily"]["time"].to<JsonArray>();
  JsonArray totals=doc["daily"]["snowfall_sum"].to<JsonArray>();
  JsonArray times=doc["hourly"]["time"].to<JsonArray>();
  JsonArray snowfall=doc["hourly"]["snowfall"].to<JsonArray>();
  const char *dates[]={"2026-12-30","2026-12-31","2027-01-01",
                       "2027-01-02","2027-01-03","2027-01-04","2027-01-05"};
  for(const char *date : dates) {
    datesDaily.add(date);
    totals.add(0);
    for(int hour=0;hour<24;hour++) {
      char timestamp[17];
      std::snprintf(timestamp,sizeof(timestamp),"%sT%02d:00",date,hour);
      times.add(std::string(timestamp));
      snowfall.add(0);
    }
  }

  // At 09:15, the window includes yesterday's 10:00 through today's 09:00.
  snowfall[9]=100;
  snowfall[10]=2;
  snowfall[24]=3;
  snowfall[24+9]=4;
  snowfall[24+10]=100;
  totals[1]=99;  // Today is excluded from the chart.
  totals[2]=17;
  totals[6]=1.5;

  PowderForecast powder;
  assert(parsePowderForecast(doc,powder));
  assert(powder.last24Cm==9);
  assert(powder.snowCm[0]==17 && powder.snowCm[1]==0);
  assert(powder.snowCm[4]==1.5f);
  assert(std::strcmp(powder.date[0],"2027-01-01")==0);
  assert(std::strcmp(powder.date[4],"2027-01-05")==0);
  assert(std::strcmp(powder.modelTime,"2026-12-31 09:15")==0);

  doc["current"]["time"]="2026-12-31T00:00";
  assert(parsePowderForecast(doc,powder) && powder.last24Cm==105);
  doc["current"]["time"]="2026-12-31T09:15";
  totals[3]=nullptr;
  assert(parsePowderForecast(doc,powder));
  assert(std::isnan(powder.snowCm[1]) && powder.snowCm[4]==1.5f);
  assert(powder.last24Cm==9);

  snowfall[24]=nullptr;
  assert(parsePowderForecast(doc,powder));
  assert(std::isnan(powder.last24Cm) && powder.snowCm[0]==17);
  snowfall[24]=3;
  times.remove(15);
  snowfall.remove(15);
  assert(parsePowderForecast(doc,powder));
  assert(std::isnan(powder.last24Cm) && powder.snowCm[0]==17);
  doc["daily_units"]["snowfall_sum"]="in";
  assert(!parsePowderForecast(doc,powder));
  std::puts("Powder forecast calculations passed");
}
