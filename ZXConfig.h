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
 * ZXConfig.h
 * Mappatura pin per ZX Spectrum 48K emulator su Raspberry Pi Pico (RP2040)
 *
 */

#ifndef ZX_CONFIG_H
#define ZX_CONFIG_H

#include "hot.h"

// ---- Uscita audio: scegline una (come Pi64 / PiMSX) ----------------------
#define AUDIO_OUT_I2S            1      // DAC/amplificatore I2S (MAX98357A), scheda del Pi64
#define AUDIO_OUT_PWM            2      // PWM + filtro RC -> PAM8403 (hardware originale PiZXS)
#ifndef AUDIO_OUTPUT
#define AUDIO_OUTPUT             AUDIO_OUT_I2S     // <-- cambia qui
#endif
#if AUDIO_OUTPUT != AUDIO_OUT_I2S && AUDIO_OUTPUT != AUDIO_OUT_PWM
#error "AUDIO_OUTPUT deve essere AUDIO_OUT_I2S o AUDIO_OUT_PWM"
#endif

// ---- Audio I2S (MAX98357A): stessi pin del Pi64 ----------------------------
#define I2S_BCLK_PIN             26     // BCLK  -> MAX98357A BCLK
                                        // LRCLK = BCLK+1 = GP27 (imposto dalla libreria) -> MAX98357A LRC
#define I2S_DIN_PIN              28     // DATA  -> MAX98357A DIN
#define I2S_GAIN_Q8              90     // 256 = guadagno 1.0 (il MAX98357A e' rumoroso: parti basso)

// ---- Audio PWM (PAM8403) ---------------------------------------------------
#define PIN_AUDIO_PWM            15     // stesso pin e stesso filtro RC della versione precedente
#define PWM_AUDIO_BITS           11     // risoluzione; portante = clock Pico / 2^bit (~123 kHz a 252 MHz)
#define PWM_GAIN_Q8              448    // onda quadra ~78% dell'escursione precedente (56..200 su 256), senza clipping

// Volume regolabile dal menu principale (VOLUME, joystick sinistra/destra): livelli 0..STEPS, 0 = muto.
// Al livello AUDIO_VOLUME_DEFAULT il guadagno e' quello nominale (I2S_GAIN_Q8 / PWM_GAIN_Q8).
#define AUDIO_VOLUME_STEPS       10
#define AUDIO_VOLUME_DEFAULT     7

// ---- Pin che cambiano con l'uscita audio -----------------------------------
// I2S = scheda del Pi64: MAX98357A su GP26/27/28, PS/2 CLK 15 / DATA 14, reset GP1.
// PWM = hardware originale di PiZXS: PS/2 DATA 27 / CLK 28, reset 26.
#if AUDIO_OUTPUT == AUDIO_OUT_I2S
#define PIN_PS2_CLOCK            15
#define PIN_PS2_DATA             14
#define PIN_RESET_BUTTON         1
#define AUDIO_GAIN_Q8            I2S_GAIN_Q8
#define AUDIO_OUT_NAME           "I2S"
#else
#define PIN_PS2_DATA             27
#define PIN_PS2_CLOCK            28
#define PIN_RESET_BUTTON         26
#define AUDIO_GAIN_Q8            PWM_GAIN_Q8
#define AUDIO_OUT_NAME           "PWM"
#endif

// ---- Joystick: pin (come Pi64) e pulsante di switch interfaccia in joystick_config.h ----

// ---- Parametri emulazione ---------------------------------------------------
#define Z80_CLOCK_HZ        3500000UL     // Z80 a 3.5MHz (Spectrum 48K)
#define TSTATES_PER_FRAME   69888         // 50Hz PAL, 48K timing (312 righe x 224 T)
#define FRAME_HZ            50
#define ULA_INT_TSTATES     32            // durata del segnale /INT della ULA a inizio frame

// ---- Audio: tempo reale dettato dall'audio (come Pi64 / PiMSX) -------------
// Il beeper produce campioni in proporzione ai T-state EMULATI; il DMA audio (clock dal
// quarzo) li consuma a velocita' reale e l'emulazione aspetta quando e' in anticipo.
#define AUDIO_SAMPLE_RATE   44100         // Hz (anche 22050 / 31250: le soglie si adattano)

// Tutte le soglie audio sono in millisecondi e si convertono in frame in base ad AUDIO_SAMPLE_RATE
#define MS_TO_FRAMES(ms)         ((uint32_t)(ms) * (uint32_t)AUDIO_SAMPLE_RATE / 1000u)
#define AUDIO_WORDS_PER_BUFFER   32
#define AUDIO_NUM_BUFFERS        ((MS_TO_FRAMES(46) + AUDIO_WORDS_PER_BUFFER - 1) / AUDIO_WORDS_PER_BUFFER)  // ring ~46 ms
#define AUDIO_RING_FRAMES        (AUDIO_NUM_BUFFERS * AUDIO_WORDS_PER_BUFFER)

#define AUDIO_TARGET_FRAMES      MS_TO_FRAMES(20)   // sopra questo livello l'emulatore "dorme"
#define AUDIO_LOW_FRAMES         MS_TO_FRAMES(10)   // il guardrail riporta il ring fin qui
#define AUDIO_CRIT_FRAMES        MS_TO_FRAMES(4)    // sotto = guardrail audio-first
#define AUDIO_PACE_TSTATES       (8 * 224)          // controllo del pacing ogni 8 righe (~0.5 ms)

// Ampiezza di un fronte del beeper prima del guadagno (il passa-alto la rende +/- meta')
#define BEEPER_AMPLITUDE         16384

#define PROFILE_STATS            1      // statistiche audio sul seriale ogni 250 frame (~5 s)

// Valvola di sicurezza per il timing reale: se 0, il display viene
// aggiornato ad ogni frame Spectrum (50Hz). Se >0, l'aggiornamento video
// (decode + push DMA) viene fatto solo ogni (ZX_FRAMESKIP+1) frame; la CPU e
// l'audio continuano comunque a essere eseguiti/generati OGNI frame, quindi
// velocità di emulazione e intonazione del beeper non vengono toccate: si
// perde solo fluidità video, recuperando tempo macchina se il push al
// display dovesse risultare il collo di botiglia rispetto ai 20ms disponibili.
#define ZX_FRAMESKIP        0

// Overclock consigliato (vedi PiMSX): necessario per stare in tempo reale
#define PICO_CLOCK_KHZ   252000UL

#endif // ZX_CONFIG_H
