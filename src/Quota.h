#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------
//  SMS-beholdningen på kontantkortet (fra sim7600-cli).
//  Lagres i flash (NVS "quota"), så den overlever strømbrudd. -1 = ikke
//  satt (teller ikke). Settes med SMSLEFT <antall> etter påfylling.
//  Trådsikker: telles ned fra modemoppgaven, leses/settes fra loop().
// ---------------------------------------------------------------------
namespace Quota {
  void    begin();
  int32_t get();
  void    set(int32_t count);      // nullstiller også påminnelsen
  void    onSent();                // etter hver SMS som er sendt
  // true én gang når beholdningen har nådd SMS_LOW_WARNING (påminnelse skal sendes)
  bool    takeReminder();
}
