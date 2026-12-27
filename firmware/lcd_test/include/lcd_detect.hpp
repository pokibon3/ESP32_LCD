#pragma once
// Detect which LCD module is on J2 by reading its chip ID.
// The LCD's SDO is not wired on this board, so the ID is read back over SDI:
// setting bit 7 of B0h makes ILI9488 / ST7796 answer on that line.
//   ILI9488: cmd 04h -> 54 80 66      ST7796: cmd D3h -> 00 77 96
//   ILI9341: has no such mode, so "no answer" is taken as the 2.8inch module.
#include <Arduino.h>

enum class LcdType { ILI9341_28, ILI9488_35, ST7796_40 };

namespace lcd_detect {
constexpr int CS = 10, RST = 38, DC = 39, SDI = 11, SCK_ = 12, T_IRQ = 1;

inline void write8(uint8_t v, bool data) {
  digitalWrite(DC, data);
  for (int i = 7; i >= 0; i--) {
    digitalWrite(SCK_, LOW);
    digitalWrite(SDI, (v >> i) & 1);
    delayMicroseconds(2);
    digitalWrite(SCK_, HIGH);
    delayMicroseconds(2);
  }
}

// Reset, switch SDI to bidirectional, then read 40 bits after `cmd`.
// ST7796 answers only the first read after B0h, so this is redone for every read.
inline uint64_t readAfterReset(uint8_t cmd) {
  digitalWrite(RST, LOW);
  delay(20);
  digitalWrite(RST, HIGH);
  delay(150);

  digitalWrite(CS, LOW);
  write8(0xB0, false);
  write8(0x80, true);
  digitalWrite(CS, HIGH);
  delayMicroseconds(5);

  digitalWrite(CS, LOW);
  write8(cmd, false);
  pinMode(SDI, INPUT_PULLUP);
  digitalWrite(DC, HIGH);
  uint64_t v = 0;
  for (int i = 0; i < 40; i++) {
    digitalWrite(SCK_, LOW);
    delayMicroseconds(5);
    v = (v << 1) | digitalRead(SDI);
    digitalWrite(SCK_, HIGH);
    delayMicroseconds(5);
  }
  digitalWrite(CS, HIGH);
  pinMode(SDI, OUTPUT);
  return v;
}

// The answer is offset by a dummy clock, so accept the ID at any bit position.
inline bool contains(uint64_t v, uint32_t id) {
  for (int s = 0; s <= 16; s++)
    if (((v >> s) & 0xFFFFFF) == id) return true;
  return false;
}

// The touch controller on the module pulls T_IRQ up; without a module it floats.
inline bool modulePresent() {
  pinMode(T_IRQ, INPUT_PULLDOWN);
  delay(5);
  bool present = digitalRead(T_IRQ);
  pinMode(T_IRQ, INPUT);
  return present;
}

// Call before lcd.init(), which resets the LCD again.
inline LcdType detect() {
  digitalWrite(CS, HIGH);
  for (int p : {CS, RST, DC, SDI, SCK_}) pinMode(p, OUTPUT);
  digitalWrite(CS, HIGH);
  LcdType type = LcdType::ILI9341_28;
  uint64_t r04 = 0, rD3 = 0;
  for (int retry = 0; retry < 2; retry++) {
    r04 = readAfterReset(0x04);
    if (contains(r04, 0x548066)) { type = LcdType::ILI9488_35; break; }
    rD3 = readAfterReset(0xD3);
    if (contains(rD3, 0x007796)) { type = LcdType::ST7796_40; break; }
  }
  Serial.printf("[detect] 04h=%02X%08lX D3h=%02X%08lX\n", (unsigned)(r04 >> 32), (unsigned long)(uint32_t)r04,
                (unsigned)(rD3 >> 32), (unsigned long)(uint32_t)rD3);
  if (type == LcdType::ILI9341_28)
    Serial.println(modulePresent() ? "[detect] no ID answer: assuming ILI9341"
                                   : "[detect] no ID answer and no LCD module found: check J2");
  return type;
}
}  // namespace lcd_detect
