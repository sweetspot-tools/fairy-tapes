# Pillow Talk — Editor v1 (grafica comune) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Sostituire l'editor verticale provvisorio con l'editor rack 1000 × 628 della preview, con il sistema di texture comune della suite, e chiudere una prima versione di Pillow Talk.

**Architecture:** Approccio ibrido, senza PNG di sfondo: pannello, riquadri, titoli e serigrafia sono disegnati dal codice con la grana come tile piccola (come The Stripper); l'usura è generata a runtime dal seme salvato nello stato come elenco di segni vettoriali (`shared/ui`: `fairy_ui/wear.h` e `WearView`, gli stessi dello Stripper) e disegnata da una vista che lascia passare i clic. Controlli, LED, display, meter, valori, scritte sul nastro e viti sono disegnati dal codice con `shared/ui`. Il processor pubblica in più i picchi di ingresso e uscita e i clip.

**Tech Stack:** C++20, VST3 SDK + VSTGUI4, `shared/ui`; Python 3 (`fontTools`) per lo strumento che converte i font del nastro; CMake/CTest.

**Spec:** `docs/superpowers/specs/2026-10-09-pillow-talk-gui-design.md` (§12 e §10-11). Preview di riferimento: `src/pillow-talk/docs/mockups/pillow_rack.html`. Linguaggio grafico: `docs/DESIGN_SYSTEM.md`.

## Global Constraints

- Lavoro nel worktree `/srv/http/fairy-tapes-wt-pillow`, branch `feat/pillow-talk`; non toccare il checkout principale (lo usa la chat dello Stripper). Push solo quando l'utente lo chiede. Stage dei file per nome.
- Build in cartella scratch fuori dal repo, `-DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON`, `-j2`, solo i target necessari; i test restano verdi prima e dopo; il nuovo codice nasce con un test che prima fallisce.
- Tutto il testo visibile nell'editor è in inglese; documentazione e spec in italiano; identificatori, commenti e commit in inglese.
- Materiali e texture come The Stripper (alluminio tornito nero anodizzato, sfondo `#161617` a grana fine); nessun nome o marchio delle fonti d'ispirazione nella UI.
- Riusare `shared/ui` (controlli, `MeterBar`, `ClipLed`, `meter_math.h`, `Skin`); ciò che serve a entrambi i plugin si aggiunge lì. Non modificare file di The Stripper.
- Dimensione dell'editor 1000 × 628, host-scalata; il processor non alloca e non attende; parametri di display in sola lettura da `kMeterBase`, fuori da `kNumParams`.
- I valori che arrivano dall'host o da file (stato, preferenze) sono sempre sanificati; un file mancante o corrotto non blocca mai l'editor.
- Licenze: i tre font del nastro (Zeyada, Rock Salt, Homemade Apple) e VSTGUI/VST3 SDK nei Credits.

## Review Focus

- Stato v1 (senza seme, viti, nastri) si carica con valori di default; stato con seme assente o a 0 genera un seme nuovo e lo salva.
- Tile di grana mancante o usura non generabile (memoria): l'editor si apre con sfondo a tinta unita e senza usura, senza crash né log in eccesso.
- La generazione dell'usura è deterministica (stesso seme e livello → stessi segni, identici a quelli dello Stripper per lo stesso seme), gira una sola volta per apertura o cambio di Wear e mai sul thread audio.
- File delle preferenze mancante, vuoto o corrotto: valori di default; scrittura non riuscita: ignorata.
- Testo del nastro molto lungo o con caratteri non previsti: troncato e filtrato, mai fuori dal nastro.
- Cambio di Wear con l'editor aperto: lo sfondo cambia senza ricostruire la finestra; il flip con un campo di testo aperto lo chiude confermando.
- Apertura e chiusura dell'editor 50 volte: nessuna perdita, nessun listener rimasto; HiDPI con fattore non esatto.

---

### Task 1: Dati del blocco LEVEL dal processor

**Files:**
- Modify: `src/pillow-talk/src/params.h`, `src/pillow-talk/src/engine.{h,cpp}`, `src/pillow-talk/src/processor.{h,cpp}`, `src/pillow-talk/src/controller.{h,cpp}`, `src/pillow-talk/tests/test_pillow_talk.cpp`

**Interfaces:**
- Produces: in `params.h` nuovi `DisplayID` dopo `kDispEcho`: `kDispInL, kDispInR, kDispOutL, kDispOutR, kDispClipIn, kDispClipOut, kClearClips` (tutti in sola lettura e nascosti, tranne `kClearClips` scrivibile e nascosto); picchi normalizzati con `meterNormFromDb(db, -60, 0)`, clip 0/1. In `Engine`: `struct LevelValues { float inL, inR, outL, outR; bool clipIn, clipOut; }; LevelValues lastLevels() const; void clearClips();` (ingresso misurato prima di tutto, uscita dopo Mix e Bypass, clip se |x| ≥ 1.0 con hold di 2 s di tempo audio).
- Riusa `DisplayAccumulator` e `DisplayRateLimiter` (massimo tra due scritture da 16 ms).

- [x] **Step 1: Test:** `test_levels_silence_is_floor`; `test_levels_in_out_peaks_follow_signal` (sinusoide -12 dBFS entro ±1.5 dB, canali diversi danno valori diversi); `test_levels_out_after_mix_and_bypass` (Mix 0 e Bypass portano l'uscita a seguire l'ingresso; l'uscita non include l'eco con Mix 0); `test_clip_at_exactly_one_and_hold_2s`; `test_clip_clear`; `test_level_ids_do_not_collide_and_not_in_state`; `test_levels_accumulator_holds_peaks`.
- [x] **Step 2: Eseguire, verificare il fallimento.**
- [x] **Step 3: Implementare** in `Engine`/`Processor`/`Controller` (registrazione read-only/hidden; `kClearClips` scrivibile e azzerato dal processor), senza allocazioni.
- [x] **Step 4: Eseguire i test del plugin.** Expected: PASS.
- [x] **Step 5: Commit** `feat(pillow-talk): publish input/output peaks and clip flags`.

---

### Task 2: Usura generata a runtime

**Superato (2026-10-14): l'usura vettoriale comune sta in `shared/ui`; Pillow Talk tiene solo posizione di nastri e viti in `decor.{h,cpp}`.** Il generatore di segni (`fairy_ui/wear.h`, con `enum class WearLevel { Off, Light, Heavy }` comune), la vista `WearView`, la serigrafia `SilkscreenView` e `draw_util` sono in `shared/ui`, copiati e generalizzati da The Stripper (stessi segni per lo stesso seme). Il renderer a pixel di Pillow Talk (`renderWear`, `renderTapes`) e i suoi test sono stati tolti; `layoutFromSeed`, `WearLayout`, `TapePlacement`, `ScrewPlacement`, `Rect`, `kTapeSlots`, `kScrewPos` restano in `src/pillow-talk/src/ui/decor.{h,cpp}` con `tests/test_decor.cpp` (target `pillow_talk_decor_tests`) e usano `WearLevel` comune. Il corpo di carta dei nastri (prima `renderTapes`) si disegna nel Task 6. Sotto, il testo originale del compito, per memoria.

**Files:**
- Create: `src/pillow-talk/src/ui/wear.{h,cpp}`, `src/pillow-talk/tests/test_wear.cpp`
- Modify: `src/pillow-talk/CMakeLists.txt`

**Interfaces:**
- Produces: `enum class Wear { Off, Light, Heavy }`; `struct WearLayout { std::vector<TapePlacement> tapes; std::vector<ScrewPlacement> screws; }` con `WearLayout layoutFromSeed(uint32_t seed, Wear w, const Rect& panel)` (posizione e rotazione dei nastri, posizioni delle viti: pure e deterministiche, base fissa in `layout.h` con piccole variazioni dal seme); `void renderWear(uint8_t* rgba, int w, int h, int scale, uint32_t seed, Wear level)` che disegna graffi, segni e sporco semitrasparenti su un buffer RGBA trasparente (pure, senza VSTGUI); la bitmap risultante si mette in cache nell'editor e si ridisegna come un normale `drawBitmap`.

- [x] **Step 1: Test:** stesso seme e livello → stessi byte; semi diversi → byte diversi; Off lascia il buffer trasparente; Heavy ha più pixel coperti di Light; nastri e viti sempre dentro il pannello e al più una vite mancante; tempo di `renderWear` a 2000 × 1256 sotto una soglia larga (es. 400 ms in Release) come controllo di sanità, non come benchmark.
- [x] **Step 2: Eseguire, verificare il fallimento.**
- [x] **Step 3: Implementare** `wear.{h,cpp}` guardando la preview (`pillow_rack.html`) come riferimento visivo e confrontando a occhio Off/Light/Heavy; riportare nella spec §12 il tempo misurato. Se l'usura risulta troppo povera rispetto alla preview, **fermarsi e segnalarlo**: il ripiego concordato è aggiungere maschere PNG piccole in scala di grigi solo per l'usura, non sfondi interi.
- [x] **Step 4: Eseguire i test.** Expected: PASS.
- [x] **Step 5: Commit** `feat(pillow-talk): runtime wear generation from the instance seed`.

---

### Task 3: Controlli in alluminio in `shared/ui`

**Esito (2026-10-14): chiuso per riuso, nessun codice nuovo.** La chat dello Stripper ha già messo in `shared/ui` (commit `c161a3b`, non ancora pubblicato su `origin/pre-release`) `RackKnob`, `RackToggle`, `RackChoice` (con `RackLed::Red/Yellow`, che copre la regola rosso = accendi/spegni, giallo = selettore) e `rack_geometry.h` con i test. Pillow Talk li usa così come sono. `SilkscreenView` (serigrafia: scale, valori, etichette) stava in `src/the-stripper/src/ui/`; dal 2026-10-14 ne esiste una versione comune e guidata dai dati in `shared/ui` (`fairy_ui/silkscreen.h`, `fairy_ui/silkscreen_view.h`), che Pillow Talk usa nel Task 4. La chat dello Stripper migrerà alla versione comune (`docs/superpowers/notes/stripper-migration-to-shared-ui.md`). Il push di questo lavoro aspetta che lo Stripper pubblichi `c161a3b`.

**Files:**
- Modify (se serve): `shared/ui/include/fairy_ui/controls.h`, `shared/ui/src/controls.cpp`, `shared/ui/tests/`

**Interfaces:**
- Produces: manopole e pulsanti con l'aspetto in alluminio nero della preview (corpo `#232427`, anello, indice crema `#d4d1c5`, pulsanti grigi `#9a9ca1`), usabili dai due plugin; usura dei controlli seguita dal livello Wear.

- [x] **Step 1: Verificare cosa c'è già** in `origin/pre-release` (`git log --oneline -- shared/ui`, e leggere `controls.cpp`): se la chat dello Stripper ha già pubblicato l'aspetto in alluminio, riusarlo e chiudere il task annotandolo nel registro; altrimenti continuare.
- ~~**Step 2: Test** dei soli calcoli puri (angoli, raggi, colori dall'usura) in `shared/ui/tests`.~~ (non eseguito: task chiuso per riuso)
- ~~**Step 3: Eseguire, verificare il fallimento; implementare** il disegno in alluminio in `AnalogKnob`/`ToggleButton` mantenendo l'API (nessun cambio per The Stripper).~~ (non eseguito: task chiuso per riuso)
- ~~**Step 4: Eseguire i test di `shared/ui` e `pillow_talk_tests`.** Expected: PASS. Controllo visivo con un render offscreen non committato.~~ (non eseguito: task chiuso per riuso)
- ~~**Step 5: Commit** `feat(ui): aluminium look for shared knobs and buttons`.~~ (non eseguito: task chiuso per riuso)

---

### Task 4: Editor orizzontale con pannello da codice

**Files:**
- Modify: `src/pillow-talk/src/ui/editor.{h,cpp}`, `src/pillow-talk/src/ui/panel_view.{h,cpp}`, `src/pillow-talk/src/ui/decor.h` (le basi `kTapeSlots`/`kScrewPos` passano in `layout.h`), `src/pillow-talk/CMakeLists.txt` (copia degli asset nel bundle)
- Create: `src/pillow-talk/src/ui/layout.h`, `src/pillow-talk/src/ui/panel_art.{h,cpp}`, `src/pillow-talk/tests/test_layout.cpp`

**Interfaces:**
- Produces: `layout.h` con la tabella dati dei controlli alle posizioni della preview (riquadri DUCKING 24,92 / LEVEL / OUTPUT / DELAY / AUTO DUCK, manopole e Sync/note) con test su: ogni parametro persistente ha esattamente un controllo, nessun rettangolo esce dal pannello 1000 × 628 né si sovrappone ad un altro; `panel_art.h`: disegno del pannello da codice (sfondo `#161617`, tile di grana riusata da `shared/ui` se pubblicata dallo Stripper, altrimenti tile piccola generata da script, riquadri con bordo bianco e titoli con `drawTitledBox` di `fairy_ui/draw_util.h`); serigrafia con `FairyTapes::Ui::SilkscreenView` (la tabella di `layout.h` fornisce gli elementi stampati: id, tipo, centro, raggio, nome, valori di fondo scala o etichette); usura con `FairyTapes::Ui::WearView` e `generateWear(seme, livello)` di `fairy_ui/wear.h` (sopra la serigrafia, sotto i controlli).
- L'editor passa a 1000 × 628; `DuckScope` si ridimensiona al riquadro (376 × 130); LEVEL usa `MeterBar`/`ClipLed`; Sync/note con dimming come oggi; Bypass in alto a destra del riquadro OUTPUT.

- [x] **Step 1: Test** per `layout.h` (`tests/test_layout.cpp`, target `pillow_talk_layout_tests`, 14 test: un controllo per parametro, tipi e LED secondo la regola, riquadri dentro il pannello e disgiunti, ogni elemento dentro il suo riquadro, nessuna sovrapposizione nello stesso riquadro, posizioni della preview, meter e LED di clip sui parametri di display, riga DUCK = 1 - mandata, attenuazione, elementi della serigrafia, testi e righe, nastri e viti). Aggiornato a 1000 × 628 anche il test della dimensione in `test_pillow_talk.cpp` e in `test_factory.cpp`.
- [x] **Step 2: Eseguire, verificare il fallimento** (`ui/layout.h` assente; dimensione 480 × 560 nei due test della dimensione).
- [x] **Step 3: Implementare** layout, disegno del pannello, serigrafia e usura comuni (tinta unita `#161617` se la tile manca; segni rigenerati solo se cambiano seme o livello) e la nuova `Editor`; aggiornare `checkSizeConstraint`/HiDPI alla nuova dimensione.
  - Esito (2026-10-15): `panel_art.{h,cpp}` non è stato creato: il disegno del pannello sta in `PanelView` (`ui/panel_view.{h,cpp}`), che legge riquadri, testi fissi e righe da `layout.h`. La tile di grana è una copia di quella dello Stripper in `shared/ui/assets/panel_grain.png`, copiata nel bundle (`Contents/Resources`) da un `POST_BUILD`. Usura: seme fisso `kDefaultWearSeed` e livello Light finché non arrivano stato v2 e preferenze (Task 5). `editor_size.h` usa l'helper comune `fairy_ui/editor_size.h`.
  - In più: test del processor sul modulo vero (`tests/test_processor_levels.cpp`, target `pillow_talk_processor_level_test`, host finto come lo Stripper): picchi di ingresso in norma del meter, clip mantenuto, `kClearClips` = 1 azzera e riceve la conferma 0 nello stesso blocco, un valore sotto 0,5 è ignorato. Strumento di render offscreen `pillow_talk_render` (`tools/render_editor.cpp`, fuori dai target di default).
- [x] **Step 4: Build e test.**
  Run: `cmake --build <scratch> --target pillow_talk pillow_talk_tests pillow_talk_factory_test -j2 && ctest --test-dir <scratch> -R pillow_talk --output-on-failure`
  Expected: PASS, 0 simboli `Steinberg::*` indefiniti. Esito: `ctest -R "pillow_talk|fairy_ui"` 14/14, `the_stripper_tests` verde, 0 simboli `Steinberg::*` indefiniti.
- [x] **Step 5: Commit** `feat(pillow-talk): landscape rack editor with code-drawn panel`.

---

### Task 5: Stato v2, seme e preferenze

**Files:**
- Modify: `src/pillow-talk/src/state.h`, `src/pillow-talk/src/processor.{h,cpp}`, `src/pillow-talk/src/controller.{h,cpp}`, `src/pillow-talk/tests/test_pillow_talk.cpp`
- Create: `src/pillow-talk/src/ui/prefs.{h,cpp}`, `src/pillow-talk/tests/test_prefs.cpp`

**Interfaces:**
- Produces: `PluginState { double params[kNumParams]; uint32_t seed; float screwAngles[4]; std::vector<std::string> tapeTexts; }` (`kStateVersion = 2`; lettura v1 con default; testi filtrati e al massimo 14 caratteri); `struct Prefs { WearLevel wear; bool notes; TapeFont tapeFont; bool handwrittenValues; }` con `Prefs loadPrefs(const std::filesystem::path&)`, `bool savePrefs(const std::filesystem::path&, const Prefs&)` (file JSON nella cartella delle preferenze dell'utente; difetti sanificati) e `std::filesystem::path prefsPath()`.

- [x] **Step 1: Test:** round-trip dello stato v2; stato v1 caricato; seme 0 → seme nuovo salvato; valori non finiti e testi invalidi sanificati; `loadPrefs` con file assente, vuoto, JSON non valido e campi mancanti; `savePrefs` su percorso non scrivibile ritorna `false`.
  - Esito (2026-10-20): in `tests/test_pillow_talk.cpp` 12 test di stato e messaggi (82 in tutto); `tests/test_prefs.cpp` (target `pillow_talk_prefs_tests`, 9 test, compreso il percorso per sistema operativo); `tests/test_state_module.cpp` (target `pillow_talk_state_module_test`, sul modulo vero con le classi host minime dell'SDK: processor fresco, stato v1 e stato v2 con seme 0 finiscono con un seme non nullo e stabile; messaggi "Decor" nei due sensi; il controller genera il seme solo se non ne ha).
- [x] **Step 2: Eseguire, verificare il fallimento.** (Compilazione fallita: `PluginState`, `ui/prefs.h`, `messages.h` assenti.)
- [x] **Step 3: Implementare** stato e preferenze; il controller espone seme, angoli e testi all'editor e ne riceve le modifiche (messaggi `IMessage`, come per il modello nello Stripper) senza toccare il thread audio.
  - Esito (2026-10-20): `state.h` con `Decor { seed, screwAngles[4], tapeTexts }` dentro `PluginState { params, decor }` (v2; v1 si legge con decor di default), `sanitizeTapeText`, `sanitizeScrewAngle`, `ensureSeed`, `newRandomSeed`; `state_stream.h` legge il blob a lunghezza variabile dallo stream dell'host; `messages.h` con il messaggio "Decor" (blob del decor, stessa sanificazione dello stato). Il processor tiene la copia salvata (seme generato nel costruttore o in `setState` se manca), la manda al controller dopo `setState` e su `connect`, adotta quella che arriva dal controller. Il controller tiene la copia per l'editor: `decor()`, `decorRevision()`, `editDecor()` (manda al processor e segna il progetto modificato con `IComponentHandler2::setDirty`). Preferenze in `ui/prefs.{h,cpp}` con `WearLevel` comune (`fairy_ui/wear.h`), `notes`, `TapeFont`, `handwrittenValues`; formato `chiave=valore` come lo Stripper (non JSON), file proprio `FairyTapes/PillowTalk.prefs`. L'editor prende il seme dal controller e il livello Wear dalle preferenze all'apertura; i segni si rigenerano quando cambia il seme (il timer controlla `decorRevision`) o il livello (`setWearLevel`, per il Task 8). Interfaccia di nastri e viti non ancora (Task 6-7).
- [x] **Step 4: Eseguire i test.** Expected: PASS. Esito: `ctest -R "pillow_talk|fairy_ui"` 16/16, `the_stripper_tests` verde, 0 simboli `Steinberg::*` indefiniti nel modulo; render offscreen: seme 1 e 2 danno usure diverse, lo stesso seme la stessa immagine, Wear Off (da parametro o dal file delle preferenze) nessun segno.
- [x] **Step 5: Commit** `feat(pillow-talk): state v2 with seed, screw angles and tape texts; user preferences` (diviso in commit più piccoli: preferenze, stato v2, editor).

---

### Task 6: Nastro con scritte a mano

**Esito (2026-10-21): la pila del nastro è comune, in `shared/ui`.** La chat dello Stripper l'aveva già costruita in `src/the-stripper/`; come per l'usura, ne esiste ora una copia comune e indipendente dal plugin (namespace `FairyTapes::Ui`), senza toccare i file dello Stripper (migrazione: `docs/superpowers/notes/stripper-migration-to-shared-ui.md`). Comune: `shared/ui/tools/gen_tape_fonts.py` (+ test pytest), `fairy_ui/tape_glyphs.h` (rigenerato dagli stessi tre TTF scaricati da `github.com/google/fonts`, SHA-256 verificati, dati dei glifi identici a quelli dello Stripper), `shared/ui/assets/fonts/` (README e tre licenze), `fairy_ui/tape_font.h` (normalizzazione dell'altezza delle cifre, variazione per lettera dal seme, `fitTapeLine`), `fairy_ui/tape_label.h` (`sanitizeTapeText`, `fitScale`), `fairy_ui/tape_paper.h` (carta con bordo strappato e fibre dal seme), `fairy_ui/tape_draw.h` (`drawTapeText`, `drawTapePaper`, in `fairy_ui_widgets`); test `fairy_ui_tape_font_tests`, `fairy_ui_tape_tests`. Pillow Talk: `src/ui/tapes.h` (puro: font dalle preferenze, testo per posizione, aspetto dal seme, inchiostro che resta dentro il nastro; `tests/test_tapes.cpp`, target `pillow_talk_tapes_tests`), `src/ui/tape_view.{h,cpp}`, editor; `kTapeSlots` spostati perché nessun nastro copra un controllo (test in `tests/test_decor.cpp`). Sotto, il testo originale del compito con lo stato.

**Files:**
- Create: `src/pillow-talk/tools/gen_tape_fonts.py`, `src/pillow-talk/tools/test_gen_tape_fonts.py`, `src/pillow-talk/src/ui/tape_fonts.h` (generato e committato), `src/pillow-talk/src/ui/tape_view.{h,cpp}`, `src/pillow-talk/tests/test_tape_text.cpp`
- Modify: `src/pillow-talk/src/ui/editor.cpp`

**Interfaces:**
- Produces: `tape_fonts.h` con i contorni vettoriali dei glifi ASCII stampabili dei tre font (curve quadratiche e cubiche, `advance`, `unitsPerEm`); `tape_view.h`: `class TapeView : public VSTGUI::CView` (un nastro di `WearLayout` da `ui/decor.h`: disegna il corpo di carta, prima previsto in `renderTapes`, e il testo con il font scelto e piccola variazione per lettera dal seme; un clic apre un campo di testo da 14 caratteri al massimo, Invio conferma, Esc annulla) e funzioni pure `std::string sanitizeTapeText(std::string)` e `float fitScale(float textWidth, float tapeWidth)`.

- [x] **Step 1: Test:** `gen_tape_fonts` produce l'header deterministicamente e ogni glifo ASCII stampabile esiste; `sanitizeTapeText` (lunghezza 14, caratteri non stampabili rimossi, spazi ai bordi tolti); `fitScale` non supera mai il nastro.
  - Esito: pytest `shared/ui/tools/test_gen_tape_fonts.py` (7 test, due nuovi: namespace comune, ogni ASCII stampabile convertito); `shared/ui/tests/test_tape_font.cpp` (portato dallo Stripper, più `truncateToWidth` e `fitTapeLine`); `shared/ui/tests/test_tape.cpp` (`sanitizeTapeText`, `fitScale`, carta identica a quella dello Stripper per lo stesso stato del generatore, limiti); `tests/test_tapes.cpp` (font, testo per posizione, scrittura, aspetto, inchiostro mai fuori dal nastro per i tre font e le larghezze 58-96); in `tests/test_decor.cpp` nessun nastro copre controlli, display o un altro nastro (5000 semi, Light e Heavy) e ogni nastro ha la sua posizione.
- [x] **Step 2: Eseguire, verificare il fallimento.** (Header comuni assenti; `TapePlacement::slot` assente; con i vecchi `kTapeSlots` il test di sovrapposizione fallisce.)
- [x] **Step 3: Implementare** lo script (sorgenti dei font da percorso indicato, licenze riportate in testa all'header) e `TapeView`; i testi vanno nello stato (Task 5).
  - Esito: `TapeView` per ogni nastro di `layoutFromSeed` (0 con Wear Off, 1-2 Light, 2-3 Heavy), tra usura e controlli; testo da `Controller::decor()` (indice = `TapePlacement::slot`), font da `Prefs::tapeFont` (`Editor::setTapeFont` per il Task 8; `handwrittenValues` riguarda i valori sotto le manopole, non il nastro). Un clic apre un `CTextEdit` sopra il nastro (schema dei valori digitati dello Stripper): Invio o perdita del fuoco confermano (`editDecor`, testo sanificato a 14 caratteri), Esc annulla; la chiusura dell'editor con il campo aperto conferma. Nastro vuoto = carta bianca. `pillow_talk_render` accetta `text=`, `text1..text6=`, `font=`.
- [x] **Step 4: Eseguire i test e la build.** Expected: PASS. Esito: `ctest -R "pillow_talk|fairy_ui"` 21/21, `the_stripper_tests` verde, 0 simboli `Steinberg::*` indefiniti nel modulo; render offscreen con i tre font e testi lunghi: testo dentro il nastro (troncato con i puntini se serve), nessun nastro sopra un controllo.
- [x] **Step 5: Commit** `feat(pillow-talk): tape handwriting with vector fonts` (diviso: `feat(ui)` per le parti comuni, `feat(pillow-talk)` per posizioni e vista).
  - Aperto: il campo di testo non limita i caratteri mentre si scrive (si taglia a 14 alla conferma).

---

### Task 7: Viti ruotabili

**Esito (2026-10-21): le viti sono comuni, in `shared/ui`.** Come per usura e nastro, copia comune e indipendente dal plugin della logica dello Stripper (senza toccarne i file): `fairy_ui/screws.h` (puro, stesso generatore e stesso ordine di estrazioni dello Stripper, fissato da test) e `FairyTapes::Ui::ScrewView` (`fairy_ui/screw_view.h`, `fairy_ui_widgets`). In Pillow Talk: `layoutFromSeed` usa il generatore comune, `src/ui/screw_angles.h` (puro) tiene la semantica dell'angolo salvato, l'editor crea le quattro viste. Al posto di `src/ui/screw_view.{h,cpp}` e `tests/test_screw_math.cpp` previsti: vista comune; `tests/test_screw_math.cpp` esiste ma prova `screw_angles.h`. Dettagli nella spec §12. Sotto, il testo originale con lo stato.

**Files:**
- Create: `src/pillow-talk/src/ui/screw_view.{h,cpp}`, `src/pillow-talk/tests/test_screw_math.cpp`
- Modify: `src/pillow-talk/src/ui/editor.cpp`

**Interfaces:**
- Produces: `class ScrewView : public VSTGUI::CView` (taglio o croce, angolo iniziale dal seme, una può mancare con bassa probabilità, trascinamento che ruota; l'angolo si salva nello stato) e la funzione pura `float angleFromDrag(...)`. Tipo, angolo iniziale e vite mancante (al più una) vengono da `ScrewPlacement` di `layoutFromSeed` (`ui/decor.h`, già testato), non da nuove funzioni.

- [x] **Step 1: Test** delle funzioni pure (deterministiche, una sola vite mancante al massimo, angolo normalizzato).
  - Esito: `shared/ui/tests/test_screws.cpp` (target `fairy_ui_screw_tests`: deterministiche, posizioni, valori fissati uguali a quelli dello Stripper per sei semi, al più una mancante su 5000 semi, trascinamento, normalizzazione, raggio del clic); `shared/ui/tests/test_screw_view.cpp` (`fairy_ui_screw_view_tests`, senza finestra: area del clic, vite mancante, fine del gesto riportata una volta, clic senza movimento, annullamento); `tests/test_screw_math.cpp` (`pillow_talk_screw_math_tests`: angolo mostrato = iniziale + rotazione dell'utente e ritorno); in `tests/test_decor.cpp` le viti di `layoutFromSeed` = quelle comuni.
- [x] **Step 2: Eseguire, verificare il fallimento; implementare** `ScrewView` e collegarla alle posizioni di `WearLayout` (`ui/decor.h`, `layoutFromSeed`: tipo, angolo iniziale e vite mancante vengono già da lì).
  - Esito: header comuni assenti; il test di `test_decor.cpp` falliva sui semi dove la copia in `float` differiva. L'editor usa `screwSpecs(seed)` (stesse viti di `layoutFromSeed` alle coordinate dell'editor); la fine di un trascinamento chiama `editDecor` una volta.
- [x] **Step 3: Eseguire i test e la build.** Expected: PASS. Esito: `ctest -R "pillow_talk|fairy_ui"` 24/24, `the_stripper_tests` verde, 0 simboli `Steinberg::*` indefiniti nel modulo; render offscreen (semi 3 e 555, rotazioni dell'utente): viti come nella preview e nello Stripper, foro della vite mancante.
- [x] **Step 4: Commit** `feat(pillow-talk): rotatable screws` (diviso: `feat(ui)` per le parti comuni, `feat(pillow-talk)` per generatore, angoli e vista).

---

### Task 8: Retro con Settings e Credits

**Esito (2026-10-21): retro e flip sono comuni, in `shared/ui`.** Come per usura, nastro e viti, copia comune e guidata dai dati del retro e del flip dello Stripper (senza toccarne i file): `fairy_ui/back_panel.h` (puro: template fisso, `BackContent` con schede, voci scelta/stepper/pulsante con callback, note e crediti forniti dal plugin, controlli dei contenuti, a capo), `BackView`, `back_widgets.h`, `fairy_ui/flip_pose.h`, `FlipView` e `PanelFlip`, `drawPanelBackground` in `draw_util`. Al posto di `src/ui/back_view.{h,cpp}` previsti: vista comune; Pillow Talk ha `src/ui/credits.h`, `src/ui/back_settings.h` (contenuti, applicazione delle scelte, `rerolledDecor`), `src/version.h`, lo stato v3 con le impostazioni di comportamento e l'editor. Dettagli nella spec §12; migrazione dello Stripper nella nota. Sotto, il testo originale con lo stato.

**Files:**
- Create: `src/pillow-talk/src/ui/back_view.{h,cpp}`, `src/pillow-talk/src/ui/credits.h`, `src/pillow-talk/tests/test_credits.cpp`
- Modify: `src/pillow-talk/src/ui/editor.{h,cpp}`

**Interfaces:**
- Produces: la voce "BACK →" nell'intestazione; `BackView` con le schede SETTINGS (Appearance: Wear, Notes, Tape font, Values font, Look/Re-roll; Behaviour: Display window, Display peaks, Tempo fallback, come nella preview) e CREDITS (versione, GPL-3.0, componenti e licenze: VST 3 SDK, VSTGUI, i tre font, avvisi di legge); animazione di rotazione del pannello di circa 0,8 s (restringimento orizzontale con prospettiva, non un vero 3D) e ritorno con "← BACK"; `credits.h` con l'elenco dati (nome, autore, licenza). Le preferenze di aspetto vanno nel file del Task 5, quelle di comportamento nello stato.

- [x] **Step 1: Test:** ogni voce di `credits.h` ha nome, autore e licenza non vuoti; i tre font e VSTGUI/VST3 SDK sono presenti.
  - Esito: `tests/test_credits.cpp` (target `pillow_talk_credits_tests`: voci complete e uniche, VST 3 SDK MIT, VSTGUI BSD-3-Clause, Zeyada OFL-1.1, Rock Salt e Homemade Apple Apache-2.0, riga GPL-3.0, avviso del marchio VST, versione = `PILLOW_TALK_VERSION`); `tests/test_back_settings.cpp` (`pillow_talk_back_settings_tests`: voci, opzioni e ordine della preview, valori correnti, applicazione delle scelte, Re-roll); in `tests/test_pillow_talk.cpp` stato v3 (round trip, v2 con comportamento di default, sanificazione, messaggio, `tempoForBlock`, `History::resized`, `scopePointsFor`); in `tests/test_decor.cpp` nessun nastro sopra "BACK →". Comuni: `fairy_ui_back_panel_tests`, `fairy_ui_flip_tests` (portati dallo Stripper, più template e progresso), `fairy_ui_back_view_tests` (clic e callback senza finestra).
- [x] **Step 2: Eseguire, verificare il fallimento; implementare** `BackView`, collegare le preferenze (Wear cambia lo sfondo con la variante corrispondente allo stesso seme) e il comando Re-roll (nuovo seme, angoli delle viti e testi dei nastri azzerati).
  - Esito: compilazione fallita (header assenti, `kStateVersion` = 2, `Behaviour` assente). Collegati dal vivo Wear, Tape font, Values font (valori a mano con `SilkscreenView::setValueDrawer`), Re-roll, Display window, Display peaks, Tempo fallback (processor); Notes layer solo salvato.
- [x] **Step 3: Eseguire i test e la build.** Expected: PASS. Esito: `ctest -R "pillow_talk|fairy_ui"` 29/29, `the_stripper_tests` verde, 0 simboli `Steinberg::*` indefiniti nel modulo; render offscreen del retro (SETTINGS, CREDITS, Wear e font diversi) e del flip a metà; 1000 cicli di costruzione e rimozione delle viste dell'editor senza crescita della memoria (`cycles=`).
- [x] **Step 4: Commit** `feat(pillow-talk): back panel with settings and credits` (diviso: `feat(ui)` per retro e flip comuni, `feat(pillow-talk)` per stato v3 e contenuti, poi editor).

---

### Task 9: Documentazione e verifica

**Files:**
- Modify: `src/pillow-talk/README.md`, `src/pillow-talk/docs/CONTROLS.md`, `src/pillow-talk/docs/UI_ASSETS.md`, `README.md` radice, spec §10-12 (stato dei compiti e decisioni), questo piano (compiti spuntati)

- [x] **Step 1: Aggiornare i docs** al codice reale: layout, meter e LED di clip, Wear, nastro e viti, retro, preferenze (dove vivono), come rigenerare l'header dei font (`gen_tape_fonts.py`) e cosa genera l'usura a runtime, dipendenze di sistema per Linux.
- [x] **Step 2: Verifica finale** (2026-10-21: `ctest -R "pillow_talk|fairy_ui|the_stripper"` 45/45, 0 simboli `Steinberg::*` indefiniti nel modulo)
  Run: `cmake --build <scratch> --target pillow_talk pillow_talk_tests pillow_talk_factory_test fairy_ui_tests -j2 && ctest --test-dir <scratch> -R "pillow_talk|fairy_ui" --output-on-failure`
  Expected: PASS.
- [ ] **Step 3: Verifica manuale in Reaper e Cubase** (a cura dell'utente): aspetto confrontato con la preview, apertura e chiusura 50 volte, automazione e undo, Sync, meter e clip con segnale vero, Wear Off/Light/Heavy, scrivere sul nastro, ruotare le viti, flip del retro, preferenze che persistono, HiDPI.
- [x] **Step 4: Commit** `docs(pillow-talk): editor v1 documentation`.

---

### Task 10: Scheda ROUTING sul retro

**Files:**
- Modify: retro dell'editor di Pillow Talk (`src/pillow-talk/src/ui/`), eventuale vista comune in `shared/ui`; spec §12 e questo piano

- [x] **Step 1: Scheda ROUTING** (fatta 2026-10-23, `ui/routing_diagram.h`, layout basso comune) come nella preview `pillow_rack.html` (2026-10-23): link SETTINGS, ROUTING, CREDITS; schema fisso SIGNAL FLOW e LEGEND secondo `docs/DESIGN_SYSTEM.md`, con test che prima fallisce.

---

### Task 11: Editor allineato alla preview 1000 × 470 (2026-10-21)

- [x] **Step 1:** DELAY e AUTO DUCK sulla stessa riga, SYNC nell'angolo di ciascun blocco, griglia delle note al posto di Time / Hold, pannello e retro a 1000 × 470, viti e nastri ricollocati; test aggiornati prima del codice (`test_layout`, `test_decor`, `test_back_settings`, dimensioni dell'editor). Fatto 2026-10-23.

---

### Task 12: SIZE sul retro (75 / 90 / 100 / 125 %, 2026-12-04)

Regola comune (`docs/DESIGN_SYSTEM.md`), modello Deep Throat (commit 3e47e14) e Happy Ending (994b725); spec §10.

- [x] **Step 1: Test che prima falliscono** (visti fallire: non compilavano): `test_prefs.cpp` `test_size_key` (chiave `size=`, valori sbagliati, andata e ritorno); `test_back_settings.cpp` `test_size_row` (sesta riga dopo LOOK, scelta, valori fuori campo, `scaledEditorSize`) e `test_back_layout_fits_six_rows` (geometria propria del retro); nuovo `test_editor.cpp` (`pillow_talk_editor_tests`: finestra da preferenze e fattore dell'host, vista creata dal controller, retro con la geometria propria, ridimensionamento chiesto all'host, host che rifiuta, `open()` che non rilegge SIZE). `test_factory.cpp` usa una cartella di preferenze vuota.
- [x] **Step 2: Implementare** `Prefs::size`, `kSetSize`, `ui/back_layout.h`, `scaledEditorSize(factor, size)`; editor: SIZE letta alla creazione, `applyWindowSize` / `setSize` / `loadAppearance` / `reloadAppearanceOnOpen` / `createSides`, salvataggio nel file letto, `BackView` con `kBackLayout`.
- [x] **Step 3:** `pillow_talk_render size=`; preview (righe ogni 34 px, SIZE, NOTES più in basso); README, `UI_ASSETS.md`, spec.
- [ ] **Step 4:** prova in Reaper e Cubase (ridimensionamento, rifiuto dell'host, fattore di scala, leggibilità delle righe più fitte).

---

### Task 13: Segni di richiamo comuni (2026-12-04)

Regola comune (`docs/DESIGN_SYSTEM.md`, 2026-12-04: segni di richiamo obbligatori per ogni plugin), modello The Stripper; codice comune in `shared/ui`; spec §10. Adozione negli altri plugin: `docs/superpowers/notes/recall-marks-rollout.md`.

- [x] **Step 1: Test che prima falliscono** (visti fallire: non compilavano; la misura dei suggerimenti fallita su tre testi prima di accorciarli; i test dell'editor e della geometria scritti prima del codice ma girati la prima volta col codice già scritto): `shared/ui/tests/test_recall_marks.cpp` (soglia 2 %, tratto, seme per manopola, modo, valori ripuliti, regola di caricamento, MARK NOW, Alt + doppio clic) e `test_recall_marks_view.cpp`; `test_pillow_talk.cpp` (stato v4, v1-v3 senza segni, valori ripuliti, flag, regola di caricamento, messaggio); `test_back_settings.cpp` (RECALL MARKS, MARK NOW, geometria a sei righe con suggerimenti liberi); `test_editor.cpp` (segni sul fronte, MARK NOW, SYNC, NOTES LAYER, Alt + doppio clic, modo, regola del controller, testi misurati); `test_state_module.cpp` (processor).
- [x] **Step 2: Implementare** `fairy_ui/recall_marks.h`, `RecallMarksView`; stato v4 (`Decor::recall`, `Behaviour::recallMode`, `applyRecallOnLoad` in processor e controller); editor (vista sopra l'usura, MARK NOW, RECALL MARKS, NOTES LAYER, `altDoubleClickTarget`, manopole nascoste); `ui/back_layout.h` (righe ogni 36 px da 138, colonne 254, NOTES a 364) e suggerimenti accorciati.
- [x] **Step 3:** `pillow_talk_render recall moved recall-mode= notes=`; preview (segni sulle manopole, MARK NOW, NOTES LAYER, nuova geometria del retro); README, spec.
- [ ] **Step 4:** prova in Reaper e Cubase (segni dopo il caricamento di un progetto, Alt/Ctrl + doppio clic, MARK NOW che segna il progetto modificato).

---

### Task 14: Preferenze comuni a tutta la suite (2026-12-18)

Spec della suite `docs/superpowers/specs/2026-12-18-common-prefs-design.md`, piano `docs/superpowers/plans/2026-12-18-common-prefs.md` (Task 4, Pillow Talk pilota); spec §10.

- [x] **Step 1: Test che prima falliscono** (visti fallire: `test_prefs.cpp` con `FAIL` su `test_only_size_is_kept`, gli altri non compilavano): `test_prefs.cpp`, `test_back_settings.cpp`, `test_editor.cpp`, `test_pillow_talk.cpp`; `test_state_module.cpp` adeguato (cartella delle preferenze di prova, modo dal file comune).
- [x] **Step 2: Implementare** `Prefs` con sola `size`, `SettingTarget::Common`, `selectedFor` / `applySetting` / `backContent` con `CommonPrefs`; editor con `loadCommon`, `pollCommon`, `applyCommon`, `CommonPrefsWatcher` dal timer (`kCommonPollTicks = 33`), scrittura della sola chiave della riga; `applyRecallOnLoad(stato, commonRecallMode())` in processor e controller, `getState` col modo comune; `pillow_talk_render`.
- [x] **Step 3:** README, spec, preview (suggerimento di RECALL MARKS e prima nota del retro).
- [ ] **Step 4:** prova in Reaper e Cubase (due istanze e due plugin aperti che si seguono, progetto salvato in MANUAL riaperto in AUTO); build Windows e macOS.

---

### Correzioni comuni (2026-12-09 / 10)

- [x] Rotellina del mouse sulle manopole: kit comune `b6408b0`, plugin `2da2ee3`.
- [x] Campo di testo del nastro che si ferma a 14 caratteri mentre si scrive: `8230bc7`, plugin `36c4a77`.
- [x] Tracciati dei font del nastro in file dati separati nel bundle (`Contents/Resources`), con le licenze accanto: fino a `ecd270a`.
- [ ] Prova in un host vero di rotellina (trackpad di macOS compreso) e campo del nastro; su Windows e macOS anche il caricamento dei font dal bundle.
