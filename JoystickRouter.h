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
// Switch di "porta" joystick (come Pi64 / PiMSX): il pulsante su JOY_PORT_SWITCH_PIN fa ruotare
// l'interfaccia emulata (Kempston, Sinclair 1, Sinclair 2, Cursor) e mostra un messaggio a schermo.
#pragma once
#include <Arduino.h>
#include "joystick_config.h"

// Interfaccia joystick attiva (ZXJoyMode)
extern volatile uint8_t g_joyPort;

// Configura il pulsante di switch (INPUT_PULLUP + interrupt sul fronte di discesa)
void joyPortBegin();

// Dal loop di core0, una volta per frame: esegue lo switch richiesto e mostra il messaggio
void joyPortService();

// Mostra l'interfaccia attuale (all'avvio dell'emulazione)
void joyPortShowMessage();

// Nome breve dell'interfaccia, per messaggi e seriale
const char* joyPortName(uint8_t mode);
