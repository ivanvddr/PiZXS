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
 * PiZXS.ino
 * Emulatore ZX Spectrum 48K — Raspberry Pi Pico (RP2040), Arduino IDE.
 *
 * ARCHITETTURA:
 *   core0:
 *     1. zxKeyboard.poll() + zxJoystick.poll()   — input fresco prima della CPU
 *     2. zxDisplay.beginFrame()                  — attende buffer libero
 *     3. spectrum.runFrame()                     — Z80 + scanline decode + audio
 *        Dentro runFrame(): ogni 224 T-state viene chiamato
 *        zxDisplay.decodeScanline() esattamente come fa la ULA reale;
 *        ogni 8 righe audioOut.pace() si allinea al DMA audio.
 *        Al termine: zxDisplay.commitFrame() marca il buffer pronto.
 *
 *   core1:
 *     setup1(): TFT_eSPI + DMA
 *     loop1():  zxDisplay.task() — espande 4bpp via LUT, push DMA al display
 *
 * AUDIO E TEMPO REALE (come Pi64 / PiMSX):
 *   - Uscita predefinita I2S -> MAX98357A (BCLK GP26, LRCLK GP27, DIN GP28), stessi pin
 *     del Pi64; in alternativa PWM su GP15 -> filtro RC -> PAM8403 (AUDIO_OUTPUT in ZXConfig.h).
 *     Con I2S la tastiera PS/2 passa a CLK GP15 / DATA GP14 (come Pi64).
 *   - Il beeper e' integrato sul tempo emulato (fronti al T-state esatto) e il DMA audio,
 *     cadenzato dal quarzo, consuma i campioni a velocita' reale: quando l'emulazione e'
 *     in anticipo aspetta. E' l'audio a dettare i 50 Hz, non piu' micros().
 *
 * RENDERING SCANLINE-ACCURATE:
 *   La ULA reale legge la RAM durante T=14336..57343 (192 linee × 224 T-state).
 *   Viene decodificata ogni riga nel momento esatto in cui la "beam" la avrebbe
 *   letta, con la RAM nello stesso stato. Questo elimina:
 *     - cursori spurii nel listing BASIC
 *     - artefatti di tearing durante scroll/ridisegno
 *   L'impatto in performance e' ~0.3ms su 20ms di budget frame (~1.5%).
 *
 * DIPENDENZE:
 *   - TFT_eSPI (Bodmer), User_Setup.h configurato per ILI9341 + DMA (vedi README)
 *   - Core RP2040 di Earle Philhower (LittleFS, multicore, hardware/pwm.h, dma.h)
 *
 * ROM: "rom48.rom" (16384 byte, BIOS + BASIC 48K). Cercata prima su SD in /PiZXS/rom/rom48.rom,
 *      in fallback in LittleFS (/PiZXS/rom/rom48.rom, poi /rom48.rom delle versioni precedenti),
 *      caricabile con il LittleFS Upload Tool dalla cartella /data dello sketch.
 */

#include "ZXConfig.h"
#include "Spectrum.h"
#include "ZXDisplay.h"
#include "AudioOut.h"
#include "AudioVolume.h"
#include "ZXKeyboard.h"
#include "ZXJoystick.h"
#include "JoystickRouter.h"
#include <hardware/clocks.h>
#include "hardware/vreg.h"    // Per vreg_set_voltage
#include "hardware/clocks.h"  // Per clock_configure e clk_peri
#include "ZXLoader.h"
#include "ZXMenu.h"
#include "ZXGameBrowser.h"
#include "PiZXSLogo.h"

volatile bool core1CanStart = false;

TFT_eSPI    tft;

enum AppState {
    STATE_MENU,
    STATE_BASIC,
    STATE_GAME
};

AppState currentState = STATE_MENU;

ZXMenu* menu = nullptr;
ZXLoader zxLoader(spectrum.ram, sizeof(spectrum.ram));
ZXGameBrowser* gameBrowser = nullptr;

void setKeyWrapper(uint8_t row, uint8_t bit, bool pressed) {
    spectrum.setKey(row, bit, pressed);
}

void cleanupTFT() {
    Serial.println("Cleanup TFT...");
    
    tft.endWrite();
    
    uint32_t timeout = millis();
    while (tft.dmaBusy() && (millis() - timeout < 200)) {
        delay(1);
    }
    
    if (tft.dmaBusy()) {
        Serial.println("TFT DMA force stop!");
        // TFT_eSPI usa di default channel 0 e 1
        dma_channel_abort(0);
        dma_channel_abort(1);
    }
    
    tft.fillScreen(TFT_BLACK);
    delay(50); // aspetta che fillScreen finisca
    
    tft.setViewport(0, 0, 320, 240);
    tft.setTextDatum(TL_DATUM);
    
    Serial.println("TFT clean");
}

void resetAllDMA() {
    Serial.println("Reset DMA channels...");
    
    // Aspetta che il TFT finisca prima di toccare qualsiasi canale
    tft.dmaWait();
    tft.endWrite();
    
    // Non fare abort su tutti i canali: distrugge lo stato TFT_eSPI
    // Basta assicurarsi che non ci siano trasferimenti pendenti
    delay(20);
    
    Serial.println("DMA reset complete");
}

bool avviaGioco(const char* path) {
    spectrum.resetMachine();              // sempre, indipendentemente dal tipo
    if (!zxLoader.caricaROM(path)) return false;

    uint8_t border = 7;
    if (!zxLoader.avvia(spectrum.cpu, setKeyWrapper, &border)) return false;

    if (zxLoader.getTipoMedia() == ZXMEDIA_SNAPSHOT) {
        spectrum.setBorder(border);
#if ZX_JOY_FROM_SNAPSHOT
        // Interfaccia joystick dichiarata dallo snapshot (il messaggio "JOY: ..." la mostra)
        const int8_t joy = zxLoader.getJoystickSnapshot();
        if (joy >= 0) {
            g_joyPort = (uint8_t)joy;
            Serial.printf("Joystick dallo snapshot: %s\n", joyPortName(g_joyPort));
        }
#endif
    }
    return true;
}

void handleGameBrowser(ZXJoystick* zxjoy) {
     // Crea browser solo una volta
    if (!gameBrowser) {
        // USA LOADER per init filesystem
        // Prova prima LittleFS, poi fallback su SD
        if (!zxLoader.initFilesystem(ZXFS_SD)) {
            Serial.println("No filesystem available!");
            tft.fillScreen(TFT_LIGHTGREY);
            tft.setTextColor(TFT_RED);
            tft.setTextSize(2);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("NO FILESYSTEM!", 160, 120);
            delay(3000);
            currentState = STATE_MENU;
            menu->draw();
            return;
        }
        
        // Crea browser (passa il filesystem dal Loader)
        gameBrowser = new ZXGameBrowser(&tft, &zxLoader, SD_CS);
        gameBrowser->setLogo(logoPiZXS_small, 61, 30);
        gameBrowser->setPath("/games");
        gameBrowser->setFileExt(".z80");
        
        if (!gameBrowser->begin(zxLoader.getCurrentFilesystem())) {
            Serial.println("Browser init failed!");
            delete gameBrowser;
            gameBrowser = nullptr;
            currentState = STATE_MENU;
            menu->draw();
            return;
        }
        
        // Browser OK, libera menu
        delete menu;
        menu = nullptr;
        Serial.printf("Browser active (%s)\n", 
                     zxLoader.getCurrentFilesystem() == ZXFS_SD ? "SD" : "LittleFS");
    }
    
    uint8_t joyState = zxjoy->joystickReadHardware();
    
    // Aggiorna browser
    bool gameSelected = gameBrowser->update(joyState);
    
    if (gameSelected) {
        Serial.println("Game selected!");

        // Browser salva il path nel Loader
        String gamePath = gameBrowser->getPrgSelected();
        
        // ========================================
        // STEP 1: Libera browser
        // ========================================
        delete gameBrowser;
        gameBrowser = nullptr;
        Serial.println("Browser destroyed");
                
        // ========================================
        // STEP 2: Reset hardware
        // ========================================
        resetAllDMA();
        cleanupTFT();
        delay(100);

        ZXsetup();
        
               
        // ========================================
        // STEP 3: Carica gioco con Loader!
        // ========================================
        if (!avviaGioco(gamePath.c_str())) {
            Serial.println("Loading error!");
            tft.fillScreen(TFT_LIGHTGREY);
            tft.setTextColor(TFT_RED);
            tft.setTextSize(2);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("LOAD ERROR!", 160, 120);
            delay(3000);
            return;
        }

               
        Serial.println("Game started!");
        
        ZXloopGames();
    }
    
    delay(10);
    yield();

}

void handleBasic() {
  SPI1.end();
  delay(100);
  resetAllDMA();
  cleanupTFT();
  delay(100);
  ZXsetup();
  ZXloop();
}

void handleMenu() {
    MenuAction action = menu->update(); 
    
    switch (action) {
        case ACTION_START_BASIC:
            Serial.println("BASIC start...");
            currentState = STATE_BASIC;
            break;
            
        case ACTION_START_GAME:
            Serial.println("GAME menu start...");
            currentState = STATE_GAME;
            break;
        case ACTION_NONE:
        default:
            // Nessuna azione
            break;
    }
}

void setup() {
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    set_sys_clock_khz(PICO_CLOCK_KHZ, true);
    clock_configure(
      clk_peri,
      0, // Nessun glitchless mux
      CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, // Sorgente: System PLL
      PICO_CLOCK_KHZ * 1000, // Frequenza di ingresso (276 MHz)
      PICO_CLOCK_KHZ * 1000  // Frequenza richiesto in uscita (276 MHz)
    );

    Serial.begin(115200);
    delay(200);

    tft.init();
    tft.initDMA();
    tft.setRotation(1); // 320x240
    tft.fillScreen(TFT_BLACK);

    zxJoystick.begin();

    // Volume salvato (EEPROM) -> guadagno audio
    audioVolumeInit();

    menu = new ZXMenu(&tft, &zxJoystick);

        //Imposta logo
    menu->setLogo(logoPiZXS, 143, 70);
    
    // Inizializza menu
    menu->begin();
    
    Serial.println("Setup completed!");

}

void loop() {

      switch (currentState) {
        case STATE_MENU:
            handleMenu();
            break;
            
        case STATE_BASIC:
            handleBasic();
            break;
            
        case STATE_GAME:
            handleGameBrowser(&zxJoystick);
            break;
      } 

}


// ===========================================================================
// CORE 0
// ===========================================================================

void ZXsetup() {

    // ROM 48K: SD (/PiZXS/rom/rom48.rom) con fallback LittleFS, come i file di gioco.
    // Prima di avviare core1: il display e' ancora di core0 e si puo' mostrare l'errore.
    if (!zxLoader.caricaROMSistema(spectrum.romData(), Spectrum::ROM_SIZE)) {
        Serial.println("[FATAL] ROM 48K non trovata (SD " ZX_SYSTEM_ROM_PATH ", LittleFS).");
        tft.fillScreen(TFT_LIGHTGREY);
        tft.setTextColor(TFT_RED);
        tft.setTextSize(2);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("ROM 48K NOT FOUND!", 160, 105);
        tft.setTextSize(1);
        tft.setTextColor(TFT_BLACK);
        tft.drawString("SD: " ZX_SYSTEM_ROM_PATH, 160, 135);
        tft.drawString("or LittleFS: " ZX_SYSTEM_ROM_PATH " / " ZX_SYSTEM_ROM_LEGACY, 160, 150);
        while (true) delay(1000);
    }

    core1CanStart = true;

    spectrum.begin();

    zxKeyboard.begin();

    // Joystick singolo + pulsante di switch interfaccia (come Pi64)
    joyPortBegin();

    // Uscita audio su core0 (l'IRQ DMA gira qui). Da ora il tempo reale lo detta l'audio.
    Serial.println("Init audio " AUDIO_OUT_NAME "...");
    if (!audioOut.begin()) {
        Serial.println("WARNING: audio non avviato, pacing di riserva sul timer del Pico");
    }

    Serial.println("ZX Spectrum 48K — avviato.");
}


// Un frame Spectrum: input, attesa del buffer video, Z80 + ULA + audio.
// Il tempo reale NON viene piu' da micros(): runFrame() si allinea al DMA audio
// (audioOut.pace() ogni 8 righe), come Pi64 e PiMSX.
static void ZXrunOneFrame() {
    // 1. Input: matrice tastiera e joystick aggiornati PRIMA che la CPU giri
    //    (joyPortService: switch interfaccia richiesto dal pulsante + messaggio a schermo)
    zxKeyboard.poll();
    joyPortService();
    zxJoystick.poll();

    // 2. Attende che il buffer di scrittura sia libero (di solito istantaneo)
    zxDisplay.beginFrame();

    // 3. Esegue un frame completo:
    //    - triggerINT() a T=0 (finestra di 32 T-state come la ULA)
    //    - step() per 69888 T-state
    //    - decodeScanline() per ogni riga nel momento ULA corretto (T=14336+n*224)
    //    - audio del beeper + pacing sul DMA audio ogni 8 righe
    //    - commitFrame() al termine
    spectrum.runFrame();

#if PROFILE_STATS
    static uint32_t frames = 0;
    static uint32_t statsT0 = time_us_32();
    static uint32_t lastWait = 0;
    static uint32_t lastTrips = 0;
    if (++frames % 250 == 0) {
        const uint32_t now = time_us_32();
        const uint32_t elapsed = now - statsT0;
        const uint32_t waited = audioOut.stats.waitUs - lastWait;
        statsT0 = now;
        lastWait = audioOut.stats.waitUs;
        Serial.printf("[emu] %u fps x100, cpu libera %u%%, fill %u/%u, guardrail %u (filler %u), drop %u\n",
                      (unsigned)(250ULL * 100000000ULL / (elapsed ? elapsed : 1)),
                      (unsigned)(elapsed ? 100ULL * waited / elapsed : 0),
                      (unsigned)audioOut.fillFrames(), (unsigned)AUDIO_RING_FRAMES,
                      (unsigned)(audioOut.stats.guardTrips - lastTrips),
                      (unsigned)audioOut.stats.fillerSamples,
                      (unsigned)audioOut.stats.dropped);
        lastTrips = audioOut.stats.guardTrips;
    }
#endif
}

void ZXloop() {
    joyPortShowMessage();
    while (true) {
        ZXrunOneFrame();
    }
}

void ZXloopGames() {
    joyPortShowMessage();
    while (true) {
        ZXrunOneFrame();
        //zxLoader.aggiornaNastro(spectrum.cpu, spectrum.ram, setKeyWrapper);
    }
}

// ===========================================================================
// CORE 1
// ===========================================================================

void setup1() {
    while(!core1CanStart) { tight_loop_contents(); }
    zxDisplay.begin();
    // L'audio (I2S/PWM + DMA) e' avviato da core0 in ZXsetup(): core1 pensa solo al display.
}

void loop1() {
    // Espande il frame 4bpp via LUT palette e lo pusha al display via DMA.
    zxDisplay.task();
}
