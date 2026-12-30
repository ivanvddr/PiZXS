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

#include "ZXJoystick.h"
#include "JoystickRouter.h"
#include "Spectrum.h"

ZXJoystick zxJoystick;

// Tasto della matrice Spectrum: riga (A8..A15) e bit (0..4)
struct ZXKey {
    uint8_t row;
    uint8_t bit;
};

// Per ogni interfaccia a tasti: sinistra, destra, giu', su, fuoco
static const ZXKey JOY_KEYS[ZXJOY_MODE_COUNT][5] = {
    /* KEMPSTON   (non usa tasti) */ {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}},
    /* SINCLAIR 1: 6 7 8 9 0      */ {{4, 4}, {4, 3}, {4, 2}, {4, 1}, {4, 0}},
    /* SINCLAIR 2: 1 2 3 4 5      */ {{3, 0}, {3, 1}, {3, 2}, {3, 3}, {3, 4}},
    /* CURSOR:     5 8 6 7 0      */ {{3, 4}, {4, 2}, {4, 4}, {4, 3}, {4, 0}},
};

void ZXJoystick::begin() {
    joy.begin(JOY1_UP_PIN, JOY1_DOWN_PIN, JOY1_LEFT_PIN, JOY1_RIGHT_PIN, JOY1_FIRE_PIN);
}

void ZXJoystick::poll() {
    const uint8_t state = joy.readDebounced();     // bit=0 premuto (come Pi64)
    const uint8_t mode  = g_joyPort;
    if (state == lastState && mode == lastMode) {
        return;
    }
    lastState = state;
    lastMode  = mode;

    const bool up    = !(state & 0x01);
    const bool down  = !(state & 0x02);
    const bool left  = !(state & 0x04);
    const bool right = !(state & 0x08);
    const bool fire  = !(state & 0x10);

    uint8_t rows[8];
    for (int i = 0; i < 8; i++) {
        rows[i] = 0xFF;
    }

    if (mode == ZXJOY_KEMPSTON) {
        uint8_t mask = 0;
        if (right) mask |= 0x01;
        if (left)  mask |= 0x02;
        if (down)  mask |= 0x04;
        if (up)    mask |= 0x08;
        if (fire)  mask |= 0x10;
        spectrum.setKempston(mask);
    } else {
        // Kempston a riposo (0): i giochi che lo leggono comunque non vedono direzioni fantasma
        spectrum.setKempston(0);
        const bool pressed[5] = {left, right, down, up, fire};
        for (int i = 0; i < 5; i++) {
            if (pressed[i]) {
                const ZXKey& key = JOY_KEYS[mode][i];
                rows[key.row] &= (uint8_t)~(1u << key.bit);
            }
        }
    }
    spectrum.setJoystickKeys(rows);
}
