# Hotline — design

Plugin VST3 stereo di effetti "da dispositivo": megafono, telefono, walkie-talkie, radio AM, PA da stazione, altoparlante economico. Pensato soprattutto per la voce; usabile su altre sorgenti e sul master per le intro effettate. Suite Fairy Tapes, stile e regole in `docs/DESIGN_SYSTEM.md`.

## 1. Intento e criteri di riuscita

- **Uso principale:** voce (voice-over, cantato). **Secondario:** strumenti e master, per le intro effettate (dal suono pulito al dispositivo con una sola curva di automazione).
- **Riuscito se:** i dispositivi sono riconoscibili e credibili sulla voce; il Morph si automatizza senza scatti; sul master il plugin non introduce latenza né sporca il resto del mix; aggiungere un dispositivo costa una riga di tabella, non nuovo codice.

## 2. Architettura del motore (approccio A, deciso)

Una **catena unica parametrica**. Ogni dispositivo è una tabella di valori per i blocchi della catena; Morph interpola da "tutto neutro" a quella tabella. Scartati: classi DSP separate per dispositivo (Morph incoerente, codice moltiplicato) e convoluzione con IR (licenze, il drive non sta nella convoluzione).

Catena, in ordine:

1. Somma mono (solo con Mono attivo)
2. Banda: HPF e LPF biquad minimum-phase
3. Drive: waveshaper asimmetrico
4. Cono: peaking EQ e, per il megafono, risonanza a tromba
5. Crush: decimazione e bit depth (effetto codec)
6. Compander e squelch (walkie-talkie)
7. Rumore: filtrato più crackle
8. Room: riverbero corto (PA)
9. Mix e Gain di uscita

- **Morph = 0:** ogni blocco è neutro, la catena è trasparente. **Morph = 1:** i blocchi hanno i valori del dispositivo. L'interpolazione è per dominio: frequenze in scala logaritmica, livelli in dB.
- **Latenza zero:** la banda sta prima del drive, quindi il segnale che arriva al waveshaper è già limitato e non serve oversampling.
- **Mono:** tasto manuale, spento all'avvio, **non** legato al dispositivo (deciso). Con Mono attivo si somma L+R, si elabora e lo stesso segnale va su entrambe le uscite. Con Mono spento L e R sono elaborati separatamente, con rumore e risonanza decorrelati.
- **Cambio di Device:** crossfade di circa 40 ms tra i valori dei blocchi, senza scatti.

### 2.1 Controlli utente e valori iniziali (fissati dal piano)

- Drive, Noise e Room moltiplicano il valore del dispositivo per `2·n` (n = 0,5 → ×1). Tone sposta l'LPF di `(n−0,5)·2` ottave e l'HPF di `−(n−0,5)` ottave. Gain = `−20 + 40·n` dB. Mix è dry/wet dell'intero dispositivo.
- Default: Device 0, Morph 1, Gain 0,5, Mono 0, Drive 0,5, Tone 0,5, Noise 0,5, Room 0,5, Mix 1, IN 1, Bypass 0.
- **IN di CHARACTER spento:** Drive, Tone, Noise, Room e Mix sono ignorati (restano banda, cono, crush e compander del dispositivo, Mix = 1). Risolve la decisione aperta su Mix.
- Valori iniziali dei sei dispositivi: tabella nel piano (`docs/superpowers/plans/2026-10-10-hotline.md`), da regolare a orecchio.
- **Tone scalato dal Morph (deciso nel Task 5):** lo spostamento è di `tone·morph` ottave (LPF `+tone·morph`, HPF `−tone·morph/2`), con `tone = 2·(n−0,5)`. A Morph 1 vale esattamente la regola sopra; a Morph 0 la banda resta neutra (20 Hz / 20 kHz) qualunque sia Tone. Senza la scala, Tone a −1 lascerebbe un LPF a 10 kHz con Morph 0, e la catena non sarebbe più trasparente.
- **Dissolvenza della banda:** l'uscita della banda è `x + w·(banda(x) − x)`, con `w` = distanza in ottave delle frequenze di taglio da 20 Hz / 20 kHz divisa per 0,5 (limitata a 1). A `w = 0` la banda è saltata; quando si riaccende riparte con lo stato azzerato. Nasconde la partenza a freddo dei filtri quando la banda lascia il neutro (scatto fino a 0,3–0,6 su un seno forte durante un'automazione lenta del Morph) e rende la banda neutra a qualunque sample rate.
- **Limite di uscita:** il percorso elaborato è limitato a ±16 (+24 dBFS), per esempio Mix 0 con Gain +20 dB su un ingresso a ±10. La copia esatta del Bypass non è limitata.
- **Bypass e campioni non finiti:** a regime il Bypass copia l'ingresso bit per bit, ma i campioni NaN o infiniti escono come 0 (come in tutto il motore).
- **Blocco della continua dopo il Drive:** il waveshaper asimmetrico aggiunge continua. Subito dopo il Drive c'è un passa-alto a un polo a circa 10 Hz, attivo solo con drive' > 0 (saltato esattamente a drive' = 0, stato azzerato alla riaccensione).
- **Tetto del rumore:** il livello del rumore è limitato a −20 dB (i picchi del crackle crescono con √fs). Noise moltiplica l'ampiezza: `noiseDb' = noiseDb + 20·log10(2n)`; spento a n = 0 o se il fondo del dispositivo morfato è già a −120 dB.
- **Room additivo e spread stereo:** `y = x + amount·wet`, con il wet dei comb a guadagno 0,125. Il Room del canale R ha uno spread stereo (stile Freeverb: `round(23·fs/44100)` campioni in più su ogni ritardo), così le code di L e R sono decorrelate anche con una sorgente al centro; con Mono attivo le uscite restano identiche.
- **Rumore fermo quando è muto:** a −120 dB il generatore restituisce esattamente 0 e non avanza.

### Dispositivi

Megaphone, Telephone, Walkie-talkie, AM radio, Station PA, Cheap speaker. I valori di ogni tabella si regolano a orecchio durante l'implementazione.

## 3. Parametri (ID fissati da subito, tabella congelata come The Stripper)

Device, Morph, Gain, Mono, Bypass, Drive, Tone, Noise, Room, Mix, IN di CHARACTER. I controlli sono gli stessi per tutti i dispositivi; cambiano i valori e, in alcuni casi, un blocco escluso (il feedback a tromba serve solo al megafono).

## 4. Interfaccia

Pannello rack orizzontale 1000 × 470 (altezza di Pillow Talk, così il retro usa il template `kShort` del kit; deciso il 2026-10-24 dopo averla vista in preview, contro i 428 iniziali) nel linguaggio comune. Materiale e texture sono quelli di The Stripper, uguali per tutti i plugin (decisione del 2026-10-10). Tutto il testo è in inglese. Preview di riferimento: `src/hotline/docs/mockups/hotline_rack.html` (derivata da `stripper_rack.html`).

- **Riga 1:** DEVICE (sei pulsanti su due righe con il nome sulla faccia: il dispositivo attivo ha la faccia ambra, nessun LED — regola comune dei tre tipi di pulsante del 2026-10-21; pulsanti un po' più stretti, preview 2026-10-21; nessun nastro), LEVEL (meter IN e OUT stereo e LED di clip IN, DRV, OUT: tenuti, deciso il 2026-10-24; il LED DRV si accende solo con drive' ≥ 0,1 quando l'uscita del waveshaper arriva a |y| ≥ 0,9), OUTPUT (Gain, Bypass in alto a destra, Mono).
- **Riga 2:** MORPH (manopola grande) e un solo blocco CHARACTER con Drive, Tone, Noise, Room e Mix (manopole un po' più ravvicinate e IN del blocco appena più in basso, preview 2026-10-21; editor da allineare).
- **IN:** un solo pulsante IN per CHARACTER, che attenua tutti e cinque i controlli (Mix compreso). Il Bypass globale attenua tutto e fa passare il segnale identico, bit per bit.
- Usura, viti e retro (SETTINGS, DEVICES, ROUTING, CREDITS) come da design system. **Viti** ai quattro angoli del pannello 470 (y 18 e y 452) e **usura** scalata al pannello 470; sei posizioni fisse per i nastri di carta (`kTapeSlots` in `ui/layout.h`), mai sopra i controlli. Le viti ci sono anche sul retro e condividono con il fronte le rotazioni salvate (scelta dell'implementatore: in Pillow Talk il retro non ne ha).
- **Preview:** `src/hotline/docs/mockups/hotline_rack.html`; dal 2026-11-02 il retro è quello dell'editor (470 di altezza, schede SETTINGS, DEVICES, ROUTING, CREDITS, testi dell'editor e schema trascritto da `src/ui/routing_diagram.h`).
- **Retro, SETTINGS (realizzato):** APPEARANCE con WEAR (Off / Light / Heavy), **NOTES LAYER** (Hide / Show: mostra o nasconde i segni di richiamo, dal 2026-12-04), TAPE FONT (Zeyada / Rock Salt / Homemade Apple) e VALUES FONT (Standard / Tape font, dal 2026-12-03: i valori gialli sotto le manopole sono scritti a mano come nella preview e negli altri plugin) e **SIZE** (75 / 90 / 100 / 125 %, dal 2026-12-04, vedi sotto) sono preferenze dell'utente (dal 2026-12-18 tutte in `Common.prefs`, comune a tutta la suite, tranne SIZE che resta in `Hotline.prefs`, vedi §5); BEHAVIOUR con **RECALL MARKS** Auto / Manual (dal 2026-12-04; dal 2026-12-18 una preferenza dell'utente, uguale per tutti i progetti e tutti i plugin, non più del progetto; suggerimento "same for all projects") e il pulsante **MARK NOW** (salvato nel progetto). Il sottotitolo del riquadro BEHAVIOUR, "saved with the project", viene dal kit comune e ora vale solo per MARK NOW. Prima nota del retro: "Appearance settings and RECALL MARKS belong to you: they apply to every project and every Fairy Tapes plugin."; la seconda: "MARK NOW saves the recall marks in the project, together with the parameters." (prima diceva che le impostazioni di comportamento sono nel progetto, ma in Hotline non ce ne sono più). RE-ROLL non è offerto. Con cinque righe in APPEARANCE il retro ha la sua geometria (`ui/back_layout.h`, gli stessi numeri di Pillow Talk: una riga ogni 36 px da 138, colonne alte 254, NOTES a 364), così i suggerimenti non toccano la riga dopo; un test misura che etichette e suggerimenti finiscano prima dei controlli.
- **Segni di richiamo (realizzati il 2026-12-04, regola comune di `docs/DESIGN_SYSTEM.md`, modello Pillow Talk):** tratto di biro blu sulla scala delle sole manopole (Morph, Gain, Drive, Tone, Noise, Room, Mix; niente segni per pulsanti e DEVICE) quando la manopola si è spostata del 2 % o più dal valore del caricamento del progetto (RECALL MARKS Auto) o dell'ultimo MARK NOW (Manual tiene i segni salvati); Alt / Ctrl + doppio clic riporta la manopola al segno mentre il segno si vede. Codice comune (`fairy_ui/recall_marks.h`, `RecallMarksView` sopra l'usura e sotto nastri, viti e controlli); NOTES LAYER Hide li nasconde. Dal 2026-12-18 il modo (RECALL MARKS) lo decide `Common.prefs` al caricamento di un progetto (§5); `isBehaviourSetting` e `applyBehaviourSetting` sono stati tolti: Hotline non ha più impostazioni di comportamento nel progetto.
- **Finestra e SIZE (realizzato il 2026-12-04, regola comune di `docs/DESIGN_SYSTEM.md`):** la finestra è 1000 × 470 per il fattore di scala dell'host per la SIZE scelta sul retro (ultima riga di APPEARANCE, 75 / 90 / 100 / 125 %, default 100 %). SIZE è una preferenza di Hotline sola (chiave `size=` di `Hotline.prefs`), letta quando l'editor viene creato, così il primo `getSize` dell'host è già la finestra giusta; `open()` rilegge le preferenze comuni ma non SIZE. Il frame è zoomato dello stesso fattore (`fairy_ui/editor_size.h`: `scaledSize`, `frameZoom`), `checkSizeConstraint` accetta solo quella dimensione. Una SIZE nuova (o un fattore dell'host nuovo) con l'editor aperto chiede la finestra all'host (`IPlugFrame::resizeView`); se l'host rifiuta, finestra e zoom restano come erano, la scelta resta salvata e vale alla prossima apertura, e cambiare un'altra impostazione non richiede di nuovo la finestra (lezione di Happy Ending, commit 994b725). Come Deep Throat (commit 3e47e14). Test: `test_back.cpp` (riga e matematica), `test_decor.cpp` (chiave `size=`), `test_editor.cpp` (nuovo bersaglio `hotline_editor_tests`: host finto che accetta o rifiuta). Preview: riga SIZE nel retro (`hl_size` nel localStorage). Da verificare in un host vero.
- **Retro, scheda DEVICES (deciso):** oltre a SETTINGS e CREDITS, il retro ha una scheda **DEVICES** che spiega cosa fa ciascun pulsante di Device e **quali valori impone** (frequenze di HPF e LPF, drive, risonanza del cono, crush, compander, rumore, room e relative note). La scheda è generata dalla stessa tabella dei dispositivi usata dal motore: i valori mostrati non possono divergere da quelli applicati.
- **Retro, scheda ROUTING (regola comune del 2026-10-23, preview fatta):** schema a blocchi fisso della catena del §2, nello stile di `docs/DESIGN_SYSTEM.md`: IN → meter IN → MONO (somma L+R, disegnata col deviatore in posizione spento) → presa del dry → BAND → DRIVE (clip DRV) → CONE → CRUSH → COMPANDER → somma del NOISE → ROOM → MIX (dry dalla presa dopo MONO) → Gain di OUTPUT → BYPASS globale (dall'ingresso) → meter OUT; DEVICE · MORPH come linea di controllo tratteggiata verso i blocchi del dispositivo; CHARACTER e il suo IN spiegati nella legenda (non cambiano il percorso). Ordine dei link: SETTINGS, DEVICES, ROUTING, CREDITS. Nell'editor (altezza 470, template `kShort`) lo schema ha le stesse voci e lo stesso ordine della preview ma con le righe compresse; la legenda sta in **una sola riga** (il riquadro LEGEND di `kShort` ne ha una), e il segno di somma del NOISE è disegnato in locale (cerchio con un più), perché il kit non ha il segno né `LegendSymbol::Sum`: si suggerisce `RoutingBuilder::sum` / `LegendSymbol::Sum` in `shared/ui` (richiesta a chi ha in carico `shared/`). Presa del dry del MIX: dopo la somma mono e prima della BAND (confermata dal motore nel Task 5).

## 5. Stato e preferenze

- Stato nel progetto, **versione 3** (dal 2026-12-04): il payload v1 (`int32` versione + 11 `double` normalizzati) seguito da seme dell'usura (`uint32`), 4 angoli delle viti (`float32`, gradi: la rotazione dell'utente sommata a quella del seme) e i testi dei nastri (conteggio, poi lunghezza + byte; ASCII stampabile, al più 14 caratteri, uno per posizione di nastro: sei), poi i **segni di richiamo** (`uint32` modo 0 = Auto / 1 = Manual, `uint32` flag 0/1, altro = stato rifiutato, 11 `double` normalizzati; lo stesso blocco del v4 di Pillow Talk). Il v1 e il v2 si caricano ancora (decor ai default, seme 0 = ne viene generato uno fuori dal thread audio; nessun segno salvato e modo Auto); versione sconosciuta, dati corti o parametri non finiti: stato ignorato. Segni ripuliti (0..1; uno non finito prende il valore caricato del parametro), modo sconosciuto = Auto. Al caricamento (`setState` del processor e `setComponentState` del controller) `applyRecallOnLoad`: Auto segna i valori appena caricati, Manual tiene quelli salvati. Il messaggio "Decor" porta anche segni e modo (MARK NOW passa da `editDecor` e segna il progetto modificato). **Dal 2026-12-18** (preferenze comuni, `docs/superpowers/specs/2026-12-18-common-prefs-design.md`, piano Task 6) il modo usato al caricamento è quello di `Common.prefs` (`commonRecallMode()`, cache di processo, Auto su ogni errore): `applyRecallOnLoad(PluginState&, RecallMode)` lo scrive in `Behaviour::recallMode` e lo passa a `projectLoaded`, il campo letto dallo stato si ignora, e `Processor::getState` scrive nel campo il valore comune (sulla copia che serializza), così formato e versione (3) non cambiano e una versione vecchia legge il campo. La scelta dal retro non passa da `editDecor`: non segna il progetto modificato. Un progetto salvato in MANUAL e aperto con la preferenza su AUTO riparte da AUTO (accettato).
- Preferenze (file globali dell'utente nella cartella `FairyTapes` delle preferenze: Linux `$XDG_CONFIG_HOME` se assoluto, altrimenti `~/.config`; macOS `~/Library/Application Support`; Windows `%APPDATA%`; righe `chiave=valore`): **dal 2026-12-18** `Common.prefs`, uguale per tutti i plugin della suite, tutte le istanze e quelle future, con `wear` (Off/Light/Heavy), `notes` (NOTES LAYER: i segni di richiamo, dal 2026-12-04), `tapeFont` (Zeyada/RockSalt/HomemadeApple), `valuesFont` (Tape/Standard) e `recallMarks` (Auto/Manual); `Hotline.prefs` tiene solo `size` (75/90/100/125, dal 2026-12-04; le chiavi vecchie si ignorano in lettura e non si scrivono più: la migrazione le copia nel file comune finché lì la chiave manca, e restano nel file del plugin solo fino alla sua prossima riscrittura (un cambio di SIZE), che scrive solo le chiavi sue; tornare a una versione precedente alle preferenze comuni non mostra le scelte fatte da allora). L'editor legge il file comune alla creazione e a ogni apertura (con la migrazione dal file del plugin), lo segue con un `CommonPrefsWatcher` interrogato dal timer ogni `kCommonPollTicks = 33` tick (circa un secondo) e scrive con `updateCommonPrefs` solo la chiave della riga scelta (rilegge il file subito prima, così non cancella la scelta di un altro plugin). Valori non validi: default campo per campo; scrittura atomica; cartella non nota o scrittura fallita: la scelta vale per quell'editor. Lo strumento `hotline_render` (dal 2026-12-19, revisione finale) punta `Common.prefs` a un percorso inesistente accanto al PNG prima di creare l'editor: non legge, non migra e non scrive mai il file vero (anche `set=` scrive lì, tranne SIZE che va in `Hotline.prefs`).

## 6. Robustezza

- Parametri smussati; automazione del Morph senza scatti.
- Rumore da seme per istanza (riproducibile nei test). Nessuna allocazione nel thread audio, protezione dai denormali.
- Coefficienti ricalcolati a ogni sample rate; LPF limitato sotto Nyquist.
- Input NaN o infinito diventa 0 e azzera lo stato dei filtri. Parametri fuori range vengono limitati.

## 7. Test (scritti prima del codice, devono prima fallire)

- Morph a 0: uscita uguale all'ingresso.
- Bypass: uscita identica bit per bit.
- Mono attivo: L e R identici.
- Telephone: attenuazione misurata sotto 300 Hz e sopra 3,4 kHz.
- Parametri a fondo scala e input estremi: niente NaN, segnale limitato.
- Latenza zero: un impulso nel primo campione esce nel primo campione.
- Salvataggio e ripristino dello stato: stessi parametri.
- La scheda DEVICES elenca tutti i dispositivi della tabella con i valori effettivi (nessun dispositivo mancante, nessun valore scritto a mano).
- Rumore identico a parità di seme.

## 8. Decisioni aperte

Nessuna decisione aperta sul kit comune (vedi "Decise").

- **Segni di richiamo in un host vero (aperta, 2026-12-04):** caricamento di un progetto (Auto e Manual), Alt / Ctrl + doppio clic e MARK NOW che segna il progetto modificato sono provati solo con test e render; da provare in Reaper e Cubase.
- **Preferenze comuni in un host vero (aperta, 2026-12-18):** la rilettura dal vivo con due istanze o con Hotline accanto a un altro plugin, e un progetto salvato in MANUAL riaperto con AUTO, sono provati solo con test e col modulo vero in una cartella di prova (`hotline_editor_tests`, `hotline_state_module_test`); da provare in Reaper e Cubase. Build Windows e macOS non verificate.
- **SIZE in un host vero (aperta, 2026-12-04):** il ridimensionamento dopo una scelta di SIZE, il rifiuto dell'host e il prodotto con il fattore di scala sono provati solo contro un host simulato (`test_editor.cpp`); restano da provare in Reaper e Cubase (Linux, Windows; su macOS il fattore dell'host resta 1).

- **Legenda di ROUTING su CHARACTER IN (corretta il 2026-11-02):** preview ed editor dicevano che con IN spento i cinque controlli "keep the device values"; ora "IN off removes drive, noise and room", come fa `applyCharacterIn` e come dice il §2. Test in `test_back.cpp`.
- **Retro della preview (deciso e fatto il 2026-11-02):** la preview si aggiorna all'editor: retro alto 470, schede SETTINGS, DEVICES, ROUTING, CREDITS, credits di Hotline (VST 3 SDK, VSTGUI, i tre font). L'immagine del README resta generata dalla preview.

Note tecniche rinviate (una riga ciascuna):
- `band.h` giudica il neutro dopo il limite `0,45·fs`: sotto circa 43,3 kHz di sample rate la banda non risulta mai neutra; il motore lo aggira con il peso di banda (`engine.cpp`).

Decise: segno di somma e centro della manopola nel kit (2026-10-24): `RoutingBuilder::sum(x, y, r = 9)` e `AnalogKnob::setCenterOffsetY` / `centerOffsetY()` (usati da `RackKnob` per centro, area del valore e disegno; predefinito `kCenterOffsetY` = 30) sono in `shared/ui`, retrocompatibili al bit, e Hotline li usa al posto di `BigRackKnob` (rimosso) e del disegno locale; nessun `LegendSymbol::Sum` (la legenda da 470 non ha posto); LED di clip DRV (2026-10-24): si accende solo con il waveshaper pienamente inserito (drive' ≥ 0,1, dove la miscela col secco è completa) e uscita del waveshaper |y| ≥ 0,9, tenuto 2 s, mai sotto drive' 0,1 (il LED IN copre già il clipping in ingresso); CI (2026-10-24): `build.yml` carica gli artefatti `hotline-linux`, `hotline-windows` e `hotline-macos` (`dist/Hotline.vst3`), la compilazione su Windows e macOS non è ancora verificata fino alla prossima esecuzione su `master`; posizioni dei sei nastri di carta (2026-10-24): accettate come realizzate, dopo il render; preview del retro (2026-10-24): `hotline_rack.html` non viene aggiornata, il suo retro è superato (628 di altezza, crediti derivati da The Stripper, senza DEVICES) e il riferimento del retro è il render offscreen dell'editor (`hotline_render`); pannello alto 470 (2026-10-24); meter LEVEL tenuti (2026-10-24); valori iniziali dei dispositivi nel piano, da affinare a orecchio durante l'implementazione; crediti e licenze di Hotline scritti nel Task 8 (la preview ha ancora quelli di The Stripper).

## 9. Processo

Il lavoro è stato fatto sul branch `feat/hotline`, in un worktree dedicato, e poi unito in `pre-release` (regole di `CLAUDE.md` §1 e §2). Piano: `docs/superpowers/plans/2026-10-10-hotline.md`; poi codice con test. Il kit grafico comune è in `shared/ui` (usura, viti, nastro, retro, controlli rack, routing).
