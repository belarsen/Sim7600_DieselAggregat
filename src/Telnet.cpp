#include "Telnet.h"
#include "Console.h"
#include "Settings.h"
#include <WiFi.h>
#include <Preferences.h>

// Samme oppbygning som Telnet.cpp i aggregat-logg (fra sim7600-cli), uten
// SMS-vinduet. Her eier modulen også WiFi, siden SIM-noden ellers ikke bruker det.

namespace {
  enum Session : uint8_t { S_NONE, S_USER, S_PASS, S_AUTH };

  Preferences prefs;
  bool     s_on = false;               // "ENABLE TELNET" (lagret i flash)
  bool     s_wifiStarted = false;
  uint32_t s_lastWifiTry = 0;
  bool     s_serverUp = false;
  uint32_t s_lockedUntil = 0;          // etter for mange feil innlogginger
  constexpr uint32_t WIFI_RETRY_MS = 30000;

  WiFiServer server(TELNET_PORT);
  WiFiClient client;
  Session  session = S_NONE;
  String   lineBuf;
  String   userName;
  uint8_t  failsThisConn = 0;
  uint8_t  failsTotal = 0;
  uint32_t lastActivityMs = 0;
  uint32_t ignoreUntil = 0;            // kort pause etter feil passord (gjør gjetting tregt)
  bool     askAgain = false;
  uint8_t  iacState = 0;

  const uint8_t IAC = 255, WILL = 251, WONT = 252, SB = 250, SE = 240, OPT_ECHO = 1;

  bool timeReached(uint32_t deadline) { return (int32_t)(millis() - deadline) >= 0; }

  void sendEcho(bool serverEchoes) {
    uint8_t cmd[3] = {IAC, (uint8_t)(serverEchoes ? WILL : WONT), OPT_ECHO};
    client.write(cmd, 3);
  }

  void endSession(const char *reason) {
    if (session == S_AUTH) {
      Console.flushTelnet();
      Console.attachTelnet(nullptr);
      Console.printf("\n[TELNET] %s logget ut (%s)\n", userName.c_str(), reason);
    }
    if (client.connected()) {
      client.printf("\r\nFrakoblet: %s\r\n", reason);
      client.stop();
    }
    session = S_NONE;
    lineBuf = "";
  }

  void startSession() {
    session = S_USER;
    failsThisConn = 0;
    lineBuf = "";
    iacState = 0;
    askAgain = false;
    lastActivityMs = millis();
    Console.printf("\n[TELNET] Tilkobling fra %s\n", client.remoteIP().toString().c_str());
    client.print("\r\nSIM-node for kjoreloggen (fw " FW_VERSION ")\r\n\r\nBrukernavn: ");
  }

  void loginLine(const String &line) {
    if (session == S_USER) {
      userName = line;
      sendEcho(true);                    // klienten slutter å vise det som tastes
      client.print("Passord: ");
      session = S_PASS;
      return;
    }
    sendEcho(false);
    client.print("\r\n");
    if (userName == TELNET_USER && line == TELNET_PASS) {
      session = S_AUTH;
      failsThisConn = 0;
      failsTotal = 0;
      Console.printf("[TELNET] %s logget inn fra %s\n", userName.c_str(), client.remoteIP().toString().c_str());
      Console.attachTelnet(&client);
      client.print("Velkommen. Skriv HELP for kommandoer, EXIT for aa logge ut.\r\n"
                   "Utskrift vises baade her og paa USB.\r\n");
      return;
    }
    failsThisConn++;
    failsTotal++;
    Console.printf("[TELNET] Feil innlogging (%s) fra %s, %u totalt\n", userName.c_str(),
                   client.remoteIP().toString().c_str(), failsTotal);
    if (failsTotal >= TELNET_MAX_FAILS_TOTAL) {
      endSession("for mange feil innlogginger");
      s_lockedUntil = millis() + TELNET_LOCKOUT_MIN * 60000UL;
      failsTotal = 0;
      Console.printf("[TELNET] Stengt i %d min etter for mange feil innlogginger\n", TELNET_LOCKOUT_MIN);
      return;
    }
    if (failsThisConn >= 3) {
      endSession("for mange forsok");
      return;
    }
    client.print("Feil brukernavn eller passord.\r\n");
    ignoreUntil = millis() + 2000;
    askAgain = true;
    session = S_USER;
  }

  void handleChar(char c) {
    lastActivityMs = millis();
    if (session == S_AUTH) {
      if (c != 0) Console.pushTelnetInput(c);
      return;
    }
    if (!timeReached(ignoreUntil)) return;
    if (c == '\r' || c == '\n') {
      if (!lineBuf.length()) return;
      String line = lineBuf;
      lineBuf = "";
      loginLine(line);
      return;
    }
    if (c == 0) return;
    if (c == 8 || c == 127) {
      if (lineBuf.length()) lineBuf.remove(lineBuf.length() - 1);
      return;
    }
    if (lineBuf.length() < 40) lineBuf += c;
  }

  // Filtrerer bort telnet-forhandlinger (IAC ...)
  void handleByte(uint8_t b) {
    switch (iacState) {
      case 0: if (b == IAC) iacState = 1; else handleChar((char)b); break;
      case 1:
        if (b >= WILL && b <= 254) iacState = 2;
        else if (b == SB) iacState = 3;
        else iacState = 0;
        break;
      case 2: iacState = 0; break;
      case 3: if (b == IAC) iacState = 4; break;
      case 4: iacState = (b == SE) ? 0 : 3; break;
    }
  }

  bool passwordOk() {
    return strlen(TELNET_PASS) && strcmp(TELNET_PASS, "endre-meg") != 0 && strlen(WIFI_SSID);
  }

  void startWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(WIFI_HOSTNAME);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    s_wifiStarted = true;
    s_lastWifiTry = millis();
    Console.printf("[WIFI] Kobler til \"%s\"\n", WIFI_SSID);
  }

  void stopAll(const char *reason) {
    if (session != S_NONE) endSession(reason);
    if (s_serverUp) {
      server.end();
      s_serverUp = false;
    }
    if (s_wifiStarted) {
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      s_wifiStarted = false;
    }
  }
}

void Telnet::begin() {
  prefs.begin("telnet", false);
  s_on = prefs.getBool("on", false);
  if (s_on) {
    Console.println("[TELNET] Fast paa (DISABLE TELNET for aa slaa av)");
    if (passwordOk()) startWifi();
    else Console.println("[TELNET] Mangler WIFI_SSID eller TELNET_PASS i include/config.h");
  }
}

String Telnet::enable() {
  if (!passwordOk()) return "ERR TELNET SET WIFI_SSID AND TELNET_PASS IN CONFIG.H";
  s_on = true;
  prefs.putBool("on", true);
  if (!s_wifiStarted) startWifi();
  return "OK TELNET=ON (lagret, ogsaa etter omstart)";
}

String Telnet::disable() {
  s_on = false;
  prefs.putBool("on", false);
  stopAll("slaatt av");
  return "OK TELNET=OFF";
}

String Telnet::status() {
  String r = "OK TELNET=";
  r += s_on ? "ON" : "OFF";
  r += " WIFI=";
  r += WiFi.status() == WL_CONNECTED ? "1" : "0";
  if (WiFi.status() == WL_CONNECTED) {
    r += " IP=" + WiFi.localIP().toString() + " RSSI=" + String(WiFi.RSSI());
  }
  r += " PORT=" + String(TELNET_PORT);
  if (session == S_AUTH) r += " USER=" + userName;
  if (s_lockedUntil && !timeReached(s_lockedUntil)) r += " LOCKED";
  return r;
}

bool Telnet::logout() {
  if (session != S_AUTH) return false;
  endSession("logget ut");
  return true;
}

void Telnet::loop() {
  if (!s_on) return;

  if (WiFi.status() != WL_CONNECTED) {
    if (s_serverUp) {
      if (session != S_NONE) endSession("WiFi borte");
      server.end();
      s_serverUp = false;
    }
    if (s_wifiStarted && millis() - s_lastWifiTry > WIFI_RETRY_MS) {
      s_lastWifiTry = millis();
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
    }
    return;
  }
  if (!s_serverUp) {
    server.begin();
    server.setNoDelay(true);
    s_serverUp = true;
    Console.printf("[TELNET] Klar: telnet %s %d\n", WiFi.localIP().toString().c_str(), TELNET_PORT);
  }

  if (server.hasClient()) {
    WiFiClient incoming = server.available();
    String ip = incoming.remoteIP().toString();
    if (session != S_NONE && client.connected()) {
      incoming.print("Opptatt - en annen bruker er logget inn.\r\n");
      incoming.stop();
    } else if (s_lockedUntil && !timeReached(s_lockedUntil)) {
      incoming.print("Stengt etter for mange feil innlogginger. Prov igjen senere.\r\n");
      incoming.stop();
    } else if (strlen(TELNET_ALLOWED_IP) && ip != TELNET_ALLOWED_IP) {
      incoming.stop();
      Console.printf("[TELNET] Avviste %s (ikke tillatt IP)\n", ip.c_str());
    } else {
      client = incoming;
      client.setNoDelay(true);
      startSession();
    }
  }

  if (session == S_NONE) return;
  if (!client.connected()) {
    endSession("forbindelsen ble brutt");
    return;
  }
  while (client.available()) handleByte((uint8_t)client.read());
  if (session == S_NONE) return;
  if (askAgain && timeReached(ignoreUntil)) {
    askAgain = false;
    client.print("Brukernavn: ");
  }
  if (timeReached(lastActivityMs + TELNET_IDLE_MIN * 60000UL)) {
    endSession("inaktiv for lenge");
    return;
  }
  Console.flushTelnet();
}
