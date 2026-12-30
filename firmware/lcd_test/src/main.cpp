// ESP32-S3-LCD2.8 board test
//  - GUI / touch panel check (main)
//  - Grove UART / I2C / ANALOG: initialization check (+ simple live values)
//
// Tabs: [Touch] draw with finger, [Color] color bars + FPS test,
//       [IO] UART/I2C/ADC/PSRAM/SD status + backlight, [Cal] touch calibration
// SD: mounted at boot. Tap the SD line, or send 's' over USB serial, for a read/write test.
// Touch calibration is stored in NVS. Hold BOOT (IO0) during the splash
// screen (after reset, not during reset) to force re-calibration.

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <vector>
#include "LGFX_ESP32S3_LCD28.hpp"
#include "sd_test.hpp"

namespace pin {
constexpr int UART_TX = 15;  // Grove J5-2
constexpr int UART_RX = 16;  // Grove J5-1
constexpr int I2C_SDA = 17;  // Grove J4-2
constexpr int I2C_SCL = 18;  // Grove J4-1
constexpr int ADC_A0 = 3;    // Grove J6-1
constexpr int ADC_A1 = 8;    // Grove J6-2
constexpr int BOOT = 0;
}  // namespace pin

static LGFX lcd;
static Preferences prefs;

// ---------------------------------------------------------------- status
struct {
  bool uart_ok = false;
  uint32_t uart_rx = 0;
  bool i2c_ok = false;
  std::vector<uint8_t> i2c_found;
  bool adc_ok = false;
  uint32_t a0_mv = 0, a1_mv = 0;
  sd_test::Result sd;
} io;

// ---------------------------------------------------------------- GUI
struct LcdInfo {
  const char* title;
  const char* panel;
  const char* calKey;  // touch calibration is kept per panel
  int w, h;
};
static const LcdInfo LCDS[] = {  // indexed by LcdType
    {"ESP32-S3-LCD2.8", "ILI9341 320x240", "cal", 320, 240},
    {"ESP32-S3-LCD3.5", "ILI9488 480x320", "cal35", 480, 320},
    {"ESP32-S3-LCD4.0", "ST7796 480x320", "cal40", 480, 320},
};
static LcdInfo info = LCDS[0];
static int W = 320, H = 240;  // set by layout()
constexpr int TAB_H = 32, TOP = TAB_H + 4;
constexpr int SD_ROW = 7;  // line in the IO tab
static int ioRowY(int row) { return TOP + 4 + row * 20; }
enum Tab { TAB_TOUCH, TAB_COLOR, TAB_IO, TAB_CAL, TAB_N };
static Tab cur = TAB_TOUCH;
static uint8_t backlight = 200;

struct Button {
  int16_t x, y, w, h;
  const char* label;
  uint16_t color;
  bool hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  void draw(bool active = false) const {
    lcd.fillRoundRect(x, y, w, h, 6, active ? color : (uint16_t)0x4208);
    lcd.drawRoundRect(x, y, w, h, 6, TFT_WHITE);
    lcd.setFont(&fonts::Font2);
    lcd.setTextDatum(textdatum_t::middle_center);
    lcd.setTextColor(TFT_WHITE);
    lcd.drawString(label, x + w / 2, y + h / 2);
  }
};

static Button tabs[TAB_N];
static Button btnClear, btnFps, btnBlDn, btnBlUp;

// Place the GUI for the detected panel size.
static void layout(LcdType type) {
  info = LCDS[(int)type];
  W = info.w;
  H = info.h;
  static const char* const names[TAB_N] = {"Touch", "Color", "IO", "Cal"};
  static const uint16_t colors[TAB_N] = {TFT_BLUE, TFT_DARKGREEN, TFT_MAROON, TFT_PURPLE};
  const int tw = W / TAB_N;
  auto btn = [](int x, int y, int w, int h, const char* label, uint16_t color) {
    return Button{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, label, color};
  };
  for (int i = 0; i < TAB_N; i++) tabs[i] = btn(tw * i + 2, 2, tw - 4, TAB_H - 4, names[i], colors[i]);
  btnClear = btn(W - 64, H - 36, 60, 32, "Clear", TFT_RED);
  btnFps = btn(W - 84, H - 44, 80, 40, "FPS", TFT_ORANGE);
  btnBlDn = btn(W - 144, H - 40, 64, 36, "BL -", TFT_NAVY);
  btnBlUp = btn(W - 70, H - 40, 64, 36, "BL +", TFT_NAVY);
}

static void drawTabs() {
  lcd.fillRect(0, 0, W, TAB_H, TFT_BLACK);
  for (int i = 0; i < TAB_N; i++) tabs[i].draw(i == cur);
}
static void clearContent() { lcd.fillRect(0, TAB_H, W, H - TAB_H, TFT_BLACK); }

// ---------------------------------------------------------------- touch calibration
static bool loadCal() {
  uint16_t cal[8];
  prefs.begin("lcdtest", true);
  size_t n = prefs.getBytes(info.calKey, cal, sizeof(cal));
  prefs.end();
  if (n != sizeof(cal)) return false;
  lcd.setTouchCalibrate(cal);
  return true;
}
static void runCal() {
  uint16_t cal[8];
  lcd.fillScreen(TFT_BLACK);
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(textdatum_t::middle_center);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString("Touch the arrow tips", W / 2, H / 2 - 10);
  lcd.drawString("(touch calibration)", W / 2, H / 2 + 10);
  lcd.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 24);
  lcd.setTouchCalibrate(cal);
  prefs.begin("lcdtest", false);
  prefs.putBytes(info.calKey, cal, sizeof(cal));
  prefs.end();
  Serial.print("[touch] calibration:");
  for (auto v : cal) Serial.printf(" %u", v);
  Serial.println();
}

// ---------------------------------------------------------------- Touch tab
static int32_t lastX = -1, lastY = -1;
static void drawTouchTab() {
  clearContent();
  lcd.drawRect(0, TOP, W, H - TOP, TFT_DARKGREY);
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(textdatum_t::top_left);
  lcd.setTextColor(TFT_DARKGREY);
  lcd.drawString("Draw here", 6, TOP + 4);
  btnClear.draw(true);
}
static void touchTab(bool touched, int32_t x, int32_t y) {
  if (!touched) { lastX = -1; return; }
  if (btnClear.hit(x, y)) { drawTouchTab(); lastX = -1; return; }
  if (y < TOP + 3) return;
  if (lastX >= 0) lcd.drawWideLine(lastX, lastY, x, y, 2.5f, TFT_YELLOW);
  else lcd.fillCircle(x, y, 3, TFT_YELLOW);
  lastX = x; lastY = y;
  lcd.fillRect(180, TOP + 2, 70, 16, TFT_BLACK);
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(textdatum_t::top_left);
  lcd.setTextColor(TFT_CYAN, TFT_BLACK);
  lcd.setCursor(180, TOP + 2);
  lcd.printf("%3d,%3d", (int)x, (int)y);
}

// ---------------------------------------------------------------- Color tab
static void drawColorTab() {
  clearContent();
  static const uint16_t bars[] = {TFT_WHITE, TFT_YELLOW, TFT_CYAN, TFT_GREEN,
                                  TFT_MAGENTA, TFT_RED, TFT_BLUE, TFT_BLACK};
  int bw = W / 8;
  for (int i = 0; i < 8; i++) lcd.fillRect(i * bw, TOP, bw, 80, bars[i]);
  lcd.drawRect(0, TOP, W, 80, TFT_DARKGREY);
  for (int x = 0; x < W; x++) {
    uint8_t v = x * 255 / (W - 1);
    lcd.drawFastVLine(x, TOP + 84, 22, lcd.color565(v, 0, 0));
    lcd.drawFastVLine(x, TOP + 108, 22, lcd.color565(0, v, 0));
    lcd.drawFastVLine(x, TOP + 132, 22, lcd.color565(0, 0, v));
  }
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(textdatum_t::top_left);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString("Bars / RGB gradient", 4, H - 34);
  btnFps.draw(true);
}
static void fpsTest() {
  LGFX_Sprite spr(&lcd);
  spr.setPsram(true);
  spr.setColorDepth(16);
  const int sw = W, sh = H - TOP;
  if (!spr.createSprite(sw, sh)) { Serial.println("[fps] sprite alloc failed"); return; }
  struct Ball { float x, y, vx, vy; uint16_t c; } b[12];
  for (int i = 0; i < 12; i++) b[i] = {float(random(20, sw - 20)), float(random(20, sh - 20)),
                                        float(random(-40, 40)) / 10, float(random(-40, 40)) / 10,
                                        (uint16_t)random(0x10000)};
  uint32_t t0 = millis(), frames = 0;
  while (millis() - t0 < 3000) {
    spr.fillScreen(TFT_BLACK);
    for (auto& k : b) {
      k.x += k.vx; k.y += k.vy;
      if (k.x < 10 || k.x > sw - 10) k.vx = -k.vx;
      if (k.y < 10 || k.y > sh - 10) k.vy = -k.vy;
      spr.fillCircle(k.x, k.y, 10, k.c);
    }
    spr.pushSprite(0, TOP);
    frames++;
  }
  float fps = frames * 1000.0f / (millis() - t0);
  spr.deleteSprite();
  Serial.printf("[fps] %.1f fps (%dx%d sprite)\n", fps, sw, sh);
  drawColorTab();
  lcd.setFont(&fonts::Font4);
  lcd.setTextDatum(textdatum_t::middle_center);
  lcd.setTextColor(TFT_BLACK, TFT_WHITE);
  char s[24];
  snprintf(s, sizeof(s), " %.1f fps ", fps);
  lcd.drawString(s, W / 2, TOP + 40);
}

// ---------------------------------------------------------------- IO tab
static void ioLine(int row, const char* name, bool ok, const char* fmt, ...) {
  int y = ioRowY(row);
  // No fillRect here: clearing before each redraw flickers. Text is drawn with its
  // background, and the padding erases what is left of a longer previous string.
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(textdatum_t::top_left);
  lcd.setTextColor(TFT_WHITE, TFT_BLACK);
  lcd.drawString(name, 4, y);
  lcd.setTextColor(ok ? TFT_GREEN : TFT_RED, TFT_BLACK);
  lcd.setTextPadding(26);
  lcd.drawString(ok ? "OK" : "NG", 60, y);
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  lcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  lcd.setTextPadding(W - 88);
  lcd.drawString(buf, 88, y);
  lcd.setTextPadding(0);
}
static void updateIoTab() {
  ioLine(0, "UART", io.uart_ok, "115200 TX15 RX16  rx=%lu", (unsigned long)io.uart_rx);
  String a;
  for (auto ad : io.i2c_found) { char t[6]; snprintf(t, sizeof(t), "%02X ", ad); a += t; }
  if (io.i2c_found.empty()) a = "(no device)";
  ioLine(1, "I2C", io.i2c_ok, "SDA17 SCL18 %s", a.c_str());
  ioLine(2, "ADC", io.adc_ok, "A0(IO3)=%4lumV A1(IO8)=%4lumV", (unsigned long)io.a0_mv, (unsigned long)io.a1_mv);
  ioLine(3, "PSRAM", ESP.getPsramSize() > 0, "%lu KB free %lu KB",
         (unsigned long)(ESP.getPsramSize() / 1024), (unsigned long)(ESP.getFreePsram() / 1024));
  ioLine(4, "FLASH", ESP.getFlashChipSize() >= 16u * 1024 * 1024, "%lu MB",
         (unsigned long)(ESP.getFlashChipSize() / (1024 * 1024)));
  ioLine(5, "BOOT", true, "IO0 = %s", digitalRead(pin::BOOT) ? "released" : "PRESSED");
  ioLine(6, "BL", true, "backlight %u / 255", backlight);
  if (!io.sd.ok) ioLine(SD_ROW, "SD", false, "%s", io.sd.error);
  else if (!io.sd.tested) ioLine(SD_ROW, "SD", true, "%.1f GB  tap: R/W test", io.sd.gb);
  else ioLine(SD_ROW, "SD", true, "%.1fGB W %lu R %lu KB/s", io.sd.gb,
              (unsigned long)io.sd.write_kbs, (unsigned long)io.sd.read_kbs);
}
static void sdReadWriteTest() {
  if (cur == TAB_IO) ioLine(SD_ROW, "SD", true, "testing...");
  io.sd = sd_test::run(lcd, true);
  if (cur == TAB_IO) updateIoTab();
}
static void drawIoTab() {
  clearContent();
  updateIoTab();
  lcd.setFont(&fonts::Font2);
  lcd.setTextColor(TFT_DARKGREY);
  lcd.setTextDatum(textdatum_t::top_left);
  lcd.drawString("Tap I2C / SD: test", 4, H - 28);
  btnBlDn.draw(true);
  btnBlUp.draw(true);
}

// ---------------------------------------------------------------- peripherals (init check)
static void i2cScan() {
  io.i2c_found.clear();
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) io.i2c_found.push_back(a);
  }
  Serial.printf("[i2c] scan: %u device(s)", (unsigned)io.i2c_found.size());
  for (auto a : io.i2c_found) Serial.printf(" 0x%02X", a);
  Serial.println();
}
static void initPeripherals() {
  Serial1.begin(115200, SERIAL_8N1, pin::UART_RX, pin::UART_TX);
  io.uart_ok = (bool)Serial1;
  Serial1.printf("%s Grove UART test (echo)\r\n", info.title);
  Serial.printf("[uart] Serial1 115200 TX=IO%d RX=IO%d : %s\n", pin::UART_TX, pin::UART_RX, io.uart_ok ? "OK" : "NG");

  io.i2c_ok = Wire.begin(pin::I2C_SDA, pin::I2C_SCL, 100000);
  Serial.printf("[i2c] Wire SDA=IO%d SCL=IO%d 100kHz : %s\n", pin::I2C_SDA, pin::I2C_SCL, io.i2c_ok ? "OK" : "NG");
  if (io.i2c_ok) i2cScan();

  analogReadResolution(12);
  analogSetPinAttenuation(pin::ADC_A0, ADC_11db);
  analogSetPinAttenuation(pin::ADC_A1, ADC_11db);
  io.a0_mv = analogReadMilliVolts(pin::ADC_A0);
  io.a1_mv = analogReadMilliVolts(pin::ADC_A1);
  io.adc_ok = true;
  Serial.printf("[adc] A0(IO%d)=%lumV A1(IO%d)=%lumV\n", pin::ADC_A0, (unsigned long)io.a0_mv, pin::ADC_A1, (unsigned long)io.a1_mv);

  io.sd = sd_test::run(lcd, false);
}

static void showTab(Tab t) {
  cur = t;
  drawTabs();
  switch (t) {
    case TAB_TOUCH: drawTouchTab(); break;
    case TAB_COLOR: drawColorTab(); break;
    case TAB_IO: drawIoTab(); break;
    case TAB_CAL: runCal(); showTab(TAB_TOUCH); break;
    default: break;
  }
}

// ---------------------------------------------------------------- setup / loop
void setup() {
  Serial.begin(115200);
  pinMode(pin::BOOT, INPUT_PULLUP);
  delay(300);
  Serial.println();
#if LCD_FORCE == 28
  const LcdType type = LcdType::ILI9341_28;
#elif LCD_FORCE == 35
  const LcdType type = LcdType::ILI9488_35;
#elif LCD_FORCE == 40
  const LcdType type = LcdType::ST7796_40;
#else
  const LcdType type = lcd_detect::detect();
#endif
  layout(type);
  Serial.printf("=== %s board test ===\n", info.title);
  Serial.printf("PSRAM %lu bytes, flash %lu bytes\n", (unsigned long)ESP.getPsramSize(), (unsigned long)ESP.getFlashChipSize());

  lcd.select(type);
  lcd.init();
  // LCD MISO is unused (-1), but Arduino's SPI driver then claims the default FSPI
  // MISO pin, IO13 = backlight, as an input. Re-attach the PWM after init.
  lcd.light()->init(backlight);
  lcd.setRotation(1);  // landscape
  Serial.printf("[lcd] %s, drawing area %dx%d\n", info.panel, (int)lcd.width(), (int)lcd.height());
  lcd.setBrightness(backlight);

  // splash
  lcd.fillScreen(TFT_NAVY);
  lcd.setFont(&fonts::Font4);
  lcd.setTextDatum(textdatum_t::middle_center);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString(info.title, W / 2, H / 2 - 20);
  lcd.setFont(&fonts::Font2);
  lcd.drawString("board test  (hold BOOT: touch cal)", W / 2, H / 2 + 14);

  initPeripherals();

  bool force = false;
  for (int i = 0; i < 15; i++) { if (!digitalRead(pin::BOOT)) force = true; delay(100); }
  if (force || !loadCal()) runCal();

  showTab(TAB_TOUCH);
}

void loop() {
  static uint32_t tIo = 0, tAdc = 0;
  static bool wasTouched = false;

  // UART echo (counts received bytes)
  while (Serial1.available()) { int c = Serial1.read(); Serial1.write(c); io.uart_rx++; }

  while (Serial.available()) if (Serial.read() == 's') sdReadWriteTest();

  if (millis() - tAdc > 200) {
    tAdc = millis();
    io.a0_mv = analogReadMilliVolts(pin::ADC_A0);
    io.a1_mv = analogReadMilliVolts(pin::ADC_A1);
  }

  int32_t x, y;
  bool touched = lcd.getTouch(&x, &y);
  bool down = touched && !wasTouched;  // edge for buttons
  wasTouched = touched;

  if (down && y < TAB_H) {
    for (int i = 0; i < TAB_N; i++)
      if (tabs[i].hit(x, y)) { showTab((Tab)i); return; }
  }

  switch (cur) {
    case TAB_TOUCH: touchTab(touched, x, y); break;
    case TAB_COLOR:
      if (down && btnFps.hit(x, y)) fpsTest();
      break;
    case TAB_IO:
      if (down && btnBlDn.hit(x, y)) { backlight = backlight > 25 ? backlight - 25 : 5; lcd.setBrightness(backlight); }
      if (down && btnBlUp.hit(x, y)) { backlight = backlight < 230 ? backlight + 25 : 255; lcd.setBrightness(backlight); }
      if (down && y > TOP && y < TOP + 40) { i2cScan(); }
      if (down && y >= ioRowY(SD_ROW) && y < ioRowY(SD_ROW) + 20) sdReadWriteTest();
      if (millis() - tIo > 250) { tIo = millis(); updateIoTab(); }
      break;
    default: break;
  }
  delay(5);
}
