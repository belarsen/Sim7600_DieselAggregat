#include "Console.h"
#include "Quota.h"
#include "Settings.h"
#include <Arduino.h>
#include <Preferences.h>
#include <mutex>

namespace {
Preferences prefs;
std::mutex  mx;
int32_t     smsLeft = -1;
bool        warned = false;     // påminnelsen er sendt for denne påfyllingen
bool        reminderDue = false;
}

void Quota::begin() {
    std::lock_guard<std::mutex> l(mx);
    prefs.begin("quota", false);
    smsLeft = prefs.getInt("sms", -1);
    warned = prefs.getBool("warned", false);
}

int32_t Quota::get() {
    std::lock_guard<std::mutex> l(mx);
    return smsLeft;
}

void Quota::set(int32_t count) {
    std::lock_guard<std::mutex> l(mx);
    smsLeft = count < 0 ? -1 : count;
    warned = false;
    reminderDue = false;
    prefs.putInt("sms", smsLeft);
    prefs.putBool("warned", false);
}

void Quota::onSent() {
    std::lock_guard<std::mutex> l(mx);
    if (smsLeft < 0) return;                 // ikke satt opp
    if (smsLeft > 0) smsLeft--;
    prefs.putInt("sms", smsLeft);
    if (smsLeft == 0) {
        Console.println("[SMS] ADVARSEL: SMS-beholdningen er brukt opp! Fyll paa kontantkortet.");
    } else if (smsLeft <= SMS_LOW_WARNING) {
        Console.printf("[SMS] ADVARSEL: bare %ld SMS igjen paa kontantkortet.\n", (long)smsLeft);
    }
    if (smsLeft <= SMS_LOW_WARNING && !warned) {
        warned = true;
        prefs.putBool("warned", true);
        reminderDue = SMS_LOW_REMINDER;
    }
}

bool Quota::takeReminder() {
    std::lock_guard<std::mutex> l(mx);
    bool r = reminderDue;
    reminderDue = false;
    return r;
}
