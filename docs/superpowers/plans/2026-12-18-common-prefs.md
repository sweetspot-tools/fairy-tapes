# Preferenze comuni Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Un solo file `Common.prefs` con wear, notes layer, tape font, values font, modo dei segni di richiamo e cartelle dei modelli, valido per tutti i plugin, tutte le istanze e le istanze future, riletto dagli editor aperti.

**Architecture:** Header puro `shared/ui/include/fairy_ui/common_prefs.h` (lettura, aggiornamento che conserva le righe altrui, migrazione dai file per plugin, osservatore del file, cache di processo del modo di richiamo). Ogni plugin lo usa al posto delle proprie copie; i `Prefs` di ogni plugin tengono solo ciò che è loro. Il modo di richiamo al caricamento di un progetto viene da `Common.prefs`, non dallo stato. Si costruisce la libreria, poi Pillow Talk come pilota, poi gli altri cinque.

**Tech Stack:** C++20, VST3 SDK, VSTGUI4, `shared/ui` (`fairy_ui`), CMake/CTest.

**Spec:** `docs/superpowers/specs/2026-12-18-common-prefs-design.md`. Modello di partenza: `src/pillow-talk/src/ui/prefs.{h,cpp}`, `src/pillow-talk/src/ui/back_settings.h`, `src/pillow-talk/src/ui/editor.cpp`.

## Global Constraints

- File: `<cartella preferenze>/FairyTapes/Common.prefs`; Linux `$XDG_CONFIG_HOME` se assoluto, altrimenti `~/.config`; macOS `~/Library/Application Support`; Windows `%APPDATA%`.
- Chiavi e valori, invariati o nuovi: `wear=Off|Light|Heavy`, `notes=Show|Hide`, `tapeFont=Zeyada|RockSalt|HomemadeApple`, `valuesFont=Tape|Standard`, `recallMarks=Auto|Manual` (nuova), `modelFolders=set` più righe `modelFolder=<percorso>`. Predefiniti: Light, Show, Zeyada, Tape, Auto, nessuna cartella configurata.
- Righe `chiave=valore`, `#` commento, chiavi sconosciute e righe sbagliate ignorate, file mancante, illeggibile, binario o oltre 512 KiB (`kMaxCommonPrefsBytes`, alzato da 256 KiB il 2026-12-19: 64 cartelle di 4096 byte devono poter essere riscritte e rilette) significa predefiniti, ogni valore non valido ricade per conto suo, scrittura atomica (file temporaneo e rename), scrittura fallita segnalata e mai fatale. Massimo 64 cartelle (`kMaxModelFolders`) di al più 4096 byte (`kMaxFolderBytes`), senza righe vuote o con a capo.
- Restano nei file dei plugin: `size` (tutti i plugin con ridimensionamento; The Stripper no), `meterHoldSeconds`, `meterReleaseDbPerSec`, `backTab` (The Stripper). RE-ROLL, MARK NOW e le altre impostazioni di comportamento restano nel progetto.
- Il formato dello stato dei plugin non cambia e nessuna versione di stato sale. Il campo `recallMode` si legge e si ignora, si scrive col valore comune.
- Nessuna lettura o scrittura del file sul thread audio. La lettura al caricamento non lancia mai: su ogni errore dà Auto.
- Il test viene scritto prima del codice e visto fallire. Build in una cartella scratch fuori dal repo: `cmake -S . -B <scratch>/build -DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON`, poi `cmake --build <scratch>/build -j2 --target <solo i target citati>`, uno alla volta quelli con VSTGUI.
- Messaggi di commit in inglese, `tipo(scope): descrizione`, scope con tutti i plugin toccati; la libreria sola usa `chore(shared-ui)`, un plugin che cambia per l'utente usa `feat(<plugin>)`. Chiudi con le righe di co-autore richieste dall'ambiente. Stage dei file per nome, mai `git add -A`.
- Spec e piano (italiano) si aggiornano nello stesso commit di ogni decisione; si spuntano i passi a compito finito. README e testi per chi usa i plugin in inglese. Il rapporto di ogni compito dichiara cosa non è stato verificato (host reali, Windows, macOS).

## Review Focus

- `Common.prefs` corrotto, binario o oltre il limite mentre un plugin gira: valori predefiniti, nessuna eccezione, e un `updateCommonPrefs` successivo lo riscrive pulito. Test nel Task 1.
- Il file sparisce mentre un editor è aperto (l'utente lo cancella): al poll successivo l'editor torna ai predefiniti e non si blocca. Test nel Task 3.
- Due plugin cambiano chiavi diverse quasi insieme: la seconda scrittura rilegge il file e non cancella la prima. Test nel Task 1.
- Cartella delle preferenze non nota (nessun `HOME`): tutte le funzioni danno predefiniti, la scrittura dà `false`, la scelta vale per quell'editor. Test nel Task 1 e nel Task 4.
- Chiavi sconosciute di una versione più nuova nel file comune: restano dopo un aggiornamento fatto da un plugin più vecchio. Test nel Task 1.

---

## File Structure

- `shared/ui/include/fairy_ui/common_prefs.h` (nuovo): tutta la libreria, header puro.
- `shared/ui/tests/test_common_prefs.cpp` (nuovo): test puri della libreria.
- `shared/ui/CMakeLists.txt`: target `fairy_ui_common_prefs_tests`.
- Per ogni plugin: `src/<plugin>/src/ui/prefs.{h,cpp}` (o `src/the-stripper/src/preferences.h`) perde i campi comuni; `back_settings.h` (o `back_content.h`) legge `CommonPrefs`; `editor.{h,cpp}` carica, osserva e scrive il file comune; `processor.cpp` e `controller.cpp` usano `commonRecallMode()`; `state.h` cambia solo la firma di `applyRecallOnLoad`; i test del plugin si adeguano; README, spec e piano del plugin si aggiornano.

---

### Task 1: Libreria: lettura, scrittura, percorso

**Files:**
- Create: `shared/ui/include/fairy_ui/common_prefs.h`
- Create: `shared/ui/tests/test_common_prefs.cpp`
- Modify: `shared/ui/CMakeLists.txt`

**Interfaces:**
- Consumes: `FairyTapes::Ui::WearLevel` (`fairy_ui/wear.h`), `TapeFontId` (`fairy_ui/tape_font.h`), `RecallMode` (`fairy_ui/recall_marks.h`).
- Produces, in `namespace FairyTapes::Ui`:
  - `struct CommonPrefs { WearLevel wear = Light; bool notesShown = true; TapeFontId tapeFont = Zeyada; bool handwrittenValues = true; RecallMode recallMarks = Auto; bool modelFoldersConfigured = false; std::vector<std::string> modelFolders; bool operator==(const CommonPrefs&) const = default; };`
  - `enum CommonKey : uint32_t { kCkWear = 1, kCkNotes = 2, kCkTapeFont = 4, kCkValuesFont = 8, kCkRecall = 16, kCkFolders = 32 };`
  - `struct CommonPrefsRead { CommonPrefs prefs; uint32_t present = 0; };` con `present` = le chiavi trovate con un valore valido (le righe `modelFolders=set` e `modelFolder` valgono `kCkFolders`).
  - `CommonPrefsRead parseCommonPrefsEx(const std::string& text);` `CommonPrefs parseCommonPrefs(const std::string& text);` `std::string serializeCommonPrefs(const CommonPrefs& p, uint32_t present = 0xFFFFFFFF);` (scrive solo le chiavi in `present`, e `modelFolders=set` con le righe solo se configurate).
  - `CommonPrefs loadCommonPrefs(const std::filesystem::path& file);` (predefiniti su ogni problema, mai eccezioni.)
  - `bool updateCommonPrefs(const std::filesystem::path& file, const std::function<void(CommonPrefs&)>& mutate);` rilegge il file subito prima di scrivere, applica `mutate`, scrive le chiavi già presenti più quelle che `mutate` ha cambiato, **conserva le righe con chiave sconosciuta**, scrittura atomica, `false` se non scrive. Chiama `invalidateCommonPrefsCache()` (Task 3; qui una funzione vuota dichiarata nello stesso header).
  - `std::filesystem::path commonPrefsPathFor(const std::string& home, const std::string& configHome, const std::string& appData);` `std::filesystem::path commonPrefsPath();` `void setCommonPrefsPathOverride(const std::filesystem::path& file);` (solo test; vuoto toglie l'override; `commonPrefsPath()` lo restituisce se impostato).
  - `constexpr std::uintmax_t kMaxCommonPrefsBytes = 512 * 1024; constexpr std::size_t kMaxModelFolders = 64, kMaxFolderBytes = 4096;`

- [x] **Step 1: Scrivi i test che falliscono** in `shared/ui/tests/test_common_prefs.cpp`, con il macro `CHECK` di `test_wear.cpp`. Nomi e asserzioni:
  - `test_defaults`: `CommonPrefs{}` ha Light, `notesShown`, Zeyada, `handwrittenValues`, Auto, nessuna cartella.
  - `test_parse_every_key`: `parseCommonPrefs("wear=Heavy\nnotes=Hide\ntapeFont=RockSalt\nvaluesFont=Standard\nrecallMarks=Manual\nmodelFolders=set\nmodelFolder=/a\nmodelFolder=/b\n")` dà i valori e `modelFolders == {"/a","/b"}`; `parseCommonPrefsEx(...).present == 63`.
  - `test_bad_values_fall_back_one_by_one`: `wear=Rusty`, `notes=Hide`, `tapeFont=Comic`, `recallMarks=Sometimes` danno Light, `!notesShown`, Zeyada, Auto, e `present` contiene solo `kCkNotes`.
  - `test_unknown_keys_and_comments_and_spaces`: `"# c\n  wear = Heavy  \r\nunknown=1\n=x\nplain\n"` dà wear Heavy.
  - `test_folder_limits`: 70 righe `modelFolder` danno 64; una cartella di 4097 byte, una vuota e una con `\r` nel valore sono scartate; doppioni scartati.
  - `test_load_problems_give_defaults`: file mancante, percorso vuoto, cartella al posto del file, `"wear=Off\n\0\0\0binary"`, 300 KiB di `x`: `loadCommonPrefs(...) == CommonPrefs{}`.
  - `test_round_trip`: ogni combinazione di wear, tapeFont, notes, valuesFont, recallMarks si salva e si rilegge uguale; nessun `.tmp` resta; le cartelle del percorso vengono create.
  - `test_update_changes_only_its_key`: file con `wear=Heavy\ntapeFont=RockSalt\n`; `updateCommonPrefs(f, [](CommonPrefs& p){ p.notesShown = false; })` lascia wear Heavy e tapeFont RockSalt e scrive `notes=Hide`; una chiave non presente e non cambiata (`valuesFont`) non compare nel file.
  - `test_update_keeps_unknown_lines`: `"futureKey=7\nwear=Heavy\n"` dopo un update contiene ancora `futureKey=7`.
  - `test_update_rereads_before_writing`: si legge un `CommonPrefs` vecchio, un altro "plugin" fa `updateCommonPrefs` su `wear=Off`, poi il primo fa `updateCommonPrefs` su `notes`: il file finale ha `wear=Off` e `notes=Hide`.
  - `test_update_repairs_a_corrupt_file`: file binario, update su `wear=Heavy` riesce e il file si rilegge pulito.
  - `test_update_fails_on_unwritable_path`: percorso vuoto, cartella al posto del file, genitore che è un file: `false`, nessuna eccezione.
  - `test_path_per_os`: `commonPrefsPathFor` sul sistema in prova: Linux `XDG_CONFIG_HOME` assoluto vince, relativo ignorato, altrimenti `home/.config`, tutto vuoto dà percorso vuoto; il nome finale è `FairyTapes/Common.prefs`.
  - `test_override`: dopo `setCommonPrefsPathOverride(x)`, `commonPrefsPath() == x`; dopo `setCommonPrefsPathOverride({})` torna quello dell'ambiente.
- [x] **Step 2: Aggiungi il target** in `shared/ui/CMakeLists.txt` come gli altri: `add_executable(fairy_ui_common_prefs_tests tests/test_common_prefs.cpp)`, `target_link_libraries(... PRIVATE fairy_ui)`, `add_test(NAME fairy_ui_common_prefs_tests COMMAND fairy_ui_common_prefs_tests)`. Esegui `cmake --build <scratch>/build -j2 --target fairy_ui_common_prefs_tests`. Atteso: errore di compilazione (header assente).
- [x] **Step 3: Implementa** `common_prefs.h` con le firme dell'Interfaces. Il parser riusa lo stile di `src/the-stripper/src/preferences.h` (`trim`, righe, chiavi). `updateCommonPrefs` legge il testo grezzo (vuoto se mancante, binario o troppo grande), tiene le righe con chiave non nota, e calcola le chiavi cambiate confrontando `CommonPrefs` prima e dopo `mutate`.
- [x] **Step 4: Esegui** `<scratch>/build/shared/ui/fairy_ui_common_prefs_tests` (percorso del target come lo mette CMake). Atteso: nessun `FAIL`, uscita 0.
- [x] **Step 5: Commit** `chore(shared-ui): add the common preferences library` con `git add -- shared/ui/include/fairy_ui/common_prefs.h shared/ui/tests/test_common_prefs.cpp shared/ui/CMakeLists.txt`.

---

### Task 2: Libreria: migrazione dai file per plugin

**Files:**
- Modify: `shared/ui/include/fairy_ui/common_prefs.h`
- Modify: `shared/ui/tests/test_common_prefs.cpp`

**Interfaces:**
- Consumes: Task 1.
- Produces: `CommonPrefs loadCommonPrefsMigrated(const std::filesystem::path& commonFile);` Rilegge `commonFile`; per ogni gruppo di chiavi **assente** in `commonFile` cerca nei file `*.prefs` della stessa cartella (esclusi `commonFile` stesso e i `.tmp`, al più 32 file, ognuno entro `kMaxCommonPrefsBytes`) un valore **diverso dal predefinito** (per le cartelle: `modelFolders=set`, anche con lista vuota, vale come scelta); se più file offrono un valore per lo stesso gruppo vince il file con data di modifica più recente (a parità, il nome in ordine alfabetico); scrive i gruppi trovati con `updateCommonPrefs` e restituisce il risultato di `loadCommonPrefs`. Se non c'è niente da migrare non crea `commonFile`. Non cancella e non tocca i file dei plugin.

- [x] **Step 1: Test che falliscono**:
  - `test_migrate_copies_a_non_default`: cartella con `PillowTalk.prefs` = `wear=Light\nnotes=Show\ntapeFont=Zeyada\nvaluesFont=Tape\nsize=90\n` e `Hotline.prefs` = `wear=Heavy\n...` (resto predefinito): dopo la chiamata `Common.prefs` esiste, ha `wear=Heavy` e nessuna delle altre chiavi; i due file originali sono identici a prima.
  - `test_migrate_creates_nothing_when_all_default`: solo file con valori predefiniti: `Common.prefs` non esiste e il risultato è `CommonPrefs{}`.
  - `test_migrate_newest_wins`: due file con `tapeFont` diverso e non predefinito; si imposta la data di modifica (`std::filesystem::last_write_time`) del secondo più recente: vince il secondo.
  - `test_migrate_keeps_what_common_already_has`: `Common.prefs` con `wear=Off`, un file plugin con `wear=Heavy` e `notes=Hide`: wear resta Off, notes diventa Hide.
  - `test_migrate_model_folders_as_a_block`: due file con liste diverse: vince la più recente, la lista non si mescola; `modelFolders=set` senza righe conta come lista vuota scelta.
  - `test_migrate_ignores_tmp_and_garbage`: `X.prefs.tmp`, un `.prefs` binario e uno oltre il limite non contano; più di 32 file: se ne leggono 32.
  - `test_migrate_is_idempotent`: una seconda chiamata non riscrive `Common.prefs` (stessa data di modifica) e dà lo stesso risultato.
  - `test_migrate_unknown_folder`: percorso `commonFile` vuoto dà predefiniti senza lanciare.
- [x] **Step 2: Esegui** il target, atteso `FAIL` o errore di compilazione per `loadCommonPrefsMigrated`.
- [x] **Step 3: Implementa** `loadCommonPrefsMigrated`. Per ogni file legge il testo con gli stessi limiti di `loadCommonPrefs` e usa `parseCommonPrefsEx` per sapere quali chiavi ha. Un valore è "da migrare" se la chiave è presente e il suo valore differisce da `CommonPrefs{}`.
- [x] **Step 4: Esegui** il target. Atteso: nessun `FAIL`.
- [x] **Step 5: Spunta questo compito nel piano** (la spec §6.4 dice già che la migrazione legge tutti i file `*.prefs` della cartella). Commit `chore(shared-ui): migrate the per-plug-in preferences into the common file` con i file per nome.

---

### Task 3: Libreria: osservatore e cache di processo

**Files:**
- Modify: `shared/ui/include/fairy_ui/common_prefs.h`
- Modify: `shared/ui/tests/test_common_prefs.cpp`

**Interfaces:**
- Consumes: Task 1 e 2.
- Produces:
  - `class CommonPrefsWatcher { public: explicit CommonPrefsWatcher(std::filesystem::path file); bool poll(std::filesystem::file_time_type now = std::filesystem::file_time_type::clock::now()); const CommonPrefs& prefs() const; void reset(); };` `poll` fa uno `stat`; rilegge e confronta il contenuto solo se data o dimensione sono cambiate oppure se la data di modifica è più recente di 4 secondi rispetto a `now` (`kRecentlyModifiedWindow`; 2 secondi fino al Task 11); ritorna `true` solo se i `CommonPrefs` letti differiscono da `prefs()` precedente; `prefs()` si aggiorna. Un file sparito dà `CommonPrefs{}` (un cambio se prima non lo era). La prima chiamata dopo la costruzione parte da `CommonPrefs{}` senza leggere il file in costruzione. `reset()` dimentica data, dimensione e valori.
  - `CommonPrefs commonPrefsCached() noexcept;` cache di processo, protetta da mutex: la prima chiamata usa `loadCommonPrefsMigrated(commonPrefsPath())`; le successive rifanno lo `stat` al più una volta al secondo (`std::chrono::steady_clock`) e ricaricano se il file è cambiato; su ogni errore dà `CommonPrefs{}`.
  - `RecallMode commonRecallMode() noexcept;` = `commonPrefsCached().recallMarks`.
  - `void invalidateCommonPrefsCache();` (usata da `updateCommonPrefs` e da `setCommonPrefsPathOverride`).

- [x] **Step 1: Test che falliscono**:
  - `test_watcher_sees_a_change`: file con `wear=Heavy`; watcher nuovo, `poll()` dà `true` e `prefs().wear == Heavy`; secondo `poll()` senza modifiche dà `false`.
  - `test_watcher_same_size_same_second`: si scrive `notes=Show\n`, `poll`; si riscrive `notes=Hide\n` con la stessa data di modifica (`last_write_time` rimessa uguale) e `now` entro la finestra (4 secondi dal Task 11): `poll` dà `true`. Con `now` oltre la finestra dalla data e data/dimensione invariate: `false` senza rileggere (verificato cambiando il contenuto con data e dimensione uguali).
  - `test_watcher_file_removed_and_back`: file con `wear=Heavy`, `poll`; si cancella: `poll` dà `true` e `prefs() == CommonPrefs{}`; si riscrive: `poll` dà `true`.
  - `test_watcher_corrupt_file`: file binario: `poll` non lancia e `prefs() == CommonPrefs{}`.
  - `test_cache_follows_the_file`: con override su un file scratch, `commonRecallMode()` è Auto; `updateCommonPrefs` su `recallMarks=Manual` e subito `commonRecallMode()` è Manual (invalidata dalla scrittura).
  - `test_cache_external_change`: si riscrive il file senza `updateCommonPrefs`; entro un secondo la cache può restare com'era, dopo che `setCommonPrefsPathOverride` la azzera dà il nuovo valore.
  - `test_cache_never_throws`: override su cartella al posto del file, su percorso vuoto, su file binario: `commonRecallMode() == Auto` e nessuna eccezione.
  - `test_cache_migrates_once`: con un `Pillow.prefs` con `wear=Heavy` accanto, `commonPrefsCached().wear == Heavy` e `Common.prefs` esiste.
- [x] **Step 2: Esegui**, atteso errore o `FAIL`.
- [x] **Step 3: Implementa** le firme dell'Interfaces. L'uguaglianza dei contenuti è `CommonPrefs::operator==`.
- [x] **Step 4: Esegui**, atteso nessun `FAIL`. Poi tutti i test di `shared/ui` già esistenti che si compilano senza VSTGUI (`fairy_ui_wear_tests`, `fairy_ui_editor_size_tests`) per vedere che nulla si rompe.
- [x] **Step 5: Spunta i compiti, commit** `chore(shared-ui): watch and cache the common preferences`.

---

### Task 4: Pillow Talk (pilota)

**Files:**
- Modify: `src/pillow-talk/src/ui/prefs.h`, `src/pillow-talk/src/ui/prefs.cpp`, `src/pillow-talk/src/ui/back_settings.h`, `src/pillow-talk/src/ui/editor.h`, `src/pillow-talk/src/ui/editor.cpp`, `src/pillow-talk/src/state.h`, `src/pillow-talk/src/processor.cpp`, `src/pillow-talk/src/controller.cpp`
- Test: `src/pillow-talk/tests/test_prefs.cpp`, `test_back_settings.cpp`, `test_editor.cpp` (con `processor.cpp` aggiunto al target dei test dell'editor, per i test di caricamento)
- Docs: `src/pillow-talk/README.md`, `docs/superpowers/specs/2026-10-09-pillow-talk-gui-design.md`, `docs/superpowers/plans/2026-10-10-pillow-talk-editor-v1.md`

**Interfaces:**
- Consumes: Task 1 a 3.
- Produces (le stesse forme valgono per i Task 5-9):
  - `struct Prefs { EditorSize size = EditorSize::S100; };` e `parsePrefs`/`serializePrefs` leggono e scrivono solo `size=`; le chiavi vecchie nel file si ignorano.
  - `enum class SettingTarget { None, Prefs, Common, Behaviour };`
  - `int selectedFor(int key, const FairyTapes::Ui::CommonPrefs& c, const Prefs& p, const Behaviour& b);` Wear, notes, tape font, values font e recall mode leggono `c`.
  - `SettingTarget applySetting(int key, int index, FairyTapes::Ui::CommonPrefs& c, Prefs& p, Behaviour& b);` `kSetWear`, `kSetNotes`, `kSetTapeFont`, `kSetValuesFont`, `kSetRecallMode` cambiano `c` e danno `Common`; `kSetSize` cambia `p` e dà `Prefs`; display window, peaks e tempo fallback cambiano `b` e danno `Behaviour`.
  - `BackContent backContent(const CommonPrefs& c, const Prefs& p, const Behaviour& b);`
  - `FairyTapes::Ui::PluginState`: `inline void applyRecallOnLoad(PluginState& s, FairyTapes::Ui::RecallMode mode)` imposta `s.decor.behaviour.recallMode` all'indice di `mode` e poi `s.decor.recall.projectLoaded(mode, s.params)`.
  - `Editor`: membri `CommonPrefs common_; CommonPrefsWatcher commonWatcher_; int commonTicks_`; `void loadCommon();` (`loadCommonPrefsMigrated`, applica wear, tape font, values font, notes layer e riga recall), `void pollCommon();` (se `commonWatcher_.poll()` ha dato `true`, applica solo ciò che differisce), `constexpr int kCommonPollTicks = 33;` (circa un secondo a `kTimerMs = 30`, contatore in `onTimer`).

- [x] **Step 1: Test che falliscono**:
  - `test_prefs.cpp`: `test_only_size_is_kept` (`parsePrefs("wear=Heavy\nsize=90\n").size == S90` e `serializePrefs` contiene solo `size=` più il commento); ritira i test dei vecchi campi.
  - `test_back_settings.cpp`: le asserzioni esistenti sulle chiavi vanno riscritte con la nuova firma; nuovo `test_common_keys_target_common`: `applySetting(kSetWear, 2, c, p, b) == SettingTarget::Common && c.wear == Heavy`, stesso per notes, tape font, values font; `applySetting(kSetRecallMode, 1, ...) == Common && c.recallMarks == Manual && b.recallMode` invariato; indice fuori campo dà `None`; `kSetSize` dà `Prefs`.
  - `test_editor.cpp`: `test_wear_change_writes_common_file` (con `g_prefsHome` come già fa il file: dopo `changeSetting(kSetWear, 2)` `loadCommonPrefs(g_prefsHome/"FairyTapes"/"Common.prefs").wear == Heavy` e `PillowTalk.prefs` non contiene `wear=Heavy`); `test_editor_opens_with_common_values` (si scrive `Common.prefs` con `tapeFont=RockSalt` prima di `reloadAppearanceOnOpen`: `ed.tapeFont()` è RockSalt e la riga `kSetTapeFont` seleziona 1); `test_editor_follows_the_file` (due editor; il primo cambia wear; `EditorTest::pollCommon(second)` e `second` ha wear Heavy); `test_poll_applies_removal` (file cancellato, `pollCommon`, wear Light); `test_recall_row_reads_common` (`Common.prefs` con `recallMarks=Manual`: `back->selected(kSetRecallMode) == 1` e la riga cambiata scrive `recallMarks=Manual`, non la `Behaviour`); `test_unknown_folder_still_applies` (override percorso vuoto: `changeSetting(kSetWear, 2)` applica Heavy all'editor senza eccezioni). Aggiungi `static void pollCommon(Editor&)` ai ganci di `EditorTest`.
  - `test_editor.cpp` (con `processor.cpp` aggiunto al target dei test dell'editor; i test di caricamento stanno qui, non in `test_pillow_talk.cpp`): `test_load_uses_common_recall_mode` (override su file scratch con `recallMarks=Manual`; stato salvato con `recallMode = 0` e segni validi: dopo `Processor::setState` e `Controller::setComponentState` i segni salvati restano; con `recallMarks=Auto` o file assente i segni sono i valori caricati); `test_get_state_writes_common_recall_mode` (con `Manual` comune il byte di `recallMode` nello stato serializzato è 1 anche se `decor_.behaviour.recallMode` è 0); `test_unreadable_common_means_auto` (override su cartella al posto del file: Auto). Il test esistente alla riga ~407 che imposta `recallMode = 1` nello stato va riscritto con l'override a `Manual`.
- [x] **Step 2: Esegui** `pillow_talk_prefs_tests`, `pillow_talk_back_settings_tests`, `pillow_talk_editor_tests`, `pillow_talk_tests` uno alla volta. Atteso: errori di compilazione o `FAIL`.
- [x] **Step 3: Implementa** le firme dell'Interfaces. `Editor::changeSetting` nel caso `SettingTarget::Common` chiama `updateCommonPrefs(commonFile_, [&](CommonPrefs& x){ x = c; })` con `c` costruito partendo da `common_` solo per i campi toccati dalla chiave (la mutazione deve cambiare solo il campo di quella chiave, per non sovrascrivere campi che un altro plugin ha cambiato dopo l'ultimo poll), poi applica a sé il valore anche se la scrittura fallisce. `commonFile_` viene da `commonPrefsPath()` con `try/catch` come `userPrefsFile()`. `Processor::setState` e `Controller::setComponentState` chiamano `applyRecallOnLoad(st, FairyTapes::Ui::commonRecallMode())`; `Processor::getState` imposta `st.decor.behaviour.recallMode` all'indice di `commonRecallMode()` sulla copia da serializzare. `kSetRecallMode` esce dalle voci di `Behaviour` in `changeSetting` e in `applyBehaviour`.
- [x] **Step 4: Esegui di nuovo** i quattro target e `pillow_talk_decor_tests`, `pillow_talk_layout_tests`, `pillow_talk_state_module_test` se la piattaforma li compila. Atteso: nessun `FAIL`. Controlla il testo del suggerimento di RECALL MARKS: deve dire che vale per tutti i progetti (scelta della formulazione a chi costruisce, da mostrare all'utente) e restare nella colonna delle etichette (il test `test_settings_text_fits_the_label_column` resta verde).
- [x] **Step 5: Documenti**: README (in inglese) dove descrive file e impostazioni; spec e piano del GUI; spunta i compiti. Commit `feat(pillow-talk): share appearance and recall marks settings across all plug-ins` con i file per nome.

---

### Task 5: Deep Throat

**Files:** come il Task 4 in `src/deep-throat/` (`src/ui/prefs.{h,cpp}`, `src/ui/back_settings.h`, `src/ui/editor.{h,cpp}`, `src/state.h`, `src/processor.cpp`, `src/controller.cpp`, `tests/test_ui.cpp`, `tests/test_editor.cpp`, `tests/test_deep_throat.cpp`, README, `docs/superpowers/specs/2026-10-24-deep-throat-gui-design.md`, `docs/superpowers/plans/2026-10-24-deep-throat-gui.md`).

**Interfaces:** come il Task 4, con queste differenze. `applySetting(key, index, Prefs&)` e `applyBehaviourSetting(key, index, Behaviour&)` restano due funzioni: `applySetting` prende `(int, int, CommonPrefs&, Prefs&)` e dà `bool` per le chiavi comuni e `kSetSize`; `applyBehaviourSetting` perde `kSetRecallMode` e tiene `kSetLatency`. `applyRecallOnLoad(const double* values, Decor& d, RecallMode mode)`. L'editor ha già `applyRecallMode(uint32_t)` (riga 1012): diventa `applyRecallRow(RecallMode)` che aggiorna solo la riga del retro.

- [x] **Step 1: Test che falliscono**: gli stessi nomi di test del Task 4, riscritti sui test esistenti (`test_ui.cpp` per prefs e back settings, `test_editor.cpp`, `test_deep_throat.cpp` per il caricamento).
- [x] **Step 2: Esegui** `deep_throat_ui_tests`, `deep_throat_editor_tests`, `deep_throat_tests`. Atteso: falliscono.
- [x] **Step 3: Implementa** come il Task 4. Il decor viaggia in un messaggio al processore: la scelta del modo comune non lo attraversa più, quindi `Controller::editDecor` non si chiama per RECALL MARKS.
- [x] **Step 4: Esegui** gli stessi target. Atteso: nessun `FAIL`.
- [x] **Step 5: Documenti e commit** `feat(deep-throat): share appearance and recall marks settings across all plug-ins`.

---

### Task 6: Hotline

**Files:** come il Task 4 in `src/hotline/` (`src/ui/prefs.{h,cpp}`, `src/ui/back_settings.h`, `src/ui/editor.{h,cpp}`, `src/state.h`, `src/processor.cpp`, `src/controller.cpp`, `tests/test_decor.cpp`, `tests/test_back.cpp`, `tests/test_editor.cpp`, `tests/test_hotline.cpp`, README, `docs/superpowers/specs/2026-10-10-hotline-design.md`, `docs/superpowers/plans/2026-10-10-hotline.md`).

**Interfaces:** come il Task 4. `isBehaviourSetting(int)` e `applyBehaviourSetting` perdono `kSetRecallMode` (restano senza chiavi di comportamento, o vengono tolti se nessuno le usa più: verifica con una ricerca nel plugin). `applyRecallOnLoad(PluginState&, RecallMode)`.

- [x] **Step 1: Test che falliscono**: stessi nomi del Task 4 sui test di Hotline (`test_back.cpp`, `test_decor.cpp`, `test_editor.cpp`, `test_hotline.cpp`).
- [x] **Step 2: Esegui** `hotline_back_tests`, `hotline_decor_tests`, `hotline_editor_tests`, `hotline_tests`. Atteso: falliscono.
- [x] **Step 3: Implementa** come il Task 4.
- [x] **Step 4: Esegui** gli stessi target. Atteso: nessun `FAIL`.
- [x] **Step 5: Documenti e commit** `feat(hotline): share appearance and recall marks settings across all plug-ins`.

---

### Task 7: Happy Ending

**Files:** come il Task 4 in `src/happy-ending/` (`src/ui/prefs.{h,cpp}`, `src/ui/back_settings.h`, `src/ui/editor.{h,cpp}`, `src/state.h`, `src/processor.cpp`, `src/controller.cpp`, `tests/test_ui.cpp`, `tests/test_editor.cpp`, `tests/test_controller.cpp` o il file che oggi prova `applyRecallOnLoad`, README, `docs/superpowers/specs/2026-10-21-happy-ending-design.md`, `docs/superpowers/plans/2026-10-31-happy-ending-editor.md`).

**Interfaces:** come il Task 4. `applyRecallOnLoad(const double* norm, Decor& d, RecallMode mode)`; l'editor ha `applyRecallMode(std::uint32_t)` (riga 1232) da ridurre alla sola riga del retro. La riga OVERSAMPLING e le altre del comportamento restano nel progetto.

- [x] **Step 1: Test che falliscono**: stessi nomi del Task 4 sui test di Happy Ending (`happy_ending_ui_tests`, `happy_ending_editor_tests`, `happy_ending_controller_tests`, `happy_ending_state_tests`).
- [x] **Step 2: Esegui** quei target. Atteso: falliscono.
- [x] **Step 3: Implementa** come il Task 4.
- [x] **Step 4: Esegui** gli stessi target. Atteso: nessun `FAIL`.
- [x] **Step 5: Documenti e commit** `feat(happy-ending): share appearance and recall marks settings across all plug-ins`.

---

### Task 8: Doggystyle (con le cartelle dei modelli)

**Files:** come il Task 4 in `src/doggystyle/` (`src/ui/prefs.{h,cpp}`, `src/ui/back_settings.h`, `src/ui/editor.{h,cpp}`, `src/state.h`, `src/processor.cpp`, `src/controller.cpp`, `tests/test_decor.cpp`, `tests/test_back.cpp`, `tests/test_editor.cpp`, `tests/test_doggystyle.cpp` o il file che prova il caricamento, README, `docs/superpowers/specs/2026-12-12-doggystyle-gui-design.md`, `docs/superpowers/plans/2026-12-12-doggystyle-gui.md`).

**Interfaces:** come il Task 4, più: `Prefs { EditorSize size; }` senza `modelFoldersConfigured` e `modelFolders`; `FairyTapes::Ui::ModelFolderStore modelFolderStore()` (editor.cpp, riga ~175) legge `loadCommonPrefs(commonPrefsPath())` e salva con `updateCommonPrefs(commonPrefsPath(), [&](CommonPrefs& c){ c.modelFoldersConfigured = true; c.modelFolders = folders; })`. Il blocco di `applySetting` che rilegge il file per non perdere le cartelle (riga ~740) si toglie. `applyRecallOnLoad(PluginState&, RecallMode)`.

- [x] **Step 1: Test che falliscono**: come il Task 4, più `test_model_folders_live_in_common` (salvare le cartelle dal browser scrive `modelFolders=set` e le righe in `Common.prefs`, non in `Doggystyle.prefs`; `load` le restituisce; senza cartelle configurate `load` dà `std::nullopt`) e `test_changing_a_setting_keeps_the_folders` (un cambio di wear non perde le cartelle).
- [x] **Step 2: Esegui** `doggystyle_back_tests`, `doggystyle_decor_tests`, `doggystyle_ui_tests`, `doggystyle_tests` e il target dell'editor se la piattaforma lo compila. Atteso: falliscono.
- [x] **Step 3: Implementa** come il Task 4.
- [x] **Step 4: Esegui** gli stessi target. Atteso: nessun `FAIL`.
- [x] **Step 5: Documenti e commit** `feat(doggystyle): share appearance, recall marks and model folders across all plug-ins`.

---

### Task 9: The Stripper

**Files:**
- Modify: `src/the-stripper/src/preferences.h`, `src/the-stripper/src/ui/back_content.h`, `src/the-stripper/src/ui/editor.{h,cpp}`, `src/the-stripper/src/controller.{h,cpp}`, `src/the-stripper/src/processor.cpp` (se usa il modo), `src/the-stripper/src/state.h` (nessun cambio di formato)
- Test: `src/the-stripper/tests/test_preferences.cpp`, `test_back_panel.cpp`, `test_state.cpp`, `test_processor_model.cpp` o il test che prova il controller
- Docs: `src/the-stripper/README.md`, `docs/superpowers/specs/2026-10-09-the-stripper-completion-design.md`, `docs/superpowers/plans/2026-10-09-the-stripper-completion.md`, `docs/superpowers/notes/recall-marks-rollout.md`

**Interfaces:**
- Consumes: Task 1 a 3.
- Produces: `struct Preferences { double meterHoldSeconds; double meterReleaseDbPerSec; BackTab backTab; };` (via wear, notes, tapeFont, valuesFont, modelFoldersConfigured, modelFolders; via gli enum `NotesLevel`, `TapeFont`, `ValuesFont` se nessuno li usa più, altrimenti alias di `CommonPrefs`). `makeBackContent(const CommonPrefs&, const Preferences&, const BackActions&)` (il modo di richiamo viene da `CommonPrefs`, non più da un `int` a parte). `BackActions` guadagna `std::function<void(const std::function<void(FairyTapes::Ui::CommonPrefs&)>&)> changeCommon;` e perde `recallModeChanged`. `Controller::recallMode() const` restituisce l'indice di `commonRecallMode()`; `Controller::setRecallMode(int)` e il membro `recallMode_` si tolgono; `Controller::setState`/`getState` (righe 78 e 106 di `controller.cpp`) leggono e scrivono il campo dello stato con quel valore.

- [x] **Step 1: Test che falliscono**: `test_preferences.cpp`: `test_only_own_keys_are_kept` (meter e backTab sì, wear e cartelle ignorati); `test_back_panel.cpp`: le righe wear, notes, tape font, values font e recall leggono `CommonPrefs` e chiamano `changeCommon`, non `changePreference`; `test_state.cpp` o il test del controller: `test_load_uses_common_recall_mode` come nel Task 4; `test_folders_live_in_common` per `modelFolderStore` (editor.cpp righe 110-120).
- [x] **Step 2: Esegui** `the_stripper_preferences_tests`, `the_stripper_back_panel_tests`, `the_stripper_state_tests`, `the_stripper_tests`. Atteso: falliscono.
- [x] **Step 3: Implementa**. L'editor tiene `CommonPrefs common_`, `CommonPrefsWatcher` e il contatore come nel Task 4; `changePreference` resta per meter e `backTab`, legge e scrive solo il file di The Stripper.
- [x] **Step 4: Esegui** gli stessi target più `the_stripper_recall_marks_tests`. Atteso: nessun `FAIL`.
- [x] **Step 5: Documenti e commit** `feat(the-stripper): share appearance, recall marks and model folders across all plug-ins`.

---

### Task 10: Documenti comuni e verifica finale

**Files:**
- Modify: `docs/DESIGN_SYSTEM.md`, `CLAUDE.md` (§8), `docs/superpowers/notes/recall-marks-rollout.md` (se non già fatto nel Task 9), `docs/superpowers/specs/2026-12-18-common-prefs-design.md`, `docs/superpowers/plans/2026-12-18-common-prefs.md`

- [x] **Step 1:** In `docs/DESIGN_SYSTEM.md` aggiungi una sezione "Preferenze comuni": cosa sta in `Common.prefs`, cosa resta per plugin, rilettura dal vivo, regola della migrazione, limite di 512 KiB e posizione del file; correggi le frasi che dicono ancora modo dei segni, wear, font o note salvati nel progetto o per plugin. In `CLAUDE.md` §8 aggiungi il puntatore a spec e piano.
- [x] **Step 2: Cartelle inutilizzabili in scrittura.** Test `test_hostile_folder_entries_never_reach_the_file` in `shared/ui/tests/test_common_prefs.cpp` (visto fallire rendendo `usableFolder` sempre vero, poi ripristinato): salvare una lista con `\n`, `\r`, NUL, percorso vuoto e percorso troppo lungo scrive solo le cartelle usabili e nessuna riga `wear=` iniettata; la rilettura dà la stessa lista e `wear` resta predefinito. Commit `chore(shared-ui): test that unusable model folders never reach the file`.
- [x] **Step 3:** Costruisci in una cartella scratch ed esegui `ctest` sui target compilati in tutti i plugin e in `shared/ui` (`-j2`, un plugin alla volta). Atteso: nessun fallimento. Scrivi nel rapporto cosa non è stato verificato: host reali (rilettura dal vivo tra plugin diversi), Windows, macOS.
- [x] **Step 4:** Rigenera le immagini dei README solo se un fronte o la scheda ROUTING sono cambiati (non è previsto: nessun fronte né scheda ROUTING è cambiato, quindi nessuna immagine rigenerata). Spunta tutti i compiti.
- [x] **Step 5: Commit** `docs: describe the common preferences in the design system and the project rules`.

### Fix round 1 del Task 8 (2026-12-19): lacune della libreria comune

- [x] BOM UTF-8 saltato in `readText` e in `parseCommonPrefsEx` (file comune e vecchi file della migrazione); cartelle deduplicate in scrittura (`serializeCommonPrefs`, quindi anche `updateCommonPrefs`), prima occorrenza; `kMaxCommonPrefsBytes` a 512 KiB. Test in `shared/ui/tests/test_common_prefs.cpp`: `test_size_cap_edges`, `test_bom_keeps_the_first_key`, `test_bom_in_a_migrated_file`, `test_folders_are_deduplicated_on_write`, `test_largest_folder_list_round_trips`; per Doggystyle `test_model_folder_store_applies_cap_and_dedupe` (editor).

### Revisione finale (2026-12-19): correzioni

- [x] **Visibilità nascosta:** i sei moduli e `fairy_ui_widgets` con `CXX_VISIBILITY_PRESET hidden` e `VISIBILITY_INLINES_HIDDEN ON`, così le statiche di `common_prefs.h` (e degli altri header comuni) non diventano oggetti `STB_GNU_UNIQUE` condivisi fra plugin nello stesso host Linux; escono solo i punti d'ingresso `SMTG_EXPORT_SYMBOL`. Verifica: `readelf -sW <modulo>.so | grep UNIQUE` senza `FairyTapes` nei sei moduli, `nm -D --defined-only` con `GetPluginFactory`, `ModuleEntry`, `ModuleExit`, test dei moduli verdi. Commenti dell'header corretti (una cache per binario). Commit `build(shared-ui,pillow-talk,deep-throat,hotline,happy-ending,doggystyle,the-stripper): build the modules with hidden visibility`.
- [x] **Migrazione con `Common.prefs` non scrivibile:** `loadCommonPrefsMigrated` restituisce quello che il file contiene più le scelte vecchie trovate (test `test_migrate_returns_the_choices_when_the_write_fails`, visto fallire). **Nome del file temporaneo:** `temporaryFileFor` con l'id del processo (test `test_temporary_name_has_the_process_id`, visto fallire alla compilazione). **Apertura dell'editor:** nei sei editor `loadCommon` fa il poll del watcher prima della lettura con migrazione (test `test_open_migrates_and_stays_in_step` e `test_open_keeps_old_choice_when_common_is_unwritable` in Pillow Talk e Hotline; il secondo fallisce sia senza la correzione della libreria sia applicando `commonWatcher_.prefs()` dopo il poll). Commit `fix(shared-ui,pillow-talk,deep-throat,hotline,happy-ending,doggystyle,the-stripper): keep migrated choices and later changes when an editor opens`.
- [x] **Cartelle di prova dei test:** niente più `std::rand()` senza seme né cartelle svuotate all'avvio (`test_pillow_talk.cpp`, `test_prefs.cpp` di Pillow Talk, `test_deep_throat.cpp`, `test_ui.cpp` e `test_editor.cpp` di Deep Throat, `test_hotline.cpp`); i tre main di prova puntano `Common.prefs` a un percorso di prova per tutto il processo. Commit `test(pillow-talk,deep-throat,hotline): give every test run its own scratch folder`.
- [x] **Strumenti di render:** Pillow Talk, Deep Throat e Hotline puntano `Common.prefs` a un percorso inesistente prima di creare l'editor; Deep Throat applica le opzioni con una sola `applyCommon`. Commit `chore(pillow-talk,deep-throat,hotline): keep the render tools away from the user's Common.prefs`.
- [x] **Documenti:** chiavi vecchie nei file dei plugin (ignorate, restano fino alla prossima riscrittura), cancellazione di `Common.prefs` (la migrazione ricopia le scelte vecchie), §6.4 rinominato "Migrazione dai file per plugin", cadenza "circa uno al secondo", tre decisioni aperte nuove nel §10 della spec (punti 4-6). Commit `docs: …`.
- [x] `Controller::recallMode()` di The Stripper controllato: resta, perché lo usano i test (`test_editor.cpp`).

### Correzioni dei minori rimandati (2026-12-19)

- [x] **Libreria:** il test della rilettura prima di scrivere controlla il valore visto da `mutate`; una scrittura che supererebbe `kMaxCommonPrefsBytes` lascia cadere le righe sconosciute e tiene le chiavi note (test `test_update_never_writes_past_the_limit`, visto fallire); il commento di `updateCommonPrefs` dice che un'eccezione di `mutate` dà `false`; il `.tmp` lasciato da un crash è documentato; la migrazione usa una tabella per gruppo di chiavi, legge ogni file una volta sola e non sovrascrive un gruppo che un altro writer ha messo a un valore non predefinito nel frattempo; la cache rifà la migrazione finché la scrittura fallisce (test `test_cache_keeps_migrating_while_the_write_fails`, visto fallire). Nuovi test: `Common.prefs` binario riparato dalla migrazione, righe `modelFolder=` senza `modelFolders=set`, limite di un controllo al secondo della cache, controllo più forte dei valori visti dai thread.
- [x] **Editor (sei plugin):** dopo una scrittura riuscita di una scelta comune l'editor applica il file così come è stato scritto, letto dal watcher (test: nel test dell'editor non aggiornato la chiave dell'altro plugin si vede subito dopo la scelta, visto fallire in Pillow Talk).
- [x] **Test dei plugin:** il file proprio del plugin controllato come non creato (Pillow Talk, Hotline, Doggystyle; Deep Throat e Happy Ending lo facevano già); override del percorso e file di blocco tolti da guardie anche dopo un ASSERT fallito; attesa dei test di modulo con nome (`kPastCacheRecheck`, più di 1000 ms); test di migrazione a livello di editor per Deep Throat.
- [x] **Codice morto:** `tapeFontIdOf` tolto da Pillow Talk, Deep Throat, Hotline, Happy Ending e Doggystyle (lo chiamavano solo i suoi test); The Stripper lo tiene (lo usa l'editor).
- [x] **Documenti:** `size` resta nei file dei plugin con ridimensionamento (The Stripper no); passi del Task 10 numerati in ordine; README e commenti dicono che la migrazione si valuta per ogni chiave ancora assente (creazione e apertura di un editor, primo caricamento di un progetto) e che, cancellato `Common.prefs`, RECALL MARKS torna Auto; `set=` dello strumento di render di Hotline scrive in una cartella temporanea propria, tolta alla fine; eccezione di RECALL MARKS nella frase su BEHAVIOUR di Deep Throat.

### Task 11: Decisioni dell'utente sui punti rimasti (2026-12-19)

- [x] **Step 1: Finestra del watcher e rename su Windows.** `kRecentlyModifiedWindow` = 4 s al posto dei 2 s scritti nel codice (test `test_watcher_recent_window_is_four_seconds`: un file scritto 3 s prima con data e dimensione uguali si rilegge, uno di 5 s no; visto fallire con la costante a 2 s). `renameWithRetry(from, to, attempts, pause)` in `common_prefs_detail`, usato da `updateCommonPrefs`: `kRenameAttempts` 5 su Windows e 1 altrove, `kRenamePause` 20 ms; al fallimento finale il `.tmp` si cancella e si dà `false` come prima (test `test_rename_retry_is_bounded`: verso una cartella non vuota cinque tentativi, almeno 80 ms e meno di 2 s, il file di partenza resta al chiamante; un rename riuscito si ferma al primo tentativo; visto fallire alla compilazione e con un mutante che fa un tentativo solo). Windows non verificato. Commit `fix(shared-ui,pillow-talk,deep-throat,hotline,happy-ending,doggystyle,the-stripper): widen the watcher window and retry the rename of Common.prefs`.
- [x] **Step 2: Lettura forzata dopo la scrittura dell'editor** (dalla revisione dei minori). Nei sei editor, dopo una scrittura riuscita di una scelta comune, `commonWatcher_.reset(); commonWatcher_.poll();` al posto del solo `poll()`: una scrittura della stessa dimensione con data invariata e non recente non si vedeva e l'editor mostrava la scelta annullata. Scrittura fallita: copia locale come prima. Test della libreria `test_watcher_reset_reads_an_unchanged_stamp` (il solo `poll()` non la vede, `reset()` + `poll()` sì) e `test_stamp_override_for_tests` per il nuovo aggancio di prova `common_prefs_detail::setStampOverrideForTests` (fa restituire a `readStamp` una data e una dimensione fisse); test dell'editor di Pillow Talk `test_choice_stays_when_the_stamp_does_not_move` (data e dimensione congelate dall'aggancio: visto fallire con il solo `poll()`, 22 passati e 1 fallito). Commit `fix(shared-ui,pillow-talk,deep-throat,hotline,happy-ending,doggystyle,the-stripper): force a read of Common.prefs after the editor writes it`.
- [x] **Step 3: RECALL MARKS in APPEARANCE, SIZE nel gruppo THIS PLUGIN, seconde note uniformi.** Kit comune (`fairy_ui/back_panel.h`, `back_view.cpp`): `BackColumn::ThisPlugin` con titolo "THIS PLUGIN" e sottotitolo "saved for this plugin only", disegnato sotto le righe di BEHAVIOUR nel riquadro di destra; `BackItem::extraRows` per le righe che occupano più di una riga (OVERSAMPLING di Happy Ending); `Back::kOwnershipNote` (prima nota, testo invariato) e `projectNote(...)` (seconda nota, "<elenco> are saved in the project, with the parameters."). Sei plugin: RECALL MARKS e le cartelle dei modelli in APPEARANCE, SIZE (The Stripper: METER HOLD e RELEASE) in THIS PLUGIN, seconda nota con lo schema comune. Test: `test_this_plugin_group`, `test_settings_notes_scheme`, `test_back_view_this_plugin_row` nel kit; nei sei plugin i test delle righe e una misura della seconda nota nella sua riga, visti fallire con le intestazioni vecchie. Aggiornati preview HTML, README e `docs/DESIGN_SYSTEM.md`.
- [x] **Step 4: NAM spento per ora (Doggystyle, The Stripper).** `kNamEnabled = false` e `namStageOn` nel `src/params.h` di ciascuno; catena e processor non eseguono lo stadio e non caricano modelli; pulsante, striscia e pulsante delle cartelle ignorano i clic; parametri e stato invariati. Test legati alla costante, test nuovi che NAM resta spento con il parametro, con uno stato salvato acceso e con un messaggio `LoadModel`, e che i controlli ignorano i clic; visti fallire prima del codice. Spec e piani dei due plugin, README e preview aggiornati, `panel.png` rigenerate.
- [x] **Step 5: Revisione del Task 11 (2026-12-19).** `panel.png` di Doggystyle di nuovo da `doggystyle_render` (la preview l'aveva sostituita per errore); i test di disponibilità di NAM valgono per entrambi i valori di `kNamEnabled` e ogni test legato alla costante stampa una riga `SKIP` quando non si applica; il controllo del percorso troppo lungo di Doggystyle gira sempre; Deep Throat: suggerimento di LATENCY "LIVE: no delay, breaths late" (test prima, visto fallire).
