#include "Console.h"
// Hentet fra sim7600-cli (console.cpp) via aggregat-logg, med mutex rundt utskriften.

ConsoleStream Console;

void ConsoleStream::attachTelnet(Client *c) {
    std::lock_guard<std::recursive_mutex> l(mx_);
    flushTelnet();
    telnet_ = c;
    outLen_ = 0;
    inHead_ = inTail_ = 0;
}

void ConsoleStream::pushTelnetInput(char c) {
    size_t next = (inHead_ + 1) % sizeof(in_);
    if (next == inTail_) return;  // fullt: dropp tegnet
    in_[inHead_] = c;
    inHead_ = next;
}

void ConsoleStream::flushTelnet() {
    std::lock_guard<std::recursive_mutex> l(mx_);
    if (telnet_ && outLen_) {
        if (telnet_->connected()) telnet_->write(out_, outLen_);
    }
    outLen_ = 0;
}

void ConsoleStream::addTelnet(uint8_t c) {
    if (c == '\n') {
        if (outLen_ >= sizeof(out_) - 1) flushTelnet();
        out_[outLen_++] = '\r';
    }
    if (outLen_ >= sizeof(out_)) flushTelnet();
    out_[outLen_++] = c;
    if (c == '\n') flushTelnet();
}

size_t ConsoleStream::write(uint8_t c) {
    std::lock_guard<std::recursive_mutex> l(mx_);
    Serial.write(c);
    if (telnet_) addTelnet(c);
    return 1;
}

size_t ConsoleStream::write(const uint8_t *buf, size_t n) {
    std::lock_guard<std::recursive_mutex> l(mx_);
    Serial.write(buf, n);
    if (telnet_) {
        for (size_t i = 0; i < n; i++) addTelnet(buf[i]);
    }
    return n;
}

int ConsoleStream::available() {
    int n = Serial.available();
    if (telnet_) n += (int)((inHead_ + sizeof(in_) - inTail_) % sizeof(in_));
    return n;
}

int ConsoleStream::read() {
    if (Serial.available()) {
        lastFromTelnet_ = false;
        return Serial.read();
    }
    if (telnet_ && inHead_ != inTail_) {
        char c = in_[inTail_];
        inTail_ = (inTail_ + 1) % sizeof(in_);
        lastFromTelnet_ = true;
        return (uint8_t)c;
    }
    return -1;
}

int ConsoleStream::peek() {
    if (Serial.available()) return Serial.peek();
    if (telnet_ && inHead_ != inTail_) return (uint8_t)in_[inTail_];
    return -1;
}

void ConsoleStream::flush() {
    Serial.flush();
    flushTelnet();
}
