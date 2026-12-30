/*
 * Questo file fa parte del progetto PiZXS.
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * Questo file è opera originale dell'autore e viene rilasciato
 * sotto licenza GNU General Public License v3.0.
 * Puoi ridistribuirlo e/o modificarlo secondo i termini della GPLv3.
 *
 * Questo programma è distribuito nella speranza che sia utile,
 * ma SENZA ALCUNA GARANZIA; senza neppure la garanzia implicita
 * di COMMERCIABILITÀ o IDONEITÀ PER UN PARTICOLARE SCOPO.
 * Vedi la licenza GPLv3 per maggiori dettagli.
 */
#include "JoystickRouter.h"
#include "ZXDisplay.h"

volatile uint8_t g_joyPort = JOY_PORT_DEFAULT;
static volatile bool g_portSwitchRequested = false;
static volatile uint32_t lastSwitchMs = 0;

static void portSwitchISR() {
  const uint32_t now = millis();
  if (now - lastSwitchMs < JOY_PORT_SWITCH_DEBOUNCE_MS) {
    return;
  }
  lastSwitchMs = now;
  g_portSwitchRequested = true;
}

const char* joyPortName(uint8_t mode) {
  switch (mode) {
    case ZXJOY_KEMPSTON:  return "KEMPSTON";
    case ZXJOY_SINCLAIR1: return "SINCLAIR 1 (6-0)";
    case ZXJOY_SINCLAIR2: return "SINCLAIR 2 (1-5)";
    case ZXJOY_CURSOR:    return "CURSOR (5-8,0)";
    default:              return "?";
  }
}

void joyPortBegin() {
  pinMode(JOY_PORT_SWITCH_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(JOY_PORT_SWITCH_PIN), portSwitchISR, FALLING);
  Serial.printf("Joystick: switch interfaccia su GP%d, iniziale %s\n",
                JOY_PORT_SWITCH_PIN, joyPortName(g_joyPort));
}

void joyPortShowMessage() {
  char text[32];
  snprintf(text, sizeof(text), "JOY: %s", joyPortName(g_joyPort));
  zxDisplay.postMessage(text, JOY_MSG_DURATION_MS);
}

void joyPortService() {
  if (!g_portSwitchRequested) {
    return;
  }
  g_portSwitchRequested = false;
  g_joyPort = (uint8_t)((g_joyPort + 1) % ZXJOY_MODE_COUNT);
  Serial.printf("Joystick -> %s\n", joyPortName(g_joyPort));
  joyPortShowMessage();
}
