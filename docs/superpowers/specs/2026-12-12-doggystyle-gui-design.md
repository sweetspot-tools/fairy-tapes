# Doggystyle — Editor (GUI) — Design

**Data:** 2026-12-12
**Stato:** realizzato il 2026-12-12 (Task 1-9 del piano: editor, render, immagini del README, pacchetto di release, documenti). Restano le prove in host (Reaper, Cubase) e le build Windows e macOS, a cura dell'utente (§11).
**Suite:** Fairy Tapes
**Spec del plugin:** `docs/superpowers/specs/2026-10-09-doggystyle-design.md` (DSP, 15 parametri). Il DSP è implementato (2026-12-10, versione 0.1.0); questa spec aggiunge l'editor, che la spec del plugin escludeva ("nessuna GUI custom") e che l'utente ha chiesto il 2026-12-12.
**Riferimento visivo (fonte di verità delle coordinate, da scrivere):** `src/doggystyle/docs/mockups/doggystyle_rack.html`
**Regole comuni:** `docs/DESIGN_SYSTEM.md`. **Modello da copiare:** Hotline (stessa altezza di pannello, stesso kit) per la struttura; The Stripper per la scelta del modello NAM.

## 1. Scopo e successo

Dare a Doggystyle un editor VSTGUI nel linguaggio comune della suite: pannello rack, riquadri con il titolo sul bordo basso, controlli e usura del kit `shared/ui`, retro con Settings, Routing e Credits. Oggi l'host mostra la lista dei parametri e il README non ha immagini.

Successo:
- aprendo il plugin (o con il tool di render fuori schermo) si vede lo stesso pannello della preview HTML;
- ogni parametro si regola dalla UI e dall'automazione; i meter seguono il segnale;
- il modello NAM si sceglie dal pannello e il suo percorso si salva nel progetto, come oggi;
- lo stato si salva e si ricarica (anche quello senza decor);
- il README ha `panel.png` e `routing.png` come gli altri plugin;
- il pacchetto di release funziona (vedi §8);
- tutti i test restano verdi e quelli nuovi sono nati prima del codice.

Anti-obiettivo: un editor che sembri di un'altra suite. Se in dubbio vince la regola comune.

## 2. Approcci considerati

1. **Copiare la struttura di Hotline** dentro `src/doggystyle/src/ui/`, con il kit `shared/ui` per tutto ciò che esiste (scelto). Costa la quinta copia di prefs, decor e nastri, già segnalata come debito comune.
2. Estrarre prima prefs, decor e nastri in `shared/` e poi usarli. Tocca cinque plugin: fuori scopo (già deciso nella spec dell'editor di Deep Throat), resta per un'altra chat.
3. Solo preview e immagini, senza editor. Scartato: l'utente vuole l'editor.

Per il modello NAM: **spostare** `model_browser`, `model_source`, `browser_widgets` e la parte delle cartelle dei modelli (`ModelFolders` e il suo uso nelle preferenze) dallo Stripper a `shared/ui` (scelta mia, vedi §12) invece di copiarli: due plugin li usano e sono centinaia di righe di logica di scansione. Il codice dello Stripper che dipende da colori e font del suo kit passa da un'interfaccia sottile (colori, font, funzioni di disegno) che i due plugin forniscono. **La striscia di carta** (`model_strip`, circa 130 righe, legata al `tape_kit` dello Stripper) **resta per plugin**: Doggystyle ne scrive una con il proprio kit dei nastri. Il namespace del codice spostato diventa `FairyUi`.

## 3. Decisioni

- **Pannello 1000 × 470**, come Hotline e Pillow Talk, così il retro usa il template `kShort` del kit.
- **Nessuna novità di DSP.** OVERSAMPLING e SET per la release (decisioni aperte della spec del plugin §10) restano fuori: vanno decisi a parte e, se arrivano, aggiungono controlli al pannello.
- **Stato v2 = v1 più decor e segni di richiamo** in un colpo solo (un plugin nuovo, nessun progetto reale con stati intermedi): dopo il blocco di oggi (versione, 15 `double`, percorso del modello) seme, 4 angoli delle viti, testi dei nastri, segni di richiamo. Il v1 si carica con decor di default e senza segni. Stesse regole di sanificazione di Hotline.
- **Dati di visualizzazione** tramite parametri nascosti di sola lettura (`kMeterBase = 1000`), come gli altri plugin (§6).
- **Il modello NAM si sceglie dal pannello** (striscia di carta nel riquadro NAM, clic apre il browser dei modelli come nello Stripper). `doggystyle.json` resta come ripiego: se lo stato ha già un percorso vince lo stato, come oggi. **Canale dei messaggi** (scelta mia, copiata dallo Stripper: `messages.h`, messaggi `IMessage`): editor → controller → processor per la richiesta di caricamento; processor → controller per il percorso dopo `setState` e per l'esito del caricamento (caricato, in caricamento, errore con testo). Il controller legge il percorso anche da `setComponentState`. La striscia mostra il nome del modello, `LOADING…` o il messaggio d'errore; con errore o senza modello il NAM lascia passare il segnale (comportamento di oggi).
- **Cartelle dei modelli per utente, non per progetto** (come lo Stripper): stanno nel file delle preferenze `Doggystyle.prefs`, non nello stato; compaiono sul retro, ma in BEHAVIOUR solo come comando che le gestisce (nello Stripper il README le mette lì per comodità). Lo stato v2 non le contiene.
- Niente `.uidesc`: viste costruite in codice.
- Tutto il testo visibile è in inglese; nessun nome o marchio commerciale nell'editor, nei commenti e nei commit.

## 4. Struttura dei file

`src/doggystyle/src/ui/` (namespace `FairyTapes::Doggystyle::Ui`; le parti pure non includono VSTGUI): `editor_size.h`, `layout.h` (tabella pura: riquadri, controlli, serigrafia, regole di attenuazione, nastri e viti di base), `editor.{h,cpp}`, `panel_view.{h,cpp}`, `prefs.{h,cpp}` (`FairyTapes/Doggystyle.prefs`, chiavi `wear`, `notes`, `tapeFont`, `valuesFont`, `size`, `modelFolders`, `modelFolder`), `decor.{h,cpp}`, `screw_angles.h`, `tapes.h`, `tape_view.{h,cpp}`, `back_settings.h`, `back_layout.h`, `routing_diagram.h`, `credits.h`. Fuori da `ui/`: `display.h` (valori di visualizzazione), modifiche a `processor`, `chain`, `controller`, `state.h`, CMake; `tools/render_editor.cpp` per il render fuori schermo; `docs/mockups/doggystyle_rack.html`; `docs/images/panel.png` e `routing.png`, generate dal tool di render (`doggystyle_render`, il vero editor fuori schermo): `docs/mockups/render_previews.js` non era utilizzabile (Playwright e server locale assenti nell'ambiente di lavoro).

I font del nastro sono file dati in `Contents/Resources` del bundle, come negli altri plugin.

## 5. Pannello frontale

Pannello 1000 × 470, titoli dei riquadri sul bordo basso, IN in alto a destra dei moduli, sigla del motore in alto a sinistra, regole di `DESIGN_SYSTEM.md`. **Le coordinate esatte nascono nella preview** (si parte dal modello di Hotline e si confermano insieme all'utente) e la tabella di layout le trascrive; i test fissano invarianti, non pixel.

Riquadri e contenuti proposti:
- **Riga 1:** INPUT (Input, Detector HP) · LEVEL (meter IN e OUT stereo, LED di clip IN e OUT, tenuti) · OUTPUT (Output, Mix, Bypass in alto a destra).
- **Riga 2:** SLAP (Amount, Ratio, Attack, Release, riga di riduzione) · BLEND (una manopola grande, da Slap a Thump) · THUMP (Amount, Attack, Release, riga di riduzione) · NAM (striscia del modello, Drive, IN).

I 15 parametri, ciascuno legato a un solo controllo:
- **12 manopole** (`RackKnob`): Input, Detector HP, Output, Mix, Slap Amount, Slap Attack, Slap Release, Thump Amount, Thump Attack, Thump Release, Blend, NAM Drive. Valori stampati sotto la manopola (font dei valori delle preferenze), campo modificabile con un clic sul valore, doppio clic = valore predefinito, rotella del mouse come negli altri plugin.
- **Slap Ratio** (4, 8, 12, 20, All): selettore a faccia illuminata (`RackLitChoice`, cinque facce) o a ciclo (`RackCycle`), come stabilisce la preview; il valore stampato mostra la scelta. Le manopole di Slap Attack e Release a un solo valore continuo.
- **2 pulsanti on/off** (`RackToggle`, LED rosso): Bypass e il IN del NAM (parametro NAM Bypass, invertito: IN acceso = NAM attivo; il parametro resta com'è, la UI lo inverte come lo Stripper fa col proprio).

Attenuazione (35%) come negli altri plugin: NAM spento attenua il proprio riquadro; il Bypass attenua tutto tranne se stesso e i meter IN e OUT con i LED di clip. Il Bypass globale non cambia il suono (segnale identico), come oggi.

Segni di richiamo (obbligatori, regola comune) sulla scala delle sole manopole; usura, nastri (sei posti fissi, mai sopra i controlli) e viti ai quattro angoli, come Hotline.

Livelli dal fondo: pannello, bordi e titoli, serigrafia, segni di richiamo, usura, nastri, viti, controlli, meter, LED.

## 6. Dati dal motore alla UI

Parametri nascosti, sola lettura, fuori da stato e automazione (`kMeterBase = 1000`, flag `kIsReadOnly | kIsHidden`): ingresso L e R (picco in dB, scala −60..+6), uscita L e R, **riduzione di Slap** e **riduzione di Thump** (dB, massimo del periodo), clip ingresso e clip uscita (booleani), più `kClearClips` (trigger dalla UI). Accumulo senza allocazioni e limitatore di velocità a circa 16 ms, come in Hotline e Deep Throat (`DisplayRateLimiter`). Le due righe di riduzione leggono la riduzione di guadagno di ciascun ramo: **il DSP deve esporla** (oggi `SlapComp` e `ThumpComp` non la riportano) senza cambiare il suono né allocare nel thread audio. **Scelta mia:** un getter su ciascun motore (`currentGainReductionDb()`, come i motori dello Stripper) che riporta il massimo della riduzione del blocco, calcolata dentro il ciclo per campione, **prima del Blend** (la riga mostra quanto lavora il ramo, non quanto pesa nel mix). Il test di invarianza confronta l'uscita con quella di prima, bit per bit. **Deciso (revisione del Task 3):** `kClearClips` azzera solo i flag di clip; picchi e riduzioni dei rami restano.

Elaborazione ferma: stessa regola degli altri plugin (dopo circa 0,5 s senza valori l'editor mostra valori neutri). Con il Bypass le righe di riduzione sono vuote.

## 7. Retro

Template fisso e flip come gli altri (`kShort`). Schede **SETTINGS, ROUTING, CREDITS**, più i link e **← BACK**.
- **SETTINGS:** APPEARANCE (Wear, Notes layer, Tape font, Values font, SIZE 75 / 90 / 100 / 125 %, salvate per l'utente); BEHAVIOUR (salvata con il progetto): RECALL MARKS Auto / Manual, MARK NOW e, alla riga NAM MODELS, il pulsante `FOLDERS…` che apre il browser dei modelli sulla gestione delle cartelle (le cartelle restano per utente, in `Doggystyle.prefs`; modelli e cartelle: stesso codice condiviso dello Stripper). Nessun RE-ROLL, come in Hotline.
- **ROUTING:** schema fisso nel linguaggio comune: IN → meter IN → detector HP (solo rilevamento) → SLAP e THUMP in parallelo → BLEND → MIX con il dry → NAM → OUTPUT → BYPASS → meter OUT. Trascritto dal codice (`ui/routing_diagram.h`) e dalla preview.
- **CREDITS:** nome, versione (`version.h`), licenza GPL-3.0; componenti e licenze **solo di ciò che il codice usa davvero**: VST 3 SDK, VSTGUI, i tre font del nastro, Neural Amp Modeler Core con AudioDSPTools (MIT) e le sue dipendenze Eigen (MPL-2.0) e nlohmann/json (MIT) (il README le elenca), emulazione di trasformatore e valvola da Dusk Audio (GPL-3.0, vedi `THIRD_PARTY.md`); avviso sul marchio VST. Sono nove righe; il retro di Doggystyle ha quindi una scheda CREDITS con riquadri e colonna dell'autore propri (`ui/back_layout.h`).

## 8. Release

Con i font del nastro nel bundle il pacchetto di release (`release.py pack`) smette di rifiutare Doggystyle (decisione aperta del 2026-12-10, che con l'editor si chiude). Il plugin resta alla versione 0.1.0 (regola del 2026-12-11). `THIRD_PARTY.md`, `LICENSES/` e il bundle in `dist/` seguono le regole degli altri plugin.

## 9. Test e verifiche

- **Layout (puro):** ogni ID dei 15 parametri in un solo controllo; rettangoli dentro pannello e riquadro; nessuna sovrapposizione; IN e Bypass nelle posizioni comuni; regole di attenuazione.
- **Dati di visualizzazione:** mappatura dB → normalizzato, accumulatori senza allocazioni, limitatore di velocità, `kClearClips`, riduzione per ramo non negativa e senza NaN; il suono resta identico bit per bit a prima.
- **Stato:** v1 → v2, round trip, rifiuto di dati corrotti, sanificazione di angoli, testi e segni; percorso del modello non ASCII.
- **Editor (solo Linux, senza finestra):** factory, apertura e chiusura con conteggio dei riferimenti; controlli che seguono l'host e modifiche dell'utente; meter; scelta del modello; nastri, viti, flip; usura per livello e seme; segni di richiamo; SIZE e rifiuto dell'host; campo del nastro a 14 caratteri; rotella. I parametri nascosti non compaiono nell'automazione.
- **Spostamento in `shared/ui`:** i test dello Stripper (compresi quelli del browser dei modelli) devono restare verdi e identici prima e dopo.
- **Visivo:** render di fronte e schede in PNG, confronto a occhio con la preview, dichiarato come tale. Colori, flip 3D e host reali non verificabili qui: si dichiara cosa non è stato provato.
- Build: solo i target di Doggystyle e quelli dello Stripper toccati, `-j2`, uno alla volta quelli con VSTGUI, in una cartella fuori dal repo. Windows e macOS non verificati in locale (li prova la CI al merge in `master`).

## 10. Rischi e fuori scopo

- Lo spostamento del browser dei modelli tocca The Stripper: va fatto per primo, con i suoi test come rete.
- Esporre la riduzione dei rami tocca il DSP appena scritto: deve restare passivo.
- Fuori scopo: OVERSAMPLING, SET, altre modifiche al suono, estrazione di prefs/decor/nastri in `shared/`, ridimensionamento libero.

## 11. Cose da fare dopo

- Prova in Reaper e Cubase (apertura e chiusura ripetute, automazione, meter con segnale vero, scelta del modello NAM, SIZE, segni di richiamo): a cura dell'utente.
- Build Windows e macOS (CI al merge in `master`).

## 12. Decisioni aperte

- **Spostare il browser dei modelli in `shared/ui` (scelta mia, 2026-12-12):** alternativa, copiarlo in Doggystyle (nessun rischio per lo Stripper, ma 900 righe duplicate).
- **Selettore di Slap Ratio (deciso, 2026-12-12):** cinque facce illuminate impilate (4, 8, 12, 20, ALL, la scelta attiva si accende), non a ciclo. Le facce sono 44 × 14 con passo 16; la scritta `RATIO` e il valore stanno sotto, come per una manopola.
- **Coordinate del pannello e posti dei nastri (approvati dall'utente il 2026-12-12):** la preview `src/doggystyle/docs/mockups/doggystyle_rack.html` li fissa nella tabella `GEO` in testa allo script e `ui/layout.h` la trascrive. Approvati con la disposizione dei riquadri: Slap Ratio a cinque facce, **NAM IN spento di default** (come il parametro NAM Bypass = 1, quindi il riquadro NAM parte attenuato), il pulsante **`FOLDERS…`** in BEHAVIOUR e **Eigen e nlohmann/json in CREDITS**. Sigle dei motori `FET · XFMR`, `VCA · TUBE`, `NAM`. Tre posti dei nastri sono stati spostati di pochi pixel (slot 1 e 2 a y 103,5, slot 4 a y 283) perché il test dei nastri li mostrava a contatto con i puntini delle scale delle manopole: preview e tabella sono allineate.
- **Slap Ratio "All":** è una scelta distinta dal 20 anche se il rapporto è lo stesso: attacco e rilascio dimezzati e trasformatore più spinto (spec del plugin §4, `slapRatioIsAll`), quindi il selettore a cinque facce è giusto.
- **Editor (Task 8, scelte mie del 2026-12-12):**
  - *Testi dei valori:* due stampanti, una sola fonte di mappatura. L'host vede i testi del controller (`Parameter::toString`, numeri senza unità, come oggi e come fissano i test del modulo); il pannello stampa `panelValueText` di `ui/layout.h` (stessi numeri con l'unità). Entrambi derivano dalle mappature di `params.h`; `test_panel_value_text_matches_controller` li confronta su 41 valori per parametro. Il campo che si apre con un clic sul valore passa per `getParamValueByString` del controller.
  - *Righe di riduzione:* `MeterBar` di tipo riduzione (16 LED, ambra con l'ultimo quarto rosso) secondo la regola comune di `DESIGN_SYSTEM.md`; la preview le disegna tutte ambra: vince la regola comune.
  - *Rotella sullo Slap Ratio:* una faccia per scatto, scatti parziali sommati, in su = la faccia sopra (come la preview), agli estremi nessun gesto. È una sottoclasse locale di `RackLitChoice`: i pulsanti condivisi non prendono la rotella (test del kit).
  - *Facce di Slap Ratio:* `RackLitChoice` accetta un'altezza della faccia (default 20, gli altri plugin invariati); Doggystyle usa 14.
  - *Striscia del modello:* mostra lo stato del controller (nessun modello, `Loading...`, nome, errore). Con un percorso troppo lungo mostra `Path too long` e il modello precedente resta (vedi sotto: *Striscia dopo un errore di percorso*).
  - *Suggerimento di NAM MODELS:* `folders for every project` (il testo della preview non entrava nella colonna delle etichette); preview allineata.
  - *`createView`* sta in `controller_view.cpp`, così i test del controller restano senza VSTGUI (ne definiscono uno stub).
- **Target di build e render (scelta mia):** `doggystyle_render` (tool di render fuori schermo, come `hotline_render`), `doggystyle_editor_tests`, `doggystyle_ui_tests`, `doggystyle_state_module_test`; la nuova preview si registra in `docs/mockups/render_previews.js` e in `docs/mockups/index.html`. I font del nastro si collegano con lo stesso modulo CMake di Hotline (`FairyUiTapeFonts.cmake`); `LICENCE_FILES` di `release.py` non cambia perché Doggystyle non aggiunge componenti di terzi con licenza da distribuire oltre a quelli già presenti.
- **Striscia dopo un errore di percorso (Task 9, scelta mia del 2026-12-12):** dopo `Path too long` il controller tiene `modelPath()` ma azzera il nome; il nome del modello che resta viene da `keptModelName()` del controller (vedi *Striscia dopo una riapertura*; prima era un `lastLoadedName_` dell'editor) e la striscia, larga 98 px, mostra "Path too long - <nome> kept" se entra, altrimenti "Too long - <nome> kept", altrimenti "<nome> kept" (inchiostro dell'errore), con il nome accorciato dalla larghezza misurata (mai dal numero di caratteri). Il testo intero (165 px) non entra mai in 98 px, quindi in pratica compare "<nome> kept", anche in un editor aperto dopo il rifiuto. Test in `test_model_strip_states` e `test_strip_kept_name_survives_reopen` (asserzione sul testo e sulla larghezza, controprova di mutazione fatta).
- **Retro, scheda ROUTING (Task 9):** la LEGEND di `kShort` (82 px) lasciava la seconda riga di nota sul bordo basso; il retro di Doggystyle usa la legenda della preview (riquadro 86 px, simboli a y 392, note da 422 passo 16), fissata in `test_back_layout_fits_the_settings`. Trovato con il render dell'editor.
- **Immagini del README (Task 9):** `panel.png` e `routing.png` vengono da `doggystyle_render` (`meters model="Crunch amp" seed=7 tape0=DOGGY tape4=slap` e `back=routing seed=7`); il tool accende il NAM IN (il parametro parte spento) salvo `namoff` e accetta `model=<nome>` oltre alle opzioni del piano. Il confronto con la preview è a occhio (preview aperta nel browser dell'ambiente a 100 %); colori, flip 3D e host reali non verificati.
- **Release (Task 9):** nessun componente di terzi nuovo: `LICENCE_FILES` invariato; `THIRD_PARTY.md` aggiunge alla riga di Doggystyle VSTGUI e i font. Il pacchetto locale `Doggystyle-0.1.0-linux.zip` è stato costruito e controllato; il controllo licenze (`check-licenses`) è pulito.
- **Clip LED tenuti (revisione finale, 2026-12-12):** `DisplayAccumulator::take()` azzerava i flag di clip a ogni scrittura (16 ms), quindi l'editor (30 ms) poteva non vedere mai il clip. Deciso: i flag di clip sono persistenti nel processor, a 1 in ogni scrittura finché `kClearClips` (clic sul LED) li azzera; nessuna tenuta a tempo. Il clear azzera solo i flag (picchi e riduzioni come prima) e un clip dello stesso blocco del clear non va perso (il clear precede la scansione del blocco); `setActive` riparte a LED spenti. Test: `test_accumulator_max_and_clear` e `checkClipsSticky` (modulo vero: blocco forte, blocchi silenziosi, scritture ripetute, clear, nuovo clip); controprova di mutazione fatta.
- **Nome di esempio dei modelli (revisione finale):** niente soprannomi commerciali nei nomi di esempio (immagini, README, test): il modello di esempio è "Crunch amp".
- **Thread della scansione dei modelli (revisione dei minori, 2026-12-12):** la scansione delle cartelle del browser girava su un thread staccato (`detach`): se l'host scaricava il modulo mentre girava, il thread eseguiva codice di un modulo non più caricato. Ora sta in `ModelScan` (`shared/ui`, `fairy_ui/model_scan.h`), posseduto dal browser: una nuova scansione e il distruttore la annullano e aspettano il thread (`join`); `scanFolders` chiede l'annullamento a ogni voce di cartella, quindi l'attesa è breve. Vale anche per The Stripper. Test: annullamento a ogni voce (`fairy_ui_model_source_tests`), scansione di 40 000 file interrotta dal distruttore (sotto 250 ms, nessun thread vivo), browser e editor chiusi a scansione in corso (`test_browser_gone_mid_scan_leaves_no_thread`); controprova di mutazione fatta. Fix round 1: il corpo del thread sta in un `try/catch(...)` (un'eccezione della scansione, per esempio da una conversione di percorso, dà un risultato vuoto invece di `std::terminate`) e un thread che non si riesce a creare è una scansione vuota, mai un'eccezione fuori da `start()` né dal costruttore del browser; il contatore dei thread vivi viene ripreso se il thread non parte. Test `test_model_scan_failures_are_empty_scans` (scansione e creazione del thread iniettate da test), controprove di mutazione fatte. **Rischio residuo (accettato, nessun codice):** il `join` nel distruttore del browser, in `Editor::close()` (che lo distrugge) e in `rescan()` blocca il thread della UI per la durata di una o due chiamate di filesystem bloccanti in corso (`readdir`/`stat` su un mount NFS/SMB appeso): l'annullamento viene visto solo alla voce successiva.
- **Preferenze più robuste (revisione dei minori, 2026-12-12):** `Doggystyle.prefs` salta un BOM UTF-8 all'inizio del file (prima la prima chiave andava persa), elenca una cartella `modelFolder` ripetuta una volta sola nell'ordine della prima riga (in lettura e in scrittura; il limite di 64 conta le cartelle diverse) e salva attraverso un file temporaneo solo suo, `<file>.<processo>.<contatore>.<casuale>.tmp`, invece del fisso `<file>.tmp` (un avanzo o un secondo editor non bloccano più il salvataggio). Test scritti prima: `test_prefs_utf8_bom_keeps_first_key`, `test_prefs_model_folders_deduplicated`, `test_prefs_save_uses_unique_temporary_file` (cartella abusiva al vecchio nome, due thread che salvano 300 volte ciascuno, nessun file temporaneo rimasto). Su Windows la rinomina sopra un file aperto dall'altro scrittore può fallire ogni tanto: lì il test tollera salvataggi falliti ma vuole il file intero e nessun temporaneo (fix round 1); altrove resta rigido. Le preferenze di Hotline e degli altri plugin hanno lo stesso codice e gli stessi limiti: non toccate. Rimandato: pulizia dei temporanei orfani dopo un crash.
- **Test dei nastri contro ogni scritta del fronte (revisione dei minori, 2026-12-12):** `tapesNeverCoverControlsOrEachOther` (5000 seed, Light e Heavy) controlla ora anche la scala LEVEL (-60..+3), IN / OUT / CLIP e le sigle L / R, le scritte GR e le tacche 6 / 12 / 18 / 24, `RATIO` e il suo valore, le scritte BYPASS e IN, le sigle dei motori e i titoli dei riquadri, dalla geometria vera di `ui/layout.h` e della serigrafia comune (larghezza stimata 0,72 em per carattere). Nessuna sovrapposizione vera: posti dei nastri e `GEO.tapeSlots` della preview invariati; controprova di mutazione fatta (slot 5 spostato sul titolo SLAP). Rimandato: le dimensioni dei caratteri nel test sono copiate, non prese da costanti comuni.
- **Percorso del modello nel processor (revisione dei minori, 2026-12-12):** `modelPath_` (e `modelRate_`) erano scritti da `requestModel` (messaggio `LoadModel`, `setState`, `initialize`) e letti da `getState`, anche da thread diversi, senza protezione. Ora un `modelMutex_` li protegge in `requestModel`, `setActive` e `getState`; `process()` non li tocca e resta senza lock e senza allocazioni. Stessa correzione in The Stripper (`modelPath_` e `requestedPath_`). Test: due thread, 2000 messaggi `LoadModel` contro 2000 `getState`, sul modulo vero (`doggystyle_state_module_test`, `the_stripper_model_module_test`). Sono test di stress, quindi probabilistici: senza il lock fallivano in tutte le prove fatte nella build Release (percorso illeggibile o spezzato), ma un passaggio non prova l'assenza della race. La prova vera è ThreadSanitizer, eseguito con un harness fuori dal repo (nessun job di CI): per Doggystyle il vecchio `processor.cpp` dava 3 data race in `getState`, il nuovo 0. Nella prima revisione The Stripper non era stato provato sotto TSan; nel fix round 1 lo stesso harness sul `processor.cpp` dello Stripper ha dato 3 data race in `getState` con il codice vecchio e 0 con il nuovo (tre esecuzioni).
- **Striscia dopo una riapertura e `close()` vero nei test (revisione dei minori, 2026-12-12):** con `lastLoadedName_` l'editor perdeva il nome alla riapertura (l'host crea un editor nuovo a ogni apertura) e mostrava solo `Path too long`; ora il nome vive nel controller. Deciso nella revisione (fix round 1): nel ramo del percorso troppo lungo il controller salva `keptName_` solo se lo stato precedente era 2 (caricato); un secondo rifiuto di fila lo conserva; dopo un errore, durante un caricamento o senza modello non salva nulla; un nuovo caricamento valido lo azzera. La striscia mostra "<nome> kept" solo con `keptModelName()` non vuoto (accessore protetto dal mutex come gli altri), quindi resta dopo una riapertura e non dice più "kept" per un modello che non si era caricato (il caso limite della prima versione, basata su `modelPath()`). Test: `test_controller_kept_model_name` (controller) e `test_strip_kept_name_survives_reopen` (editor: caricato → kept anche riaperto; caricamento fallito → solo `Path too long`); controprova di mutazione fatta. L'harness dei test (`EditorTest::buildSides` / `destroy`) ora fa i passi veri di `open()` senza finestra (`buildFrame`, `startTimer`, con un run loop di prova che conta i timer) e chiama il vero `close()`: un timer non fermato o parametri ancora osservati fanno fallire `test_real_close_releases_timer_watchers_and_browser`; un browser che sopravvive alla chiusura fa fallire `test_browser_gone_mid_scan_leaves_no_thread`. La chiamata a `closeBrowser()` dentro `close()` è ridondante (`frame->removeAll` e `resetViewPointers` fanno lo stesso), quindi toglierla non cambia nulla di osservabile.
