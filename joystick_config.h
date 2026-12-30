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
// Joystick: un solo joystick fisico + pulsante di switch.
#ifndef JOYSTICK_CONFIG_H
#define JOYSTICK_CONFIG_H

// ---- Joystick fisico (5 vie + fire, contatti verso GND, pull-up interni) ----
#define JOY1_UP_PIN      2   // GP2
#define JOY1_DOWN_PIN    3   // GP3
#define JOY1_LEFT_PIN    4   // GP4
#define JOY1_RIGHT_PIN   5   // GP5
#define JOY1_FIRE_PIN    6   // GP6

// ---- Pulsante di switch (verso GND) ----
// Sullo Spectrum la "porta" e' l'interfaccia joystick emulata; ogni pressione passa alla successiva:
//   KEMPSTON  -> porta 0x1F
//   SINCLAIR 1 (Interface 2, tasti 6-0): 6 sinistra, 7 destra, 8 giu', 9 su, 0 fuoco
//   SINCLAIR 2 (Interface 2, tasti 1-5): 1 sinistra, 2 destra, 3 giu', 4 su, 5 fuoco
//   CURSOR (Protek/AGF):                 5 sinistra, 6 giu', 7 su, 8 destra, 0 fuoco
#define JOY_PORT_SWITCH_PIN          22     // GP22
#define JOY_PORT_SWITCH_DEBOUNCE_MS  300
#define JOY_MSG_DURATION_MS          3000

enum ZXJoyMode : uint8_t {
    ZXJOY_KEMPSTON = 0,
    ZXJOY_SINCLAIR1,
    ZXJOY_SINCLAIR2,
    ZXJOY_CURSOR,
    ZXJOY_MODE_COUNT
};

#define JOY_PORT_DEFAULT             ZXJOY_KEMPSTON   // la maggior parte dei giochi supporta Kempston

// 1 = caricando un .z80 l'interfaccia viene presa dall'header (byte 29, bit 6-7) quando e' esplicita:
//     01 Kempston, 10 Sinclair 2 "left" = tasti 1-5, 11 Sinclair 2 "right" = tasti 6-0
//     (corrispondenza verificata su libspectrum). 00 (Cursor) e' ignorato: e' anche il valore di
//     default dei .z80 v1. Il pulsante di switch resta sempre disponibile.
// 0 = si resta sull'interfaccia scelta col pulsante.
#ifndef ZX_JOY_FROM_SNAPSHOT
#define ZX_JOY_FROM_SNAPSHOT         1
#endif

#endif
