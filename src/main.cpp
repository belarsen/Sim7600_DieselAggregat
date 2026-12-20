// =====================================================================
//  SIM-node for kjøreloggen til dieselaggregatet
//  LilyGO TTGO T-SIM7600E: slave på bussen mot CYD-en (adresse SIM).
//
//  * SMS-varsler (SENDSMS) og innkomne SMS fra godkjente numre (READSMS).
//  * MQTT over mobildata (PUB) som reserve når hytta ikke har WiFi.
//  * Strømmen styres av strømstyreren: TINY SIMPOWER ON <min> / OFF.
//
//  UART0 = USB-konsollet, UART1 = bussen, UART2 = modemet.
//  Se README.md for kobling og kommandoer.
// =====================================================================
#include <Arduino.h>
#include "Settings.h"
#include "Bus.h"
#include "Commands.h"
#include "Modem.h"

// ---------------------------------------------------------------------
//  USB-konsollet: samme kommandoer som på bussen, uten "SIM " foran
//  (det godtas også). Linjer som begynner med AT går rett til modemet.
// ---------------------------------------------------------------------
static void handleConsoleLine(String l) {
    l.trim();
    if (!l.length()) return;
    String upper = l;
    upper.toUpperCase();
    if (upper.startsWith(BUS_ADDR " ")) {
        l = l.substring(strlen(BUS_ADDR) + 1);
        l.trim();
        upper = l;
        upper.toUpperCase();
    }
    if (upper.startsWith("AT")) {
        Serial.println(Modem::queueAt(l) ? "(sendt til modemet)" : "ERR FULL");
        return;
    }
    if (upper == "HELP" || upper == "MENU") {
        Serial.println("STATUS | PING | VERSION | SENDSMS [<nummer>] <tekst> | READSMS [<index>]");
        Serial.println("DELSMS <index>|ALL | SMSRELAY [LIST]|ADD <fra> <til>|DEL <nr> | SMSLEFT [<antall>|OFF]");
        Serial.println("PUB <topic> <innhold> | CRC ON|OFF | MODEM ON|OFF | AT...");
        return;
    }
    Serial.println(Commands::handle(l.c_str()));
}

static void consoleLoop() {
    static String buf;
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\r' || c == '\n') {
            if (buf.length()) handleConsoleLine(buf);
            buf = "";
        } else if (buf.length() < BUS_LINE_MAX) {
            buf += c;
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("SIM-node for kjoreloggen, fw " FW_VERSION ". Skriv HELP for kommandoer.");
    Commands::begin();
    Bus::begin();
    Modem::begin();
}

void loop() {
    Bus::loop();
    consoleLoop();
    delay(1);
}
