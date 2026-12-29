#include "Commands.h"
#include "Modem.h"
#include "Quota.h"
#include "Relay.h"
#include "Telnet.h"
#include "Settings.h"
#include <Preferences.h>

namespace {

Preferences prefs;
bool crcOn = false;

// Første ord i line (store bokstaver) i cmd, resten (uten innledende mellomrom) i rest
void split(const char *line, String &cmd, String &rest) {
    while (*line == ' ') line++;
    const char *sp = strchr(line, ' ');
    if (!sp) {
        cmd = line;
        rest = "";
    } else {
        cmd = String(line).substring(0, sp - line);
        while (*sp == ' ') sp++;
        rest = sp;
    }
    cmd.toUpperCase();
}

// Klipper en UTF-8-tekst til maks bytes uten å dele et tegn
String clipUtf8(const String &s, size_t maxBytes) {
    if (s.length() <= maxBytes) return s;
    size_t n = maxBytes;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;   // ikke midt i et flerbyte-tegn
    return s.substring(0, n);
}

String cmdStatus() {
    Modem::Status s = Modem::status();
    String r = "OK MODEM=";
    r += Modem::stateName(s.state);
    r += " NET=";   r += s.net ? "1" : "0";
    r += " CSQ=";   r += String(s.csq);
    r += " OP=";    r += s.op[0] ? s.op : "NA";
    r += " DATA=";  r += s.data ? "1" : "0";
    r += " MQTT=";  r += s.mqtt ? "1" : "0";
    r += " SMSIN="; r += String(s.smsIn);
    r += " SMSQ=";  r += String(s.smsQueued);
    r += " SMSID="; r += String(s.smsLastId);
    r += " SMSOK="; r += String(s.smsOkId);
    r += " SMSFAIL="; r += String(s.smsFailId);
    int32_t left = Quota::get();
    r += " SMSLEFT="; r += left < 0 ? String("NA") : String((long)left);
    r += " PUBQ=";  r += String(s.pubQueued);
    r += " PUBID="; r += String(s.pubLastId);
    r += " PUBOK="; r += String(s.pubOkId);
    r += " PUBERR="; r += String(s.pubFails);
    r += " CRC=";   r += crcOn ? "1" : "0";
    r += " FW=" FW_VERSION " UP=";
    r += String(millis() / 1000);
    return r;
}

// Ser første ord ut som et telefonnummer? "+4791234567", "91234567" og
// kortnummer som "2525" (minst 3 sifre). Tekst som begynner med et kort tall
// ("12 V lav") sendes derfor som tekst.
bool looksLikeNumber(const String &word) {
    size_t start = word.startsWith("+") ? 1 : 0;
    size_t digits = word.length() - start;
    if (digits < 3 || digits > 15) return false;
    for (size_t i = start; i < word.length(); i++)
        if (word[i] < '0' || word[i] > '9') return false;
    return true;
}

// SENDSMS [<nummer>] <tekst>
String cmdSendSms(const String &rest) {
    String number, text = rest;
    int firstSp = rest.indexOf(' ');
    String first = firstSp < 0 ? rest : rest.substring(0, firstSp);
    if (looksLikeNumber(first)) {
        int sp = firstSp;
        if (sp < 0) return "ERR SENDSMS [<nummer>] <tekst>";
        number = rest.substring(0, sp);
        text = rest.substring(sp + 1);
        text.trim();
    }
    if (!text.length()) return "ERR SENDSMS [<nummer>] <tekst>";
    if (!number.length() && !strlen(ALERT_NUMBERS)) return "ERR SENDSMS NO ALERT_NUMBERS";
    uint32_t id = Modem::queueSms(number, text);
    if (!id) return "ERR SENDSMS FULL";
    return "OK SENDSMS ID=" + String(id);
}

// READSMS          -> OK READSMS N=2 I=3,5
// READSMS <index>  -> OK SMS I=3 FROM=+4791234567 TS=26/12/21,00:10:00+04 TXT=Hei
String cmdReadSms(const String &rest) {
    if (!rest.length()) {
        size_t n = Modem::smsCount();
        String r = "OK READSMS N=" + String(n);
        if (n) {
            r += " I=";
            for (size_t i = 0; i < n; i++) {
                Modem::Sms s;
                if (!Modem::smsGet(i, s)) break;
                if (i) r += ",";
                r += String(s.index);
            }
        }
        return r;
    }
    String a = rest;
    a.toUpperCase();
    if (a == "ALL") return "ERR READSMS ALL ONLY ON CONSOLE (USE READSMS <I>)";
    int idx = rest.toInt();
    for (size_t i = 0; i < Modem::smsCount(); i++) {
        Modem::Sms s;
        if (!Modem::smsGet(i, s) || s.index != idx) continue;
        String r = "OK SMS I=" + String(s.index) + " FROM=" + s.from + " TS=" + s.ts + " TXT=";
        // Hele svaret må få plass hos CYD-en (BUS_REPLY_MAX)
        size_t room = BUS_REPLY_MAX > r.length() ? BUS_REPLY_MAX - r.length() : 0;
        r += clipUtf8(s.text, room);
        return r;
    }
    return "ERR READSMS NOT FOUND";
}

String cmdDelSms(const String &rest) {
    String a = rest;
    a.toUpperCase();
    if (a == "ALL") {
        Modem::smsDelete(-1);
        return "OK DELSMS ALL";
    }
    if (!a.length()) return "ERR DELSMS <index>|ALL";
    int idx = a.toInt();
    if (!Modem::smsDelete(idx)) return "ERR DELSMS NOT FOUND";
    return "OK DELSMS " + String(idx);
}

// PUB <topic> <innhold>
String cmdPub(const String &rest) {
    int sp = rest.indexOf(' ');
    if (sp <= 0) return "ERR PUB <topic> <innhold>";
    String topic = rest.substring(0, sp);
    String payload = rest.substring(sp + 1);
    if (!strlen(MQTT_HOST)) return "ERR PUB NO MQTT_HOST";
    uint32_t id = Modem::queuePub(topic, payload);
    if (!id) return "ERR PUB FULL";
    return "OK PUB ID=" + String(id);
}

String cmdOnOff(const String &name, const String &rest, bool &value, bool save) {
    String a = rest;
    a.toUpperCase();
    if (a == "ON") value = true;
    else if (a == "OFF") value = false;
    else if (a.length()) return "ERR " + name + " ON|OFF";
    if (save) prefs.putBool("crc", crcOn);
    return "OK " + name + "=" + (value ? "ON" : "OFF");
}

} // namespace

// "26/12/29,12:10:00+04" (modemets format) -> "2026-12-29 12:10:00"
static String niceTs(const String &ts) {
    if (ts.length() < 17 || ts[2] != '/' || ts[8] != ',') return ts;
    return "20" + ts.substring(0, 2) + "-" + ts.substring(3, 5) + "-" + ts.substring(6, 8) + " " + ts.substring(9, 17);
}

void Commands::printAllSms(Print &out) {
    size_t n = Modem::smsCount();
    if (!n) {
        out.println("Ingen innkomne SMS.");
        return;
    }
    out.printf("%u innkomne SMS (eldste forst):\n", (unsigned)n);
    for (size_t i = 0; i < n; i++) {
        Modem::Sms s;
        if (!Modem::smsGet(i, s)) break;
        out.printf("[%d] %s  fra %s\n", s.index, niceTs(s.ts).c_str(), s.from.c_str());
        out.printf("    %s\n", s.text.c_str());
    }
    out.println("DELSMS <index> eller DELSMS ALL sletter.");
}

void Commands::begin() {
    Quota::begin();
    Relay::begin();
    prefs.begin("sim", false);
    crcOn = prefs.getBool("crc", false);
}

bool Commands::crcRequired() { return crcOn; }

String Commands::handle(const char *line) {
    String cmd, rest;
    split(line, cmd, rest);
    if (cmd == "PING") return "OK PONG";
    if (cmd == "STATUS") return cmdStatus();
    if (cmd == "VERSION") return "OK FW=" FW_VERSION;
    if (cmd == "SENDSMS") return cmdSendSms(rest);
    if (cmd == "READSMS") return cmdReadSms(rest);
    if (cmd == "DELSMS") return cmdDelSms(rest);
    if (cmd == "PUB") return cmdPub(rest);
    // ENABLE TELNET / DISABLE TELNET / TELNET (som på CYD-en, lagret i flash)
    if (cmd == "ENABLE" || cmd == "DISABLE") {
        String a = rest;
        a.toUpperCase();
        if (a != "TELNET") return "ERR " + cmd + " TELNET";
        return cmd == "ENABLE" ? Telnet::enable() : Telnet::disable();
    }
    if (cmd == "TELNET") return Telnet::status();
    if (cmd == "SMSRELAY") return Relay::command(rest);
    // SMSLEFT [<antall>]. SetAvailableSMSMessages og SMSCOUNT som i sim7600-cli.
    if (cmd == "SMSLEFT" || cmd == "SMSCOUNT" || cmd == "SETAVAILABLESMSMESSAGES") {
        if (rest.length()) {
            String a = rest;
            a.toUpperCase();
            long n = a == "OFF" ? -1 : rest.toInt();
            if (a != "OFF" && (n < 0 || (n == 0 && rest[0] != '0'))) return "ERR SMSLEFT <antall>|OFF";
            Quota::set(n);
        }
        int32_t left = Quota::get();
        return "OK SMSLEFT=" + (left < 0 ? String("NA") : String((long)left)) + " WARN=" + String(SMS_LOW_WARNING);
    }
    if (cmd == "CRC") return cmdOnOff("CRC", rest, crcOn, true);
    if (cmd == "MODEM") {
        String a = rest;
        a.toUpperCase();
        if (a == "ON") { Modem::setPower(true); return "OK MODEM=ON"; }
        if (a == "OFF") { Modem::setPower(false); return "OK MODEM=OFF"; }
        return "ERR MODEM ON|OFF";
    }
    return "ERR UNKNOWN";
}
