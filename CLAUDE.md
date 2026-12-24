# Fairy Tapes — regole di progetto per chat e agent

Suite di plugin VST3 (C++20, VST3 SDK, VSTGUI4). Più chat e più agent lavorano sullo stesso repo: queste regole servono a non pestarsi i piedi. Leggile prima di toccare codice, branch o documenti.

## 1. Branch e flusso

- **`master`** è la linea rilasciata. Non si lavora e non si pusha mai direttamente su `master`: ci arriva solo un merge di `pre-release`.
- **`pre-release`** è il raccoglitore e il branch di lavoro: di norma si lavora direttamente lì. I branch `feat/...` **non sono obbligatori**: se ne crea uno solo quando serve (lavoro lungo o rischioso, esperimento da poter scartare, più chat sullo stesso plugin nello stesso momento). Quando esiste un branch, si sgancia da `pre-release` (non da `master`), si mergia dentro `pre-release` e le sue PR hanno come destinazione `pre-release`.
- La CI (`.github/workflows/build.yml`, build e `ctest` sulle tre piattaforme) parte solo su push e PR verso `master`: così la build gira una volta sola, al merge `pre-release` → `master`, e non a ogni merge di un plugin. Non aggiungere `pre-release` ai trigger senza chiedere.
- Nome dei branch, quando servono: `feat/<plugin>` (es. `feat/the-stripper`), `fix/<argomento>`, `docs/<argomento>`.
- Se si usa un branch, prima di mergiarlo in `pre-release` si riportano nel branch le novità di `pre-release` (merge di `pre-release` nel branch) e si risolvono lì i conflitti.

## 2. Più chat insieme: un worktree ciascuna

Più chat sullo stesso checkout si rovinano a vicenda (cambi di branch sotto i piedi, file modificati da altri). Se lavora una chat sola, si lavora su `pre-release` nel checkout principale. Se ne lavorano più insieme:

- Ogni chat lavora nel **proprio worktree**, su un proprio branch (qui il branch serve, perché due worktree non possono avere lo stesso):
  `git worktree add ../fairy-tapes-wt-<nome> -b feat/<nome> pre-release`
  poi, nel nuovo worktree: `git submodule update --init --recursive`.
- Se un checkout è condiviso, **non cambiare branch** e non fare `git checkout`, `reset --hard`, `stash` o `clean` su file che non hai creato tu.
- Prima di ogni commit: `git branch --show-current` e `git status`. Metti in stage **solo i file tuoi, per nome** (mai `git add -A` o `git add .`). Un commit finito sul branch sbagliato si sposta con cherry-pick, non lasciandolo lì.
- Dopo un'operazione lunga (build, ricerca) ricontrolla il branch: un'altra chat potrebbe averlo cambiato.

## 3. Commit e push

- Messaggi di commit in inglese, Conventional Commits `tipo(scope): descrizione` (`feat`, `fix`, `perf`, `docs`, `build`, `refactor`, `test`, `ci`, `chore`). Chiudi con la riga di co-autore richiesta dall'ambiente.
- **Lo scope elenca tutti i plugin coinvolti** (nomi delle cartelle sotto `src/`, separati da virgola): è obbligatorio per chiunque committi, persone e IA, perché `tools/release/release.sh` calcola da lì la prossima versione. Un cambiamento in `shared/`, `vendors/` o nel CMake comune che modifica il binario di un plugin lo nomina accanto al componente (`fix(shared-ui,the-stripper,doggystyle): …`); `all` vale per tutta la suite. Senza plugin nello scope solo ciò che non cambia nessun binario (`docs: …`, `ci: …`).
- L'hook `tools/git-hooks/commit-msg` rifiuta i messaggi che violano queste regole; si attiva una volta per clone con `git config core.hooksPath tools/git-hooks`. Non saltarlo (`--no-verify`).
- Il tipo decide la versione: `fix`/`perf` → patch, `feat` → minor, `!` o `BREAKING CHANGE:` nel corpo → major (minor sotto `1.0.0`). Usa `feat` e `fix` solo per ciò che cambia per chi usa il plugin.
- Push solo quando l'utente lo chiede ("committa e pusha"): del proprio branch oppure di `pre-release`. Mai `--force` sui branch condivisi.
- Non dichiarare un lavoro finito senza averlo verificato: build e test eseguiti, oppure dichiarare con precisione cosa non è stato verificato.

## 4. Build e risorse

- Il disco `/srv/http` è piccolo: **costruisci in una cartella scratch fuori dal repo** (es. `/tmp/.../build`), non dentro la copia di lavoro.
- Configura con `-DCMAKE_BUILD_TYPE=Release -DGPU_NAM_DISABLE_CUDA=ON`, usa `-j2` e compila **solo i target che servono** (`the_stripper`, `the_stripper_tests`, …): una build di tutto è stata uccisa per memoria. CUDA si verifica a parte, su una macchina con driver NVIDIA.
- Il bundle di ogni plugin è in PascalCase senza spazi (`TheStripper.vst3`, `PillowTalk.vst3`, `DeepThroat.vst3`): vale per `OUTPUT_NAME`, per i percorsi in `dist/` e per la CI. Il nome mostrato nell'host non cambia.
- macOS: binari universali (`arm64` + `x86_64`), minimo macOS 11 (deciso il 2026-12-24). Si impostano nel `CMakeLists.txt` radice prima di `project()`; `build.yml` li controlla su ogni bundle. Niente API che richiedono un macOS più recente.
- **Release: una per plugin** (deciso il 2026-11-02). Tag `<plugin>-v<MAJOR.MINOR.PATCH>` (cartella sotto `src/`, es. `the-stripper-v1.2.0`) su un commit di `master`; la versione deve coincidere con `project(... VERSION)` del CMakeLists del plugin e con `src/version.h`, da alzare insieme. Si parte da `0.1.0` (deciso il 2026-12-11): un plugin passa a `1.0.0` solo quando è stabile; niente suffissi tipo `-alpha1` (CMake, `release.py` e il sito accettano solo `x.y.z`). Asset: `<Bundle>-<versione>-<windows|macos|linux>.zip` con bundle, `LICENSE`, `THIRD_PARTY.md` e `LICENSES/`. Il sito di Sweetspot Tools costruisce i pulsanti di download da questi nomi: **non cambiarli** senza dirlo all'utente. Si rilascia con `tools/release/release.sh` (`release.sh [--dry-run] [--all | <plugin>]`: propone la versione dai commit, la scrive e committa su `pre-release`; dopo il merge in `master` lo stesso script mette i tag, solo se la Build di `master` è verde, dopo aver chiesto della prova in un host). Non creare né pushare tag di release a mano: un push con più di tre tag non fa partire nessuna Action. Regola, controllo e impacchettamento in `tools/release/release.py` (test `python -m pytest tools/release`), workflow `.github/workflows/release.yml`. Un nuovo componente di terzi con licenza da distribuire va aggiunto anche a `LICENCE_FILES` dello script.
- I test devono restare verdi prima e dopo ogni modifica. Il nuovo codice nasce con un test che prima fallisce.

## 5. Submodule

- I submodule in `vendors/` sono di terzi e fissati a un commit dal repo: `vst3sdk`, `NeuralAmpModelerCore`, `airwindows`, `dusk-audio-plugins` (più i loro annidati: non sono nostri). Il codice nostro sta in `src/` e `shared/`.
- `tools/license-compliance-checker` è uno strumento nostro (repo `swolley/license-compliance-checker`, MIT), non una dipendenza: controlla le licenze di `vendors/` e dei manifest (`tools/license-compliance-checker/check-licenses --path .`, serve bash 4.4+ e `jq`). Non entra nella build. Le eccezioni accettate (`exclude eigen/bench`, i font) sono in `.license-compliance` nella radice, ognuna con il motivo: se ne serve un'altra va detta all'utente.
- `airwindows` e `dusk-audio-plugins` sono **solo di riferimento**: il loro codice è già portato in `src/` e `shared/`, la build non li usa e in `.gitmodules` hanno `update = none` (un clone ricorsivo e la CI li saltano). Per consultarli o portare altro: `git submodule update --init --checkout vendors/airwindows vendors/dusk-audio-plugins`. Ogni codice portato va registrato in `THIRD_PARTY.md` (e la licenza MIT copiata in `LICENSES/` se il sorgente non sta in un submodule scaricato).
- **Non aggiornare, sostituire o cambiare i commit dei submodule senza dirlo all'utente.** Un `git pull` dentro un submodule rompe la build di tutti (è già successo con NAM). Se serve una nuova versione: branch dedicato, adeguare le liste dei sorgenti dei CMake, test, commit del nuovo puntatore.
- `git status` mostra ` M vendors/...` o `+` quando il checkout differisce dal commit fissato: non è una modifica tua, non committarla per sbaglio.

## 6. Documenti sempre allineati

- Ogni plugin ha una spec in `docs/superpowers/specs/` e un piano in `docs/superpowers/plans/`. **Ogni decisione presa in chat entra nella spec e nel piano nello stesso commit** (o subito dopo): lo stato dei compiti (`[ ]` / `[x]`) si aggiorna quando un compito finisce.
- Le decisioni aperte stanno nella sezione "Decisioni aperte" della spec, non solo nella chat.
- Spec, piani e note di progetto in italiano. I **README** (radice e plugin), `THIRD_PARTY.md` e i testi pensati per chi usa i plugin sono **in inglese** (repo pubblico; deciso il 2026-11-02). Identificatori, commenti nel codice e messaggi di commit in inglese.
- Ogni README di plugin segue lo stesso schema: presentazione per l'utente, stato, quando usarlo, schema del segnale (`docs/images/routing.png`), controlli, editor, build, note tecniche, codice di terzi e licenze (solo ciò che il codice usa davvero), documenti.

## 7. Grafica comune

Le regole visive condivise sono in **`docs/DESIGN_SYSTEM.md`** (pannello rack, livelli, controlli, usura, nastro, viti, retro con Settings e Credits, lingua). Materiale dei controlli e texture del pannello sono **uguali per tutti i plugin** (quelli di The Stripper, vedi lì). Le preview HTML di riferimento stanno in `src/<plugin>/docs/mockups/`; la preview di The Stripper (`stripper_rack.html`) è il riferimento del linguaggio comune. Tutto il testo visibile nell'editor è **in inglese**. Le immagini dei README (`src/<plugin>/docs/images/panel.png`, il fronte, e `routing.png`, la scheda ROUTING) si rigenerano dalle preview con `docs/mockups/render_previews.js` ogni volta che cambia il fronte o la scheda ROUTING di una preview (`panel` o `routing` come secondo argomento per farne solo una).

## 8. Puntatori utili

- Stato e decisioni di The Stripper: `docs/superpowers/specs/2026-10-09-the-stripper-completion-design.md` e `.../plans/2026-10-09-the-stripper-completion.md`.
- Pillow Talk: `docs/superpowers/specs/2026-10-08-pillow-talk-design.md`; Doggystyle: `2026-10-09-doggystyle-design.md`.
- Doggystyle, editor: spec `docs/superpowers/specs/2026-12-12-doggystyle-gui-design.md` (decisioni nel §12), piano `docs/superpowers/plans/2026-12-12-doggystyle-gui.md`, README `src/doggystyle/README.md`, preview `src/doggystyle/docs/mockups/doggystyle_rack.html`.
- Deep Throat: spec `docs/superpowers/specs/2026-10-10-deep-throat-design.md`, piano `docs/superpowers/plans/2026-10-10-deep-throat.md`, README `src/deep-throat/README.md`; editor: spec `docs/superpowers/specs/2026-10-24-deep-throat-gui-design.md` (decisioni aperte nel §11), piano `docs/superpowers/plans/2026-10-24-deep-throat-gui.md`.
- Hotline: spec `docs/superpowers/specs/2026-10-10-hotline-design.md`, piano `docs/superpowers/plans/2026-10-10-hotline.md`, README `src/hotline/README.md`.
- Happy Ending (mastering): spec `docs/superpowers/specs/2026-10-21-happy-ending-design.md`, piano del motore audio `docs/superpowers/plans/2026-10-24-happy-ending.md`, piano dell'editor `docs/superpowers/plans/2026-10-31-happy-ending-editor.md` (scelte tecniche nel §13 della spec), README `src/happy-ending/README.md`, preview `src/happy-ending/docs/mockups/happy_ending_rack.html`.
- Pagina con tutte le preview: `docs/mockups/index.html` (da un server locale con radice nel repo).
- Componenti condivisi: `shared/gpu_nam`, `shared/nam_drive`, `shared/inflator`.
- Preferenze comuni a tutta la suite (`Common.prefs`: wear, notes, tape font, values font, modo dei segni di richiamo, cartelle dei modelli): spec `docs/superpowers/specs/2026-12-18-common-prefs-design.md`, piano `docs/superpowers/plans/2026-12-18-common-prefs.md`, libreria `shared/ui/include/fairy_ui/common_prefs.h`, sezione "Preferenze comuni" di `docs/DESIGN_SYSTEM.md`. Cosa resta per plugin (`size`, meter e `backTab` di The Stripper) e le regole di migrazione sono lì.
- Marchio (logo, avatar, favicon): non sta in questo repo ma in `sweetspot-tools/brand` (licenza CC BY-ND 4.0, separata dalla GPL del codice), cartella `fairy-tapes/` con il generatore; copia locale in `/srv/http/sweetspot-tools-brand`. Nei README si usa il link raw, niente submodule.
