#include "Console.h"
#include "Modem.h"
#include "Settings.h"
#include "Quota.h"
#include "Relay.h"
#include <deque>
#include <vector>
#include <mutex>

// TinyGSM og PubSubClient brukes bare her, og bare fra modemoppgaven
#include <TinyGsmClient.h>
#include <PubSubClient.h>

#define SerialAT Serial2   // UART2 til modemet (bussen bruker UART1, USB UART0)

namespace {

TinyGsm       modem(SerialAT);
TinyGsmClient netClient(modem);
PubSubClient  mqtt;

// ---------------------------------------------------------------------
//  Delt tilstand (beskyttet av mx)
// ---------------------------------------------------------------------
enum class JobType : uint8_t { Sms, At, DelSms, PowerOff, PowerOn };

struct Job {
    JobType  type;
    uint32_t id = 0;
    String   a, b;     // Sms: nummer, tekst. At: kommando. DelSms: indeks i a.
    uint8_t  tries = 0;
};

struct Pub {
    uint32_t id;
    String   topic, payload;
};

std::mutex          mx;
Modem::Status       st;
std::deque<Job>     jobs;      // SMS, AT, sletting, av/på
std::deque<Pub>     pubs;      // MQTT-meldinger
std::vector<Modem::Sms> inbox; // innkomne SMS fra tillatte avsendere

// Bare modemoppgaven bruker disse
bool     ready = false;
bool     wantOn = true;
bool     checkSms = true;             // +CMTI eller oppstart: les innboksen
uint32_t lastSmsCheck = 0;
uint32_t lastStatus = 0;
uint32_t pubRetryAt = 0;
uint32_t pubBackoff = 30000;
String   rxBuf;

void setState(Modem::State s) {
    std::lock_guard<std::mutex> l(mx);
    st.state = s;
}

// ---------------------------------------------------------------------
//  Linjebasert lesing og AT-kommandoer (fra sim7600-cli)
// ---------------------------------------------------------------------
bool readLine(String &line) {
    while (SerialAT.available()) {
        char c = SerialAT.read();
        if (c == '\r') continue;
        if (c == '\n') {
            // Ikke trim(): Ø/ø i GSM-tegnsettet (0x0B/0x0C) regnes som "whitespace"
            line = rxBuf;
            rxBuf = "";
            if (line.length()) return true;
            continue;
        }
        if (rxBuf.length() < 600) rxBuf += c;
    }
    return false;
}

void handleUrc(const String &line) {
    if (line.startsWith("+CMTI:")) checkSms = true;   // ny SMS
}

void pollUrc() {
    String line;
    while (readLine(line)) handleUrc(line);
}

bool atCommand(const String &cmd, String *response, uint32_t timeoutMs = 5000) {
    pollUrc();
    rxBuf = "";
    SerialAT.print(cmd);
    SerialAT.print("\r");
    uint32_t start = millis();
    String line;
    while (millis() - start < timeoutMs) {
        if (!readLine(line)) {
            delay(1);
            continue;
        }
        if (line == cmd) continue;                       // ekko (ATE1)
        if (line.startsWith("+CMTI:")) { handleUrc(line); continue; }
        if (line == "OK") return true;
        if (response) *response += line + "\n";
        if (line == "ERROR" || line.startsWith("+CME ERROR") || line.startsWith("+CMS ERROR")) return false;
    }
    if (response) *response += "(tidsavbrudd)\n";
    return false;
}

// ---------------------------------------------------------------------
//  Tegnsett (fra sim7600-cli)
// ---------------------------------------------------------------------
void appendUtf8(String &out, uint32_t cp) {
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

// GSM 03.38: bokstaver og tall som ASCII, æøå på kontrolltegnplassene
String gsmToUtf8(const String &in) {
    String out;
    for (size_t i = 0; i < in.length(); i++) {
        uint8_t c = in[i];
        switch (c) {
            case 0x00: out += '@'; break;
            case 0x01: appendUtf8(out, 0xA3); break;  // £
            case 0x02: out += '$'; break;
            case 0x04: appendUtf8(out, 0xE8); break;  // è
            case 0x05: appendUtf8(out, 0xE9); break;  // é
            case 0x0B: appendUtf8(out, 0xD8); break;  // Ø
            case 0x0C: appendUtf8(out, 0xF8); break;  // ø
            case 0x0E: appendUtf8(out, 0xC5); break;  // Å
            case 0x0F: appendUtf8(out, 0xE5); break;  // å
            case 0x11: out += '_'; break;
            case 0x1C: appendUtf8(out, 0xC6); break;  // Æ
            case 0x1D: appendUtf8(out, 0xE6); break;  // æ
            case 0x1F: appendUtf8(out, 0xC9); break;  // É
            default: out += (char)c;
        }
    }
    return out;
}

// UCS2 i hex, f.eks. "00480065006A" = "Hej"
String ucs2HexToUtf8(const String &hex) {
    String out;
    uint16_t high = 0;
    for (size_t i = 0; i + 3 < hex.length(); i += 4) {
        uint16_t u = (uint16_t)strtoul(hex.substring(i, i + 4).c_str(), nullptr, 16);
        if (u >= 0xD800 && u < 0xDC00) { high = u; continue; }
        if (u >= 0xDC00 && u < 0xE000 && high) {
            appendUtf8(out, 0x10000 + ((uint32_t)(high - 0xD800) << 10) + (u - 0xDC00));
            high = 0;
        } else {
            appendUtf8(out, u);
        }
    }
    return out;
}

// Tegn som er like i ASCII og GSM-tegnsettet. Alt annet sendes som UCS2.
bool isGsmSafe(const String &s) {
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) continue;
        if (c != 0 && strchr(" .,!?:;'\"()+-*/=%&#<>\n", c)) continue;
        return false;
    }
    return true;
}

size_t utf8ToUtf16(const String &in, uint16_t *out, size_t maxUnits) {
    size_t n = 0, i = 0, len = in.length();
    while (i < len && n < maxUnits) {
        uint8_t c = in[i++];
        uint32_t cp;
        int extra;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else continue;
        for (int k = 0; k < extra && i < len; k++) cp = (cp << 6) | (in[i++] & 0x3F);
        if (cp >= 0x10000) {
            if (n + 2 > maxUnits) { n = maxUnits; break; }
            cp -= 0x10000;
            out[n++] = 0xD800 | (cp >> 10);
            out[n++] = 0xDC00 | (cp & 0x3FF);
        } else {
            out[n++] = (uint16_t)cp;
        }
    }
    return n;
}

// "+47 912 34 567", "004791234567" og "91234567" blir "+4791234567"
String normalizeNumber(const String &raw) {
    String n;
    for (size_t i = 0; i < raw.length(); i++) {
        char c = raw[i];
        if ((c >= '0' && c <= '9') || (c == '+' && n.length() == 0)) n += c;
    }
    if (n.startsWith("00")) n = "+" + n.substring(2);
    if (n.length() == 8 && n[0] != '+') n = "+47" + n;
    return n;
}

// Kaller fn(nummer) for hvert nummer i en kommaseparert liste
template <typename F>
void forEachNumber(const char *list, F fn) {
    String s(list);
    int from = 0;
    while (from <= (int)s.length()) {
        int comma = s.indexOf(',', from);
        if (comma < 0) comma = s.length();
        String n = normalizeNumber(s.substring(from, comma));
        if (n.length()) fn(n);
        from = comma + 1;
    }
}

bool isAllowed(const String &sender) {
    String n = normalizeNumber(sender);
    bool ok = false;
    forEachNumber(ALLOWED_NUMBERS, [&](const String &a) { if (a == n) ok = true; });
    return ok;
}

// ---------------------------------------------------------------------
//  Oppstart og av/på
// ---------------------------------------------------------------------
void powerKeyPulse(uint32_t ms) {         // ca. 0,5 s = PÅ, minst 2,5 s = AV
    digitalWrite(MODEM_PWRKEY, HIGH);     // invertert via transistor på kortet
    delay(ms);
    digitalWrite(MODEM_PWRKEY, LOW);
}

bool waitForAT(uint32_t timeoutMs) {
    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (modem.testAT(1000)) return true;
    }
    return false;
}

void hwInit() {
    // GPIO12 er både LED og strømstyring til modemet ("må være HIGH" ifølge LilyGO)
    pinMode(BOARD_POWERON_PIN, OUTPUT);
    digitalWrite(BOARD_POWERON_PIN, HIGH);
    pinMode(MODEM_PWRKEY, OUTPUT);
    digitalWrite(MODEM_PWRKEY, LOW);
    pinMode(MODEM_FLIGHT, OUTPUT);
    digitalWrite(MODEM_FLIGHT, HIGH);     // HIGH = normal drift
    pinMode(MODEM_STATUS, INPUT);
    pinMode(MODEM_DTR, OUTPUT);
    digitalWrite(MODEM_DTR, LOW);         // våken
    pinMode(MODEM_RI, INPUT);
    SerialAT.begin(MODEM_UART_BAUD, SERIAL_8N1, MODEM_RX, MODEM_TX);
    delay(200);
}

bool startModem() {
    setState(Modem::State::Starting);
    Console.println("[MODEM] Starter");
    bool alive = waitForAT(3000);
    // Opptil to PWRKEY-pulser: var modemet allerede på vei opp, kan første slå det av
    for (int attempt = 1; !alive && attempt <= 2; attempt++) {
        Console.printf("[MODEM] PWRKEY-puls (forsok %d), venter inntil 45 s\n", attempt);
        powerKeyPulse(500);
        alive = waitForAT(45000);
    }
    if (!alive) {
        Console.println("[MODEM] Svarer ikke paa AT");
        setState(Modem::State::Error);
        return false;
    }
    if (!modem.init(SIM_PIN)) {
        Console.println("[MODEM] init feilet - sjekk SIM-kortet og PIN");
        setState(Modem::State::NoSim);
        return false;
    }
    atCommand("AT+CMGF=1", nullptr);           // SMS i tekstmodus
    atCommand("AT+CSCS=\"GSM\"", nullptr);
    atCommand("AT+CSDH=1", nullptr);           // utvidet header (tegnkoding)
    atCommand("AT+CNMI=2,1,0,0,0", nullptr);   // +CMTI når en SMS kommer
    ready = true;
    setState(Modem::State::Ready);

    Console.print("[MODEM] Venter paa nettet");
    for (int i = 0; i < NETWORK_WAIT_S && !modem.isNetworkConnected(); i++) {
        delay(1000);
        pollUrc();
    }
    Console.println(modem.isNetworkConnected() ? " OK" : " ikke ennaa");
    checkSms = true;
    lastStatus = 0;
    return true;
}

void stopModem() {
    if (mqtt.connected()) mqtt.disconnect();
    if (ready) modem.poweroff();               // AT+CPOF
    ready = false;
    std::lock_guard<std::mutex> l(mx);
    st.state = Modem::State::Off;
    st.net = st.data = st.mqtt = false;
    st.csq = 99;
    st.op[0] = 0;
    Console.println("[MODEM] Av");
}

// ---------------------------------------------------------------------
//  Status
// ---------------------------------------------------------------------
void refreshStatus() {
    bool net = modem.isNetworkConnected();
    int csq = modem.getSignalQuality();
    String op = net ? modem.getOperator() : String("");
    op.replace(" ", "_");
    bool data = net && modem.isGprsConnected();
    std::lock_guard<std::mutex> l(mx);
    st.net = net;
    st.csq = csq;
    strncpy(st.op, op.c_str(), sizeof(st.op) - 1);
    st.op[sizeof(st.op) - 1] = 0;
    st.data = data;
    st.mqtt = mqtt.connected();
}

// ---------------------------------------------------------------------
//  SMS
// ---------------------------------------------------------------------
bool sendOneSms(const String &number, const String &text) {
    if (isGsmSafe(text)) {
        if (text.length() > 160) return false;
        return modem.sendSMS(number, text);
    }
    uint16_t buf[71];                           // æøå o.l.: UCS2, maks 70 tegn
    size_t n = utf8ToUtf16(text, buf, 71);
    if (n > 70) return false;
    bool ok = modem.sendSMS_UTF16(number.c_str(), buf, n);
    atCommand("AT+CSCS=\"GSM\"", nullptr);      // tilbake til vanlig tekst-SMS
    atCommand("AT+CSMP=17,167,0,0", nullptr);
    return ok;
}

// Sender og teller ned SMS-beholdningen. Når den når SMS_LOW_WARNING, sendes
// én påminnelse til ALERT_NUMBERS (påminnelsen teller også).
bool sendCounted(const String &number, const String &text) {
    bool ok = sendOneSms(number, text);
    if (!ok) return false;
    Quota::onSent();
    if (Quota::takeReminder()) {
        String msg = "Aggregat: bare " + String((long)Quota::get()) +
                     " SMS igjen paa kontantkortet. Fyll paa og send SMSLEFT <antall>.";
        forEachNumber(ALERT_NUMBERS, [&](const String &n) {
            if (sendOneSms(n, msg)) Quota::onSent();
        });
        Console.println("[SMS] Paaminnelse om SMS-beholdningen sendt");
    }
    return true;
}

// true = ferdig (sendt eller gitt opp), false = prøv igjen senere
bool runSms(Job &j) {
    bool ok = true;
    if (j.a.length()) {
        ok = sendCounted(j.a, j.b);
    } else {
        int count = 0;
        forEachNumber(ALERT_NUMBERS, [&](const String &n) { count++; if (!sendCounted(n, j.b)) ok = false; });
        if (!count) ok = false;
    }
    j.tries++;
    Console.printf("[SMS] #%lu %s (forsok %u)\n", (unsigned long)j.id, ok ? "sendt" : "FEIL", j.tries);
    if (ok || j.tries >= SMS_TRIES) {
        std::lock_guard<std::mutex> l(mx);
        if (ok) st.smsOkId = j.id; else st.smsFailId = j.id;
        return true;
    }
    return false;
}

// Finn posisjonene til de første n anførselstegnene
int findQuotes(const String &s, int *pos, int n) {
    int found = 0, from = 0;
    while (found < n) {
        int q = s.indexOf('"', from);
        if (q < 0) break;
        pos[found++] = q;
        from = q + 1;
    }
    return found;
}

// Leser én SMS med AT+CMGR.
//   +CMGR: "REC READ","+4791234567","","26/12/21,00:10:00+04",145,4,0,0,"+4792001000",145,5
//   Hallo
bool readSms(int index, Modem::Sms &out, bool &unread) {
    String resp;
    if (!atCommand(String("AT+CMGR=") + index, &resp, 5000)) return false;
    int nl = resp.indexOf('\n');
    if (nl < 0 || !resp.startsWith("+CMGR:")) return false;
    String head = resp.substring(0, nl);
    String body = resp.substring(nl + 1);
    while (body.endsWith("\n")) body.remove(body.length() - 1);

    int q[8];
    int nq = findQuotes(head, q, 8);
    unread = nq >= 2 && head.substring(q[0] + 1, q[1]) == "REC UNREAD";
    if (nq >= 4) out.from = head.substring(q[2] + 1, q[3]);
    if (nq >= 8) out.ts = head.substring(q[6] + 1, q[7]);
    int dcs = 0;                                // tegnkoding: 4. tall etter tidsstempelet
    if (nq >= 8) {
        int p = head.indexOf(',', q[7]);
        for (int k = 0; k < 3 && p >= 0; k++) p = head.indexOf(',', p + 1);
        if (p >= 0) dcs = head.substring(p + 1).toInt();
    }
    bool ucs2 = ((dcs & 0xC0) == 0x00) && ((dcs & 0x0C) == 0x08);
    if (ucs2) {
        body.replace("\n", "");
        out.text = ucs2HexToUtf8(body);
    } else {
        out.text = gsmToUtf8(body);
    }
    out.text.replace("\r", " ");
    out.text.replace("\n", " ");
    out.index = index;
    return true;
}

// Allerede i lista, eller venter på sletting (DELSMS er ikke kjørt ennå)?
bool knownOrDeleting(int index) {
    std::lock_guard<std::mutex> l(mx);
    for (auto &s : inbox) if (s.index == index) return true;
    for (auto &j : jobs) {
        if (j.type == JobType::DelSms && (j.a == "ALL" || j.a.toInt() == index)) return true;
    }
    return false;
}

void checkInbox() {
    checkSms = false;
    lastSmsCheck = millis();
    String resp;
    if (!atCommand("AT+CMGL=\"ALL\"", &resp, 15000)) return;
    std::vector<int> found;
    int pos = 0;
    while (pos < (int)resp.length()) {
        int eol = resp.indexOf('\n', pos);
        if (eol < 0) eol = resp.length();
        String line = resp.substring(pos, eol);
        pos = eol + 1;
        if (line.startsWith("+CMGL:")) found.push_back(line.substring(6).toInt());
    }
    for (int idx : found) {
        if (knownOrDeleting(idx)) continue;
        Modem::Sms s;
        bool unread = false;
        if (!readSms(idx, s, unread)) continue;     // AT+CMGR merker den som lest
        // SMS-relay bare for nye meldinger, så en omstart ikke videresender på nytt
        if (unread) Relay::incoming(s.from, s.text, sendCounted);
        if (!isAllowed(s.from)) {
            Console.printf("[SMS] Slettet SMS fra ukjent nummer %s\n", s.from.c_str());
            atCommand(String("AT+CMGD=") + idx, nullptr);
            continue;
        }
        Console.printf("[SMS] Fra %s: %s\n", s.from.c_str(), s.text.c_str());
        std::lock_guard<std::mutex> l(mx);
        if (inbox.size() >= SMS_CACHE_MAX) continue;   // blir liggende på SIM-kortet til det er plass
        inbox.push_back(s);
        st.smsIn = inbox.size();
    }
}

// ---------------------------------------------------------------------
//  MQTT over mobildata
// ---------------------------------------------------------------------
bool mqttConnect() {
    if (mqtt.connected()) return true;
    if (!strlen(MQTT_HOST)) return false;
    if (!modem.isGprsConnected()) {
        Console.printf("[DATA] Kobler til APN \"%s\"\n", APN);
        if (!modem.gprsConnect(APN, APN_USER, APN_PASS)) return false;
    }
    bool ok = strlen(MQTT_USER) ? mqtt.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASS)
                                : mqtt.connect(MQTT_CLIENT_ID);
    Console.printf("[MQTT] %s %s:%d (state %d)\n", ok ? "Tilkoblet" : "Fikk ikke kontakt med",
                  MQTT_HOST, MQTT_PORT, mqtt.state());
    if (!ok) netClient.stop();
    return ok;
}

void runPub() {
    Pub p;
    {
        std::lock_guard<std::mutex> l(mx);
        if (pubs.empty()) return;
        p = pubs.front();
    }
    bool ok = mqttConnect() && mqtt.publish(p.topic.c_str(), p.payload.c_str(), false);
    std::lock_guard<std::mutex> l(mx);
    if (ok) {
        // Fjern bare hvis den fortsatt står først (køen kan ikke endres fra andre steder, men vær sikker)
        if (!pubs.empty() && pubs.front().id == p.id) pubs.pop_front();
        st.pubOkId = p.id;
        st.pubQueued = pubs.size();
        pubBackoff = 30000;
    } else {
        st.pubFails++;
        pubRetryAt = millis() + pubBackoff;
        if (pubBackoff < 300000) pubBackoff *= 2;     // 30 s, 1, 2, 4, 5 min
    }
}

// ---------------------------------------------------------------------
//  Jobber
// ---------------------------------------------------------------------
// true = ferdig med jobben
bool runJob(Job &j) {
    switch (j.type) {
        case JobType::Sms:
            return runSms(j);
        case JobType::At: {
            String resp;
            bool ok = atCommand(j.a, &resp, 10000);
            Console.print(resp);
            Console.println(ok ? "OK" : "(ingen OK)");
            return true;
        }
        case JobType::DelSms:
            if (j.a == "ALL") atCommand("AT+CMGD=1,4", nullptr, 15000);
            else atCommand(String("AT+CMGD=") + j.a, nullptr);
            return true;
        case JobType::PowerOff:
            wantOn = false;
            stopModem();
            return true;
        case JobType::PowerOn:
            wantOn = true;
            return true;
    }
    return true;
}

bool popJob(Job &out) {
    std::lock_guard<std::mutex> l(mx);
    if (jobs.empty()) return false;
    out = jobs.front();
    jobs.pop_front();
    return true;
}

void finishJob(Job &j, bool done) {
    std::lock_guard<std::mutex> l(mx);
    if (!done) jobs.push_back(j);              // prøv igjen etter de andre
    uint32_t n = 0;
    for (auto &x : jobs) if (x.type == JobType::Sms) n++;
    st.smsQueued = n;
}

void task(void *) {
    hwInit();
    mqtt.setClient(netClient);
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setBufferSize(1024);
    mqtt.setSocketTimeout(20);                 // mobilnett kan være tregt
    mqtt.setKeepAlive(120);

    for (;;) {
        // Av/på-jobber gjelder også når modemet er av
        if (!ready) {
            Job j;
            if (popJob(j)) {
                if (j.type == JobType::PowerOn || j.type == JobType::PowerOff) runJob(j);
                else finishJob(j, false);      // venter til modemet er klart
            }
            if (wantOn && !startModem()) {
                vTaskDelay(pdMS_TO_TICKS(30000));   // prøv igjen om litt
            }
            if (!ready) { vTaskDelay(pdMS_TO_TICKS(200)); continue; }
        }

        pollUrc();
        uint32_t now = millis();
        if (checkSms || now - lastSmsCheck >= SMS_CHECK_INTERVAL_MS) checkInbox();
        if (lastStatus == 0 || now - lastStatus >= STATUS_REFRESH_MS) {
            refreshStatus();
            lastStatus = millis();
        }

        Job j;
        if (popJob(j)) {
            finishJob(j, runJob(j));
        } else if ((int32_t)(millis() - pubRetryAt) >= 0) {
            runPub();
        }
        if (mqtt.connected()) mqtt.loop();
        {
            std::lock_guard<std::mutex> l(mx);
            st.mqtt = mqtt.connected();
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

} // namespace

// ---------------------------------------------------------------------
//  Offentlige funksjoner (kalles fra loop(), aldri blokkerende)
// ---------------------------------------------------------------------
const char *Modem::stateName(State s) {
    switch (s) {
        case State::Off:      return "OFF";
        case State::Starting: return "STARTING";
        case State::NoSim:    return "NOSIM";
        case State::Ready:    return "READY";
        case State::Error:    return "ERROR";
    }
    return "?";
}

void Modem::begin() {
    // Egen oppgave med god stakk (TinyGSM og String), på kjerne 0 sammen med WiFi-
    // stakken (som ikke brukes her), så loop() på kjerne 1 alltid svarer bussen.
    xTaskCreatePinnedToCore(task, "modem", 8192, nullptr, 1, nullptr, 0);
}

Modem::Status Modem::status() {
    std::lock_guard<std::mutex> l(mx);
    return st;
}

uint32_t Modem::queueSms(const String &number, const String &text) {
    std::lock_guard<std::mutex> l(mx);
    if (st.smsQueued >= SMS_QUEUE_MAX) return 0;
    Job j;
    j.type = JobType::Sms;
    j.id = ++st.smsLastId;
    j.a = number.length() ? normalizeNumber(number) : String("");
    j.b = text;
    jobs.push_back(j);
    st.smsQueued++;
    return j.id;
}

uint32_t Modem::queuePub(const String &topic, const String &payload) {
    std::lock_guard<std::mutex> l(mx);
    if (pubs.size() >= PUB_QUEUE_MAX) return 0;
    Pub p{++st.pubLastId, topic, payload};
    pubs.push_back(p);
    st.pubQueued = pubs.size();
    return p.id;
}

bool Modem::queueAt(const String &cmd) {
    std::lock_guard<std::mutex> l(mx);
    if (jobs.size() >= SMS_QUEUE_MAX + 4) return false;
    Job j;
    j.type = JobType::At;
    j.a = cmd;
    jobs.push_back(j);
    return true;
}

void Modem::setPower(bool on) {
    std::lock_guard<std::mutex> l(mx);
    Job j;
    j.type = on ? JobType::PowerOn : JobType::PowerOff;
    jobs.push_front(j);                        // før alt annet
}

size_t Modem::smsCount() {
    std::lock_guard<std::mutex> l(mx);
    return inbox.size();
}

bool Modem::smsGet(size_t i, Sms &out) {
    std::lock_guard<std::mutex> l(mx);
    if (i >= inbox.size()) return false;
    out = inbox[i];
    return true;
}

bool Modem::smsDelete(int index) {
    std::lock_guard<std::mutex> l(mx);
    bool found = index < 0;
    if (index < 0) {
        inbox.clear();
    } else {
        for (size_t i = 0; i < inbox.size(); i++) {
            if (inbox[i].index == index) { inbox.erase(inbox.begin() + i); found = true; break; }
        }
    }
    if (!found) return false;
    st.smsIn = inbox.size();
    Job j;
    j.type = JobType::DelSms;
    j.a = index < 0 ? String("ALL") : String(index);
    jobs.push_back(j);
    return true;
}
