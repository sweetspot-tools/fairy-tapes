# Segni di richiamo: adozione della versione comune

Regola dell'utente del 2026-12-04: ogni plugin ha i segni di richiamo di The Stripper (`docs/DESIGN_SYSTEM.md`, sezione "Segni di richiamo"). La versione comune sta in `shared/ui`; Pillow Talk è il primo plugin che la usa ed è il modello da copiare (commit della chat del 2026-12-04, spec `2026-10-09-pillow-talk-gui-design.md` §10, piano `2026-10-10-pillow-talk-editor-v1.md` Task 13).

## Pezzi comuni

- `shared/ui/include/fairy_ui/recall_marks.h` (puro): soglia 2 %, tratto della biro, seme per manopola, `RecallMode` (Auto / Manual), `RecallMarks<N>` con `projectLoaded`, `markNow`, `target` (Alt + doppio clic), `value`, `sanitize`.
- `shared/ui/include/fairy_ui/recall_marks_view.h` / `src/recall_marks_view.cpp` (`fairy_ui_widgets`): `RecallMarksView(rect, {id, cx, cy, capRadius}..., seme)`, `setValues`, `setMarksExist`, `setKnobShown`, `setSeed`; `setVisible` per NOTES LAYER.
- `AnalogKnob::altDoubleClickTarget` (già esistente) per il gesto.

## Cosa fa ogni plugin (lo schema di Pillow Talk)

1. **Stato** (`src/<plugin>/src/state.h`): nuova versione con modo (0/1), flag (0/1, altro = stato rifiutato) e un double per parametro persistente; versioni vecchie senza segni e in Auto; valori ripuliti (`RecallMarks::sanitize` con i parametri caricati). Una funzione tipo `applyRecallOnLoad` chiamata dal `setState` del processor e dal `setComponentState` del controller (`RecallMarks::projectLoaded`). Se il decor viaggia in un messaggio, i segni ci vanno dentro (MARK NOW passa da `editDecor`, progetto segnato modificato).
2. **Retro** (`src/<plugin>/src/ui/back_settings.h`): in BEHAVIOUR `RECALL MARKS` AUTO / MANUAL e il pulsante `MARK NOW`; in APPEARANCE `NOTES LAYER` HIDE / SHOW (se manca); quarta nota sul doppio clic e Alt + doppio clic. Controllare che la colonna abbia posto (geometria del retro del plugin) e che i suggerimenti finiscano prima dei controlli (test che li misura, come `test_settings_text_fits_the_label_column` di Pillow Talk).
3. **Editor** (`src/<plugin>/src/ui/editor.cpp`, `editor.h`): `RecallMarksView` sopra l'usura e sotto nastri, viti e controlli, con le sole manopole; aggiornare i valori a ogni modifica (host e utente) e quando cambiano i segni; `setKnobShown(false)` per le manopole nascoste; `altDoubleClickTarget` su ogni manopola; `setSeed` col seme dell'istanza; NOTES LAYER → `setVisible`.
4. **Render, preview, documenti:** opzioni `recall` e `moved` nel tool di render, segni e righe del retro nella preview `src/<plugin>/docs/mockups/*_rack.html`, README (inglese), spec e piano (italiano).

## Per plugin

- **The Stripper:** ha già tutto, con copie proprie (`src/the-stripper/src/ui/recall_marks.h`, `recall_marks_view.{h,cpp}`, `controller.cpp` con `recall_`/`recallMode_`, `state.h` v11, `back_content.h` con `kKeyRecall`/`kKeyMarkNow`). Da fare: sostituire le copie con i pezzi comuni (`hasRecallMark` resta suo, dalla tabella `kControls`; la vista prende le manopole con centro `rect.y + 30` e raggio `knobLookOf`, e `setKnobShown` per `visibleInMode`), lasciare invariato il formato dello stato v11 (`RecallMarks<kNumParams>` al posto di `recallValid` + `recall[]`), poi togliere `the_stripper_recall_marks_tests` o ridurlo a `hasRecallMark`. Fa parte della migrazione in `stripper-migration-to-shared-ui.md`.
- **Hotline:** stato v2 (`src/hotline/src/state.h`) → v3 con i segni; il retro non offre NOTES LAYER (commento in `src/hotline/src/ui/back_settings.h`): va aggiunto perché ora ha uno strato note; BEHAVIOUR + RECALL MARKS e MARK NOW; editor `src/hotline/src/ui/editor.cpp` (manopole `RackKnob`). Verificare la geometria del retro (non ha un `back_layout.h` proprio).
- **Deep Throat:** stato v3 (`src/deep-throat/src/state.h`, `Behaviour` e `Decor` già nel messaggio) → v4; NOTES LAYER tolto dalla prima preview (`src/deep-throat/src/ui/back_settings.h`): da rimettere; RECALL MARKS e MARK NOW in BEHAVIOUR; editor `src/deep-throat/src/ui/editor.cpp`; nessun `back_layout.h`: controllare che le righe stiano.
- **Happy Ending:** stato v2 (`src/happy-ending/src/state.h`) → v3; le righe NOTES LAYER della preview oggi non fanno nulla (`src/happy-ending/src/ui/back_settings.h`): collegarle ai segni; RECALL MARKS e MARK NOW; geometria in `src/happy-ending/src/ui/back_layout.h`; editor `src/happy-ending/src/ui/editor.cpp` (manopole a scatti comprese: il segno va all'angolo del valore normalizzato, come le altre).
