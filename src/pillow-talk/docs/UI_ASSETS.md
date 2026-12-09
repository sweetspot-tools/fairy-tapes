# Pillow Talk — Grafica dell'editor

L'editor (**1000 x 470** logici, host-scalato) è **interamente disegnato da codice**: non c'è skin PNG, né sfondo né immagini dei controlli. Il vecchio meccanismo di skin opzionale (`panel.png`, `knob_body.png`, `button_on/off.png`) e la finestra 480 x 560 non esistono più nell'editor di Pillow Talk.

Riferimento visivo: `docs/mockups/pillow_rack.html`. Linguaggio comune della suite: `docs/DESIGN_SYSTEM.md`. Tutto il testo visibile è in inglese.

## Livelli, dal fondo

1. `PanelView` (`src/ui/panel_view.{h,cpp}`): tinta `#161617`, grana, riquadri con bordo e titolo sul bordo inferiore (`drawTitledBox`), testi fissi e righe, da `src/ui/layout.h`.
2. `SilkscreenView` (`fairy_ui/silkscreen_view.h`): serigrafia dei controlli (sigle, scale, valori), guidata dalla tabella di `layout.h`.
3. `WearView` (`fairy_ui/wear_view.h`): usura vettoriale; lascia passare i clic.
4. Nastri (`src/ui/tape_view.{h,cpp}`).
5. Viti (`ScrewView`, `fairy_ui/screw_view.h`).
6. Controlli (`RackKnob`, `RackToggle`, `RackChoice`), display del ducking (`DuckScope`), meter (`MeterBar`) e LED di clip (`ClipLed`).
7. Retro e animazione di flip (`BackView`, `FlipView`/`PanelFlip`), sopra al resto.

Posizioni e dimensioni (riquadri, controlli, meter, LED, testi, nastri e viti) stanno in `src/ui/layout.h`, con test (`pillow_talk_layout_tests`): un controllo per parametro, tutto dentro il pannello, niente sovrapposizioni.

## Asset

Per la grafica un solo file: `shared/ui/assets/panel_grain.png`, la tile di grana del pannello (la stessa di The Stripper), copiata da un passo `POST_BUILD` in `PillowTalk.vst3/Contents/Resources/`. Se manca o non si carica, lo sfondo è a tinta unita `#161617` e l'editor si apre comunque. Il bundle viene riscritto a ogni build. La grana di manopole e pulsanti è incorporata nella libreria comune (`fairy_ui/control_grain.h`) e, come l'usura dei controlli, compare solo con Wear Light o Heavy. Le due texture si generano dai filtri SVG delle preview con `python3 shared/ui/tools/gen_textures.py` (serve Chrome); controllo: `python3 -m pytest shared/ui/tools/test_gen_textures.py`.

I font del nastro non sono font installati: i tracciati vettoriali dei glifi sono tre file di dati, uno per font e ciascuno con la sua licenza (`shared/ui/assets/fonts/tape_zeyada.glyphs`, `tape_rocksalt.glyphs`, `tape_homemade.glyphs`), copiati dallo stesso passo `POST_BUILD` in `Contents/Resources/` insieme ai tre testi di licenza e letti dall'editor all'apertura; non sono compilati nel modulo. Se un file manca o è rovinato, le scritte di quel font usano il font di sistema. Sorgenti, SHA-256 e licenze: `shared/ui/assets/fonts/README.md`. Rigenerare (serve `fontTools`):

```bash
python3 shared/ui/tools/gen_tape_fonts.py --zeyada Zeyada.ttf --rocksalt RockSalt-Regular.ttf \
  --homemade HomemadeApple-Regular.ttf --out-dir shared/ui/assets/fonts
python3 -m pytest shared/ui/tools/test_gen_tape_fonts.py
```

## Usura generata a runtime

Nessuna immagine di usura. Graffi, macchie e sporco sono un elenco di segni vettoriali prodotto da `generateWear(seme, livello)` (`fairy_ui/wear.h`, lo stesso generatore di The Stripper: stesso seme, stessi segni), una volta all'apertura dell'editor o al cambio di Wear, mai sul thread audio. Il seme (32 bit) è salvato nello stato; Wear (Off / Light / Heavy) è una preferenza dell'utente. Posizione dei nastri (0 con Off, 1-2 Light, 2-3 Heavy) e viti (quattro agli angoli, una può mancare) vengono dallo stesso seme (`src/ui/decor.{h,cpp}`, `layoutFromSeed`; viti da `fairy_ui/screws.h`).

## HiDPI e vincoli

- Dimensione logica fissa 1000 x 470 (era 628 fino al 2026-10-21). La finestra è questa dimensione per il fattore di scala dell'host per la SIZE scelta sul retro (75 / 90 / 100 / 125 %, preferenza di Pillow Talk, chiave `size=`; dal 2026-12-04), e `checkSizeConstraint` accetta solo quella. Su Windows e Linux l'host passa il fattore (`setContentScaleFactor`); su macOS la scala Retina è del sistema e conta solo SIZE. Il frame VSTGUI è zoomato del prodotto (`fairy_ui/editor_size.h`: `frameZoom`) e le viste restano in coordinate logiche, quindi il disegno da codice resta nitido a ogni scala. Una SIZE nuova chiede la finestra all'host (`IPlugFrame::resizeView`); se l'host rifiuta, la finestra resta com'era e la scelta vale alla prossima apertura.
- I controlli attenuati sono disegnati con opacità ridotta e restano operativi.
- Testi e posizioni sono nel codice (`layout.h`, `editor.cpp`, `panel_view.cpp`).

## Verifica senza host

`pillow_talk_render` (target `EXCLUDE_FROM_ALL`, `tools/render_editor.cpp`) disegna l'editor in un PNG con le stesse viste dell'host; opzioni in testa al sorgente e nel README del plugin.
