#pragma once
#include <Arduino.h>
#include <functional>

// ---------------------------------------------------------------------
//  SMS-relay (fra sim7600-cli): nye SMS fra bestemte avsendere
//  videresendes i sin helhet til et annet nummer. Eks: engangskoder fra
//  mobilleverandøren (04300) til innlogging på Min side.
//
//  SMSRELAY [LIST]            vis tabellen (indeks 1-8)
//  SMSRELAY ADD <fra> <til>   legg til (maks 8). <fra> kan være et avsendernavn
//  SMSRELAY DEL <nr>          slett
//
//  Tabellen lagres i flash (NVS "smsrelay"). Trådsikker.
// ---------------------------------------------------------------------
namespace Relay {
  void   begin();
  String command(const String &args);     // svar "OK ..." / "ERR ..." (én linje)

  // Kalles fra modemoppgaven for hver NY innkommende SMS. send(til, tekst)
  // sender én SMS og returnerer true ved suksess. Returnerer antall sendt.
  using SendFn = std::function<bool(const String &to, const String &text)>;
  int incoming(const String &sender, const String &text, SendFn send);
}
