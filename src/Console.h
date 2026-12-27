#pragma once
#include <Arduino.h>
#include <Client.h>
#include <mutex>

// ---------------------------------------------------------------------
//  Console: all brukerutskrift går hit i stedet for rett til Serial.
//  * Skriver alltid til Serial (USB).
//  * Er en telnet-bruker logget inn (Telnet.cpp), speiles utskriften dit også
//    (med \r\n som telnet forventer, og bufret så det ikke blir én
//    TCP-pakke per tegn).
//  * Leser tastetrykk fra både Serial og telnet, så CLI-en virker likt
//    begge steder.
//  * Trådsikker utskrift: modemoppgaven skriver også hit (mutex).
// ---------------------------------------------------------------------
class ConsoleStream : public Stream {
public:
    // Kobler en innlogget telnet-klient til (nullptr = ingen)
    void attachTelnet(Client *c);
    bool telnetAttached() const { return telnet_ != nullptr; }

    // Telnet-modulen legger inn rene tegn (etter IAC-filtrering) her
    void pushTelnetInput(char c);

    // Sender det som ligger i telnet-bufferet
    void flushTelnet();

    // true hvis siste tegn som ble lest, kom fra telnet (for EXIT)
    bool lastFromTelnet() const { return lastFromTelnet_; }

    size_t write(uint8_t c) override;
    size_t write(const uint8_t *buf, size_t n) override;
    int available() override;
    int read() override;
    int peek() override;
    void flush();
    using Print::write;

private:
    void addTelnet(uint8_t c);

    std::recursive_mutex mx_;
    Client *telnet_ = nullptr;
    uint8_t out_[256];
    size_t outLen_ = 0;

    char in_[256];
    size_t inHead_ = 0, inTail_ = 0;
    bool lastFromTelnet_ = false;
};

extern ConsoleStream Console;
