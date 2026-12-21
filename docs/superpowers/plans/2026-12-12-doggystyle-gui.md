# Doggystyle Editor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dare a Doggystyle un editor VSTGUI nel linguaggio comune della suite (fronte, retro con SETTINGS / ROUTING / CREDITS, scelta del modello NAM dal pannello), con preview HTML, immagini per il README e pacchetto di release funzionante.

**Architecture:** Struttura copiata da Hotline dentro `src/doggystyle/src/ui/`, con il kit `shared/ui` per tutto ciò che esiste. Dati di visualizzazione tramite parametri nascosti; stato che passa a v2 (decor e segni di richiamo); messaggi controller↔processor per decor e per il modello NAM (come lo Stripper). Il browser dei modelli NAM si sposta dallo Stripper a `shared/ui` dietro un'interfaccia per le cartelle.

**Tech Stack:** C++20, VST3 SDK, VSTGUI4, `shared/ui` (`fairy_ui`, `fairy_ui_widgets`), `shared/nam_drive`, CMake/CTest.

**Spec:** `docs/superpowers/specs/2026-12-12-doggystyle-gui-design.md` (poi anche `docs/superpowers/specs/2026-10-09-doggystyle-design.md` e `docs/DESIGN_SYSTEM.md`). **Modelli da copiare:** `src/hotline` (struttura, display, stato, CMake, render) e `src/the-stripper` (modello NAM).

## Global Constraints

- Pannello **1000 × 470**; retro `Back::kShort`; titoli dei riquadri sul bordo basso; IN in alto a destra dei moduli; tutto il testo visibile in **inglese**.
- 15 parametri, ID invariati (`params.h`, `kNumParams == 15`); nessuna modifica al suono: OVERSAMPLING e SET restano fuori.
- Versione del plugin **0.1.0** (`version.h` e `project(...)` invariati).
- Bundle `Doggystyle.vst3`; font del nastro come file dati in `Contents/Resources` (`fairy_ui_add_tape_fonts`), mai compilati nel binario.
- Parametri di visualizzazione `kMeterBase = 1000`, `kIsReadOnly | kIsHidden`, scrittura a ~16 ms, nessuna allocazione nel thread audio.
- Cartelle dei modelli **per utente** (`Common.prefs` dal 2026-12-18, prima `Doggystyle.prefs`), non nello stato.
- Nessun nome o marchio commerciale in UI, commenti, documenti nuovi e messaggi di commit; nessuna riga `Co-Authored-By`; messaggi di commit in inglese `tipo(scope): descrizione`.
- Si lavora su `pre-release` nel checkout principale; stage dei file per nome; **nessun push** finché l'utente non lo chiede.
- Build in una cartella scratch fuori dal repo: `cmake -S . -B <scratch>/build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON`, `-j2`, solo i target citati, uno alla volta quelli con VSTGUI. Il test viene scritto prima del codice e visto fallire.
- Spec e piano (italiano) si aggiornano nello stesso commit di ogni decisione; si spuntano i passi a compito finito.
- Il rapporto di ogni compito dichiara cosa non è stato verificato (host reali, Windows, macOS).

## Review Focus

- NaN, infiniti e blocchi da 0 o 1 campione nel nuovo codice di visualizzazione e nei getter di riduzione: nessun crash, valori sempre finiti (Task 2, 3).
- Stato v1 (senza decor), troncato, con testi o angoli corrotti, con flag dei segni diverso da 0/1: v1 si carica con default, il resto è rifiutato intero (Task 4).
- Percorso del modello non ASCII o lungo più di 4096 byte, modello inesistente, file non `.nam`: la striscia mostra l'errore e il NAM lascia passare il segnale (Task 5).
- Elaborazione ferma (host che non chiama `process`): i meter tornano neutri dopo ~0,5 s, il primo valore che arriva si mostra subito (Task 3, 7).
- Bypass globale: segnale identico e controlli attenuati tranne Bypass e meter IN/OUT (Task 6, 7).
- SIZE rifiutata dall'host: finestra e zoom restano, la scelta resta salvata (Task 7).
- Cartella dei modelli con migliaia di file o cicli di link: la scansione ha limiti (Task 1).
- `release.py pack` su un bundle senza font o senza licenze: rifiuta (Task 9).

---

### Task 1: Browser dei modelli in `shared/ui`

**Files:**
- Create: `shared/ui/include/fairy_ui/model_source.h`, `fairy_ui/browser_widgets.h`, `fairy_ui/model_browser.h`, `fairy_ui/user_dirs.h`, `shared/ui/src/browser_widgets.cpp`, `shared/ui/src/model_browser.cpp`, `shared/ui/tests/test_model_source.cpp`
- Modify: `shared/ui/CMakeLists.txt`, `src/the-stripper/CMakeLists.txt`, `src/the-stripper/src/ui/editor.cpp`, `src/the-stripper/src/preferences.h`
- Delete (con `git mv`): `src/the-stripper/src/ui/{model_source.h,browser_widgets.h,browser_widgets.cpp,model_browser.h,model_browser.cpp}`, `src/the-stripper/tests/test_model_source.cpp`
- Resta nello Stripper: `ui/model_strip.*` (dipende da `tape_kit.h`).

**Interfaces:**
- Produces, namespace `FairyTapes::Ui`: tutto ciò che oggi sta in `model_source.h` (`ModelEntry`, `scanFolders`, `filterModels`, `stripTooltip`, `displayName`, `toUtf8`, `fromUtf8`, `hasNamExtension`, `utf8Length`), `PushButton`, `ListBox`, e
  - `struct ModelFolderStore { std::function<std::optional<std::vector<std::string>>()> load; std::function<void(const std::vector<std::string>&)> save; };` (`load` ritorna `std::nullopt` se l'utente non ha mai toccato l'elenco: allora il browser propone `defaultFolders()`).
  - `ModelBrowser(const CRect& frameSize, std::string loadedPath, ModelFolderStore store)` con `onLoad(const std::string&)`, `onClose()`, `poll()` come oggi; `defaultFolders()` resta nel browser e usa `userHome()`.
  - `fairy_ui/user_dirs.h`: `std::filesystem::path userHomeFrom(...)` e `userHome()` (stesse firme di oggi in `preferences.h`).
- Consumes: `fairy_ui/tape_font.h`, `fairy_ui/draw_util.h`.

- [x] **Step 1: Baseline.** Costruire `the_stripper`, `the_stripper_tests`, `the_stripper_model_source_tests`, `the_stripper_preferences_tests` e salvare l'esito di `ctest -R the_stripper`. Expected: PASS.
- [x] **Step 2: `git mv` dei file** e cambio di namespace in `FairyTapes::Ui`; `test_model_source.cpp` passa in `shared/ui/tests` come target `fairy_ui_model_source_tests` (link `fairy_ui fairy_ui_tape_fonts_preload`), con `using namespace FairyTapes::Ui`. Le funzioni `userHome*` si spostano in `user_dirs.h`; `preferences.h` le richiama con `using`, così `test_preferences.cpp` resta invariato.
- [x] **Step 3: Interfaccia delle cartelle.** `ModelBrowser` smette di includere `preferences.h`: `sharedFolders()` e `saveSharedFolders()` diventano le due funzioni di `ModelFolderStore`; con `load()` = `std::nullopt` il browser propone `defaultFolders()` come oggi.
- [x] **Step 4: Stripper.** `editor.cpp` crea il browser con uno store che usa `loadPreferences` / `savePreferences` su `preferencesPath("TheStripper")` e i campi `modelFoldersConfigured` / `modelFolders`. CMake: i `.cpp` spostati entrano in `fairy_ui_widgets`; il modulo dello Stripper non li elenca più.
- [x] **Step 5: Test.** In `fairy_ui_model_source_tests` un nuovo `test_scan_stops_at_limits` (cartella con più di `maxEntries` file e una catena più profonda di `maxDepth`: la scansione si ferma e restituisce al più `maxEntries` voci) e `test_scan_survives_symlink_loop` (link ciclico: termina). Eseguire.
  Run: `ctest -R "fairy_ui_model_source|the_stripper" --output-on-failure`
  Expected: PASS, gli stessi test dello Stripper di prima (18/18 più i nuovi).
- [x] **Step 6: Commit** `refactor(ui): model browser moves to shared/ui behind a folder store`; aggiungere a `THIRD_PARTY.md`/docs nulla (solo codice nostro). Aggiornare nel piano dello Stripper una riga "browser spostato in `shared/ui`".
- Nota (2026-12-12): `PushButton` esiste già in `fairy_ui/back_widgets.h` con un altro disegno: il pulsante del popup si chiama `BrowserButton`. La baseline dello Stripper era 17/17 (non 18); dopo lo spostamento 16 `the_stripper_*` + `fairy_ui_model_source_tests`. I due test nuovi sulla scansione passavano già (i limiti esistevano).

---

### Task 2: Riduzione di guadagno per ramo

**Files:**
- Modify: `src/doggystyle/src/dsp/slap_comp.{h,cpp}`, `dsp/thump_comp.{h,cpp}`, `dsp/parallel_comp.{h,cpp}`, `src/chain.{h,cpp}`, `src/doggystyle/tests/test_doggystyle.cpp`

**Interfaces:**
- Produces: `float SlapComp::takeMaxReductionDb()`, `float ThumpComp::takeMaxReductionDb()` (massimo, ≥ 0, della riduzione nel blocco, **prima del Blend e prima del make-up**; riporta a 0 dopo la lettura), `ParallelComp::takeReductionDb() -> struct BranchReduction { float slapDb, thumpDb; }`, `Chain::takeReductionDb() -> BranchReduction`. Una riga di `reductionDb` nel ciclo per campione è l'unico punto di raccolta (`slap_comp.cpp`: dopo `reductionDb = over > 0 ? over * slope_ : 0`; `thump_comp.cpp`: dopo `reductionDb = kFastShare * fastDb_ + ...`).

- [x] **Step 1: Test che passa prima e dopo (rete).** `test_output_unchanged_by_reduction_readout`: segnale deterministico (rumore da seed fisso a -12 dBFS per 2 s e clic a 120 BPM, 48 kHz, parametri di default e `Amount` 0,8); si calcola un checksum dell'uscita di `Chain` e lo si confronta con il valore costante annotato nel test, preso **prima** di toccare il DSP. Eseguirlo e annotare il valore.
- [x] **Step 2: Test nuovi che falliscono.** `test_reduction_zero_on_silence`, `test_reduction_grows_with_amount` (Amount 0.2 → 0.8, riduzione maggiore per entrambi i rami), `test_reduction_taken_once` (seconda lettura senza audio = 0), `test_reduction_finite_on_nan_input` (ingresso NaN: valore finito e ≥ 0), `test_reduction_zero_and_one_sample_blocks`.
  Run: `cmake --build <scratch>/build --target doggystyle_tests && ctest -R doggystyle_tests`
  Expected: errore di compilazione (getter mancanti).
- [x] **Step 3: Implementare i getter** come nell'Interfaces; nessuna allocazione, nessun cambio al calcolo del guadagno.
- [x] **Step 4: Eseguire.** Expected: PASS compreso il checksum del Step 1 (identico).
- [x] **Step 5: Commit** `feat(doggystyle): report the gain reduction of each branch`.

---

### Task 3: Parametri di visualizzazione

**Files:**
- Create: `src/doggystyle/src/display.h`
- Modify: `src/doggystyle/src/params.h`, `processor.{h,cpp}`, `controller.{h,cpp}`, `tests/test_doggystyle.cpp`, `tests/test_module.cpp`

**Interfaces:**
- Produces in `params.h`: `constexpr ParamID kMeterBase = 1000; enum DisplayID : ParamID { kMeterInL = kMeterBase, kMeterInR, kMeterOutL, kMeterOutR, kReductionSlap, kReductionThump, kClipIn, kClipOut, kClearClips, kNumDisplayIDs };` `kMeterMinDb = -60`, `kMeterMaxDb = 6`, `kReductionMaxDb = 24`; `meterNormFromDb(double)` / `meterDbFromNorm(double)` (lineari, clamp, NaN → 0), `reductionNormFromDb(double)` / `reductionDbFromNorm(double)` (0..24 dB → 0..1).
- Produces in `display.h` (copia di `src/hotline/src/display.h`): `DisplayRateLimiter { prepare(double sampleRate); bool advance(int numSamples); }` (16 ms), `struct DisplayValues { float inPeakDb[2], outPeakDb[2]; float slapReductionDb, thumpReductionDb; bool clipIn, clipOut; }`, `DisplayAccumulator { add(const DisplayValues&); DisplayValues take(); clearClips(); }` (massimo dei picchi e delle riduzioni, OR dei clip).
- Controller: registra i display con `kIsReadOnly | kIsHidden` (`kClearClips`: solo `kIsHidden`, step 1); `setParamNormalized` conta in `std::atomic<uint32_t> displayBeat_` ogni scrittura di un ID in `[kMeterBase, kClearClips)`; `uint32_t displayBeat() const`.
- Processor: dopo `chain_.process`, accumula picchi in/out (su `in`/`out` del blocco), clip (|x| ≥ 1.0) e `chain_.takeReductionDb()`; scrive i punti di uscita quando il limitatore lo consente; `kClearClips ≥ 0.5` azzera i flag dei clip (picchi e riduzioni restano) e risponde con 0.

- [x] **Step 1: Test che falliscono** (`test_doggystyle.cpp`): `test_display_ids_after_params` (nessuna sovrapposizione con `kNumParams`), `test_meter_norm_roundtrip`, `test_reduction_norm_endpoints` (0 dB → 0, 24 dB → 1, NaN → 0), `test_rate_limiter_every_16ms` (a 48 kHz blocchi da 64: una scrittura ogni 12 blocchi, la prima subito), `test_accumulator_max_and_clear`, `test_accumulator_no_allocation` (contatore di `operator new` attorno a `add`/`take`).
- [x] **Step 2: Test sul modulo vero** (`test_module.cpp`): `test_display_params_written_and_hidden` (dopo 40 blocchi con un seno a -6 dBFS i punti di `kMeterInL` e `kMeterOutL` arrivano e sono > 0; i parametri nascosti non hanno `kCanAutomate`), `test_clear_clips_resets_and_acks`, `test_display_values_finite_on_nan` (un blocco NaN non produce NaN nei punti scritti).
  Run: `cmake --build <scratch>/build --target doggystyle_tests doggystyle_module_test && ctest -R doggystyle --output-on-failure`
  Expected: FAIL.
- [x] **Step 3: Implementare** secondo le Interfaces. Il suono non cambia: il test del checksum del Task 2 resta verde.
- [x] **Step 4: Eseguire.** Expected: PASS.
- [x] **Step 5: Commit** `feat(doggystyle): display parameters for meters, branch reduction and clips`.

---

### Task 4: Stato v2, decor e messaggio "Decor"

**Files:**
- Create: `src/doggystyle/src/state_stream.h`, `src/doggystyle/src/messages.h`
- Modify: `src/doggystyle/src/state.h`, `processor.{h,cpp}`, `controller.{h,cpp}`, `tests/test_doggystyle.cpp`; Create: `tests/test_state_module.cpp`, `CMakeLists.txt`

**Interfaces:**
- Produces in `state.h` (copia adattata di `src/hotline/src/state.h`; costanti `kNumScrews = 4`, `kMaxTapeTexts = 6`, `kMaxTapeChars = 14`, `kMaxStoredTexts = 64`, `kMaxStoredTextBytes = 256`): `kStateVersion = 2`; `struct Behaviour { uint32_t recallMode = 0; }`; `using RecallMarks = FairyTapes::Ui::RecallMarks<kNumParams>;` `struct Decor { uint32_t seed = 0; float screwAngles[kNumScrews]; std::vector<std::string> tapeTexts; Behaviour behaviour; RecallMarks recall; };` `struct PluginState { double params[kNumParams]; std::string modelPath; Decor decor; };` `defaultState`, `sanitizeDecor(Decor&, const double* params = nullptr)`, `newRandomSeed()`, `ensureSeed(Decor&)`, `serializeState(const PluginState&, std::vector<uint8_t>&)`, `deserializeState(const uint8_t*, size_t, PluginState&)`, `applyRecallOnLoad(PluginState&)`, `serializeDecor` / `deserializeDecor`.
- Layout v2 (little endian): il v1 di oggi (versione, 15 `double`, `int32` lunghezza + percorso), poi `uint32` seme, 4 × `float32` angoli, `uint32` numero di testi (per testo `uint32` lunghezza + byte), `uint32` recallMode, `uint32` flag (0/1, altro = rifiuto), 15 `double` dei segni. Il v1 si carica con decor di default e senza segni; il resto di ciò che Hotline sanifica vale uguale (angoli finiti in [0,360), testi ASCII ≤ 14 caratteri, un testo per posto).
- `messages.h`: `kMsgDecor = "Decor"`, `encodeDecorMessage(Msg*, const Decor&)`, `decodeDecorMessage(Msg*, Decor&)`. `state_stream.h`: `readStateBytes(IBStream*, std::vector<uint8_t>&)`.
- Processor / Controller (come Hotline): `ensureSeed` in costruzione, `setState`/`getState` col v2, `connect` e `notify` per il messaggio, `sendDecor`; controller `decor()`, `editDecor(Decor)` (che chiama `setDirty(true)`), `decorRevision()`.

- [x] **Step 1: Test che falliscono** (`test_doggystyle.cpp`, con le macro esistenti): `test_state_v1_loads_with_default_decor`, `test_state_v2_roundtrip` (parametri, percorso non ASCII, seme, angoli, testi, segni), `test_state_rejects_bad_recall_flag`, `test_state_rejects_truncated`, `test_state_sanitizes_angles_and_texts`, `test_ensure_seed_never_zero`, `test_decor_message_roundtrip_and_oversize_rejected`, `test_apply_recall_on_load_auto_marks_loaded_values`.
- [x] **Step 2: `test_state_module.cpp`** (classi host dell'SDK come `hotline_state_module_test`): `test_set_state_v1_then_get_state_is_v2_with_seed`, `test_decor_message_reaches_controller`. Target `doggystyle_state_module_test` (SKIP 77, dipende da `doggystyle`).
  Run: `cmake --build <scratch>/build --target doggystyle_tests doggystyle_state_module_test doggystyle && ctest -R doggystyle --output-on-failure`
  Expected: FAIL.
- [x] **Step 3: Implementare** secondo le Interfaces; i test di stato v1 esistenti restano verdi (il v1 si legge ancora).
- [x] **Step 4: Eseguire.** Expected: PASS.
- [x] **Step 5: Commit** `feat(doggystyle): state v2 with decor and recall marks, Decor message`.

---

### Task 5: Modello NAM: messaggi e stato di caricamento

**Files:**
- Modify: `src/doggystyle/src/messages.h`, `processor.{h,cpp}`, `controller.{h,cpp}`, `tests/test_doggystyle.cpp`, `tests/test_module.cpp`

**Interfaces:**
- Produces in `messages.h` (copia adattata da `src/the-stripper/src/messages.h`): `kMsgLoadModel = "LoadModel"`, `kMsgModelStatus = "ModelStatus"`, `kMaxMessageString = 4096`, `struct ModelStatus { int state; std::string name, error; bool gpu; }` (state 0 nessuno, 1 in caricamento, 2 caricato, 3 errore), `encodeLoadMessage` / `decodeLoadMessage` / `encodeStatusMessage` / `decodeStatusMessage`.
- Processor: `notify` per `LoadModel` → `requestModel(path)` e `sendModelStatus()`; `connect` e il callback di `NamDrive::setLoadCallback` mandano lo stato; il percorso dello stato vince su `doggystyle.json` come oggi. Controller: `requestModelLoad(const std::string&)`, `modelPath()`, `modelName()`, `modelError()`, `modelGpu()`, `modelState()`; `setComponentState` legge il percorso del v1/v2.

- [x] **Step 1: Test che falliscono:** `test_load_message_roundtrip_non_ascii_and_oversize_rejected`, `test_status_message_roundtrip`, `test_controller_model_state_follows_status` (con messaggi finti come i test dello Stripper), nel modulo vero `test_load_model_message_loads_fixture` (fixture `linear_delay3.nam`: stato Loaded, nome corretto), `test_missing_file_reports_error_and_passes_signal` (uscita uguale a quella senza NAM), `test_empty_path_unloads`.
  Expected: FAIL.
- [x] **Step 2: Implementare** secondo le Interfaces; nessun cambio al comportamento di oggi senza editor.
- [x] **Step 3: Eseguire.** Run: `ctest -R doggystyle --output-on-failure`. Expected: PASS.
- [x] **Step 4: Commit** `feat(doggystyle): NAM model load and status messages`.

---

### Task 6: Preview HTML (si ferma per l'utente)

**Files:**
- Create: `src/doggystyle/docs/mockups/doggystyle_rack.html`
- Modify: `docs/mockups/render_previews.js`, `docs/mockups/index.html`

**Interfaces:**
- Produces: la preview 1000 × 470 con fronte (`#ui`), retro (`#back`, `#card`, `showTab(k)`), come `src/hotline/docs/mockups/hotline_rack.html` (stesso modello di funzioni `box`, `knob`, `btn`, `choice`, `byp`, wear, viti, nastri, segni di richiamo, SIZE). Riquadri e posizioni sono quelli proposti nel §5 della spec: riga 1 INPUT, LEVEL, OUTPUT; riga 2 SLAP, BLEND, THUMP, NAM; Slap Ratio come `RackLitChoice` a cinque facce (4, 8, 12, 20, ALL); due righe di riduzione GR (SLAP e THUMP); striscia del modello nel riquadro NAM; schede SETTINGS, ROUTING, CREDITS.

- [x] **Step 1: Scrivere la preview** partendo da `hotline_rack.html`; chiavi di `localStorage` proprie del plugin (`dg_*`) tranne `st_wear` come negli altri; coordinate dei moduli: l'IN a `(x+w−29, y+38)`, contenuti dei moduli −12 px in y, regole di `DESIGN_SYSTEM.md`.
- [x] **Step 2: Registrarla:** voce `'doggystyle'` in `PREVIEWS` di `render_previews.js` e riga in `MAIN` di `docs/mockups/index.html`.
- [x] **Step 3: Controllo a occhio** in un server locale (`python3 -m http.server`) e render (`node docs/mockups/render_previews.js http://localhost:8765/ panel`): niente testo fuori dai riquadri, nessuna sovrapposizione, retro corretto in tutte e tre le schede.
- [x] **Step 4: Commit** `docs(doggystyle): rack preview`.
- [x] **Step 5: STOP.** Mostrare `panel.png` all'utente e chiedere conferma di disposizione e Slap Ratio (facce o ciclo); le correzioni si fanno nella preview prima di passare al Task 7. Registrare la decisione nella spec (§12).

---

### Task 7: Parti pure della UI

**Files:**
- Create in `src/doggystyle/src/ui/`: `editor_size.h`, `layout.h`, `decor.{h,cpp}`, `screw_angles.h`, `tapes.h`, `prefs.{h,cpp}`, `back_layout.h`, `back_settings.h`, `credits.h`, `routing_diagram.h`
- Create: `src/doggystyle/tests/test_decor.cpp`, `tests/test_back.cpp`, `tests/test_layout.cpp`
- Modify: `src/doggystyle/CMakeLists.txt`

**Interfaces:**
- Produces (copie adattate dei file omonimi di `src/hotline/src/ui/`, namespace `FairyTapes::Doggystyle::Ui`): `kEditorWidth = 1000`, `kEditorHeight = 470`, `scaledEditorSize`; in `layout.h` le tabelle `kBoxes`, `kControls` (ogni controllo con `id`, `kind`, `rect`, nome, scala, LED), `kMeterRows`, `kClips`, `silkscreenItems()` (con `steps` e `defaultStep` per Slap Ratio), `kScrewPos`, `kTapeSlots` (6), regole di attenuazione (`dimmedBy(id, bypass, namOn)`), `recallKnobs()`, `panelValueText(id, norm)` per i valori stampati (stessa funzione di `formatParam` del controller); `Prefs {size}` con `parsePrefs`, `serializePrefs`, `loadPrefs`, `savePrefs`, `prefsPath()` (`Doggystyle.prefs`; wear, notes, caratteri, RECALL MARKS e cartelle dei modelli stanno in `Common.prefs`, Task 10); `back_settings.h` con `backContent(const CommonPrefs&, const Prefs&)`, `applySetting` (BEHAVIOUR: RECALL MARKS dal file comune, MARK NOW e il pulsante MODEL FOLDERS che apre il browser dei modelli sulla gestione delle cartelle); `routing_diagram.h` col percorso della spec §7; `credits.h` solo con componenti usati davvero.

- [x] **Step 1: Test che falliscono:** `test_layout.cpp`: `test_every_param_in_one_control` (i 15 ID compaiono una volta sola), `test_rects_inside_panel_and_box`, `test_no_overlap_between_controls`, `test_in_button_position`, `test_dimming_rules` (NAM spento attenua il proprio riquadro; Bypass attenua tutto tranne Bypass e meter IN/OUT con i clip); `test_decor.cpp`: layout dell'usura dal seme, viti, testi dei nastri (come `hotline_decor_tests`), `test_prefs_roundtrip_defaults_on_bad_values`, `test_prefs_model_folders_cap_and_configured_flag`; `test_back.cpp`: `test_back_content_valid` (`backContentProblems` vuoto), `test_settings_rows_and_size_options`, `test_credits_list_only_used_components`, `test_routing_diagram_blocks_in_engine_order`.
  Run: `cmake --build <scratch>/build --target doggystyle_layout_tests doggystyle_decor_tests doggystyle_back_tests`
  Expected: errore di compilazione.
- [x] **Step 2: Implementare** i file (parte pura, senza VSTGUI; `decor.cpp` e `prefs.cpp` non includono VSTGUI) e i target di test in CMake (link `fairy_ui`, `fairy_ui_tape_fonts_preload` per i decor).
- [x] **Step 3: Eseguire.** Run: `ctest -R "doggystyle_(layout|decor|back)" --output-on-failure`. Expected: PASS.
- [x] **Step 4: Commit** `feat(doggystyle): editor layout, decor, preferences and back content`.

**Esito e note per il Task 8:** il layout riproduce la preview del 2026-12-12 (approvata dall'utente), con tre ritocchi ai posti dei nastri, fatti anche in `GEO.tapeSlots` della preview perché il test dei nastri mostrava un tocco con i puntini delle scale: slot 1 `[139,103.5,25,1]`, slot 2 `[800,103.5,25,1]`, slot 4 `[265,283,22,2]`. Slap Ratio non è una manopola a passi: `silkscreenItems()` stampa solo la scritta `RATIO` (`PrintKind::Label`, base 382) e il valore (`panelValueText`, base `kRatioValueY` = 397,5) lo mette l'editor; le facce sono 44 × 14 con passo 16, quindi `RackLitChoice` (che oggi usa `Rack::kLitFaceHeight` = 20) deve poter prendere l'altezza della faccia. `panelValueText` stampa le unità del pannello (`dB`, `%`, `ms`, `Hz`), i numeri sono quelli di `params.h`. `kSetModelFolders` (pulsante `FOLDERS…`) non ha preferenza né comportamento dietro: lo collega l'editor al browser dei modelli (gestione cartelle) con `ModelFolderStore` su `Prefs::modelFolders`.

---

### Task 8: Editor VSTGUI

**Files:**
- Create in `src/doggystyle/src/ui/`: `editor.{h,cpp}`, `panel_view.{h,cpp}`, `tape_view.{h,cpp}`, `model_strip.{h,cpp}`; Create: `src/doggystyle/tests/test_editor.cpp`, `tests/test_ui.cpp`, `tests/test_factory.cpp`
- Modify: `src/doggystyle/src/controller.{h,cpp}` (`createView`, `getParamStringByValue`/`ByString` = `formatParam`), `src/doggystyle/CMakeLists.txt` (fonts, grain, link `fairy_ui fairy_ui_widgets`, editor test targets, nota "No Contents/Resources" tolta), `src/doggystyle/src/plug.cpp` se serve

**Interfaces:**
- Produces: `class Editor : VSTGUIEditor, IPlugViewContentScaleSupport, IControlListener` costruito come `src/hotline/src/ui/editor.cpp` (ordine dei livelli del §5 della spec; `RackKnob` per le 12 manopole, `RackLitChoice` per Slap Ratio, `RackToggle` per Bypass e NAM IN invertito, `MeterBar` per IN/OUT e per le due righe di riduzione, `ClipLed`, `RecallMarksView`, `WearView`, `ScrewView`, `TapeView`, `ModelStrip`, `BackView` + `PanelFlip`). `ModelStrip(const CRect&)` con `setModel(Kind, std::string)`, `onClick` (copia adattata di quella dello Stripper, con il `tape_kit` di Doggystyle, cioè `fairy_ui/tape_draw.h` + `ui/tapes.h`). Il clic sulla striscia apre `FairyTapes::Ui::ModelBrowser` con uno `ModelFolderStore` su `Common.prefs`; `onLoad` chiama `controller->requestModelLoad(path)`. Display: timer UI da 30 ms; `displayBeat` fermo per 17 giri → valori neutri (stessa logica di Deep Throat: `kDisplayStaleRuns = 17`); i valori di riduzione si mostrano solo senza Bypass. Rotella, campo del nastro a 14 caratteri (`LimitedTextEdit`), SIZE (`resizeView`), segni di richiamo e MARK NOW come in Hotline.

- [x] **Step 1: Test che falliscono** (`test_editor.cpp`, solo Linux, con un `Controller` reale e struct amica `EditorTest`, come `hotline_editor_tests`): `test_every_param_bound_to_one_control`, `test_controls_follow_host_values`, `test_user_edit_calls_begin_perform_end`, `test_slap_ratio_faces_follow_steps`, `test_nam_in_is_inverse_of_nam_bypass`, `test_meters_follow_display_params`, `test_stale_display_goes_neutral_and_recovers`, `test_bypass_dims_all_but_bypass_and_io_meters`, `test_clip_click_sends_clear`, `test_model_strip_states` (nessun modello, in caricamento, caricato, errore), `test_open_close_refcounts_clean`, `test_wear_level_and_seed_change_marks`, `test_recall_marks_and_mark_now`, `test_size_rejected_by_host_keeps_window`, `test_tape_field_stops_at_14_chars`, `test_wheel_moves_knob_and_steps_ratio`, `test_hidden_params_not_automatable`; `test_factory.cpp` (come `hotline_factory_test`): crea la vista dal modulo vero; `test_ui.cpp`: geometria della manopola Blend grande.
  Run: `cmake --build <scratch>/build --target doggystyle_editor_tests` (uno alla volta, `-j2`)
  Expected: FAIL (editor mancante).
- [x] **Step 2: Implementare** viste ed editor; `plug.cpp`/controller espongono `createView("editor")`.
- [x] **Step 3: Eseguire** `doggystyle_editor_tests`, `doggystyle_ui_tests`, `doggystyle_factory_test`, poi `doggystyle` (modulo) e `doggystyle_module_test`, `doggystyle_state_module_test`. Expected: PASS.
- [x] **Step 4: Commit** `feat(doggystyle): VSTGUI editor`.

---

### Task 9: Render, immagini, release e documenti

**Files:**
- Create: `src/doggystyle/tools/render_editor.cpp`, `src/doggystyle/docs/images/panel.png`, `routing.png`
- Modify: `src/doggystyle/CMakeLists.txt` (target `doggystyle_render`, `EXCLUDE_FROM_ALL`), `src/doggystyle/README.md`, `src/doggystyle/docs/CONTROLS.md`, `docs/superpowers/specs/2026-10-09-doggystyle-design.md` (§1 "nessuna GUI" → vedi spec dell'editor; §10 chiusa la decisione sul pacchetto di release), `docs/superpowers/specs/2026-12-12-doggystyle-gui-design.md` (stato), `CLAUDE.md` (puntatore a spec e piano), `README.md` radice, `THIRD_PARTY.md` se cambiano componenti

**Interfaces:**
- Produces: `doggystyle_render out.png [bypass] [namoff] [meters] [clips] [wear=off|light|heavy] [seed=N] [tape<slot>=<text>] [back=settings|routing|credits] [flip=0..1] [size=75|90|100|125] [recall] [moved] [notes=hide|show]` (stessa struttura `EditorPreview` di Hotline).

- [x] **Step 1: Render** del fronte e delle tre schede; confronto a occhio con la preview (dichiarato come tale); regolare le differenze nell'editor, non nella preview.
- [x] **Step 2: Immagini del README** (fatto con `doggystyle_render`, il vero editor fuori schermo, perché `render_previews.js` non girava: Playwright e server locale assenti; dichiarato nel commit e nel README); README del plugin nello schema comune (presentazione, stato, quando usarlo, schema del segnale con `routing.png`, controlli, editor, build, note tecniche, codice di terzi e licenze, documenti), in inglese; `CONTROLS.md` aggiornato (NAM dal pannello, `doggystyle.json` come ripiego).
- [x] **Step 3: Release.** Test (python) che `release.py pack` accetta il bundle di Doggystyle con font e licenze e rifiuta quello senza (estendere `tools/release/test_release.py`): `python -m pytest tools/release`. Costruire `doggystyle`, eseguire `release.py pack` in una cartella scratch e verificare il contenuto dello zip (`Doggystyle-0.1.0-linux.zip`). Expected: PASS e zip con bundle, `LICENSE`, `THIRD_PARTY.md`, `LICENSES/`.
- [x] **Step 4: Controllo licenze e della regola commerciale:** `tools/license-compliance-checker/check-licenses --path .`; ricerca nei file nuovi di nomi di plugin o marchi commerciali (nessuno ammesso).
- [x] **Step 5: Documenti allineati** (spec, piano spuntato, README radice, `CLAUDE.md`), poi la suite completa di Doggystyle, dello Stripper e di `shared/ui` toccati: `ctest -R "doggystyle|the_stripper|fairy_ui|nam_drive"`. Expected: tutto verde.
- [x] **Step 6: Commit** `feat(doggystyle): render tool, README images and release check`, più `docs(doggystyle): editor documents aligned`.
- [ ] **Step 7: Prova in host (a cura dell'utente):** Reaper e Cubase, apertura e chiusura ripetute, automazione, meter con segnale vero, scelta del modello, SIZE, segni di richiamo; build Windows e macOS alla prima CI su `master`. Resta aperto nel piano.

Note di chiusura (2026-12-12): nel Task 9 sono emersi e risolti due difetti dell'editor, la seconda riga di nota della LEGEND sul bordo e la striscia dopo `Path too long` (vedi spec dell'editor §12). The Stripper ricostruito e verificato dopo la modifica di `RackLitChoice` (`ctest`: 56/56 con Doggystyle, Stripper, `fairy_ui` e `nam_drive`). Lo Step 7 resta aperto: è dell'utente.

### Revisione dei minori (2026-12-12)

- [x] Thread della scansione dei modelli in `shared/ui` (`ModelScan`): mai staccato, annullato e atteso alla chiusura del browser (spec §12); vale anche per The Stripper.
- [x] Striscia del modello: "<nome> kept" da `modelPath()` del controller, resta dopo una riapertura (spec §12); l'harness dei test usa i passi veri di `open()` (senza finestra) e il vero `close()`.
- [x] `modelPath_` del processor protetto da `modelMutex_` (fuori dal thread audio), in Doggystyle e in The Stripper (spec §12).
- [x] Preferenze: BOM UTF-8 saltato, cartelle dei modelli senza doppioni, file temporaneo unico per ogni salvataggio (spec §12); test dei due scrittori tollerante su Windows (fix round 1).
- [x] Test dei nastri esteso a ogni scritta del fronte (scala LEVEL, sigle, GR, RATIO, BYPASS / IN, sigle dei motori, titoli): nessuna sovrapposizione, posti invariati (spec §12).
- [x] Fix round 1: "<nome> kept" dal `keptModelName()` del controller, salvato solo se il modello era caricato; scansione che fallisce = scansione vuota; rischio residuo del `join` su un mount appeso documentato; test di concorrenza dichiarati probabilistici, prova TSan per Doggystyle e The Stripper (spec §12).

### Task 10 (2026-12-18): preferenze comuni a tutta la suite, cartelle dei modelli comprese

Spec della suite `docs/superpowers/specs/2026-12-18-common-prefs-design.md`, piano `docs/superpowers/plans/2026-12-18-common-prefs.md` (Task 8); spec del plugin §12.

- [x] **Test prima, visti fallire** (non compilavano o `FAIL`): `test_back.cpp`, `test_decor.cpp` (`test_only_size_is_kept`), `test_doggystyle.cpp` (`applyRecallOnLoad` a due argomenti), `test_controller.cpp` (`test_component_state_takes_the_marks_mode_from_common_prefs`), `test_editor.cpp` (file comune, editor che seguono il file, editor non aggiornato in due scenari, file cancellato, riga RECALL MARKS, caricamento di controller e processor, `getState`, `test_model_folders_live_in_common`, `test_changing_a_setting_keeps_the_folders`), `test_state_module.cpp` (cartella delle preferenze di prova, modo dal file comune). Controprova di mutazione sul test dell'editor non aggiornato (`x = c` nella funzione di modifica): fallisce in entrambi gli scenari e anche `test_changing_a_setting_keeps_the_folders`.
- [x] `Prefs` con sola `size`; `applySetting(key, index, CommonPrefs&, Prefs&)`; `modelFolderStore()` legge `loadCommonPrefs` e salva solo le cartelle con `updateCommonPrefs`; il blocco che rileggeva il file per non perdere le cartelle è tolto; editor con `loadCommon`, `pollCommon`, `applyCommon`, `applyRecallRow` e `CommonPrefsWatcher` dal timer (`kCommonPollTicks = 33`); RECALL MARKS non passa da `editDecor`; `applyRecallOnLoad(PluginState&, RecallMode)` in processor e controller, `getState` col modo comune; `doggystyle_editor_tests` compila anche `processor.cpp` (e `chain`, `model_config`, i tre DSP, `nam_drive`); `doggystyle_render` con `recall-mode=` e `Common.prefs` mai letto né scritto.
- [x] README, spec, preview (suggerimento di RECALL MARKS e prime due note del retro), `docs/CONTROLS.md`.
- [ ] Prova in Reaper e Cubase (due istanze e due plugin aperti che si seguono, cartelle condivise con The Stripper, progetto salvato in MANUAL riaperto in AUTO); build Windows e macOS.

### Task 11 (2026-12-19): NAM spento per ora

Decisione dell'utente; spec del plugin §12, spec della suite `2026-12-18-common-prefs-design.md` §10, piano della suite Task 11.

- [x] **Test prima, visti fallire:** `test_doggystyle.cpp` (`test_chain_runs_the_loaded_model_only_when_nam_is_on` legato alla costante, `test_nam_stage_follows_the_availability`), `test_layout.cpp` (IN attenuato), `test_back.cpp` (FOLDERS... disabilitato), `test_editor.cpp` (`test_nam_in_is_inert`, striscia e FOLDERS... senza clic, browser aperto dal test per le prove del browser), `test_state_module.cpp` (`test_processor_nam_stays_off`), `test_module.cpp` (`test_nam_unavailable_loads_nothing`; i tre test di caricamento legati alla costante).
- [x] `kNamEnabled = false` e `namStageOn` in `src/params.h`; `chain.cpp`, `processor.cpp` (`loadModel`), `ui/layout.h` (`dimmedBy`), `ui/back_settings.h`, `ui/model_strip.cpp`, `ui/editor.cpp`.
- [x] Preview (IN spento e attenuato, striscia `No model`, FOLDERS... disabilitato), `panel.png` rigenerata, README.


### Nota (2026-12-21): meter IN dopo INPUT (spec §12)

- [x] `Chain::inputPeak`, `processor.cpp` legge da lì meter IN e CLIP IN; test del modulo visto fallire, poi verde.
- [x] Retro cliccabile in un host: correzione comune di `BackView` (`shared/ui`).
