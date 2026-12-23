#include "../src/smooth_font_data.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>

int main() {
  // A 3-pixel glyph with transparent, half-covered, and fully covered pixels.
  const uint8_t bitmap[]={0x08,0xf0};
  const SmoothGlyph glyphs[]={{0,3,1,4,0,0}};
  const SmoothFont font={bitmap,glyphs,'A','A'};
  const uint16_t background=0x07e0, foreground=0xf800;
  const uint16_t half=(17<<11)|(29<<5);
  assert(blendTextPixel(background,foreground,0)==background);
  assert(blendTextPixel(background,foreground,8)==half);
  assert(blendTextPixel(background,foreground,15)==foreground);
  assert(smoothTextBounds(font,"AA").width()==7);

  uint16_t normal[15], rotated[15];
  std::fill(normal,normal+15,background);
  std::fill(rotated,rotated+15,background);
  drawSmoothText(normal,5,3,false,1,1,"A",foreground,font);
  drawSmoothText(rotated,5,3,true,1,1,"A",foreground,font);
  assert(normal[6]==background && normal[7]==half && normal[8]==foreground);
  for(int i=0;i<15;i++) assert(normal[i]==rotated[14-i]);

  // Glyphs clipped off the screen cannot write outside the framebuffer.
  uint16_t guarded[17];
  std::fill(guarded,guarded+17,background);
  guarded[0]=guarded[16]=0x1234;
  drawSmoothText(guarded+1,5,3,false,-1,0,"AA",foreground,font);
  drawSmoothText(guarded+1,5,3,true,4,2,"AA",foreground,font);
  drawSmoothText(guarded+1,5,3,false,0,-1,"A",foreground,font);
  assert(guarded[0]==0x1234 && guarded[16]==0x1234);

  // Generated glyphs contain real partial coverage and fit the native layout.
  uint16_t pixels[800*64];
  std::fill(pixels,pixels+800*64,background);
  drawSmoothText(pixels,800,64,false,10,48,"Powder forecast",foreground,TextBold18);
  assert(std::any_of(pixels,pixels+800*64,[&](uint16_t p){return p!=background && p!=foreground;}));
  assert(smoothTextBounds(TextBold12,"REFRESH").width()<=120);
  assert(smoothTextBounds(TextBold12,"BACK").width()<=82);
  assert(smoothTextBounds(TextClock,"12:59").width()+smoothTextBounds(TextBold18,"PM").width()+16<800);
  for(char ch : std::string("0123456789:-")) {
    assert(smoothGlyph(TextClock,ch)->width>0);
  }
  assert(smoothGlyph(TextMenuSmall,'A')->advance==12);
  assert(smoothGlyph(TextMenuLarge,'A')->advance==24);
  std::puts("Smooth font blending, rotation, clipping and metrics passed");
}
