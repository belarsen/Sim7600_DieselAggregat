# SIM-node for kjøreloggen til dieselaggregatet

LilyGO TTGO T-SIM7600E som slave på bussen til [kjøreloggsystemet](https://github.com/belarsen/aggregat-logg).
CYD-en er master; SIM-noden svarer på adressen `SIM`, på samme måte som strømstyreren svarer på `TINY`.

- **SMS-varsler:** CYD-en sender `SIM SENDSMS <tekst>`, f.eks. når startbatteriet svikter, så et nytt kan
  bestilles før neste tur til hytta.
- **Innkomne SMS** fra godkjente numre holdes klare for CYD-en (`READSMS`). Andre slettes.
- **SMS-relay:** SMS fra bestemte avsendere videresendes, f.eks. engangskoder fra mobilleverandøren
  til innlogging på Min side.
- **SMS-beholdning:** teller ned for hver SMS som sendes, og sender én påminnelse når kontantkortet
  begynner å gå tomt.
- **Telnet over WiFi:** samme konsoll som på USB, så noden kan testes uten PC-kabel
  (`ENABLE TELNET`, som på CYD-en).
- **MQTT over mobildata** (`PUB`): reserve når hytta ikke har WiFi, så ladeloggen og batteristatusen
  kommer fram også de årene hytta står tom.

## Kobling
| LilyGO | Til | Merknad |
|---|---|---|
| GPIO18 (TX, UART1) | CYD GPIO22 (RX) | Åpen drain, 220 Ω i serie. Felles svarlinje med strømstyreren, pull-up 4,7 kΩ til CYD-ens 3,3 V |
| GPIO19 (RX, UART1) | CYD GPIO27 (TX) | 1–4,7 kΩ i serie (vern når SIM-noden er strømløs) |
| GND | Felles jord | |
| 5 V inn | Egen buck 12→5 V | Må tåle modemets toppstrøm på ca. 2 A. 12 V fra high side-bryteren på strømstyrerens PA3 |

Modemet bruker UART2 (GPIO27 TX / GPIO26 RX) og pinnene i `include/board_pins.h` (fra LilyGO).
USB-porten er UART0 (konsollet).

Strømmen styres av strømstyreren: `TINY SIMPOWER ON <min>` (standard 5 min) og `TINY SIMPOWER OFF`.
Den kuttes alltid når CYD-en slås av. Send gjerne `SIM MODEM OFF` (AT+CPOF) noen sekunder før strømmen kuttes.

## Kom i gang
1. Sett inn SIM-kortet mens kortet er strømløst, og koble til LTE-antennen.
2. Kopier `include/config.example.h` til `include/config.h` og fyll inn PIN, APN, telefonnumre og MQTT-broker.
3. Upload og Monitor (115200). Skriv `HELP`. Kommandoene virker også uten bussen, så kortet kan testes alene.

## Kommandoer
På bussen med `SIM` foran (`SIM STATUS*XX`). I USB-konsollet uten (`STATUS`), og linjer som begynner med
`AT` går rett til modemet.

| Kommando | Svar | Merknad |
|---|---|---|
| `PING` | `OK PONG` | |
| `STATUS` | `OK MODEM=READY NET=1 CSQ=18 OP=Telenor DATA=1 MQTT=1 SMSIN=0 SMSQ=0 SMSID=3 SMSOK=3 SMSFAIL=0 SMSLEFT=180 PUBQ=0 PUBID=12 PUBOK=12 PUBERR=1 CRC=1 FW=0.3.1 UP=95` | Se under |
| `SENDSMS [<nummer>] <tekst>` | `OK SENDSMS ID=4` | Nummer med eller uten landkode, eller kortnummer på minst 3 sifre (`SENDSMS 2525 saldo`). Uten nummer: alle i `ALERT_NUMBERS`. Med æøå maks 70 tegn, ellers 160. `ERR SENDSMS FULL` når køen er full |
| `READSMS` | `OK READSMS N=2 I=3,5` | Innkomne SMS (plassene på SIM-kortet) |
| `READSMS ALL` | Alle innkomne SMS med hele teksten | Bare i konsollet (USB/telnet), siden svaret går over flere linjer. Over bussen: `ERR READSMS ALL ONLY ON CONSOLE` |
| `READSMS <i>` | `OK SMS I=3 FROM=+4791234567 TS=26/12/21,00:10:00+04 TXT=Hei` | Teksten kuttes så svaret holder seg under 240 tegn |
| `DELSMS <i>` / `DELSMS ALL` | `OK DELSMS 3` | Sletter fra lista og SIM-kortet |
| `SMSRELAY [LIST]` | `OK SMSRELAY N=1 1=04300>+4791234567` | Videresendingstabellen (maks 8, lagres i flash) |
| `SMSRELAY ADD <fra> <til>` | `OK SMSRELAY ADD 1=04300>+4791234567` | `<fra>` kan være nummer, kortnummer eller avsendernavn (`OneCall`) |
| `SMSRELAY DEL <nr>` | `OK SMSRELAY DEL 1` | |
| `SMSLEFT [<antall>\|OFF]` | `OK SMSLEFT=200 WARN=20` | Viser eller setter SMS-beholdningen etter påfylling. `OFF` = teller ikke. `SetAvailableSMSMessages` og `SMSCOUNT` virker også |
| `PUB <topic> <innhold>` | `OK PUB ID=13` | Hele topic, f.eks. `PUB aggregat/batteri/lading {...}`. `ERR PUB FULL` ved 32 i kø |
| `CRC ON\|OFF` | `OK CRC=ON` | ON: busslinjer uten sjekksum ignoreres (lagres i flash) |
| `MODEM ON\|OFF` | `OK MODEM=OFF` | Slår modemet av (AT+CPOF) eller på igjen |
| `ENABLE TELNET` / `DISABLE TELNET` | `OK TELNET=ON (lagret, ogsaa etter omstart)` | Telnet fast på (lagret i flash) eller av. WiFi er bare på når telnet er på |
| `TELNET` | `OK TELNET=ON WIFI=1 IP=192.168.1.51 RSSI=-58 PORT=23 USER=admin` | Status. `EXIT` logger ut av telnet-økten |
| `VERSION` | `OK FW=0.3.1` | |

**Feltene i STATUS**
| Felt | Betydning |
|---|---|
| `MODEM` | `OFF`, `STARTING`, `READY`, `NOSIM` (SIM/PIN-feil) eller `ERROR` (svarer ikke) |
| `NET` / `CSQ` / `OP` | Registrert på nettet, signal 0–31 (99 = ukjent), operatør |
| `DATA` / `MQTT` | Mobildata og MQTT-forbindelse oppe |
| `SMSIN` | Innkomne SMS klare for `READSMS` |
| `SMSQ` / `SMSID` / `SMSOK` / `SMSFAIL` | SMS i kø, siste ID lagt i kø, siste ID sendt, siste ID som ga opp (etter 3 forsøk) |
| `SMSLEFT` | SMS igjen på kontantkortet, `NA` når den ikke er satt |
| `PUBQ` / `PUBID` / `PUBOK` / `PUBERR` | MQTT-meldinger i kø, siste ID lagt i kø, siste ID levert, mislykkede forsøk totalt |

**Telnet:** sett `WIFI_SSID`, `WIFI_PASS`, `TELNET_USER` og `TELNET_PASS` i `config.h`, og skriv
`ENABLE TELNET` på USB (eller `Sim ENABLE TELNET` fra CYD-ens CLI). Påslåingen lagres i flash, så noden
kobler seg til WiFi og starter telnet ved hver oppstart til `DISABLE TELNET` gis. Vertsnavnet er
`aggregat-sim`, og IP-adressen skrives ut og vises med `TELNET`. Én bruker om gangen; 10 feil innlogginger
stenger i 15 minutter. All utskrift (også fra modemet) vises både på USB og i telnet.

**SMS-relay:** bare nye (uleste) meldinger videresendes, så en omstart ikke sender dem på nytt. Teksten
kuttes til én SMS, med avsenderen foran når det er plass. Maks `SMS_RELAY_MAX_PER_HOUR` (10) per time,
som vern mot løkker. Meldinger fra avsendere som ikke står i `ALLOWED_NUMBERS`, slettes etter videresending.

**SMS-beholdningen** teller ned for hver SMS som sendes (varsler, videresendinger og påminnelsen selv).
Når den når `SMS_LOW_WARNING` (20), sendes én påminnelse til `ALERT_NUMBERS`. Neste påminnelse kommer
først etter en ny `SMSLEFT <antall>`. Beholdningen og påminnelsen huskes over strømbrudd.

**Sikker levering:** køene behandles i rekkefølge, så alt til og med `PUBOK` er levert til brokeren.
En melding som ikke kommer fram, prøves igjen med økende pause (30 s til 5 min). Kuttes strømmen,
forsvinner køen; CYD-en ser at `PUBOK` ikke nådde fram og sender på nytt neste gang.
