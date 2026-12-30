#pragma once
// microSD test (J3 -> SD slot of the LCD module), SPI mode.
//   CS=IO7 MOSI=IO6 MISO=IO5 SCK=IO4
// The LCD uses SPI2 and the touch controller SPI3, so the SD test borrows SPI3:
// touch is released during the test and initialized again afterwards.
//
// The write test only touches its own new file, which it deletes at the end.
// Existing files are never opened, and the card is never formatted.
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "LGFX_ESP32S3_LCD28.hpp"

namespace sd_test {
constexpr int CS = 7, MOSI_ = 6, MISO_ = 5, SCK_ = 4;
constexpr size_t BLOCK = 4096, TEST_SIZE = 256 * 1024;

struct Result {
  bool ok = false;      // last test passed
  bool tested = false;  // read/write test has run
  float gb = 0;
  uint32_t write_kbs = 0, read_kbs = 0;
  const char* error = "no card";
};

inline bool mount(SPIClass& spi) {
  for (uint32_t f : {20000000u, 4000000u}) {
    if (SD.begin(CS, spi, f) && SD.cardType() != CARD_NONE) return true;
    SD.end();
  }
  return false;
}

// Pseudo random data, reproducible from the seed.
inline void fill(uint32_t* p, uint32_t& s) {
  for (size_t i = 0; i < BLOCK / 4; i++) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    p[i] = s;
  }
}

inline const char* readWrite(SPIClass& spi, Result& r) {
  if (SD.totalBytes() - SD.usedBytes() < 2 * TEST_SIZE) return "card full";
  char path[20];
  int n = 0;
  do {
    if (n > 9) return "delete LCDTEST*.TMP";
    snprintf(path, sizeof(path), "/LCDTEST%d.TMP", n++);
  } while (SD.exists(path));

  std::vector<uint32_t> buf(BLOCK / 4), ref(BLOCK / 4);
  const uint32_t seed = esp_random() | 1;
  const char* err = nullptr;

  File f = SD.open(path, FILE_WRITE);
  if (!f) return "cannot create file";
  uint32_t s = seed, us = 0;
  for (size_t i = 0; i < TEST_SIZE && !err; i += BLOCK) {
    fill(buf.data(), s);
    uint32_t t = micros();
    if (f.write((const uint8_t*)buf.data(), BLOCK) != BLOCK) err = "write error";
    us += micros() - t;
  }
  uint32_t t = micros();
  f.close();
  us += micros() - t;
  r.write_kbs = TEST_SIZE / 1.024f / (us / 1000.0f);

  // Mount again so that the data comes from the card, not from a cache.
  SD.end();
  if (!mount(spi)) return "remount failed";
  if (!err) {
    f = SD.open(path, FILE_READ);
    if (!f || f.size() != TEST_SIZE) err = "file size mismatch";
    s = seed;
    us = 0;
    for (size_t i = 0; i < TEST_SIZE && !err; i += BLOCK) {
      fill(ref.data(), s);
      t = micros();
      if (f.read((uint8_t*)buf.data(), BLOCK) != BLOCK) err = "read error";
      us += micros() - t;
      if (!err && memcmp(buf.data(), ref.data(), BLOCK)) err = "data mismatch";
    }
    if (f) f.close();
    if (!err) r.read_kbs = TEST_SIZE / 1.024f / (us / 1000.0f);
  }
  if ((!SD.remove(path) || SD.exists(path)) && !err) err = "cannot delete file";
  return err;
}

// write=false: only mount the card and read its size.
inline Result run(LGFX& lcd, bool write) {
  Result r;
  lgfx::spi::release(SPI3_HOST);
  {
    SPIClass spi(HSPI);  // = SPI3 on the ESP32-S3
    spi.begin(SCK_, MISO_, MOSI_, CS);
    if (mount(spi)) {
      r.gb = SD.cardSize() / 1e9f;
      r.error = nullptr;
      if (write) {
        r.tested = true;
        r.error = readWrite(spi, r);
      }
      r.ok = !r.error;
      SD.end();
    }
    spi.end();
  }
  digitalWrite(CS, HIGH);
  if (!lcd.touch()->init()) Serial.println("[touch] init after SD test failed");

  if (!r.ok) Serial.printf("[sd] NG: %s\n", r.error);
  else if (!write) Serial.printf("[sd] OK: %.1f GB (mount only)\n", r.gb);
  else Serial.printf("[sd] OK: %.1f GB, %u KB written, verified, deleted. write %lu KB/s read %lu KB/s\n", r.gb,
                     (unsigned)(TEST_SIZE / 1024), (unsigned long)r.write_kbs, (unsigned long)r.read_kbs);
  return r;
}
}  // namespace sd_test
