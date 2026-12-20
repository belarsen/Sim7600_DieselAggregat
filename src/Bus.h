#pragma once

// ---------------------------------------------------------------------
//  Bussen mot CYD-en (UART1), samme protokoll som strømstyreren:
//
//    -> SIM STATUS*XX
//    <- [SIM] OK MODEM=READY NET=1 ...*XX
//
//  * CYD-en er master. Bare linjer som begynner med BUS_ADDR og mellomrom
//    besvares; alt annet (f.eks. "TINY ...") ignoreres uten svar.
//  * Sjekksum "*XX" = CRC-8 (polynom 0x07, start 0) over alt foran '*'.
//    Linjer med feil sjekksum forkastes. Svaret får sjekksum når
//    forespørselen hadde det. CRC ON: linjer uten sjekksum ignoreres.
//  * TX er åpen drain: den trekker bare linjen lav og er ellers høyohmig,
//    så flere slaver kan dele svarlinjen (pull-up på CYD-siden).
// ---------------------------------------------------------------------
namespace Bus {
  void begin();
  void loop();
}
