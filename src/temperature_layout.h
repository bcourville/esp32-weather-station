#pragma once

#include "smooth_font_data.h"

struct TemperatureLayout {
  static constexpr int DEGREE_RADIUS=4;
  static constexpr int GAP=6;
  int valueX, degreeX, unitX, width;
};

// Positions relative to the left edge of the temperature's visible pixels.
// Use both glyph bearings, so the spacing remains constant for any number of digits.
inline TemperatureLayout temperatureLayout(const char *value,const char *unit) {
  SmoothTextBounds number=smoothTextBounds(TextBold18,value);
  SmoothTextBounds suffix=smoothTextBounds(TextBold12,unit);
  int degree=number.width()+TemperatureLayout::GAP+TemperatureLayout::DEGREE_RADIUS;
  int unitLeft=degree+TemperatureLayout::DEGREE_RADIUS+1+TemperatureLayout::GAP;
  return {-number.left,degree,unitLeft-suffix.left,unitLeft+suffix.width()};
}
