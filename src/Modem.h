#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------
//  Modemet (SIM7600) i en egen FreeRTOS-oppgave.
//
//  Alt som snakker med modemet er tregt (SMS-sending tar sekunder, MQTT-
//  tilkobling enda lenger), mens bussen må svare CYD-en innen ca. 800 ms.
//  Derfor eier oppgaven modemet alene, og bussen/konsollet legger bare
//  arbeid i køer og leser en kopi av statusen. Ingen funksjon her blokkerer.
//
//  Sendte SMS og MQTT-meldinger får et løpenummer (ID). STATUS viser hvilket
//  nummer som sist gikk bra (SMSOK/PUBOK). Køene behandles i rekkefølge, så
//  CYD-en vet at alt til og med PUBOK er levert.
// ---------------------------------------------------------------------
namespace Modem {

enum class State : uint8_t { Off, Starting, NoSim, Ready, Error };
const char *stateName(State s);

struct Status {
    State    state = State::Off;
    bool     net = false;        // registrert på mobilnettet
    int      csq = 99;           // signal 0-31, 99 = ukjent
    char     op[24] = "";        // operatør (mellomrom erstattet med _)
    bool     data = false;       // mobildata tilkoblet
    bool     mqtt = false;       // tilkoblet MQTT-brokeren
    uint32_t smsQueued = 0;      // SMS som venter
    uint32_t smsLastId = 0;      // siste ID som er lagt i køen
    uint32_t smsOkId = 0;        // siste ID som er sendt
    uint32_t smsFailId = 0;      // siste ID som ga opp etter SMS_TRIES forsøk
    uint32_t pubQueued = 0;
    uint32_t pubLastId = 0;
    uint32_t pubOkId = 0;
    uint32_t pubFails = 0;       // mislykkede forsøk totalt (meldingen prøves igjen)
    uint8_t  smsIn = 0;          // innkomne SMS klare for READSMS
};

struct Sms {
    int    index = -1;           // plassen på SIM-kortet (DELSMS <index>)
    String from;                 // "+4791234567"
    String ts;                   // "26/12/21,00:10:00+04" (modemets format)
    String text;                 // UTF-8, linjeskift erstattet med mellomrom
};

void   begin();                  // starter oppgaven (slår på modemet)
Status status();

// Køer arbeid. Returnerer ID-en, eller 0 hvis køen er full.
// number "" = alle i ALERT_NUMBERS.
uint32_t queueSms(const String &number, const String &text);
uint32_t queuePub(const String &topic, const String &payload);

bool queueAt(const String &cmd);   // rå AT-kommando, svaret skrives på USB-konsollet
void setPower(bool on);            // MODEM ON/OFF (AV = AT+CPOF, blir av til MODEM ON)

// Innkomne SMS fra tillatte avsendere (kopi i RAM, eldste først)
size_t smsCount();
bool   smsGet(size_t i, Sms &out);
bool   smsDelete(int index);       // fra SIM-kortet og lista. -1 = alle

} // namespace Modem
