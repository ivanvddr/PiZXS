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
 * AudioOut - beeper dello Spectrum con tempo reale dettato dall'audio 
 *
 *   - Il beeper e' integrato sul tempo EMULATO: ogni campione vale la frazione del suo
 *     intervallo in cui l'uscita ULA (bit 4 della porta FE) era alta. Conti interi in
 *     unita' di 1/(Z80_CLOCK_HZ * AUDIO_SAMPLE_RATE) s: nessuna deriva, e i fronti piu'
 *     brevi di un campione (toni acuti, "pseudo-polifonia") restano proporzionali invece
 *     di sparire o fare aliasing.
 *   - Il DMA audio (I2S o PWM, clock dal quarzo) consuma i campioni a velocita' reale:
 *     quando il ring e' sopra AUDIO_TARGET_FRAMES l'emulazione aspetta. E' questo che
 *     dà il tempo reale allo Spectrum, non piu' micros().
 *   - Guardrail: se il ring scende sotto AUDIO_CRIT_FRAMES (emulazione in ritardo) si
 *     aggiungono campioni con il livello attuale del beeper: niente click, l'emulazione
 *     rallenta invece di recuperare a raffica.
 *   - Riserva: se l'uscita audio non parte, il pacing usa il timer a 1 MHz del Pico.
 */
#pragma once
#include <Arduino.h>
#include "ZXConfig.h"
#if AUDIO_OUTPUT == AUDIO_OUT_PWM
#include "PwmOut.h"
#else
#include <I2S.h>
#endif

struct AudioStats {
  uint32_t fillerSamples = 0;   // campioni generati senza avanzare il tempo emulato (guardrail)
  uint32_t guardTrips    = 0;   // quante volte e' scattato il guardrail
  uint32_t dropped       = 0;   // campioni scartati (ring pieno: non dovrebbe succedere)
  uint32_t waitUs        = 0;   // tempo passato ad aspettare il DMA audio (= margine di CPU)
};

class AudioOut {
public:
  // Una sola volta, sul core che esegue l'emulazione (l'IRQ DMA dell'audio gira su quel core).
  bool begin();
  bool running() const { return _running; }

  // Frame in coda: ring del DMA + campioni preparati ma non ancora scritti.
  HOT uint32_t fillFrames();

  // Tempo emulato fino al T-state assoluto tAbs (cpu.totalCycles) -> campioni del beeper.
  HOT void advanceTo(uint32_t tAbs);

  // Fronte del beeper all'istante tAbs: chiude l'audio fino a li' con il livello precedente.
  HOT void beeperEdge(uint32_t tAbs, uint8_t level);

  // Punto di sincronizzazione: scrive i campioni preparati, applica il guardrail e
  // aspetta finche' l'emulazione e' in anticipo sul DMA audio.
  HOT void pace();

  AudioStats stats;

private:
  static const uint32_t STAGE_FRAMES = 32;

  HOT void pushSample(int32_t x);
  HOT void pushConstant(uint32_t n);
  HOT void flush();
  HOT uint32_t hwFill();
  HOT void paceByTimer();

#if AUDIO_OUTPUT == AUDIO_OUT_PWM
  PwmOut _out;
#else
  I2S _out{OUTPUT};
#endif
  bool _running = false;

  // Integratore del beeper (unita' = T-state * AUDIO_SAMPLE_RATE; un campione = Z80_CLOCK_HZ unita')
  bool _synced = false;
  uint32_t _posT = 0;                   // T-state assoluto fin dove l'audio e' stato prodotto
  uint32_t _phase = 0;                  // unita' gia' trascorse nel campione corrente
  uint32_t _highAcc = 0;                // di cui con il beeper alto
  uint8_t _level = 0;                   // livello attuale del beeper (0/1)

  int16_t _stage[2 * STAGE_FRAMES];     // frame stereo in attesa di scrittura
  uint32_t _staged = 0;
  int32_t _dcPrev = 0;                  // filtro passa-alto (toglie la componente continua)
  int32_t _dcAccQ8 = 0;

  // Pacing di riserva (solo senza audio): T-state emulati dall'ultimo riallineamento
  bool _timerStarted = false;
  uint64_t _timerT0 = 0;
  uint64_t _timerCycles = 0;
};

extern AudioOut audioOut;
