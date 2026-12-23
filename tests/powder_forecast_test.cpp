#include "../src/powder_forecast.h"
#include <cassert>
#include <cstdio>
#include <string>

// Run on a host with ArduinoJson's headers (available after a PlatformIO build).
int main() {
  JsonDocument doc;
  doc["current"]["time"]="2026-12-31T09:15";
  doc["hourly_units"]["snowfall"]="cm";
  JsonArray times=doc["hourly"]["time"].to<JsonArray>();
  JsonArray snowfall=doc["hourly"]["snowfall"].to<JsonArray>();
  const char *dates[]={"2026-12-30","2026-12-31","2027-01-01",
                       "2027-01-02","2027-01-03","2027-01-04"};
  for(const char *date : dates) {
    for(int hour=0;hour<24;hour++) {
      char timestamp[17];
      std::snprintf(timestamp,sizeof(timestamp),"%sT%02d:00",date,hour);
      times.add(std::string(timestamp));
      snowfall.add(0);
    }
  }

  // The hour ending at 6 PM belongs to that day, and the following hour
  // belongs to the next ski day.
  snowfall[18]=100;           // previous day, excluded
  snowfall[19]=2;
  snowfall[24]=3;
  snowfall[24+18]=4;
  snowfall[24+19]=8;
  snowfall[2*24+18]=9;
  snowfall[5*24+18]=1.5;
  snowfall[5*24+19]=100;       // sixth ski day, excluded

  PowderForecast powder;
  assert(parsePowderForecast(doc,powder));
  assert(powder.snowCm[0]==9);
  assert(powder.snowCm[1]==17);
  assert(powder.snowCm[2]==0 && powder.snowCm[3]==0);
  assert(powder.snowCm[4]==1.5f);
  assert(powder.totalCm()==27.5f);
  assert(std::strcmp(powder.date[1],"2027-01-01")==0);
  assert(std::strcmp(powder.modelTime,"2026-12-31 09:15")==0);

  // Missing snowfall should never be interpreted as zero.
  snowfall[3*24+12]=nullptr;
  assert(parsePowderForecast(doc,powder));
  assert(std::isnan(powder.snowCm[2]) && std::isnan(powder.totalCm()));

  // Incomplete timestamps invalidate just the affected ski day.
  times[24+15]="2026-12-31T14:00";
  assert(parsePowderForecast(doc,powder));
  assert(std::isnan(powder.snowCm[0]) && powder.snowCm[1]==17);

  snowfall.remove(snowfall.size()-1);
  assert(!parsePowderForecast(doc,powder));
  assert(!powder.available());
  std::puts("Powder forecast calculations passed");
}
