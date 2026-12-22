# Deep Throat — Editor (GUI) — Design

**Data:** 2026-10-24
**Stato:** implementata (2026-10-31, commit da `621d89c` a `a2b33f0` più la chiusura dei documenti); punti aperti per l'utente nel §11
**Suite:** Fairy Tapes
**Spec del plugin:** `docs/superpowers/specs/2026-10-10-deep-throat-design.md` (DSP, 25 parametri; §10 descrive la grafica ad alto livello)
**Riferimento visivo (fonte di verità delle coordinate):** `src/deep-throat/docs/mockups/deep_throat_rack.html`
**Regole comuni:** `docs/DESIGN_SYSTEM.md`

## 1. Scopo e successo

Scrivere l'editor VSTGUI di Deep Throat, uguale alla preview HTML (pannello 1000 × 614): riquadri con il titolo sul bordo basso, pulsante IN di ogni modulo, selettore di modo a faccia illuminata, SCOPE e LEVEL animati dal motore, retro con le schede SETTINGS, MODES, ROUTING e CREDITS. Prima di questo lavoro il plugin non aveva editor (l'host mostrava la lista dei parametri).

Successo: aprendo il plugin in un host (o con il tool di render fuori schermo) si vede lo stesso pannello della preview; ogni parametro si regola dalla UI e dall'automazione; i meter e lo scope seguono il segnale; lo stato si salva e si ricarica (anche quello di versione 1); i test restano verdi.

## 2. Decisioni (2026-10-24)

- **Una spec e un piano** per fronte e retro; nel piano il fronte viene per primo, il retro è l'ultimo gruppo di task.
- **Struttura copiata da Pillow Talk dentro `src/deep-throat/`**, con il kit `shared/ui` per tutto ciò che esiste (manopole, pulsanti, selettori, meter, retro, usura, viti, nastro, flip, schema ROUTING). Estrarre prefs, decor e nastri in `shared/` (oggi duplicati in The Stripper e Pillow Talk) tocca altri plugin e resta fuori: da fare in un'altra chat.
- **Una sola tabella per modalità** (`mode_table.h`), letta dai blocchi DSP, dall'engine e dalla UI (scritte dinamiche e scheda MODES), come chiede `DESIGN_SYSTEM.md` ("generata dalla stessa tabella usata dal codice").
- **Dati per scope e meter** tramite parametri di visualizzazione nascosti (ID da 1000), a circa 16 ms, come in Pillow Talk. Nessuna allocazione nel thread audio.
- **Stato v2:** dopo i 25 valori si salva il decor (seme, viti, testi dei nastri). La v1 si carica con i default.
- Niente file `.uidesc`: viste costruite in codice, come negli altri plugin.

## 3. Struttura dei file

`src/deep-throat/src/ui/` (namespace `FairyTapes::DeepThroat::Ui`; le parti pure non includono VSTGUI):
- `editor_size.h`: 1000 × 614 (da `fairy_ui/editor_size.h`).
- `layout.h`: tabella pura: riquadri, controlli (kind, rect, nome, scala, LED), elementi stampati (serigrafia), regole di attenuazione (IN, bypass), nastri e viti di base.
- `editor.{h,cpp}`: `VSTGUIEditor`, costruzione delle viste per livelli, legame ai parametri (`beginEdit` / `performEdit` / `endEdit`), timer UI che applica i cambi dall'host e legge i parametri di visualizzazione, flip del retro.
- `panel_view.{h,cpp}`: sfondo e grana (livello 1) e bordi con titoli (livello 2).
- `scope_view.{h,cpp}` e `history.h`: vista SCOPE e buffer circolare dei valori (parte pura testabile).
- `prefs.{h,cpp}`: preferenze di questo plugin, file `<cartella preferenze>/FairyTapes/DeepThroat.prefs`, solo `size=` (dal 2026-12-18 wear, notes, tapeFont, valuesFont e il modo dei segni di richiamo stanno in `Common.prefs`, `fairy_ui/common_prefs.h`, vedi §12).
- `decor.{h,cpp}`, `screw_angles.h`, `tapes.h`, `tape_view.{h,cpp}`: posizionamento di nastri e viti dal seme, come Pillow Talk.
- `back_settings.h`, `back_modes.h`, `routing_diagram.h`, `credits.h`: contenuti delle quattro schede del retro.
- `tools/render_editor.cpp`: render fuori schermo del fronte e delle quattro schede in PNG (cartella scratch), per il confronto con la preview.

Fuori da `ui/`: `src/mode_table.h` (nuovo), `src/display.h` (valori di visualizzazione), modifiche a `engine`, `processor`, `controller`, `state.h`, CMake.

## 4. Pannello frontale

Pannello 1000 × 614, titoli dei riquadri sul bordo basso, regole di `DESIGN_SYSTEM.md`. La tabella di layout trascrive la preview: i contenuti dei moduli (`modBox`) hanno l'origine spostata di −12 px in y, l'IN sta in `(x+w−29, y+38)` in tutti i riquadri dei moduli, come chiede `DESIGN_SYSTEM.md` (dal 2026-12-03; prima 24 px come la prima preview, con 34 per BREATH e 36 per DE-ESS); i LISTEN di BREATH e DE-ESS stanno nella colonna dell'IN. Preview e tabella di layout allineate.

Riquadri (x, y, w, h): INPUT (24,96,110,130), SCOPE (140,96,324,130), LEVEL (470,96,330,130), OUTPUT (806,96,170,130), MODE (24,238,130,174), RIDER (160,238,234,174), BREATH (400,238,355,174), EQ (761,238,215,174), DE-ESS (24,424,237,166), COMP (267,424,403,166), TONE (676,424,300,166).

I 25 parametri, ciascuno legato a un solo controllo:
- **12 manopole** (`RackKnob`): Input, Output, Rider Target, Rider Range, Breath Amount, Breath Sensitivity, EQ Amount, De-ess Amount, De-ess Freq, Comp Amount, Comp Mix, Tone. Valori stampati sotto la manopola (font dei valori delle preferenze), campo modificabile con un clic sul valore, doppio clic = valore predefinito.
- **9 pulsanti on/off** (`RackToggle`, LED rosso): Bypass (nel riquadro OUTPUT, in alto a destra), sei IN (Rider, Breath, EQ, De-ess, Comp, Tone), Breath Listen, De-ess Listen.
- **Mode** (`RackLitChoice`, tre facce impilate SPEAK / SING / PUKE, faccia attiva illuminata ambra) nel riquadro MODE, con la sigla a due righe in alto a sinistra.
- **Tre selettori a ciclo** (`RackCycle`, LED giallo acceso quando il valore non è quello predefinito, valore sotto il LED): Comp Ratio (AUTO, 2, 3, 4, 6, 8, 10, 20:1), Comp Dist (AUTO, OFF, Dist 2, Dist 3), Comp SC HPF (OFF, 80 Hz, 150 Hz). In AUTO il valore stampato mostra quello imposto dalla modalità (per esempio `AUTO 3:1`).

Scritte dinamiche (serigrafia, sotto l'usura): sigla del rilevatore (SPECTRAL / LEVEL) in BREATH, descrizione della modalità in MODE, `MAX ±x dB · y dB/s` in RIDER, HPF e MUD CUT in EQ (seguono modalità e Amount: `hpf × (0.5 + Amount)`, `mud × 2·Amount`), i tre valori in dB del Tone (seguono modalità e manopola), `MOSTLY OFF IN PUKE (X0.15)` in DE-ESS solo in Puke. Tutte derivano da `mode_table.h` e dai valori correnti dei parametri tramite funzioni pure.

Attenuazione (35%), come la preview: un modulo con IN spento attenua i propri controlli e le proprie scritte, compreso il suo Listen (BREATH e DE-ESS); il Bypass globale attenua tutto tranne il proprio pulsante (anche gli IN si attenuano); SCOPE e LEVEL si attenuano solo col Bypass, salvo le righe IN e OUT dei meter e i LED di clip. Le scritte stampate seguono la preview: titolo, FAIRY TAPES, tagline, le etichette di LEVEL (L, R, IN, OUT, CLIP) e le sigle di MODE non si attenuano mai; la scala e l'etichetta GR, la legenda dello SCOPE e le scritte dei moduli sì (flag `dimsWithBypass` su ogni testo).

Controlli a scatti (Mode, Ratio, Dist, SC HPF): un valore dell'host fuori griglia si mostra sullo scatto che usa il DSP (`stepIndex` dell'SDK), così faccia accesa, scritte AUTO e audio coincidono. Le stringhe dei valori mostrate dall'host (`getParamStringByValue`) sono quelle del pannello, prodotte da una funzione pura comune a controller ed editor (`src/value_format.h`); il testo digitato passa per la stessa analisi ("%" sul Tone è la sua scala con segno, sulle altre manopole la corsa).

Livelli (dal fondo): pannello, bordi e titoli, serigrafia, usura, nastri, viti, controlli, SCOPE, meter, LED. La spia BREATH sta sul livello più alto (la `ReadoutView` separa le scritte, sotto l'usura, dalla spia, sopra), come nella preview.

## 5. Dati dal motore alla UI

Parametri nascosti, sola lettura, fuori dallo stato e dall'automazione (`kMeterBase = 1000`): ingresso L e R (picco in dB, scala −60..+6), uscita L e R, riduzione del compressore (0..21 dB), inviluppo della voce (dB, livello RMS del segnale lineare mono d'ingresso, quello del Rider), guadagno del Rider (dB, ±range), probabilità del respiro (0..1, uscita del rilevatore), clip ingresso e clip uscita (booleani), più `kClearClips` (trigger dalla UI, riconosciuto dal processor).

L'engine accumula questi valori senza allocare (massimo del periodo per i picchi, la voce, il respiro e la riduzione del compressore; minimo per il guadagno del Rider; ultimo valore per gli altri) e un limitatore di velocità ne consente la scrittura ogni circa 16 ms di audio (`DisplayRateLimiter` di Pillow Talk come modello). Il processor li scrive come punti di parametro in uscita; il controller li registra con i flag `kIsReadOnly | kIsHidden`.

Lo SCOPE sta sulla linea temporale dell'**ingresso**: il buffer circolare dell'editor tiene 292 punti (una colonna di pixel ciascuno, un punto per ogni giro del timer dell'editor da 30 ms, quindi circa 8,8 s; il processor scrive ogni 16 ms e l'editor legge l'ultimo valore); la linea del guadagno del Rider è quella calcolata per l'audio ritardato, quindi appare circa D prima (80 ms più un frame del rilevatore spettrale: circa 101 ms a 48 kHz) rispetto alla voce disegnata: è solo estetico, scritto nei limiti noti del README.

Scala dello SCOPE come la preview (decisa nel Task 9): la voce va da −64 dB (in basso, 2 px sopra il bordo) a −10 dB (94 % dell'altezza); il guadagno del Rider ±6 dB occupa l'85 % della mezza altezza attorno alla linea tratteggiata di metà (0 dB), così nessuna traccia tocca il bordo. Filtri nell'editor, come la preview (il motore riporta i valori grezzi): il respiro (spia BREATH e banda rossa dello SCOPE) si mostra solo con Breath IN acceso e senza Bypass; la linea del guadagno del Rider sta su 0 dB (metà) col Bypass o con RIDER IN spento (dal 2026-12-03; il motore continua a girare sotto Bypass); con il Bypass la riga GR è vuota (con Comp IN spento il motore riporta già 0, perché la GR è scalata dalla rampa di Comp IN). Il filtro sta nell'editor: il motore continua a riportare la probabilità grezza del rilevatore.

**Elaborazione ferma (2026-12-03):** quando l'host smette di chiamare `process` (plug-in disattivato o non elaborato) i valori di visualizzazione non arrivano più. Il controller conta ogni valore di visualizzazione che l'host gli passa (`setParamNormalized` sugli ID `kDisp*` e `kClearClips`, anche se il valore è lo stesso: `displayBeat`); se per 17 giri del timer (circa 0,5 s) il conteggio non cambia, l'editor mostra valori neutri: righe LEVEL che scendono a vuoto (con il picco mantenuto), LED di clip e spia BREATH spenti, punti di silenzio nello SCOPE con la linea del Rider su 0 dB. Il primo valore che torna si mostra subito. Tutto sul thread della UI, niente nel thread audio. Limite: un host che non ripassasse valori identici farebbe vedere i meter neutri durante il silenzio digitale (solo estetico).

## 6. Stato v2 e preferenze

Stato v2 (little endian): v1 (int32 versione, 25 `double`), poi `uint32` seme, 4 × `float32` angoli delle viti, `uint32` numero di testi, per ogni testo `uint32` lunghezza e byte. La v1 si carica con i default del decor (seme 0 = "nessuno ancora": lo genera `ensureSeed` fuori dal thread audio e si salva con il prossimo `getState`). Tutto ciò che si legge è sanificato come in Pillow Talk (angoli finiti, testi ASCII stampabili, al massimo 14 caratteri e un testo per posto di nastro); uno stato corrotto è rifiutato intero. `kStateVersion` passa a 2. **Stato v3 (2026-11-02, spec del plugin §9b):** dopo il decor un `uint32` LATENCY (0 MIX, 1 LIVE) nella struttura `Behaviour` del decor; anche il blob del messaggio "Decor" finisce con questo blocco; v1 e v2 si caricano in MIX. **Stato v4 (2026-12-04, segni di richiamo, regola comune di `docs/DESIGN_SYSTEM.md`):** dopo LATENCY il blocco dei segni (`uint32` modo 0 Auto / 1 Manual in `Behaviour::recallMode`, `uint32` flag 0/1, altro = stato rifiutato, 25 `double` normalizzati: lo stesso blocco del v4 di Pillow Talk), anche nel messaggio "Decor"; v1-v3 si caricano senza segni e in Auto; segni ripuliti (0..1, uno non finito prende il valore caricato del parametro). Al caricamento (`setState` del processor, `setComponentState` del controller) `applyRecallOnLoad`: Auto segna i valori appena caricati, Manual tiene quelli salvati.

Preferenze: in `DeepThroat.prefs` resta solo size (75, 90, 100, 125: SIZE della finestra, solo di questo plug-in, dal 2026-12-03); in `Common.prefs`, comune a tutta la suite dal 2026-12-18, stanno Wear (Off, Light, Heavy), notes (NOTES LAYER: mostra o nasconde i segni di richiamo, dal 2026-12-04), tapeFont, valuesFont e recallMarks (Auto, Manual). SIZE si legge quando l'editor viene creato (l'host chiede subito la dimensione), il file comune anche all'apertura e poi ogni secondo circa mentre l'editor è aperto; scritte in modo atomico; un problema qualsiasi dà i default. Le impostazioni dello stato dell'istanza (seme, viti, testi) vanno al decor.

## 7. Tabella unica per modalità

`src/mode_table.h`, header-only: per ognuna delle tre modalità (Speak, Sing, Puke), in `constexpr`: tipo di rilevatore, range massimo e pendenza del Rider (`mode_presets.h` è stato rimosso: i blocchi DSP e l'engine leggono direttamente `modeRow`), HPF e taglio del fango dell'EQ, scala del de-esser (1, 1, 0.15), rapporto e Dist in AUTO del compressore, guadagni del Tone a +100% (mud, presenza, aria). I blocchi DSP e l'engine leggono da qui al posto delle costanti locali. I test dei blocchi restano invariati e verdi; nuovi test fissano i valori della tabella ai numeri della spec del plugin.

Dalla stessa tabella una funzione pura (`back_modes.h`) produce le righe della scheda MODES.

## 8. Retro

Template fisso (quello di `stripper_rack.html`, vedi `DESIGN_SYSTEM.md`; il retro non ha viti, come il template condiviso): titolo della scheda in corsivo 38 px, "FAIRY TAPES" sotto, in alto a destra "DEEP THROAT · VOCAL CHANNEL STRIP VST3", link alle schede nell'ordine SETTINGS, MODES, ROUTING, CREDITS e **← BACK**; flip 3D come negli altri plugin (`PanelFlip`, circa 0,8 s).
- **SETTINGS:** APPEARANCE (Wear, Tape font, Values font, LOOK con RE-ROLL, SIZE 75 / 90 / 100 / 125 %; salvate per l'utente, tutte comuni a tutti i plugin tranne SIZE, dal 2026-12-18), BEHAVIOUR (salvata con il progetto, tranne RECALL MARKS, che dal 2026-12-18 è una preferenza comune dell'utente in `Common.prefs`) e NOTES; RE-ROLL dà all'istanza un nuovo seme (viti e nastri azzerati). Implementata con il template fisso condiviso (`fairy_ui/back_view.h`): a destra il riquadro BEHAVIOUR con una riga, **LATENCY** MIX / LIVE (dal 2026-11-02, spec del plugin §9b; prima il riquadro era vuoto), NOTES sotto con 4 righe; le righe segnaposto della prima preview (METER HOLD/RELEASE) non ci sono. **Segni di richiamo (dal 2026-12-04, regola comune, modello Pillow Talk):** NOTES LAYER torna in APPEARANCE (seconda riga, Hide / Show) perché ora ha uno strato da mostrare o nascondere; in BEHAVIOUR, sotto LATENCY, **RECALL MARKS** Auto / Manual e il pulsante **MARK NOW**; la quarta nota dice il doppio clic e Alt + doppio clic. Sei righe in APPEARANCE e tre in BEHAVIOUR stanno nel template `kTall` (sette righe ogni 48 px), i suggerimenti finiscono prima dei controlli (misurato in un test). Sul fronte un tratto di biro blu sulla scala delle sole manopole (12; niente segni per pulsanti, MODE e i tre selettori del COMP) quando la manopola si è spostata del 2 % o più dal valore del caricamento (Auto) o dell'ultimo MARK NOW; Alt / Ctrl + doppio clic la riporta al segno mentre il segno si vede; la vista comune (`RecallMarksView`) sta sopra l'usura e sotto nastri, viti, SCOPE e controlli. RECALL MARKS non chiede il riavvio di latenza (solo LATENCY lo fa). Con LIVE il fronte mostra `LEVEL DETECTOR · LIVE` in ambra nel riquadro MODE e la sigla del rilevatore in BREATH dice LEVEL. La preview ha ora la stessa disposizione (APPEARANCE e BEHAVIOUR affiancati, NOTES sotto, SIZE come quinta riga). **SIZE** (dal 2026-12-03, `DESIGN_SYSTEM.md`, modello Happy Ending): finestra = 1000 × 614 × fattore dell'host × SIZE (`fairy_ui/editor_size.h`), frame e istantanee del flip con lo stesso zoom; una scelta chiede all'host la nuova finestra (`IPlugFrame::resizeView`); se l'host rifiuta, finestra e zoom restano, la scelta resta salvata e vale alla prossima creazione dell'editor, e le altre impostazioni non la richiedono di nuovo.
- **MODES:** "WHAT THE MODE BUTTONS DO", generata dalla tabella del §7, con la colonna della modalità attiva in giallo.
- **ROUTING:** schema fisso trascritto dalla preview con `RoutingBuilder` (riquadri SIGNAL FLOW e LEGEND); l'ordine è quello del motore audio. La LEGEND sta dove la mette il template condiviso, non esattamente dove la mette la preview.
- **CREDITS:** nome, versione (`src/version.h`, letta anche da `plug.cpp`) e licenza nel riquadro DEEP THROAT del template condiviso (in più rispetto alla preview); COMPONENTS AND LICENSES: VST 3 SDK (Steinberg, MIT), VSTGUI (Steinberg, BSD-3-Clause), Zeyada (OFL-1.1), Rock Salt e Homemade Apple (Apache-2.0); NOTICES con l'avviso sul marchio VST. Nessun altro componente di terzi (il DSP è scritto da noi).

## 9. Test e verifiche

- **Layout (puro):** ogni ID dei 25 parametri compare in un solo controllo; ogni rettangolo sta dentro il pannello e dentro il proprio riquadro; nessuna sovrapposizione tra controlli; IN in `(x+w−29, y+38)` in ogni modulo; regole di attenuazione per modulo e per Bypass.
- **Scritte dinamiche (pure):** per ogni modalità e valore di Amount/Tone le stringhe di EQ, Tone, Ratio, Dist, sigla del rilevatore e `MAX ±` coincidono con la tabella.
- **Tabella per modalità:** valori fissati alla spec; i blocchi DSP la usano (i loro test esistenti passano senza modifiche).
- **Stato:** v1 e v2 round trip, v1 carica con decor di default, rifiuto di dati corrotti, sanificazione di angoli e testi.
- **Dati di visualizzazione:** mappatura dB → normalizzato, accumulatori senza allocazioni (contatore di `operator new`), limitatore di velocità, `kClearClips`.
- **Scope:** buffer circolare e conversione in punti (pura).
- **Editor:** il test della factory crea la vista, la apre e la chiude senza finestra e controlla il conteggio dei riferimenti (come Pillow Talk); i parametri nascosti non compaiono nell'automazione. Il comportamento dell'editor (controlli che seguono l'host, modifiche dell'utente, meter, scope, nastri, viti, flip) si prova in `deep_throat_editor_tests` (`tests/test_editor.cpp`), con un `Controller` reale come host e una struct amica `EditorTest`, senza finestra: **solo Linux** (dipende dalla factory VSTGUI di Linux, come il tool di render). Stato v2 e messaggi del decor sul modulo reale: `deep_throat_state_module_test` (`tests/test_state_module.cpp`, classi host dell'SDK).
- **Visivo:** il tool di render produce fronte e le quattro schede in PNG; il confronto con la preview è a occhio e va dichiarato come tale, non come test automatico. I colori e il flip 3D non sono verificabili senza un host: si dichiara cosa non è stato provato.
- Build: solo i target `deep_throat`, `deep_throat_tests`, `deep_throat_factory_test`, `deep_throat_state_module_test`, `deep_throat_ui_tests`, `deep_throat_editor_tests` e `deep_throat_render`, `-j2`, uno alla volta quelli con VSTGUI, in una cartella fuori dal repo. La compilazione su Windows e macOS non è verificata in locale: la verifica la CI al merge verso `master`.

## 10. Rischi e fuori scopo

- La prima compilazione di VSTGUI sul target `deep_throat` è lenta e pesante in memoria: `-j2`, un solo target alla volta.
- Il bundle cresce (VSTGUI e kit); la CI deve già installare le dipendenze di VSTGUI su Linux (lo fa per gli altri plugin).
- Il collegamento di meter e scope dipende dai parametri nascosti: un host che li mostri nell'automazione sarebbe un difetto del controller (flag da verificare nel test).
- Fuori scopo: gli altri plugin, l'estrazione in `shared/`, preset, ridimensionamento libero della finestra (dimensione fissa per fattore dell'host e SIZE, come gli altri).

## 11. Decisioni aperte

- **Meter IN dopo INPUT (regola comune dell'utente, 2026-12-21, fatta):** il picco e il CLIP IN si leggono dopo il gain d'ingresso; con il Bypass seguono la dissolvenza verso l'ingresso com'è (il gain è fuori). ROUTING: IN METER e CLIP IN tra INPUT e DELAY, il Bypass parte dalla presa prima di INPUT (preview, editor, `routing.png`). Test in `test_deep_throat.cpp` (`test_display_peaks_and_clip`) e `test_ui.cpp`. Supera le voci del 2026-11-02 sul meter all'ingresso grezzo.

Da decidere con l'utente (emerse durante l'implementazione):

- **Viti sul retro della preview:** il retro della preview disegna le quattro viti, il template condiviso no (l'editor segue il template). È l'unica differenza rimasta tra retro della preview e template (verificato il 2026-12-03: SETTINGS con SIZE, posizione dei link, LEGEND di ROUTING e riquadro DEEP THROAT di CREDITS coincidono). Togliere le viti dalla preview o aggiungerle al template condiviso.
- **Copie da Pillow Talk:** `state_stream.h`, `ensureSeed`/`newRandomSeed`, `messages.h` e `rerolledDecor` (quarta copia) sono copie quasi alla lettera di Pillow Talk; con prefs, decor e nastri (tre copie) vanno spostati in `shared/` da un'altra chat.
- **Inviluppo della voce:** è lo stesso della preview (livello dopo il guadagno d'ingresso), salvo la finestra RMS di 200 ms del Rider al posto della media della preview.
- **Ridimensionamento in un host reale:** SIZE e il rifiuto di `resizeView` sono provati con un host simulato; resta da provare in host veri (Linux, Windows, macOS, dove il fattore dell'host vale 1). Le istantanee del flip prendono lo zoom della finestra quando i lati vengono creati: dopo un cambio di SIZE (o del fattore dell'host) a editor aperto il giro usa lo zoom vecchio fino alla riapertura (`PanelFlip` condiviso non ha un modo di cambiarlo; Happy Ending fa lo stesso): da decidere se aggiungerlo in `shared/ui`.
- **Segni di richiamo in un host reale (2026-12-04):** caricamento di un progetto (Auto e Manual), Alt / Ctrl + doppio clic e MARK NOW che segna il progetto modificato sono provati solo con test e render; da provare in host veri.
- **Windows e macOS:** la compilazione dell'editor su queste piattaforme non è verificata (la fa la CI al merge `pre-release` → `master`); i test dell'editor e il tool di render girano solo su Linux.

Restano dalla prima stesura:

- Nessun controllo "display window" come in Pillow Talk: finestra dello scope fissa a 292 punti. Da rivedere se sembra corta.
- Il confronto con la preview è manuale: se serve un confronto automatico (immagini di riferimento) va deciso a parte.

## 12. Decisioni prese durante l'implementazione (2026-10-24 → 2026-12-03)

- Lavoro direttamente su `pre-release` nel checkout condiviso, senza worktree.
- Test di stato, decor e messaggi in `deep_throat_state_module_test` (non in `test_factory.cpp`, che apre solo il modulo); comportamento dell'editor in `deep_throat_editor_tests` (Task 7).
- Bypass globale: attenua tutto tranne il proprio pulsante, IN compresi (come la preview; la vecchia frase del §4 "e IN/OUT dei clip" era imprecisa).
- IN a 24 px dal bordo destro come la preview (BREATH 34, DE-ESS 36); superata il 2026-12-03: 29 px ovunque, vedi sotto.
- Listen di BREATH e DE-ESS si attenua con l'IN del proprio modulo, come la preview.
- Scritte stampate: si attenuano come nella preview (18 testi con `dimsWithBypass`).
- Stringhe dei valori nell'host uguali a quelle del pannello tramite `src/value_format.h` (prima l'host mostrava "+0.0 dB", "%" e "6501 Hz"); tolleranza del giro andata e ritorno di De-ess Freq 0,014 (metà dello scatto di 0,1 kHz a 4 kHz).
- Controlli a scatti: mostrano lo scatto del DSP anche per valori fuori griglia.
- GR scalata dalla rampa di Comp IN nel motore (Comp IN spento → GR 0).
- Spia BREATH e banda dei respiri accese solo con Breath IN acceso e senza Bypass; riga GR vuota col Bypass; filtri nell'editor, il motore riporta i valori grezzi.
- Scala dello SCOPE come la preview (voce al 94 % dell'altezza con 2 px di margine in basso, Rider ±6 dB all'85 % della mezza altezza); timer dell'editor a 30 ms (292 punti ≈ 8,8 s).
- Spia BREATH sul livello più alto (scritte e spia separate nella `ReadoutView`).
- Pannello con Wear Off e seme fisso 0x51 nei test dei pixel; la vista del nastro usa il riquadro del modello del decor (margine 4 px), così posizionamento e disegno coincidono.
- SETTINGS, ROUTING e CREDITS con il template fisso condiviso (vedi §8 e §11); link alle schede circa 10 px a destra della preview.
- `deepThroatRouting()` restituisce un `BackRouting` con lo schema in `.flow`; versione del plugin in `src/version.h`.
- **Scheda ROUTING allineata al motore (2026-11-02):** IN METER e CLIP IN sull'ingresso grezzo, poi INPUT, poi DELAY; il rilevamento parte dopo INPUT; il Bypass dall'ingresso grezzo; legenda "LISTEN plays what DE-ESS or BREATH removes (BREATH wins)". Preview ed editor insieme, test `test_routing_diagram_input_side_follows_the_engine`.

**Correzioni del 2026-12-03 (piano, Task 14):**

- Usura e grana su ogni manopola e pulsante: l'editor chiama `setWear` su `RackKnob`, `RackToggle`, `RackCycle` e `RackLitChoice` (seme per controllo, livello del pannello) alla creazione, al cambio del livello e con un seme nuovo, come Pillow Talk e Happy Ending; il tool di render passa dallo stesso codice. Il test della grana del pannello misura ora lo scarto di ogni riga del margine (la grana resa dai filtri della preview, dal 2026-12-03, è più fine).
- Riga SIZE in APPEARANCE (§6, §8), modello Happy Ending.
- IN a 29 px dal bordo destro in tutti i moduli, LISTEN nella colonna dell'IN (§4); preview e immagine `docs/images/panel.png` rigenerate.
- Linea del Rider su 0 dB col Bypass o con RIDER IN spento, filtrata nell'editor (§5).
- Testi e lettura dei valori indipendenti dal locale C: l'uscita di `snprintf` riporta il punto al posto del separatore del locale, i numeri si leggono con un `istringstream` nel locale classico (non più `strtod`); "6.5" e "6,5" valgono 6,5. Resta su `strtod` solo il lettore dei pulsanti on/off del controller (`parseNumber`, testi "0"/"1").
- Meter, clip, spia e SCOPE non restano fermi quando l'elaborazione si ferma (§5).

**Preferenze comuni a tutta la suite (2026-12-18, spec `2026-12-18-common-prefs-design.md`, piano `2026-12-18-common-prefs.md` Task 5):**

- Wear, notes layer, tape font, values font e il modo dei segni di richiamo stanno in `FairyTapes/Common.prefs` (`fairy_ui/common_prefs.h`), uguale per tutti i plugin, tutte le istanze e quelle future; `DeepThroat.prefs` tiene solo `size=` (le chiavi vecchie si ignorano in lettura e non si scrivono più: `loadCommonPrefsMigrated` le copia nel file comune finché lì la chiave manca, e restano nel file del plugin solo fino alla sua prossima riscrittura (un cambio di SIZE), che scrive solo le chiavi sue; tornare a una versione precedente alle preferenze comuni non mostra le scelte fatte da allora). `Prefs` ha solo `size`; `TapeFont` è un alias di `FairyTapes::Ui::TapeFontId`.
- `applySetting(key, index, CommonPrefs&, Prefs&)` dà `bool` per le chiavi comuni (WEAR, NOTES LAYER, TAPE FONT, VALUES FONT, RECALL MARKS) e per `kSetSize`; `applyBehaviourSetting` perde `kSetRecallMode` e tiene `kSetLatency`; `selectedFor`, `settingsItems` e `backContent` ricevono `CommonPrefs`. RE-ROLL, LATENCY e MARK NOW restano del progetto o dell'istanza.
- **Editor:** `loadCommon()` (alla creazione e a ogni `open()`) legge il file comune con la migrazione, applica i valori e sincronizza un `CommonPrefsWatcher`; il timer lo interroga ogni `kCommonPollTicks = 33` tick (circa un secondo a 30 ms) e `pollCommon()` applica solo ciò che differisce, così un editor aperto segue le scelte fatte in un'altra istanza o in un altro plugin, e un file cancellato riporta i predefiniti. Una scelta sul retro scrive con `updateCommonPrefs` solo la chiave della sua riga (rilegge il file subito prima: una chiave cambiata da un altro plugin dopo l'ultimo poll resta) e vale per l'editor anche se la scrittura fallisce (cartella non nota). `applyRecallMode(uint32_t)` è diventata `applyRecallRow(RecallMode)`: aggiorna solo la riga del retro.
- **RECALL MARKS** è una preferenza dell'utente, non più del progetto: la riga legge e scrive `recallMarks=` e non passa da `Controller::editDecor`, quindi non segna il progetto modificato; `applyRecallOnLoad(valori, decor, modo)` riceve il modo da `commonRecallMode()` (cache di processo, Auto su ogni errore) in `Processor::setState` e `Controller::setComponentState` e lo scrive in `Behaviour::recallMode`; `Processor::getState` scrive nel campo il valore comune sulla copia che serializza. Formato e versione dello stato (v4) invariati; il campo si legge e si ignora. Il cambio di LATENCY scrive nel decor solo `latency`.
- Suggerimento della riga: "same for all projects" (prima "auto: set at every load"); prima nota del retro: "Appearance settings and RECALL MARKS belong to you: they apply to every project and every Fairy Tapes plugin." Preview allineata. `deep_throat_render recall-mode=` e `notes=` cambiano la preferenza mostrata senza scrivere il file. Dal 2026-12-19 (revisione finale) lo strumento punta `Common.prefs` a un percorso inesistente nella cartella di uscita prima di creare l'editor, quindi non legge, non migra e non scrive mai il file vero; `wear=`, `font=`, `values=`, `notes=` e `recall-mode=` passano da una sola chiamata `applyCommon`, così il retro mostra le stesse scelte del fronte.
- Test: `test_ui.cpp` (`test_prefs_only_size_is_kept`, le righe e a quale deposito vanno), `test_deep_throat.cpp` (`applyRecallOnLoad` col modo comune, file illeggibile = Auto), `test_editor.cpp` (scrittura del file comune e non di quello del plugin, apertura con i valori comuni, due editor che si seguono, un editor non aggiornato che non cancella le chiavi di un altro plugin, file cancellato, riga RECALL MARKS senza toccare il decor, cartella non nota, regola di caricamento di controller e processor, `getState`; il bersaglio `deep_throat_editor_tests` compila anche `processor.cpp` e il DSP), `test_state_module.cpp` (modulo vero con `$XDG_CONFIG_HOME` di prova). Non verificato: due plugin diversi in un host vero, Windows e macOS.

