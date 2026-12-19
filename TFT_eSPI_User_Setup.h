// Copy this file over User_Setup.h in the installed TFT_eSPI library
// if compiling from Arduino IDE instead of using flash.bat.
#define USER_SETUP_INFO "ESP32 NodeMCU-32S + MSP4031 ST7796S"

// ESP32 Arduino core 4.x renamed the former VSPI_HOST alias.
#ifndef VSPI_HOST
#define VSPI_HOST SPI3_HOST
#endif

#define ST7796_DRIVER
#define TFT_WIDTH  320
#define TFT_HEIGHT 480

#define TFT_MISO 19
#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_CS   14
#define TFT_DC   21
#define TFT_RST  22

#define SPI_FREQUENCY       27000000
#define SPI_READ_FREQUENCY  16000000

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
