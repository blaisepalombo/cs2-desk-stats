// TFT_eSPI setup for the ESP32-2432S028R "Cheap Yellow Display" (CYD)
// Copy this file over Arduino/libraries/TFT_eSPI/User_Setup.h
// (back up the original first).

#define USER_SETUP_INFO "CYD ESP32-2432S028R"

// ---- Display driver ----
// Most CYDs (single micro-USB port) use ILI9341:
#define ILI9341_DRIVER     // trying the original ILI9341 init; ILI9341_2_DRIVER looked green-tinted head-on
// Two-port version (micro-USB + USB-C) often uses ST7789 instead.
// If your screen stays white/garbled, comment the line above and uncomment:
// #define ST7789_DRIVER
// (then set INVERT_DISPLAY = true in the sketch if colors look inverted)

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ---- Pins ----
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1
#define TFT_BL   21
#define TFT_BACKLIGHT_ON HIGH

// Display uses the HSPI bus; touch uses VSPI (set up in the sketch)
#define USE_HSPI_PORT

// ---- Fonts ----
#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

// ---- SPI speed ----
#define SPI_FREQUENCY       55000000
#define SPI_READ_FREQUENCY  20000000
#define SPI_TOUCH_FREQUENCY  2500000
