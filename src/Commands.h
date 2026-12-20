#pragma once
#include <Arduino.h>

// Kommandoene til SIM-noden. Brukes både av bussen (etter "SIM ") og av
// USB-konsollet. Svaret er én linje som begynner med "OK" eller "ERR",
// uten adresse og sjekksum. Ingen kommando blokkerer: alt som trenger
// modemet, legges i kø (se Modem.h).
namespace Commands {
  void   begin();                       // leser innstillinger (CRC) fra flash
  String handle(const char *line);      // f.eks. "STATUS" -> "OK MODEM=READY ..."
  bool   crcRequired();                 // CRC ON: busslinjer uten sjekksum ignoreres
}
