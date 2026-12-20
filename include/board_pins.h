#pragma once

// Pinout for LilyGO TTGO T-SIM7600E (fra LilyGO sine eksempler)
#define MODEM_UART_BAUD 115200
#define MODEM_TX        27
#define MODEM_RX        26
#define MODEM_PWRKEY    4    // invertert via transistor: HIGH-puls = "trykk på knappen"
#define MODEM_DTR       32
#define MODEM_RI        33
#define MODEM_FLIGHT    25   // HIGH = normal drift, LOW = flymodus
#define MODEM_STATUS    34

#define BAT_ADC_PIN     35
#define SOLAR_ADC_PIN   36

// GPIO12 er både LED og strømstyring til modem/SD-kort.
// LilyGO: "When using SD or modem, this GPIO must be set to high level"
#define BOARD_POWERON_PIN 12
#define LED_PIN           12

// microSD-kortleseren (SPI). Krever BOARD_POWERON_PIN HIGH.
#define SD_MISO           2
#define SD_MOSI           15
#define SD_SCLK           14
#define SD_CS             13
