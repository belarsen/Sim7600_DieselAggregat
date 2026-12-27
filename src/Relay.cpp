#include "Console.h"
#include "Relay.h"
#include "Settings.h"
#include <Preferences.h>
#include <mutex>

namespace {

constexpr int RELAY_MAX = 8;

struct RelayEntry {
    String from;
    String to;
};

std::mutex mx;
RelayEntry table[RELAY_MAX];
int        count = 0;

// Enkel beskyttelse mot løkker og spam (koster SMS-beholdning)
uint32_t windowStart = 0;
int      sentInWindow = 0;

// ---------------------------------------------------------------------
//  Lagring: "fra>til,fra>til,..." i NVS "smsrelay"/"tbl"
// ---------------------------------------------------------------------
void load() {
    count = 0;
    Preferences p;
    if (!p.begin("smsrelay", true)) return;
    String s = p.getString("tbl", "");
    p.end();
    int start = 0;
    while (start < (int)s.length() && count < RELAY_MAX) {
        int comma = s.indexOf(',', start);
        if (comma < 0) comma = s.length();
        String item = s.substring(start, comma);
        int gt = item.indexOf('>');
        if (gt > 0) {
            table[count].from = item.substring(0, gt);
            table[count].to = item.substring(gt + 1);
            count++;
        }
        start = comma + 1;
    }
}

bool save() {
    String s;
    for (int i = 0; i < count; i++) {
        if (i) s += ',';
        s += table[i].from + ">" + table[i].to;
    }
    Preferences p;
    if (!p.begin("smsrelay", false)) return false;
    bool ok;
    if (s.length()) ok = p.putString("tbl", s) > 0;
    else ok = p.remove("tbl") || !p.isKey("tbl");
    p.end();
    return ok;
}

// ---------------------------------------------------------------------
//  Nummersammenligning
//  "+4791562735", "004791562735" og "91562735" regnes som samme nummer.
//  Korte nummer (04300) og tekstavsendere (OneCall) må være like.
// ---------------------------------------------------------------------
String normalize(const String &raw) {
    String s = raw;
    s.trim();
    bool numeric = s.length() > 0;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (!(isdigit((unsigned char)c) || (c == '+' && i == 0) || c == ' ')) {
            numeric = false;
            break;
        }
    }
    if (!numeric) {                          // alfanumerisk avsender
        s.toUpperCase();
        return s;
    }
    String d;
    for (size_t i = 0; i < s.length(); i++)
        if (isdigit((unsigned char)s[i])) d += s[i];
    if (s.startsWith("+")) return d;
    if (d.startsWith("00") && d.length() > 8) return d.substring(2);
    if (d.length() == 8) return String(SMS_RELAY_COUNTRY) + d;   // norsk nummer uten landkode
    return d;
}

bool validNumber(const String &s, bool allowText) {
    if (s.length() < 3 || s.length() > 16) return false;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (isdigit((unsigned char)c) || (c == '+' && i == 0)) continue;
        if (allowText && (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.')) continue;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------
//  Tilpass teksten til én SMS (samme regel som sendingen i Modem.cpp:
//  ren GSM-tekst gir 160 tegn, æøå o.l. sendes som UCS2 med maks 70)
// ---------------------------------------------------------------------
bool plainGsm(const String &s) {
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (isalnum((unsigned char)c) && (uint8_t)c < 0x80) continue;
        if (c != 0 && strchr(" .,!?:;'\"()+-*/=%&#<>\n", c)) continue;
        return false;
    }
    return true;
}

size_t utf16Units(const String &s) {
    size_t n = 0;
    for (size_t i = 0; i < s.length(); i++) {
        uint8_t c = s[i];
        if ((c & 0xC0) == 0x80) continue;    // fortsettelsesbyte
        n += (c >= 0xF0) ? 2 : 1;            // emoji o.l. tar to
    }
    return n;
}

bool fits(const String &s) {
    return plainGsm(s) ? s.length() <= 160 : utf16Units(s) <= 70;
}

void dropLastChar(String &s) {
    int i = s.length() - 1;
    while (i > 0 && ((uint8_t)s[i] & 0xC0) == 0x80) i--;
    s.remove(i < 0 ? 0 : i);
}

String buildMessage(const String &sender, const String &text) {
    String full = sender + ": " + text;
    if (fits(full)) return full;
    if (fits(text)) return text;             // dropp avsender-prefikset heller enn teksten
    String t = text;
    while (t.length() && !fits(t + "..")) dropLastChar(t);
    return t + "..";
}

} // namespace

void Relay::begin() {
    std::lock_guard<std::mutex> l(mx);
    load();
}

int Relay::incoming(const String &sender, const String &text, SendFn send) {
    // Kopier treffene først, så sendingen (sekunder) ikke holder låsen
    String targets[RELAY_MAX];
    int nTargets = 0;
    {
        std::lock_guard<std::mutex> l(mx);
        String ns = normalize(sender);
        for (int i = 0; i < count; i++) {
            if (normalize(table[i].from) != ns) continue;
            if (normalize(table[i].to) == ns) continue;   // aldri tilbake til avsenderen
            targets[nTargets++] = table[i].to;
        }
    }
    int sent = 0;
    for (int i = 0; i < nTargets; i++) {
        if (millis() - windowStart > 3600000UL) {
            windowStart = millis();
            sentInWindow = 0;
        }
        if (sentInWindow >= SMS_RELAY_MAX_PER_HOUR) {
            Console.printf("[RELAY] Grensen paa %d per time er naadd, %s -> %s ikke sendt.\n",
                          SMS_RELAY_MAX_PER_HOUR, sender.c_str(), targets[i].c_str());
            continue;
        }
        sentInWindow++;
        bool ok = send(targets[i], buildMessage(sender, text));
        Console.printf("[RELAY] %s -> %s: %s\n", sender.c_str(), targets[i].c_str(), ok ? "videresendt" : "FEIL");
        if (ok) sent++;
    }
    return sent;
}

// SMSRELAY [LIST] | ADD <fra> <til> | DEL <nr>
String Relay::command(const String &args) {
    String a = args;
    a.trim();
    String sub = a, p1, p2;
    int sp = a.indexOf(' ');
    if (sp > 0) {
        sub = a.substring(0, sp);
        String rest = a.substring(sp + 1);
        rest.trim();
        int sp2 = rest.indexOf(' ');
        p1 = sp2 > 0 ? rest.substring(0, sp2) : rest;
        if (sp2 > 0) { p2 = rest.substring(sp2 + 1); p2.trim(); }
    }
    sub.toUpperCase();

    std::lock_guard<std::mutex> l(mx);
    if (sub == "" || sub == "LIST") {
        String r = "OK SMSRELAY N=" + String(count);
        for (int i = 0; i < count; i++) r += " " + String(i + 1) + "=" + table[i].from + ">" + table[i].to;
        return r;
    }
    if (sub == "ADD") {
        if (!p1.length() || !p2.length() || p2.indexOf(' ') >= 0) return "ERR SMSRELAY ADD <fra> <til>";
        if (!validNumber(p1, true) || !validNumber(p2, false)) return "ERR SMSRELAY INVALID NUMBER";
        if (normalize(p1) == normalize(p2)) return "ERR SMSRELAY SAME NUMBER";
        for (int i = 0; i < count; i++) {
            if (normalize(table[i].from) == normalize(p1) && normalize(table[i].to) == normalize(p2))
                return "ERR SMSRELAY EXISTS " + String(i + 1);
        }
        if (count >= RELAY_MAX) return "ERR SMSRELAY FULL";
        table[count].from = p1;
        table[count].to = p2;
        count++;
        if (!save()) return "ERR SMSRELAY SAVE";
        return "OK SMSRELAY ADD " + String(count) + "=" + p1 + ">" + p2;
    }
    if (sub == "DEL") {
        long idx = p1.toInt();
        if (idx < 1 || idx > count) return "ERR SMSRELAY DEL <nr>";
        for (int i = idx - 1; i < count - 1; i++) table[i] = table[i + 1];
        count--;
        table[count] = RelayEntry();
        if (!save()) return "ERR SMSRELAY SAVE";
        return "OK SMSRELAY DEL " + String(idx);
    }
    return "ERR SMSRELAY [LIST]|ADD <fra> <til>|DEL <nr>";
}
