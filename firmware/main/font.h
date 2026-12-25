#pragma once
#include <stdint.h>
namespace Font {
constexpr uint8_t SEG_A = 1u << 0;
constexpr uint8_t SEG_B = 1u << 1;
constexpr uint8_t SEG_C = 1u << 2;
constexpr uint8_t SEG_D = 1u << 3;
constexpr uint8_t SEG_E = 1u << 4;
constexpr uint8_t SEG_F = 1u << 5;
constexpr uint8_t SEG_G = 1u << 6;
constexpr uint8_t COLON = 1u << 7;

enum Glyph : uint8_t {
  GL_0 = 0, GL_1, GL_2, GL_3, GL_4, GL_5, GL_6, GL_7, GL_8, GL_9,
  GL_DASH = 10, GL_C = 11, GL_DEGREE = 12, GL_BLANK = 13, GL_COUNT = 14
};

static const uint8_t TABLE[GL_COUNT] = {
  SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,
  SEG_B | SEG_C,
  SEG_A | SEG_B | SEG_D | SEG_E | SEG_G,
  SEG_A | SEG_B | SEG_C | SEG_D | SEG_G,
  SEG_B | SEG_C | SEG_F | SEG_G,
  SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,
  SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
  SEG_A | SEG_B | SEG_C,
  SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
  SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G,
  SEG_G,
  SEG_A | SEG_D | SEG_E | SEG_F,
  SEG_A | SEG_B | SEG_F | SEG_G,
  0
};

static inline uint8_t glyph(uint8_t g) { return g < GL_COUNT ? TABLE[g] : 0; }
static inline uint8_t digit(uint8_t n) { return n <= 9 ? TABLE[n] : 0; }
}
