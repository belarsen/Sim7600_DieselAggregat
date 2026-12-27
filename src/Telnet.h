#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------
//  Telnet-konsoll over WiFi, med samme metodikk som på CYD-en
//  (aggregat-logg, opprinnelig fra sim7600-cli):
//
//  * "ENABLE TELNET" slår telnet fast på og lagrer det i flash (NVS
//    "telnet"/"on"), så det overlever strømbrudd. Bare "DISABLE TELNET"
//    slår det av. Virker fra USB-konsollet, telnet og bussen
//    ("SIM ENABLE TELNET" fra CYD-ens CLI: Sim ENABLE TELNET).
//  * WiFi slås bare på når telnet er på (sparer strøm), og kobles til på
//    nytt hvert 30. sekund hvis forbindelsen er borte.
//  * Én bruker om gangen, brukernavn/passord fra config.h. Etter innlogging
//    er det samme kommandoer som på USB, og all utskrift vises begge steder
//    (Console). EXIT logger ut. Ingenting blokkerer.
// ---------------------------------------------------------------------
namespace Telnet {
  void   begin();               // leser påslåing fra flash, starter WiFi om den er på
  void   loop();

  String enable();              // "OK TELNET=ON ..." / "ERR TELNET NO PASSWORD"
  String disable();             // "OK TELNET=OFF"
  String status();              // "OK TELNET=ON WIFI=1 IP=192.168.1.51 PORT=23 USER=admin"
  bool   logout();              // EXIT fra telnet-brukeren
}
