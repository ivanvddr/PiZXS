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
 *
 * ZXJoystick.h
 * Joystick fisico (5 vie + fire, contatti verso GND) letto con FunduinoJoystick,
 * collegato all'interfaccia scelta con il pulsante di switch (JoystickRouter):
 *   KEMPSTON   -> porta 0x1F (bit0=RIGHT 1=LEFT 2=DOWN 3=UP 4=FIRE, bit=1 attivo)
 *   SINCLAIR 1 -> tasti 6-0, SINCLAIR 2 -> tasti 1-5, CURSOR -> tasti 5-8 e 0
 */

#ifndef ZX_JOYSTICK_H
#define ZX_JOYSTICK_H

#include <Arduino.h>
#include "ZXConfig.h"
#include "joystick_config.h"
#include "FunduinoJoystick.h"

class ZXJoystick {
public:
    void begin();   // da chiamare da core0 (setup())
    void poll();    // nel loop di core0, una volta per frame: aggiorna Kempston o i tasti dell'interfaccia

    // Stato grezzo per menu e browser (formato FunduinoJoystick, bit=0 premuto):
    // bit0=UP 1=DOWN 2=LEFT 3=RIGHT 4=FIRE
    inline uint8_t joystickReadHardware() { return joy.read(); }

private:
    FunduinoJoystick joy{JOYSTICK_PORT_1};
    uint8_t lastState = 0xFF;
    uint8_t lastMode  = 0xFF;
};

extern ZXJoystick zxJoystick;

#endif // ZX_JOYSTICK_H
