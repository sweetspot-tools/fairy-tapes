# The Stripper — Controlli (parametri) modificabili da UI

Elenco di **tutti i parametri** esposti al host. Il plugin ha un editor VSTGUI (1000 × 628) con un controllo per ognuno, tranne i due del gain staging (inerti) e `kEqHPFOn`/`kEqLPFOn` (funzionano, ma solo dall'host; restano a On); l’host li mostra anche nella sua lista. Ordine **per ID** (come appare nel host).

**Totale: 39 parametri** (ID 0…38, `kNumParams`; la tabella è bloccata in `tests/param_table_golden.h`). Il compressore espone **Compressor Mode** in Channel e **Transient** in Mix bus. [Modalità del compressore](COMPRESSION_MODES.md)

---

## Lista completa (ordine ID)

| # | ID   | Titolo (host)     | Unità / valori      | Note |
|---|-----|-------------------|---------------------|------|
| 0 | `kBypass` | Bypass | On/Off | Bypass globale plugin (standard VST3). |
| 1 | `kStripMode` | Strip Mode | Channel / Mix bus | 0 = Channel (4K-EQ Black, Multi-Comp Voice/Drums/Classic, Drive subito dopo l'Input), 1 = Mix bus (4K-EQ Brown, Multi-Comp Bus, Drive prima del Limiter). |
| 2 | `kInputGain` | Input Gain | dB | Trim ingresso (−20 … +20 dB). |
| 3 | `kOutputGain` | Output Gain | dB | Trim uscita (−20 … +20 dB). |
| 4 | `kBypassGainStaging` | Gain Staging Bypass | On/Off | Gain staging: **inerte** (fuori scopo nella versione 1), nessun controllo nell'editor. |
| 5 | `kBypassLPHP` | LP/HP Bypass | On/Off | Bypass HPF/LPF del 4K-EQ, in entrambe le modalità (pulsante IN dei FILTERS, polarità invertita). Dal 2026-11-02 i filtri seguono solo questo IN: con l'EQ in bypass e i filtri accesi l'HPF e l'LPF lavorano ancora (bande e SATURATE restano spente con l'EQ). |
| 6 | `kBypassEQ` | EQ Bypass | On/Off | Bypass dello stadio EQ (4K-EQ in entrambe le modalità: bande, sfasatore del Brown e saturazione). I filtri non dipendono da questo bypass (2026-11-02). |
| 7 | `kBypassCompression` | Compression Bypass | On/Off | Bypass compressione (Multi-Comp: Opto/FET/VCA in Channel, Bus in Mix bus). |
| 8 | `kBypassDrive` | Drive Bypass | On/Off | Bypass dell'intero blocco Drive (NAM e TAPE). |
| 9 | `kBypassLimiter` | Limiter Bypass | On/Off | Bypass limiter (BlockParty). |
| 10 | `kBypassGate` | Gate Bypass | On/Off | Bypass gate (Denoise). |
| 11 | `kGainStagingTrim` | Gain Staging Trim | % | Trim del gain staging: **inerte** (fuori scopo nella versione 1), nessun controllo nell'editor. |
| 12 | `kCompressAmount` | Compress Amount | 0…100 % | Amount compressione (Multi-Comp). Default 0 %. Dal 2026-12-21 con recupero automatico: rumore rosa a −18 dBFS RMS esce allo stesso livello su tutta la corsa; in DRUMS il rapporto va da 4:1 a 20:1; a 0 % nessuna riduzione fino a −6 dBFS. |
| 13 | `kCompressMix` | Compress Mix | 0…100 % | Dry/wet compressione (0 = dry, 1 = wet). Default 100 %. |
| 14 | `kCompressorMode` | Compressor Mode | Voice / Drums / Classic | Solo Channel: 0=Voice (Opto), 1=Drums (FET), 2=Classic (VCA, dbx 160). Mix bus ignora; engine = Bus. Default Voice. |
| 15 | `kEqHPFFreq` | EQ HPF Freq | Hz | Frequenza high-pass 4K-EQ (20…500 Hz, logaritmica dal 2026-12-21: 100 Hz a metà corsa; prima lineare, gli stati < v14 sono convertiti alla stessa frequenza). Default 20 Hz. Sotto 30 Hz il filtro si apre progressivamente e a 20 Hz è fuori (dal 2026-12-21; prima a 20 Hz toglieva 4 dB a 30 Hz). Entrambe le modalità. |
| 16 | `kEqHPFOn` | EQ HPF On | On/Off | Abilita HPF 4K-EQ. Default On; nessun controllo nell'editor (solo host). |
| 17 | `kEqLPFFreq` | EQ LPF Freq | Hz | Frequenza low-pass 4K-EQ (3–20 kHz), in entrambe le modalità. Apertura progressiva tra 18 e 20 kHz, anticipata a sample rate bassi. A 20 kHz (default) il passa-basso è completamente aperto. |
| 18 | `kEqLPFOn` | EQ LPF On | On/Off | Abilita LPF 4K-EQ. Default On; nessun controllo nell'editor (solo host). |
| 19 | `kEqLFGain` | EQ LF Gain | dB | Gain banda LF (−20…+20 dB). Default 0 dB. |
| 20 | `kEqLFFreq` | EQ LF Freq | Hz | Frequenza banda LF (30…480 Hz). Default 100 Hz. |
| 21 | `kEqLFBell` | EQ LF Bell | Shelf/Bell | 0 = shelf, 1 = bell (solo Black, cioè Channel; in Mix bus è ignorato). Default shelf. |
| 22 | `kEqLMGain` | EQ LM Gain | dB | Gain banda LM (−20…+20 dB). Default 0 dB. |
| 23 | `kEqLMFreq` | EQ LM Freq | Hz | Frequenza banda LM (200…2500 Hz). Default 600 Hz. |
| 24 | `kEqLMQ` | EQ LM Q | — | Q banda LM (0.4…4). Default 0.7. |
| 25 | `kEqHMGain` | EQ HM Gain | dB | Gain banda HM (−20…+20 dB). Default 0 dB. |
| 26 | `kEqHMFreq` | EQ HM Freq | Hz | Frequenza banda HM (600…7000 Hz). Default 2 kHz. |
| 27 | `kEqHMQ` | EQ HM Q | — | Q banda HM (0.4…4). Default 0.7. |
| 28 | `kEqHFGain` | EQ HF Gain | dB | Gain banda HF (−20…+20 dB). Default 0 dB. |
| 29 | `kEqHFFreq` | EQ HF Freq | Hz | Frequenza banda HF (1.5k…16k Hz). Default 8 kHz. |
| 30 | `kEqHFBell` | EQ HF Bell | Shelf/Bell | 0 = shelf, 1 = bell (solo Black, cioè Channel; in Mix bus è ignorato). Default shelf. |
| 31 | `kEqSaturation` | EQ Saturation | % | Saturazione console 4K (0…100%), **ultimo passo dell'EQ** (manopola SATURATE; serie G in Channel, E in Mix bus; si spegne con l'IN dell'EQ). Dal 2026-10-14 al 2026-10-24 era il motore alternativo del Drive. |
| 32 | `kDriveAmount` | Drive | 0…100 % | Quantità del Drive con il NAM acceso: 0 = unità (solo la colorazione del modello), 1 = +20 dB nel modello; uscita compensata. Senza modello il NAM è in passthrough. Default 0 %. |
| 33 | `kLimiterPound` | Limiter Pound | 0…10 | Quantità del limiter (BlockParty "pound", normalizzato 0…1, mostrato 0…10). Default 0 (dal 2026-12-21; prima 0.5 = 5.0, che resta per gli stati < v8). |
| 34 | `kGateThreshold` | Gate Threshold | dB (−∞…−48) | Soglia del gate (DeNoise, uguale per le sue 6 bande). Default 0.0 = gate aperto. Nel DSP la soglia è `(t/4)^4` in ampiezza; host ed editor mostrano lo stesso valore, `80·log10(t/4)` dB: `-inf dB` a 0, −72 dB a 0,5, −48 dB a 1 (dal 2026-11-02; prima la scritta diceva −72…0 dB). Serigrafia −∞…−48. |
| 35 | `kDriveNamOn` | Drive NAM | On / Off | Motore NAM del Drive acceso (1) o saltato (0), pulsante NAM. Default 1. Fino al 2026-10-24: 1 = NAM, 0 = saturazione 4K. |
| 36 | `kDriveTapeOn` | Drive Tape | On / Off | Motore TAPE del Drive acceso (1) o saltato (0), pulsante TAPE. Default 1; spento negli stati salvati prima della v12. |
| 37 | `kDriveTapeAmount` | Tape | 0…10 | Una manopola sopra slam e head bump (Airwindows Tape); voicing Tracking in Channel, Mixdown in Mix bus; uscita compensata. Default 0. |
| 38 | `kCompressTransient` | Transient | 0…100 % | Solo Mix bus. Recupero dell'attacco dei colpi. Default 0 %, anche nei preset precedenti. |

---

## Raggruppamento per stadio

- **Globali:** `kBypass`, `kStripMode`, `kInputGain`, `kOutputGain`.
- **Gain staging (solo Channel, inerte):** `kBypassGainStaging`, `kGainStagingTrim`.
- **LP/HP:** `kEqHPFFreq`, `kEqLPFFreq`; nell'editor **un solo pulsante IN** per entrambi i filtri (`kBypassLPHP`, polarità invertita). `kEqHPFOn`/`kEqLPFOn` restano a 1 (default, neutro: 20 Hz / 20 kHz) senza controllo.
- **EQ (4K-EQ in entrambe le modalità):** `kBypassEQ`, i parametri delle quattro bande e `kEqSaturation` (SATURATE, l'ultima manopola).
- **Compressione:** `kBypassCompression`, `kCompressAmount`, `kCompressMix`, `kCompressorMode` (solo Channel), `kCompressTransient` (solo Mix bus). [Modalità del compressore](COMPRESSION_MODES.md)
- **Drive (NAM → TAPE in serie):** `kBypassDrive` (IN del modulo), `kDriveNamOn` e `kDriveAmount` (NAM, manopola DRIVE), `kDriveTapeOn` e `kDriveTapeAmount` (TAPE). Il blocco sta subito dopo l'Input in Channel e tra Compression e Limiter in Mix bus. Il modello si sceglie dal popup sulla striscia di nastro (non è un parametro: il percorso sta nello stato). Vedi [DRIVE_STAGE_PARAMS.md](DRIVE_STAGE_PARAMS.md).
- **Limiter / Gate:** `kBypassLimiter`/`kLimiterPound`, `kBypassGate`/`kGateThreshold`.

Nell'editor i pulsanti **IN** mostrano l'inverso dei `kBypass*` (acceso = modulo inserito); gli ID e i valori dei parametri non cambiano.

## Parametri di meter (da `kMeterBase = 1000`)

Scritti dal processor (al massimo ogni 16 ms), in sola lettura, mai salvati nello stato. Quasi tutti nascosti all'host; i tre di **gain reduction** (`Compressor Gain Reduction`, `Limiter Gain Reduction`, `Gate Gain Reduction`; quello del gate è una stima dai picchi con rilascio veloce) sono in sola lettura ma **visibili**, nella codifica richiesta da SSL 360 Link: 0 = nessuna riduzione, dB = 20·log10(1 − valore) (vedi [FEATURES.md](FEATURES.md) §4). Gli altri: picchi In/Out L/R (−60…+6 dBFS), sei LED di clip per stadio (0/1) e `kClearClips` (scrivibile: un clic su un LED li azzera tutti).
