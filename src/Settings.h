#pragma once
// Standardverdier. config.h (lokal, ikke i git) overstyrer dem.
#include "config.h"
#include "board_pins.h"

#define FW_VERSION "0.3.0"

#ifndef SIM_PIN
#define SIM_PIN ""
#endif
#ifndef APN
#define APN "internet"
#endif
#ifndef APN_USER
#define APN_USER ""
#endif
#ifndef APN_PASS
#define APN_PASS ""
#endif
#ifndef NETWORK_WAIT_S
#define NETWORK_WAIT_S 90
#endif

#ifndef BUS_ADDR
#define BUS_ADDR "SIM"
#endif
#ifndef BUS_UART_TX
#define BUS_UART_TX 18
#endif
#ifndef BUS_UART_RX
#define BUS_UART_RX 19
#endif
#ifndef BUS_UART_BAUD
#define BUS_UART_BAUD 38400
#endif
#ifndef BUS_LINE_MAX
#define BUS_LINE_MAX 400            // PUB med topic og JSON er opptil ca. 300 tegn
#endif
#ifndef BUS_REPLY_MAX
#define BUS_REPLY_MAX 240           // CYD-en tar 256 tegn inkludert "[SIM] " og "*XX"
#endif

#ifndef ALERT_NUMBERS
#define ALERT_NUMBERS ""
#endif
#ifndef ALLOWED_NUMBERS
#define ALLOWED_NUMBERS ""
#endif
#ifndef SMS_CHECK_INTERVAL_MS
#define SMS_CHECK_INTERVAL_MS 60000UL   // i tillegg til varselet modemet sender (+CMTI)
#endif
#ifndef SMS_CACHE_MAX
#define SMS_CACHE_MAX 10                // innkomne SMS som holdes klare for READSMS
#endif
#ifndef SMS_QUEUE_MAX
#define SMS_QUEUE_MAX 8
#endif
#ifndef SMS_TRIES
#define SMS_TRIES 3
#endif

// SMS-beholdning på kontantkortet (SMSLEFT): varsel ved så mange igjen
#ifndef SMS_LOW_WARNING
#define SMS_LOW_WARNING 20
#endif
#ifndef SMS_LOW_REMINDER
#define SMS_LOW_REMINDER 1              // 1 = send én påminnelse til ALERT_NUMBERS
#endif
// SMS-relay
#ifndef SMS_RELAY_COUNTRY
#define SMS_RELAY_COUNTRY "47"          // landkode for 8-sifrede nummer uten +
#endif
#ifndef SMS_RELAY_MAX_PER_HOUR
#define SMS_RELAY_MAX_PER_HOUR 10       // vern mot løkker/spam (koster SMS-beholdning)
#endif

#ifndef MQTT_HOST
#define MQTT_HOST ""
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif
#ifndef MQTT_USER
#define MQTT_USER ""
#endif
#ifndef MQTT_PASS
#define MQTT_PASS ""
#endif
#ifndef MQTT_CLIENT_ID
#define MQTT_CLIENT_ID "aggregat-sim"
#endif
#ifndef PUB_QUEUE_MAX
#define PUB_QUEUE_MAX 32
#endif
// WiFi og telnet (bare på når ENABLE TELNET er gitt)
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASS
#define WIFI_PASS ""
#endif
#ifndef WIFI_HOSTNAME
#define WIFI_HOSTNAME "aggregat-sim"
#endif
#ifndef TELNET_USER
#define TELNET_USER "admin"
#endif
#ifndef TELNET_PASS
#define TELNET_PASS ""
#endif
#ifndef TELNET_PORT
#define TELNET_PORT 23
#endif
#ifndef TELNET_IDLE_MIN
#define TELNET_IDLE_MIN 15
#endif
#ifndef TELNET_MAX_FAILS_TOTAL
#define TELNET_MAX_FAILS_TOTAL 10
#endif
#ifndef TELNET_LOCKOUT_MIN
#define TELNET_LOCKOUT_MIN 15
#endif
#ifndef TELNET_ALLOWED_IP
#define TELNET_ALLOWED_IP ""
#endif

#ifndef STATUS_REFRESH_MS
#define STATUS_REFRESH_MS 30000UL
#endif
