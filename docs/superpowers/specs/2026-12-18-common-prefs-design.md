# Preferenze comuni a tutta la suite — Design

**Data:** 2026-12-18
**Stato:** implementato in tutti e sei i plugin (piano `2026-12-18-common-prefs.md`, compiti 1-10); manca la prova in un host vero (§10, punto 3). Approvato dall'utente l'approccio A il 2026-12-18.
**Suite:** Fairy Tapes (tutti i plugin: The Stripper, Pillow Talk, Deep Throat, Hotline, Happy Ending, Doggystyle)
**Regole comuni:** `docs/DESIGN_SYSTEM.md`. **Modello da cui si parte:** le preferenze per plugin di Pillow Talk (`src/pillow-talk/src/ui/prefs.{h,cpp}`) e di The Stripper (`src/the-stripper/src/preferences.h`).

## 1. Scopo e successo

L'utente vuole scegliere l'aspetto una volta sola. Oggi wear, notes layer, tape font e values font sono già preferenze dell'utente, valide per tutti i progetti e tutte le istanze, ma ogni plugin ha il suo file (`FairyTapes/<Plugin>.prefs`). Cambiare il wear in Hotline non cambia Pillow Talk, e un editor già aperto legge il file solo quando si apre.

Successo, dal punto di vista dell'utente:

- Una scelta di aspetto fatta nell'editor di un plugin vale per tutti i plugin della suite, per tutte le istanze e per le istanze future.
- Gli editor già aperti si aggiornano da soli, senza chiuderli e riaprirli.
- Il modo dei segni di richiamo (AUTO / MANUAL) è una scelta dell'utente, uguale per tutti i progetti e tutti i plugin.
- Chi ha già scelto un aspetto non lo perde con l'aggiornamento.

## 2. Obiettivi, non obiettivi, anti-obiettivi

**Obiettivi**

- Un file comune `Common.prefs` con le impostazioni uguali in tutti i plugin (§4).
- Rilettura dal vivo negli editor aperti (§6).
- Migrazione dai file per plugin (§6.4).
- Il modo dei segni di richiamo letto dal file comune al caricamento di un progetto, con l'editor chiuso (§7).

**Non obiettivi**

- Size resta per plugin: è la finestra di quel plugin e il design system lo dice (`DESIGN_SYSTEM.md`).
- RE-ROLL e il seme dell'istanza restano nel progetto: sono lo stato di quella copia del plugin, non una preferenza.
- MARK NOW resta un'azione sull'istanza.
- Le impostazioni di comportamento specifiche di un plugin (LATENCY di Deep Throat, DISPLAY WINDOW, DISPLAY PEAKS e TEMPO FALLBACK di Pillow Talk, OVERSAMPLING di Happy Ending) restano nel progetto.
- Le preferenze di The Stripper che non esistono altrove (`meterHoldSeconds`, `meterReleaseDbPerSec`, `backTab`) restano nel suo file.
- Nessuna sincronizzazione tra computer, nessuna interfaccia nuova per le preferenze: si usa il retro di ogni plugin, com'è.
- Nessun cambio al formato dello stato dei plugin e nessun cambio ai parametri.

**Anti-obiettivi** (il lavoro è fallito, anche se compila, se succede una di queste)

- Un progetto vecchio non si apre più o carica valori diversi dai parametri salvati.
- Due plugin che salvano insieme si cancellano le chiavi a vicenda.
- Un file comune rovinato o scritto da una versione più nuova blocca un plugin o ne rovina le impostazioni specifiche.
- Il controllo del file tocca il thread audio, o fa lavorare l'editor a ogni frame.

## 3. Vincoli

- C++20, nessun SDK né VSTGUI nel codice delle preferenze: header puro in `shared/ui/include/fairy_ui/`, come `user_dirs.h` e `wear.h`, testato senza interfaccia.
- Stesse regole di cartella, formato e robustezza dei file attuali: righe `chiave=valore`, `#` commento, chiavi sconosciute e righe sbagliate ignorate, file mancante, illeggibile, troppo grande o binario significa valori predefiniti, ogni valore non valido ricade per conto suo, scrittura atomica (file temporaneo e rename), scrittura fallita segnalata e mai fatale. Limite di dimensione a 512 KiB (`kMaxCommonPrefsBytes`, deciso il 2026-12-19, alzato da 256 KiB dopo la prova con la lista più grande): la lista più grande che la scrittura accetta, 64 cartelle di 4096 byte (circa 257 KiB), deve sempre poter essere riletta, e un vecchio `Doggystyle.prefs` fino a 288 KiB deve ancora migrare (il limite di 256 KiB di The Stripper non bastava). Un BOM UTF-8 all'inizio del file (anche dei vecchi file letti per la migrazione) si salta, così la prima chiave non si perde; le cartelle si scrivono una volta sola, alla prima occorrenza (la lettura le deduplica già). Il file temporaneo di una scrittura ha nel nome l'id del processo, un numero casuale e un contatore, e finisce in `.tmp` (la migrazione non lo legge).
- Le variabili statiche dell'header (cache, generazione, percorso dei test, contatore) esistono una volta per binario di plugin: i sei moduli e `fairy_ui_widgets` si compilano con `CXX_VISIBILITY_PRESET hidden` e `VISIBILITY_INLINES_HIDDEN`, così su Linux non diventano oggetti `STB_GNU_UNIQUE` condivisi fra plugin Fairy Tapes caricati nello stesso host (con versioni dell'header magari diverse, perché si rilascia un plugin alla volta). Escono solo i punti d'ingresso dell'SDK marcati `SMTG_EXPORT_SYMBOL`. (Deciso il 2026-12-19, revisione finale.)
- Cartella: `<cartella delle preferenze>/FairyTapes/Common.prefs`, con le stesse regole per Linux (`$XDG_CONFIG_HOME` se assoluto, altrimenti `~/.config`), macOS (`~/Library/Application Support`) e Windows (`%APPDATA%`). Se la cartella non è nota i valori restano quelli predefiniti e la scelta vale solo per quell'editor, come oggi.
- I nomi delle chiavi esistenti non cambiano mai (regola già in vigore). I valori sono gli stessi testi di oggi, così il vecchio parser capisce il nuovo file dove serve.
- Il caricamento di un progetto non gira sul thread audio, ma può girare senza editor. La lettura del file lì deve essere breve e non deve mai fallire con un'eccezione (§7).
- Nessun nuovo prodotto di terzi: nessuna voce in `THIRD_PARTY.md`.

## 4. Cosa passa nel file comune

| Chiave | Valori | Oggi |
|---|---|---|
| `wear` | `Off`, `Light`, `Heavy` | file di ogni plugin |
| `notes` | `Show`, `Hide` | file di ogni plugin |
| `tapeFont` | `Zeyada`, `RockSalt`, `HomemadeApple` | file di ogni plugin |
| `valuesFont` | `Tape`, `Standard` | file di ogni plugin |
| `recallMarks` (nuova) | `Auto`, `Manual` | stato del progetto, `Behaviour::recallMode` |
| `modelFolders`, `modelFolder` | `set` più una riga per cartella, come oggi | file di The Stripper e di Doggystyle |

Predefiniti invariati: wear Light, notes Show, tape font Zeyada, values font Tape, recall marks Auto, nessuna cartella configurata.

Restano nei file dei plugin: `size` (tutti i plugin con ridimensionamento; The Stripper no), `meterHoldSeconds`, `meterReleaseDbPerSec`, `backTab` (The Stripper).

## 5. Approcci considerati

- **A. Un file comune e i file per plugin con il resto.** Scelto dall'utente. Ogni chiave ha un solo proprietario logico, un plugin non riscrive le chiavi degli altri, la libreria è un header puro.
- **B. Un solo file con chiavi prefissate per plugin.** Scartato: due plugin che salvano nello stesso momento rileggono e riscrivono l'intero file e si sovrascrivono, e un file rovinato toglie anche le impostazioni specifiche.
- **C. Valori condivisi in memoria tra istanze, file solo per salvare.** Scartato: funziona solo nello stesso processo, e alcuni host isolano ogni plugin in un processo a parte. Il file serve comunque.

## 6. Come funziona

### 6.1 Libreria comune

Nuovo header `shared/ui/include/fairy_ui/common_prefs.h`, nello spazio `FairyTapes::Ui`, con test in `shared/ui/tests/` e un target in `shared/ui/CMakeLists.txt` come gli altri. Contiene:

- `struct CommonPrefs` con i campi della tabella del §4. Usa `WearLevel` (`wear.h`), `TapeFontId` (`tape_font.h`) e `RecallMode` (`recall_marks.h`), che esistono già. Gli enum dei plugin (`TapeFont` in ogni plugin, `NotesLevel` e `ValuesFont` in The Stripper) diventano alias o si convertono con lo stesso ordine numerico di oggi, perché i retri leggono `static_cast<int>`.
- `parseCommonPrefs(text)`, `serializeCommonPrefs(prefs)`, `loadCommonPrefs(file)`, `commonPrefsPathFor(home, configHome, appData)` e `commonPrefsPath()`, con le stesse firme e lo stesso stile delle funzioni attuali.
- `updateCommonPrefs(file, modifica)`: rilegge il file subito prima di scrivere, applica la sola modifica richiesta, **conserva le righe che non conosce** (anche chiavi di una versione più nuova di un altro plugin) e scrive in modo atomico. Una scelta dell'utente cambia solo la sua chiave. È la risposta all'anti-obiettivo sulle sovrascritture.
- `CommonPrefsWatcher`: tiene data di modifica, dimensione e contenuto dell'ultimo file visto. `poll()` fa un controllo tipo `stat` (file regolare, dimensione, data); la cadenza di circa uno al secondo viene dal contatore del timer dell'editor, il watcher in sé non ha un limite di frequenza. Rilegge e confronta il contenuto solo se data o dimensione sono cambiate, oppure se la data di modifica è più recente di 4 secondi fa (`kRecentlyModifiedWindow`; erano 2 secondi fino al 2026-12-19, allargati per decisione dell'utente). La seconda regola copre i file system con timestamp grossolani e due scritture ravvicinate con la stessa dimensione, per esempio `Show` e `Hide`. Il file è piccolo e il controllo è circa uno al secondo (contatore dell'editor). Nessun thread, nessun osservatore del sistema operativo: è portabile sulle tre piattaforme. (Scelta mia.)
- Percorso sostituibile: un gancio di processo, usato solo dai test, imposta il percorso di `Common.prefs` al posto di quello letto dall'ambiente e azzera la cache del §7. Editor, processore e controller non cambiano firma. (Scelta mia.)

### 6.2 Rilettura negli editor aperti

Ogni editor usa `CommonPrefsWatcher` dal suo timer già esistente, circa una volta al secondo. Se il file è cambiato, lo ricarica e applica ciò che differisce da quello che ha (wear, notes layer, tape font, values font, e per The Stripper e Doggystyle la lista delle cartelle al prossimo uso del browser). Se i valori letti sono uguali a quelli correnti, non fa nulla, così la scrittura fatta dallo stesso editor non produce un secondo ridisegno. Le applicazioni usano le stesse funzioni di oggi (`setWearLevel`, `setTapeFont`, `setValuesFont`, `applyNotesLayer`).

Quando l'editor si crea o si apre (`loadCommon`), il watcher guarda il file **prima** della lettura con migrazione, e l'editor applica il risultato di quella lettura (deciso il 2026-12-19, revisione finale). Così una modifica fatta da un altro plugin fra le due letture finisce in ciò che l'editor mostra, e il poll successivo vede la scrittura della migrazione (o una modifica più tarda) e la applica. Con l'ordine opposto il watcher assorbiva quella modifica senza mostrarla. Con `Common.prefs` non scrivibile il watcher legge i predefiniti fin dall'inizio, quindi i suoi poll non tolgono le scelte vecchie che la lettura con migrazione ha restituito.

### 6.3 Scrittura

Quando l'utente cambia una di queste impostazioni dal retro, l'editor chiama `updateCommonPrefs` e applica subito il valore a sé stesso, anche se la scrittura fallisce (come oggi). Il file del plugin non viene più toccato per queste chiavi.

Dopo una scrittura riuscita l'editor applica il file così come è stato scritto, letto dal suo watcher (che così resta allineato e al poll successivo non riapplica niente; la lettura è forzata con `reset()` e poi `poll()`, perché una scrittura della stessa dimensione con una data che non si muove, timestamp grossolani o orologio indietro su una condivisione, sembrerebbe invariata e l'editor mostrerebbe la scelta annullata; deciso il 2026-12-19 dalla revisione dei minori): una chiave cambiata da un altro plugin dopo l'ultimo poll si vede subito, non fino a un secondo dopo. Se la scrittura fallisce applica la sua copia locale con la scelta, come prima. Se il file scritto supererebbe il limite di lettura (512 KiB: 64 cartelle da 4096 byte più molte righe sconosciute), le righe sconosciute portate dietro si lasciano cadere e restano tutte le chiavi note, perché un file oltre il limite si leggerebbe come predefiniti. (Decisi il 2026-12-19, correzioni dei minori rimandati.)

La sostituzione atomica del file (rename del file temporaneo sopra `Common.prefs`) passa da `renameWithRetry`: su Windows il rename fallisce finché un altro processo (un altro plugin che legge il file) lo tiene aperto, quindi si riprova fino a `kRenameAttempts` = 5 volte con `kRenamePause` = 20 ms fra un tentativo e l'altro; sugli altri sistemi un tentativo solo (un rename fallito non si risolve aspettando), ma il ciclo è compilato ovunque ed è provato su Linux. Al fallimento finale tutto come prima: il file temporaneo si cancella e la scrittura dà `false`. Il comportamento su Windows non è verificato. (Deciso dall'utente il 2026-12-19.)

### 6.4 Migrazione dai file per plugin

Per chiave, non per file. Ogni volta che un editor si crea o si apre (`loadCommonPrefsMigrated`), e alla prima lettura per ciascun percorso della cache di processo (§7), per ogni chiave **assente** in `Common.prefs` si leggono gli altri file `*.prefs` della stessa cartella (al più 32) e si cerca un valore da migrare. Se c'è, lo si copia nel file comune. Così il risultato non dipende da quale plugin parte per primo. Il limite di 32 si applica dopo l'ordinamento per nome e conta solo i file davvero letti (non ogni `*.prefs` trovato): un file illeggibile, binario o troppo grande si salta e non occupa un posto. I file attuali scrivono sempre tutte le chiavi, anche con il valore predefinito, quindi un valore predefinito non è una scelta dell'utente. Valgono queste regole (scelta mia):

- Un valore diverso dal predefinito vale più di uno predefinito, anche se il file è di un altro plugin. Un utente che ha scelto Heavy in Hotline non lo perde perché Pillow Talk è partito per primo con Light di fabbrica.
- Se due file hanno valori diversi dal predefinito per la stessa chiave, vince quello del file modificato più di recente.
- Se la lettura di migrazione non trova niente da migrare, cioè ogni chiave è assente o predefinita in tutti i file, `Common.prefs` non viene creato (una scrittura dell'utente lo crea sempre): un plugin con file vuoto, assente o tutto predefinito non occupa il posto degli altri.
- Finché una chiave è assente da `Common.prefs` la migrazione la rivaluta a ogni lettura di migrazione; quando la migrazione ha scritto una chiave, quella chiave è decisa: da quel momento le scelte vecchie nei file dei plugin sono ignorate.
- Il file comune contiene solo le chiavi migrate o cambiate dall'utente. Una chiave mai scelta non viene scritta, così non blocca la migrazione di un altro plugin.
- Una scelta esplicita di un valore uguale al predefinito, con la chiave assente dal file, non aggiunge la riga di quella chiave: `updateCommonPrefs` emette solo le chiavi già presenti o cambiate rispetto a quello che ha letto, e il predefinito vale comunque su ogni macchina. Il file però viene riscritto lo stesso: ogni scrittura è atomica, crea la cartella e il file se mancano e li normalizza (toglie commenti e righe vuote, riscrive l'intestazione).
- La migrazione non cancella niente e non tocca i file dei plugin. Le chiavi vecchie si ignorano in lettura (dopo la migrazione i loro valori stanno già in `Common.prefs`) e restano nel file del plugin solo finché quel plugin non lo riscrive: un cambio di SIZE, e per The Stripper un cambio di METER HOLD o METER RELEASE o un clic su una scheda del retro, riscrive il file con le sole chiavi sue. Conseguenza: tornare a una versione precedente a questo lavoro non mostra le scelte fatte da allora, e dopo una riscrittura neanche quelle di prima per quel plugin. (Deciso il 2026-12-19: i writer restano come sono.)
- Se `Common.prefs` non si può scrivere (cartella di sola lettura, un'altra cosa al suo posto), `loadCommonPrefsMigrated` restituisce comunque quello che il file contiene più le scelte vecchie trovate, invece dei predefiniti; la migrazione si ritenta alla lettura successiva. (Deciso il 2026-12-19, revisione finale.) La cache di processo fa lo stesso: finché le scelte migrate non si possono scrivere tiene il valore unito e rifà la migrazione a ogni lettura del file (un file mancante si rilegge a ogni controllo, al più una volta al secondo), finché una scrittura riesce o non resta niente da migrare; prima, dopo un secondo, rileggeva il file mancante come predefiniti. Nella scrittura della migrazione, un gruppo che un altro writer ha portato a un valore non predefinito fra la lettura e la scrittura resta com'è. (Decisi il 2026-12-19, correzioni dei minori rimandati.)
- Cancellare `Common.prefs` non riporta per forza i predefiniti: alla prossima apertura di un editor la migrazione ricopia le scelte vecchie rimaste nei file dei plugin; i predefiniti valgono solo per le chiavi che nessun file offre.
- Le cartelle dei modelli sono un blocco solo, `modelFolders` più le righe `modelFolder`. Una lista configurata, anche vuota, conta come una scelta. Se The Stripper e Doggystyle hanno liste diverse vince il file modificato più di recente, come per le altre chiavi (vedi §10, decisione aperta 2).

## 7. Segni di richiamo

Oggi il modo sta nello stato di ogni istanza (`Behaviour::recallMode`, o `recallMode_` del controller di The Stripper) e `applyRecallOnLoad` lo passa a `RecallMarks::projectLoaded`. Il caricamento del progetto avviene nel `setState` del processore e nel `setComponentState` del controller, anche con l'editor chiuso.

Regola nuova:

- Al caricamento, il modo usato è quello di `Common.prefs`. Il campo salvato nello stato viene letto (il formato non cambia, nessuna versione nuova) ma **ignorato**: dopo la lettura lo si sostituisce con il valore comune, poi si chiama `applyRecallOnLoad`.
- Lo stato continua a scrivere il campo, così i progetti salvati con la nuova versione si aprono anche con una vecchia. Il valore scritto in `getState` è quello letto dalla cache comune in quel momento, non quello di un messaggio dall'editor: funziona anche con l'editor chiuso e non serve un nuovo percorso di messaggi. (Scelta mia.)
- Il retro cambia la scelta nel file comune invece che nel progetto. L'istanza non viene più segnata come modificata per questa scelta. Le altre istanze la prendono con la rilettura del §6.2.
- Conseguenza accettata dall'utente: un progetto salvato in MANUAL, aperto con la preferenza su AUTO, riparte da AUTO e i segni salvati vengono sostituiti dai valori caricati.
- La lettura al caricamento passa da una cache, una per binario di plugin (i moduli si compilano con visibilità nascosta, §3: due plugin nello stesso host non la condividono), ricontrollata con `stat` al più una volta al secondo e protetta da un mutex, e non lancia mai: su qualunque errore restituisce Auto. Non gira sul thread audio. Processore e controller leggono la stessa cache. La cache guarda i file dei plugin (migrazione del §6.4) solo alla prima lettura di ciascun percorso; le riletture dopo una scrittura o una modifica del file non li guardano più. Gli editor invece chiamano `loadCommonPrefsMigrated` quando si creano e quando si aprono, quindi rivalutano la migrazione per le chiavi ancora assenti. (Scelta mia.) Se il file cambia proprio fra le due letture dello stesso caricamento, i segni possono differire, e l'effetto è solo su dove stanno i segni, mai sui parametri. Lo accetto. (Scelta mia.)
- I segni già salvati nello stato restano nello stato come oggi. La regola cambia solo come `projectLoaded` decide, non cosa si salva.

## 8. Plugin per plugin

Per ognuno dei sei: l'editor apre `Common.prefs` (con migrazione dal proprio file), applica i valori, usa `CommonPrefsWatcher`, e le righe del retro per wear, notes layer, tape font, values font e recall marks scrivono il file comune. Il `Prefs` del plugin resta solo con ciò che è suo.

- **The Stripper:** `Preferences` perde wear, notes, tapeFont, valuesFont. Tiene meter, backTab. Il suo controller prende il modo dal file comune (§7). La lista delle cartelle passa al file comune.
- **Pillow Talk, Deep Throat, Hotline, Happy Ending:** `Prefs` tiene solo `size`. `selectedFor` e `applySetting` dei `back_settings.h` leggono i campi comuni da `CommonPrefs`. Il modo dei segni esce dalle chiavi di comportamento del progetto.
- **Doggystyle:** `Prefs` tiene `size`. `modelFolderStore()` legge e scrive il file comune. Il codice che oggi rilegge il file prima di salvare per non perdere le cartelle (`editor.cpp`, `applySetting`) non serve più.

Testo del retro: la riga RECALL MARKS cambia suggerimento per dire che vale per tutti i progetti. Il testo resta nella colonna delle etichette (i test che misurano le etichette restano verdi).

## 9. Test

Il test nasce prima del codice e si vede fallire.

- **`shared/ui` (puri):** parse di ogni chiave e di ogni valore non valido; file mancante, cartella al posto del file, binario, troppo grande; serializzazione e rilettura uguali; `updateCommonPrefs` cambia una chiave e tiene le altre, comprese quelle sconosciute; scrittura atomica e scrittura fallita; migrazione per chiave (chiave assente copiata, presente ignorata, niente da migrare non crea il file, il primo vince); `CommonPrefsWatcher` vede una modifica, non vede un file uguale, regge file sparito e riapparso; cap di cartelle e di byte.
- **Per plugin, in `tests/`:** un cambio di wear, notes, tape font o values font scrive `Common.prefs` e non il file del plugin; l'editor che si apre legge il comune; un secondo editor sullo stesso file si aggiorna dopo il poll; il caricamento di un progetto usa il modo comune e ignora il campo dello stato; un file di stato vecchio si apre uguale. I test che oggi usano `savePrefs(file, p)` per wear e font vanno riscritti.
- **Non verificabile qui:** la rilettura con due plugin diversi in un host vero, su Reaper e Cubase, e le build Windows e macOS. Il rapporto di ogni compito dichiara cosa non è stato provato.

## 10. Decisioni aperte

1. **Testo del suggerimento di RECALL MARKS:** chiusa il 2026-12-19, vedi "Decisioni prese".
2. **Cartelle dei modelli diverse in The Stripper e in Doggystyle:** la migrazione tiene la lista del file modificato più di recente e scarta l'altra. Se l'utente vuole l'unione delle due liste, va detto. È una scelta mia, non ancora confermata.
3. **Prova in host:** la rilettura dal vivo tra istanze e tra plugin va provata dall'utente in un host vero.
4. **Dove sta RECALL MARKS sul retro:** chiusa il 2026-12-19, vedi "Decisioni prese".
5. **Prima nota e SIZE:** chiusa il 2026-12-19, vedi "Decisioni prese".
6. **Testi della seconda nota diversi fra plugin:** chiusa il 2026-12-19, vedi "Decisioni prese".

### Decisioni prese

- **Finestra del watcher (2026-12-19):** allargata da 2 a 4 secondi (`kRecentlyModifiedWindow` in `common_prefs.h`), per i file system con timestamp grossolani (HFS+, SMB, FAT) dove due scritture ravvicinate della stessa dimensione, per esempio Show e Hide, potevano perdersi per sempre (§6.1).
- **Rename su Windows (2026-12-19):** retry con pausa, `renameWithRetry` con 5 tentativi a 20 ms su Windows, poi il comportamento di prima (§6.3). Non verificato su Windows.
- **RECALL MARKS in APPEARANCE (2026-12-19):** la riga esce da BEHAVIOUR ("saved with the project") ed entra nel riquadro APPEARANCE di tutti e sei i plugin, perché vale per tutti i progetti. La prima nota (`Back::kOwnershipNote` in `fairy_ui/back_panel.h`) resta: "Appearance settings and RECALL MARKS belong to you: they apply to every project and every Fairy Tapes plugin." Con la stessa logica le cartelle dei modelli (NAM MODELS di Doggystyle, MODEL FOLDERS di The Stripper) passano in APPEARANCE: stanno in `Common.prefs`, non nel progetto (scelta mia).
- **SIZE fuori da APPEARANCE (2026-12-19):** nuovo gruppo per plugin in fondo al riquadro di destra, sotto le righe di BEHAVIOUR: titolo "THIS PLUGIN" con sottotitolo "saved for this plugin only" (`BackColumn::ThisPlugin`, `Back::kThisPluginTitle`/`kThisPluginSubtitle`; disegnato dal kit comune in `back_view.cpp` con una riga divisoria interrotta dal titolo). Ci va SIZE in Pillow Talk, Deep Throat, Hotline, Happy Ending e Doggystyle; in The Stripper, che non ha SIZE, METER HOLD e METER RELEASE. NAM INFERENCE di The Stripper resta in BEHAVIOUR.
- **Suggerimento e seconde note (2026-12-19):** il suggerimento "same for all projects" di RECALL MARKS resta. La seconda nota segue in tutti i plugin lo schema "<elenco> are saved in the project, with the parameters." (`Back::projectNote`), con l'elenco delle righe di BEHAVIOUR e di ciò che si salva nel progetto: Pillow Talk "DISPLAY WINDOW, DISPLAY PEAKS, TEMPO FALLBACK, RE-ROLL, the tape writing and MARK NOW", Deep Throat "LATENCY, RE-ROLL, the tape writing and MARK NOW", Hotline e Doggystyle "The tape writing and MARK NOW", Happy Ending "OVERSAMPLING, RE-ROLL, the tape writing and MARK NOW", The Stripper "RE-ROLL, the tape writing and MARK NOW". La spiegazione della latenza di Deep Throat esce dalla nota; dopo la revisione il suggerimento della riga LATENCY porta il costo di LIVE, "LIVE: no delay, breaths late" (nella colonna: 135 px su 144), mentre il ritardo di MIX resta sulla scheda ROUTING (LOOKAHEAD, MIX ONLY). Il riquadro NOTES è pieno (quattro righe su quattro), quindi una nota in più non entra. I test di ogni plugin misurano che la nota stia nella sua riga.
- **NAM spento per ora in Doggystyle e The Stripper (2026-12-19):** trattato come bypassato e non attivabile, senza opzione di CMake: il codice resta compilato. Una costante per plugin, `kNamEnabled = false` in `src/params.h` di ciascuno, con `namStageOn(...)`: lo stadio non gira mai, nessun modello caricato e nessun worker NAM, il pulsante (IN di Doggystyle, interruttore NAM dello Stripper) e la striscia del modello ignorano i clic e sono disegnati spenti, il pulsante delle cartelle (FOLDERS... / MANAGE...) è disabilitato con il suggerimento "NAM is disabled for now". I parametri (NAM Bypass, Drive NAM) restano con i loro default e lo stato non cambia formato né versione. Le cartelle dei modelli restano in `Common.prefs`: il browser solo non si apre. Il problema del registro NAM condiviso su Linux fra i due plugin nello stesso host (visibilità di default di `nam_drive` e `gpu_nam`) resta, ma senza modelli caricati non si presenta; va ripreso quando NAM si riaccende.

## 11. Documenti da aggiornare nello stesso commit del codice

- `docs/DESIGN_SYSTEM.md`: nuova sezione sulle preferenze comuni e su cosa resta per plugin.
- README di ogni plugin, in inglese: dove descrivono le preferenze e il file.
- Spec e piani di ogni plugin che nominano le preferenze (`pillow-talk-gui`, `hotline`, `deep-throat-gui`, `happy-ending`, `doggystyle-gui`, `the-stripper-completion`), con la decisione e lo stato dei compiti.
- `docs/superpowers/notes/recall-marks-rollout.md`: il modo dei segni ora è una preferenza.
- `CLAUDE.md`, §8: puntatore a questa spec.
- Messaggi di commit: tipo `feat`, scope con tutti i plugin toccati, perché cambia ciò che vede l'utente.

## 12. Lasciato a chi costruisce

- Come e dove si ancora il timer di rilettura in ogni editor, riusando quello che c'è.
- Il nome esatto degli alias degli enum e come si evitano le conversioni doppie.
- Dove vive la cache del modo di richiamo (un solo punto, nello stesso header) e come si resetta nei test.
- L'ordine dei compiti: libreria e test, poi un plugin pilota (consiglio Pillow Talk), poi gli altri.
- Il piano va scritto con la skill dei piani e va in `docs/superpowers/plans/2026-12-18-common-prefs.md`.
