# CLAUDE.md – SIM-node for kjøreloggen til dieselaggregatet

LilyGO TTGO T-SIM7600E (ESP32-WROVER + SIM7600E) som slave på bussen til kjøreloggsystemet
(`belarsen/aggregat-logg`). Gir SMS-varsler og MQTT over mobildata når hytta ikke har WiFi.
Brukeren er norsk: svar, kommentarer i koden og commit-meldinger skrives på norsk.

## Bygg
- PlatformIO i VS Code. `pio run`, `pio run -t upload`, `pio device monitor` (115200).
- Bygg alltid etter endringer og rett alle feil og advarsler før du sier deg ferdig.
- `include/config.h` (telefonnumre, MQTT-passord) ligger i `.gitignore`. Mal: `include/config.example.h`.
  Nye innstillinger legges i begge filene, med standardverdi i `src/Settings.h` (`#ifndef`).
  Rør aldri brukerens verdier i `config.h`.

## Arkitektur
- UART0 = USB-konsollet, UART1 = bussen (`Bus.cpp`, GPIO18 TX / GPIO19 RX), UART2 = modemet (`Modem.cpp`, GPIO27/26).
- `Modem.cpp` kjører i en egen FreeRTOS-oppgave og er den eneste som snakker med modemet (TinyGSM,
  PubSubClient). Bussen og konsollet legger bare arbeid i køer og leser en kopi av statusen (mutex).
  **Ingen buss-kommando får blokkere**: CYD-en venter bare ca. 800 ms på svar.
- SMS og MQTT-meldinger får løpenummer (ID). `STATUS` viser `SMSOK`/`PUBOK` = siste ID som gikk bra.
  Køene er FIFO, så CYD-en kan merke alt til og med `PUBOK` som publisert.
- Modemkoden (oppstart, tegnsett, SMS-lesing), `Relay.cpp` (SMS-relay) og `Quota.cpp` (SMS-beholdning) er hentet fra
  `belarsen/sim7600-cli`, som er testet på samme kort. Begge er trådsikre (mutex) og lagrer i NVS.
- `Console.cpp` (fra aggregat-logg/sim7600-cli): **all utskrift går til `Console`, ikke `Serial`**. Speiler til telnet, med
  mutex fordi modemoppgaven også skriver. `Telnet.cpp`: `ENABLE TELNET`/`DISABLE TELNET` lagres i NVS ("telnet"/"on");
  modulen eier WiFi og slår det bare på når telnet er på.
- Alle SMS som sendes, går gjennom `sendCounted()` i `Modem.cpp`, som teller beholdningen og sender påminnelsen.

## Protokoll (felles med strømstyreren i aggregat-logg)
- Linjer `SIM <kommando>*XX`, svar `[SIM] OK|ERR ...*XX`. CRC-8, polynom 0x07, start 0, over alt foran `*`.
- Bare linjer til `BUS_ADDR` besvares. Lange linjer til andre noder ignoreres.
- TX er åpen drain (`GPIO.pin[n].pad_driver = 1` etter `Serial1.begin()`; ikke `gpio_set_direction()`,
  som kobler UART-signalet fra pinnen). Pull-upen sitter på CYD-ens 3,3 V.
- Svar maks `BUS_REPLY_MAX` (240) tegn, så de får plass i CYD-ens linjebuffer (256).
- Endres protokollen, må CYD-siden (`src/Tiny.cpp` i aggregat-logg) og dokumentasjonen der oppdateres.
- Strømmen styres av strømstyreren (`TINY SIMPOWER ON <min>` / `OFF`). Den kuttes alltid når CYD-en slås av.
