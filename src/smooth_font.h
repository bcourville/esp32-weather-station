#pragma once

#include <cstddef>
#include <cstdint>

// Four-bit coverage, two pixels per byte. Glyphs start on byte boundaries.
struct SmoothGlyph {
  uint32_t offset;
  uint16_t width, height, advance;
  int16_t xOffset, yOffset;
};

struct SmoothFont {
  const uint8_t *bitmap;
  const SmoothGlyph *glyphs;
  uint8_t first, last;
};

struct SmoothTextBounds {
  int left=0, right=0;
  int width() const { return right-left; }
};

inline const SmoothGlyph *smoothGlyph(const SmoothFont &font,unsigned char ch) {
  if(ch<font.first || ch>font.last) return nullptr;
  return &font.glyphs[ch-font.first];
}

inline SmoothTextBounds smoothTextBounds(const SmoothFont &font,const char *text) {
  SmoothTextBounds bounds;
  int pen=0;
  bool hasPixels=false;
  for(;*text;text++) {
    const SmoothGlyph *glyph=smoothGlyph(font,*text);
    if(!glyph) continue;
    if(glyph->width && glyph->height) {
      int left=pen+glyph->xOffset, right=left+glyph->width;
      if(!hasPixels || left<bounds.left) bounds.left=left;
      if(!hasPixels || right>bounds.right) bounds.right=right;
      hasPixels=true;
    }
    pen+=glyph->advance;
  }
  return bounds;
}

// Blend against the existing RGB565 pixel, so text can also sit over photos.
inline uint16_t blendTextPixel(uint16_t background,uint16_t foreground,uint8_t coverage) {
  if(coverage==0) return background;
  if(coverage==15) return foreground;
  int inv=15-coverage;
  int red=((background>>11)*inv+(foreground>>11)*coverage+7)/15;
  int green=(((background>>5)&63)*inv+((foreground>>5)&63)*coverage+7)/15;
  int blue=((background&31)*inv+(foreground&31)*coverage+7)/15;
  return (red<<11)|(green<<5)|blue;
}

inline void drawSmoothText(uint16_t *framebuffer,int width,int height,bool flipped,
                           int x,int baseline,const char *text,uint16_t color,const SmoothFont &font) {
  if(!framebuffer) return;
  for(;*text;text++) {
    const SmoothGlyph *glyph=smoothGlyph(font,*text);
    if(!glyph) continue;
    int left=x+glyph->xOffset, top=baseline+glyph->yOffset;
    for(int row=0;row<glyph->height;row++) {
      int y=top+row;
      if(y<0 || y>=height) continue;
      for(int col=0;col<glyph->width;col++) {
        int px=left+col;
        if(px<0 || px>=width) continue;
        size_t pixel=(size_t)row*glyph->width+col;
        uint8_t packed=font.bitmap[glyph->offset+pixel/2];
        uint8_t coverage=pixel%2 ? packed&15 : packed>>4;
        if(!coverage) continue;
        size_t index=flipped ? (size_t)(height-1-y)*width+(width-1-px) : (size_t)y*width+px;
        framebuffer[index]=blendTextPixel(framebuffer[index],color,coverage);
      }
    }
    x+=glyph->advance;
  }
}
