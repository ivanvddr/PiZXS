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
#include "AudioOut.h"
#include "AudioVolume.h"
#include "pico/stdlib.h"

AudioOut audioOut;

// Un campione dura Z80_CLOCK_HZ unita'; un T-state vale AUDIO_SAMPLE_RATE unita'.
static const uint32_t SAMPLE_UNITS = Z80_CLOCK_HZ;
// Conversione "unita' alte nel campione" -> ampiezza, senza divisioni a 64 bit:
// ampiezza = ((acc >> 6) * LEVEL_SCALE) >> 16   (acc >> 6 <= 54687, prodotto < 2^31)
static const uint32_t LEVEL_SCALE =
    (uint32_t)(((uint64_t)BEEPER_AMPLITUDE * 64u * 65536u) / Z80_CLOCK_HZ);
// Oltre questo salto di tempo emulato (es. caricamento, reset) non si produce una raffica di audio
static const uint32_t MAX_GAP_TSTATES = Z80_CLOCK_HZ / 10;
// Pezzi di tempo emulato convertiti in una volta: CHUNK * AUDIO_SAMPLE_RATE < 2^32
static const uint32_t CHUNK_TSTATES = 65536;

bool AudioOut::begin() {
  if (_running) {
    return true;
  }
#if AUDIO_OUTPUT == AUDIO_OUT_I2S
  _out.setBCLK(I2S_BCLK_PIN);          // LRCLK = BCLK+1
  _out.setDATA(I2S_DIN_PIN);
  _out.setBitsPerSample(16);
#endif
  _out.setBuffers(AUDIO_NUM_BUFFERS, AUDIO_WORDS_PER_BUFFER);
  if (!_out.begin(AUDIO_SAMPLE_RATE)) {
    Serial.println(AUDIO_OUT_NAME " begin FAILED");
    return false;
  }
  _synced = false;
  _phase = 0;
  _highAcc = 0;
  _staged = 0;
  _dcPrev = 0;
  _dcAccQ8 = 0;
  _running = true;
  Serial.printf(AUDIO_OUT_NAME " ok: %d Hz, ring %d frames (%d ms), target %d ms\n",
                AUDIO_SAMPLE_RATE, (int)AUDIO_RING_FRAMES,
                (int)(AUDIO_RING_FRAMES * 1000u / AUDIO_SAMPLE_RATE),
                (int)(AUDIO_TARGET_FRAMES * 1000u / AUDIO_SAMPLE_RATE));
  return true;
}

HOT uint32_t AudioOut::hwFill() {
  // availableForWrite() = byte liberi (stereo 16/16 => 4 byte per frame)
  int freeFrames = _out.availableForWrite() >> 2;
  int fill = (int)AUDIO_RING_FRAMES - freeFrames;
  return fill < 0 ? 0 : (uint32_t)fill;
}

HOT uint32_t AudioOut::fillFrames() {
  return hwFill() + _staged;
}

HOT void AudioOut::flush() {
  if (!_staged) {
    return;
  }
  const uint32_t freeFrames = (uint32_t)(_out.availableForWrite() >> 2);
  uint32_t n = _staged;
  if (n > freeFrames) {                 // ring pieno: non bloccare mai
    stats.dropped += n - freeFrames;
    n = freeFrames;
  }
  if (n) {
    _out.write((const uint8_t*)_stage, n * 4);
  }
  _staged = 0;
}

// un campione unipolare (0..BEEPER_AMPLITUDE) -> passa-alto -> guadagno -> stereo int16
HOT void AudioOut::pushSample(int32_t x) {
  const int32_t d = x - _dcPrev;
  _dcPrev = x;
  _dcAccQ8 += (d << 8) - (_dcAccQ8 >> 8);              // y = x - x1 + (1 - 1/256) * y1
  const int32_t gain = g_audioGainQ8;                   // volume scelto nel menu
  int32_t s = ((_dcAccQ8 >> 8) * gain) >> 8;
  if (s > 32767) {
    s = 32767;
  } else if (s < -32768) {
    s = -32768;
  }
  _stage[2 * _staged] = (int16_t)s;
  _stage[2 * _staged + 1] = (int16_t)s;
  if (++_staged >= STAGE_FRAMES) {
    flush();
  }
}

// n campioni interi con il livello attuale del beeper
HOT void AudioOut::pushConstant(uint32_t n) {
  const int32_t x = _level ? BEEPER_AMPLITUDE : 0;
  while (n--) {
    pushSample(x);
  }
}

HOT void AudioOut::advanceTo(uint32_t tAbs) {
  if (!_synced) {
    _synced = true;
    _posT = tAbs;
    return;
  }
  uint32_t d = tAbs - _posT;
  if ((int32_t)d <= 0) {
    if ((int32_t)d < 0) {
      _posT = tAbs;                     // cpu.reset() azzera totalCycles: riallinea
    }
    return;
  }
  _posT = tAbs;
  if (d > MAX_GAP_TSTATES) {            // salto anomalo: niente raffica di campioni
    return;
  }
  if (!_running) {
    _timerCycles += d;                  // senza audio: conta solo il tempo emulato
    return;
  }

  while (d) {
    const uint32_t chunk = d > CHUNK_TSTATES ? CHUNK_TSTATES : d;
    d -= chunk;
    uint32_t units = chunk * (uint32_t)AUDIO_SAMPLE_RATE;
    while (units) {
      const uint32_t room = SAMPLE_UNITS - _phase;
      if (units < room) {               // il campione corrente non e' ancora finito
        _phase += units;
        if (_level) {
          _highAcc += units;
        }
        break;
      }
      // chiude il campione corrente: media del livello sul suo intervallo
      if (_level) {
        _highAcc += room;
      }
      int32_t x;
      if (_highAcc >= SAMPLE_UNITS) {
        x = BEEPER_AMPLITUDE;
      } else if (_highAcc == 0) {
        x = 0;
      } else {
        x = (int32_t)(((_highAcc >> 6) * LEVEL_SCALE) >> 16);
      }
      pushSample(x);
      units -= room;
      _phase = 0;
      _highAcc = 0;
      // campioni interi tutti allo stesso livello
      const uint32_t whole = units / SAMPLE_UNITS;
      if (whole) {
        pushConstant(whole);
        units -= whole * SAMPLE_UNITS;
      }
    }
  }
}

HOT void AudioOut::beeperEdge(uint32_t tAbs, uint8_t level) {
  advanceTo(tAbs);
  _level = level ? 1 : 0;
}

// Pacing di riserva senza audio: il tempo emulato non deve superare quello reale.
HOT void AudioOut::paceByTimer() {
  const uint64_t now = time_us_64();
  if (!_timerStarted) {
    _timerStarted = true;
    _timerT0 = now;
    _timerCycles = 0;
    return;
  }
  const uint64_t due = _timerT0 + _timerCycles * 1000000ULL / Z80_CLOCK_HZ;
  if (now < due) {
    // in anticipo: aspetta l'istante reale che corrisponde ai T-state emulati
    stats.waitUs += (uint32_t)(due - now);
    sleep_until(from_us_since_boot(due));
  } else if (now - due > 50000) {
    // in ritardo di oltre 50 ms (es. caricamento): riallinea, niente recupero a raffica
    _timerT0 = now;
    _timerCycles = 0;
  }
  // riallinea la base ogni minuto emulato (numeri piccoli, nessuna perdita di precisione)
  if (_timerCycles >= (uint64_t)Z80_CLOCK_HZ * 60u) {
    _timerCycles -= (uint64_t)Z80_CLOCK_HZ * 60u;
    _timerT0 += 60000000ULL;
  }
}

HOT void AudioOut::pace() {
  if (!_running) {
    paceByTimer();
    return;
  }
  flush();

  // GUARDRAIL: ring quasi vuoto -> l'audio ha la precedenza. Il beeper continua con il livello
  // attuale fino a LOW; l'emulazione non recupera a raffica: rallenta, ma il suono resta pulito.
  const uint32_t fill = hwFill();
  if (fill < AUDIO_CRIT_FRAMES) {
    const uint32_t need = AUDIO_LOW_FRAMES - fill;
    pushConstant(need);
    flush();
    stats.fillerSamples += need;
    stats.guardTrips++;
  }

  // PACING: siamo in anticipo sul DMA audio -> aspetta (il tempo reale lo detta il quarzo dell'audio)
  if (hwFill() > AUDIO_TARGET_FRAMES) {
    const uint32_t t0 = time_us_32();
    while (hwFill() > AUDIO_TARGET_FRAMES) {
      sleep_us(50);
    }
    stats.waitUs += time_us_32() - t0;
  }
}
