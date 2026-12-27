#pragma once
// LovyanGFX setting for ESP32-S3-LCD2.8 board (MSP2807: ILI9341 + XPT2046)
//   With -DLCD35_ILI9488: 3.5inch 480x320 module (ILI9488 + XPT2046), same pins
//   With -DLCD40_ST7796 : 4.0inch 480x320 module (ST7796 + XPT2046), same pins
//   LCD  : SPI2 (IO MUX)  SCK=IO12 MOSI=IO11 CS=IO10 DC=IO39 RST=IO38 BL=IO13
//          LCD SDO(MISO) is not connected -> readable=false
//   Touch: SPI3           CLK=IO14 DIN=IO47 DO=IO48 CS=IO21 IRQ=IO1
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX : public lgfx::LGFX_Device {
#ifdef LCD35_ILI9488
  lgfx::Panel_ILI9488 _panel;
#elif defined(LCD40_ST7796)
  lgfx::Panel_ST7796 _panel;
#else
  lgfx::Panel_ILI9341 _panel;
#endif
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
  lgfx::Touch_XPT2046 _touch;

 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
#ifdef LCD35_ILI9488
      cfg.freq_write = 20000000;  // ILI9488 datasheet limit; 40MHz often works
#else
      cfg.freq_write = 40000000;  // IO MUX pins: up to 80MHz may work
#endif
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 12;
      cfg.pin_mosi = 11;
      cfg.pin_miso = -1;
      cfg.pin_dc = 39;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 10;
      cfg.pin_rst = 38;
      cfg.pin_busy = -1;
#if defined(LCD35_ILI9488) || defined(LCD40_ST7796)
      cfg.panel_width = 320;
      cfg.panel_height = 480;
#else
      cfg.panel_width = 240;
      cfg.panel_height = 320;
#endif
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = false;
      cfg.invert = false;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl = 13;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _touch.config();
      // rough defaults; real values come from calibrateTouch() (saved in NVS)
      cfg.x_min = 300;
      cfg.x_max = 3900;
      cfg.y_min = 3700;
      cfg.y_max = 200;
      cfg.pin_int = 1;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI3_HOST;
      cfg.freq = 1000000;
      cfg.pin_sclk = 14;
      cfg.pin_mosi = 47;
      cfg.pin_miso = 48;
      cfg.pin_cs = 21;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};
