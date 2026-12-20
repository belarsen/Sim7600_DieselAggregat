#include "Bus.h"
#include "Commands.h"
#include "Settings.h"
#include <Arduino.h>
#include <soc/gpio_struct.h>

#define BusSerial Serial1   // UART1 (modemet bruker UART2, USB UART0)

namespace {

char     line[BUS_LINE_MAX];
size_t   len = 0;
bool     tooLong = false;

uint8_t crc8(const char *data, size_t n) {
    uint8_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        crc ^= (uint8_t)data[i];
        for (uint8_t b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

void reply(const String &body, bool withCrc) {
    String out = "[" BUS_ADDR "] " + body;
    if (withCrc) {
        char tail[5];
        snprintf(tail, sizeof(tail), "*%02X", crc8(out.c_str(), out.length()));
        out += tail;
    }
    out += "\n";
    BusSerial.print(out);
    BusSerial.flush();                       // venter til siste bit er ute
}

void handleLine(char *l) {
    size_t n = strlen(l);
    while (n && l[n - 1] == ' ') l[--n] = 0;

    bool hadCrc = false;
    if (n >= 3 && l[n - 3] == '*') {
        int h = hexVal(l[n - 2]), lo = hexVal(l[n - 1]);
        if (h >= 0 && lo >= 0) {
            if (crc8(l, n - 3) != (uint8_t)(h * 16 + lo)) return;   // ødelagt linje
            n -= 3;
            l[n] = 0;
            hadCrc = true;
        }
    }
    if (!hadCrc && Commands::crcRequired()) return;

    const size_t a = strlen(BUS_ADDR);
    if (n <= a || strncasecmp(l, BUS_ADDR, a) != 0 || l[a] != ' ') return;   // til en annen node
    char *rest = l + a;
    while (*rest == ' ') rest++;
    if (!*rest) return;

    reply(Commands::handle(rest), hadCrc);
}

} // namespace

void Bus::begin() {
    BusSerial.setRxBufferSize(1024);         // en hel PUB-linje får plass selv om loop() er travel
    BusSerial.begin(BUS_UART_BAUD, SERIAL_8N1, BUS_UART_RX, BUS_UART_TX);
    // Åpen drain på TX. Settes direkte i GPIO-registeret: gpio_set_direction()
    // ville koblet UART-signalet fra pinnen.
    GPIO.pin[BUS_UART_TX].pad_driver = 1;
}

void Bus::loop() {
    while (BusSerial.available()) {
        char c = BusSerial.read();
        // CR, LF og CR+LF godtas som linjeslutt (som på strømstyreren)
        if (c == '\r' || c == '\n') {
            line[len] = 0;
            if (len && !tooLong) handleLine(line);   // avkuttet linje = ugyldig
            len = 0;
            tooLong = false;
        } else if (len < sizeof(line) - 1) {
            line[len++] = c;
        } else {
            tooLong = true;
        }
    }
}
