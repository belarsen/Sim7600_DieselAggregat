// =====================================================================
//  SIM-node for kjøreloggen til dieselaggregatet
//  LilyGO TTGO T-SIM7600E: slave på bussen mot CYD-en (adresse SIM).
//
//  * SMS-varsler (SENDSMS) og innkomne SMS fra godkjente numre (READSMS).
//  * MQTT over mobildata (PUB) som reserve når hytta ikke har WiFi.
//  * Strømmen styres av strømstyreren: TINY SIMPOWER ON <min> / OFF.
//
//  * Telnet over WiFi (ENABLE TELNET), så noden kan testes uten USB.
//
//  UART0 = USB-konsollet, UART1 = bussen, UART2 = modemet.
//  Se README.md for kobling og kommandoer.
// =====================================================================
#include <Arduino.h>
#include "Console.h"
#include "Settings.h"
#include "Bus.h"
#include "Commands.h"
#include "Modem.h"
#include "Telnet.h"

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
        Console.println(Modem::queueAt(l) ? "(sendt til modemet)" : "ERR FULL");
        return;
    }
    if (upper == "READSMS ALL") {
        Commands::printAllSms(Console);
        return;
    }
    if (upper == "EXIT") {
        if (!Console.lastFromTelnet() || !Telnet::logout()) Console.println("EXIT gjelder bare telnet-okten.");
        return;
    }
    if (upper == "HELP" || upper == "MENU") {
        Console.println("STATUS | PING | VERSION | SENDSMS [<nummer>] <tekst> | READSMS [<index>|ALL]");
        Console.println("DELSMS <index>|ALL | SMSRELAY [LIST]|ADD <fra> <til>|DEL <nr> | SMSLEFT [<antall>|OFF]");
        Console.println("PUB <topic> <innhold> | CRC ON|OFF | MODEM ON|OFF | AT...");
        Console.println("ENABLE TELNET | DISABLE TELNET | TELNET | EXIT (logg ut av telnet)");
        return;
    }
    Console.println(Commands::handle(l.c_str()));
}

static void consoleLoop() {
    static String buf;
    while (Console.available()) {
        char c = Console.read();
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
    Console.println();
    Console.println("SIM-node for kjoreloggen, fw " FW_VERSION ". Skriv HELP for kommandoer.");
    Commands::begin();
    Bus::begin();
    Modem::begin();
    Telnet::begin();
}

void loop() {
    Bus::loop();
    consoleLoop();
    Telnet::loop();
    delay(1);
}
