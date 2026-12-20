#pragma once
// =====================================================================
//  MAL: kopier denne filen til include/config.h og fyll inn egne verdier.
//  config.h ligger i .gitignore og skal ikke sjekkes inn (telefonnumre,
//  passord). Nye innstillinger legges i begge filene; standardverdiene
//  står i src/Settings.h, så en eldre config.h kompilerer fortsatt.
// =====================================================================

// ---------------------------------------------------------------------
//  SIM-kort og mobildata
// ---------------------------------------------------------------------
#define SIM_PIN               ""              // tom hvis PIN-koden er slått av
#define APN                   "internet"
#define APN_USER              ""
#define APN_PASS              ""
#define NETWORK_WAIT_S        90              // hvor lenge det ventes på nettet ved oppstart

// ---------------------------------------------------------------------
//  Bussen mot CYD-en (UART1, samme protokoll som strømstyreren)
//  TX er åpen drain med 220 Ω i serie, RX har 1–4,7 kΩ i serie.
//  Pull-upen (4,7 kΩ) sitter på CYD-ens 3,3 V.
// ---------------------------------------------------------------------
#define BUS_ADDR              "SIM"
#define BUS_UART_TX           18
#define BUS_UART_RX           19
#define BUS_UART_BAUD         38400           // = TINY_BAUD på CYD-en og UART_BAUD på ATtiny-en

// ---------------------------------------------------------------------
//  SMS
// ---------------------------------------------------------------------
// SENDSMS uten nummer sendes til disse (kommaseparert, med landkode)
#define ALERT_NUMBERS         "+4791234567"
// Innkomne SMS fra andre numre slettes uten å bli vist
#define ALLOWED_NUMBERS       "+4791234567"

// Kontantkort: påminnelse (én SMS til ALERT_NUMBERS) når så mange SMS er igjen.
// Beholdningen settes med SMSLEFT <antall> etter påfylling.
#define SMS_LOW_WARNING       20
#define SMS_LOW_REMINDER      1               // 0 = bare melding i konsollet og STATUS

// SMS-relay (SMSRELAY ADD <fra> <til>): videresender f.eks. engangskoder fra
// mobilleverandøren. Tabellen lagres i flash, ikke her.
#define SMS_RELAY_COUNTRY     "47"            // landkode for 8-sifrede nummer uten +
#define SMS_RELAY_MAX_PER_HOUR 10

// ---------------------------------------------------------------------
//  MQTT over mobildata (reserve når hytta ikke har WiFi)
//  Brokeren må være nåbar fra Internett.
// ---------------------------------------------------------------------
#define MQTT_HOST             "mqtt.example.com"
#define MQTT_PORT             1883
#define MQTT_USER             ""
#define MQTT_PASS             ""
#define MQTT_CLIENT_ID        "aggregat-sim"
