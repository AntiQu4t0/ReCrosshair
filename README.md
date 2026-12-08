# ReCrosshair — overlay crosshair per Windows

ReCrosshair è un'app desktop Windows per sovrapporre un mirino personalizzato a qualsiasi gioco:
nasce come alternativa leggera a Crosshair X, senza servizi esterni e senza modificare i file
dei giochi.

- Importa **codici crosshair di VALORANT** (`0;P;c;5;...`).
- Importa **codici CS2/CS:GO**: sia il nuovo formato 2026 (`CS...`, 44 caratteri), sia i
  classici `CSGO-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX` (versioni 1, 3 e 4).
- Usa una **foto/immagine** (PNG, JPG, BMP, GIF, TIFF) come mirino.
- Editor con anteprima: lunghezza, spessore, distanza, punto centrale, contorno, colore,
  opacità, offset, scala, stile T, linee esterne, forma (croce, cerchio, quadrato, punto).
- Due modalità di overlay:
  - **finestra esterna** trasparente, click-through, che non tocca il processo del gioco;
  - **DLL iniettata** con hook DXGI/D3D11, per il vero **fullscreen esclusivo**.
- Interfaccia scura, selezione monitor, elenco processi, iniezione in un gioco già avviato
  o avvio + iniezione.
- Chiusura in background nella tray: il menu dell'icona permette di attivare o disattivare
  il crosshair e di uscire. Impostazioni salvate in `%APPDATA%\ReCrosshair`.

> **Nota onesta sul "funziona in tutti i giochi".** L'overlay esterno copre finestra,
> borderless e la maggior parte dei giochi in "fullscreen" su Windows 10/11 (che usano le
> Ottimizzazioni schermo intero). Il fullscreen esclusivo vero richiede l'iniezione, che
> funziona con i giochi **D3D11**. Giochi solo **D3D12/Vulkan** e giochi con anti-cheat
> kernel possono richiedere l'overlay esterno (o il borderless). I dettagli sono nella
> [guida tecnica](docs/TECNICA.md).

---

## Download

Scarica l'ultima versione dalla pagina
[Releases](https://github.com/AntiQu4t0/ReCrosshair/releases). Il download è un unico
`ReCrosshair.exe`: contiene già `ReCrosshairHook.dll`, che viene estratta in
`%LOCALAPPDATA%\ReCrosshair` quando serve. Non serve installazione; le impostazioni restano
in `%APPDATA%\ReCrosshair`.

L'exe non è firmato: Windows SmartScreen può chiedere conferma.

## Requisiti

- Windows 10 o 11, 64 bit.
- Visual Studio 2022 (o successivo) con il carico di lavoro
  **"Sviluppo di applicazioni desktop con C++"**.
- CMake ≥ 3.25 (quello incluso in Visual Studio va bene).
- Nessuna libreria esterna da scaricare: il progetto usa solo Win32, D3D11, DXGI, WIC e
  Common Controls.

## Compilazione

Da un prompt "x64 Native Tools Command Prompt for VS" nella cartella del progetto:

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

Con Visual Studio 2022 il generatore è `"Visual Studio 17 2022"`. Se `cmake` non è nel PATH,
si può usare quello incluso in VS:

```bat
"%ProgramFiles%\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B build -G "Visual Studio 18 2026" -A x64
```

Risultato in `build\Release\`:

| File | Descrizione |
| --- | --- |
| `ReCrosshair.exe` | l'app standalone; nella release contiene già la DLL dell'hook |
| `ReCrosshairHook.dll` | DLL di sviluppo, incorporata nell'exe della release |
| `recrosshair_tests.exe` | test di decoder, rasterizzatore e immagini |
| `recrosshair_hook_test.exe` | test end-to-end dell'hook DXGI e del renderer |
| `recrosshair_safety_test.exe` | test del blocco anti-cheat e dei giochi protetti |

La build copia automaticamente `ReCrosshairHook.dll` accanto a `ReCrosshair.exe`.

### Test

```bat
ctest --test-dir build -C Release --output-on-failure
```

I test non richiedono un gioco: `recrosshair_hook_test` crea una vera finestra D3D11, carica la
DLL, disegna il mirino e verifica i pixel nel backbuffer. `recrosshair_safety_test` verifica il
riconoscimento dei giochi protetti (CS2, VALORANT, Fortnite, Apex, League of Legends) e dei
nomi simili.

Il workflow `.github/workflows/release.yml` compila su tag `v*` e pubblica solo
`ReCrosshair.exe` nella release. Su GitHub Actions girano i test unitari e anti-cheat; il
test D3D11 dell'hook richiede una GPU e va eseguito in locale.

## Uso rapido

1. Avvia `ReCrosshair.exe`.
2. Incolla un codice nella scheda **Crosshair** e premi **Importa** (il formato viene
   riconosciuto automaticamente), oppure scegli **Immagine** e **Sfoglia...**.
3. Regola aspetto e posizione con gli slider. L'anteprima è ingrandita 2×.
4. Passa alla scheda **Overlay**, scegli il monitor e premi **Attiva overlay**.
   Con la modalità esterna il mirino compare subito sopra al gioco.
5. Per il fullscreen esclusivo: seleziona il processo del gioco e premi
   **Inietta nel processo**, oppure **Avvia gioco e inietta...**. L'iniezione viene rifiutata
   se ReCrosshair rileva un anti-cheat noto o un gioco protetto.
6. Chiudi la finestra con la **X**: ReCrosshair resta nella tray e l'overlay continua a
   funzionare. Dal menu dell'icona puoi attivarlo o disattivarlo in qualsiasi momento.

### Tray e chiusura in background

La **X** non chiude l'app: salva le impostazioni, nasconde la finestra e lascia il processo e
l'overlay attivi. L'icona di ReCrosshair nella tray (in basso a destra, eventualmente nel
cassetto delle icone nascoste) apre questo menu:

- **Apri ReCrosshair** — riapre la finestra;
- **Attiva crosshair / Disattiva crosshair** — mostra o nasconde il mirino, con la spunta
  quando è attivo;
- **Esci** — chiude davvero l'app.

Non ci sono hotkey globali: il crosshair si attiva dal menu della tray o dal pulsante nella
scheda Overlay. Se Explorer si riavvia, l'icona viene ricreata automaticamente.

### Codici di esempio

```text
0;P;c;5;h;0;0t;1;0l;4;0o;2;0a;1;0f;0;1b;0
```

VALORANT: colore ciano, contorni spenti, linee interne 4×1 px, gap 2 px.

```text
CSvbPubOq37zTGqtsPTP5QTrp5CB4xFXiKRLfzJsm49ZRe
```

Nuovo codice CS2 (formato `cs2-v1`, 44 caratteri dopo `CS`): Static Cross, punto centrale,
rosso.

```text
CSGO-ABCDE-ABCDE-ABCDE-ABCDE-ABCDE
```

Codice legacy CS:GO/CS2. ReCrosshair lo importa ancora; CS2 aggiornato rifiuta i vecchi codici
`CSGO-`, ma la geometria resta utile per ricreare il mirino.

### Immagini

L'immagine viene ridimensionata mantenendo le proporzioni: il lato più lungo vale
`240 px × scala` a 1080p, poi scala con l'altezza dello schermo. Con **Sfoglia...** puoi
scegliere un PNG con trasparenza, un JPG, un BMP o un GIF/TIFF. L'anteprima mostra il
risultato reale.

## Formati dei codici

### VALORANT

Il codice è una sequenza di coppie `chiave;valore` separata da `;`, con la sezione primaria
introdotta da `P`. ReCrosshair legge la sezione `P` e applica i default del gioco quando una
chiave manca.

| Chiave | Significato | Valori |
| --- | --- | --- |
| `c` | colore predefinito | 0 bianco, 1 verde, 2 giallo-verde, 3 verde-giallo, 4 giallo, 5 ciano, 6 rosa, 7 rosso, 8 custom |
| `u` | colore custom `RRGGBBAA` | usato con `c;8` |
| `h` | contorni on/off | 0/1 |
| `t` / `o` | spessore / opacità contorno | 1–6 / 0–1 |
| `d` / `z` / `a` | punto on/off, spessore, opacità | 0/1, 1–6, 0–1 |
| `0b` / `0t` / `0l` / `0v` / `0o` / `0a` | linee interne: on/off, spessore, lunghezza, lunghezza verticale, gap, opacità | vedi gioco |
| `0g` | lunghezza verticale indipendente | 0/1 |
| `1b` / `1t` / `1l` / `1v` / `1o` / `1a` | linee esterne, stessi campi | vedi gioco |
| `0m` / `0f` / `1m` / `1f` | errori di movimento/sparo | 0/1 |

Le misure VALORANT sono in **pixel assoluti**: un `0l;4` è largo 4 px sia a 1080p sia a
1440p. ReCrosshair riproduce questo comportamento (`resolutionMode = absolute`), quindi il
mirino importato ha la stessa dimensione in pixel del gioco.

### CS2 / CS:GO

Tutti i codici usano un alfabeto base 57:

```text
ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789
```

I caratteri sono scritti dalla cifra meno significativa alla più significativa; i byte
risultanti sono big-endian. Il byte 0 è un checksum (`somma(byte 1..n) % 256`), il byte 1 è
la versione.

| Formato | Prefisso | Caratteri | Byte | Versione |
| --- | --- | --- | --- | --- |
| CS2 2026 (`cs2-v1`) | `CS` | 44 | 32 | 1 |
| CS2 legacy v4 | `CSGO-` | 25 utili | 18 | 4 (24/09/2026) |
| CS2 legacy v3 | `CSGO-` | 25 utili | 18 | 3 (23/09/2026) |
| CS:GO legacy v1 | `CSGO-` | 25 utili | 18 | 1 |

Nel nuovo formato i campi principali sono: altezza schermo (byte 2–3), stile/flag (byte 4),
RGBA (5–8), RGBA contorno (9–12), spessore+outline (13), gap int16 (14–15), lunghezza (16),
spread (17), bitfield (18–21), scala punto mirino (22). Nei formati legacy la geometria è
`gap/length/thickness` con `screenHeight` per normalizzare; la v1 usa le vecchie unità
frazioni di uno schermo alto 480 px.

ReCrosshair normalizza tutto a un riferimento di 1080p e poi scala con l'altezza della superficie
di destinazione, come fa CS2 con `cl_crosshair_screen_height`.

## Le due modalità di overlay

### 1. Finestra esterna (consigliata)

`WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`,
disegnata con `UpdateLayeredWindow` e posizionata al centro del monitor scelto.

- Funziona in finestra, borderless e in fullscreen con le **Ottimizzazioni schermo intero**
  di Windows 10/11 (impostazione predefinita per la maggior parte dei giochi).
- **Non intercetta mouse e tastiera** e non ruba il focus.
- Non tocca il processo del gioco: è la modalità da usare con anti-cheat e giochi protetti.
- Se il gioco passa davvero in **fullscreen esclusivo**, Windows smette di comporre il
  desktop e la finestra esterna non è più visibile: in quel caso serve la modalità 2.

### 2. DLL iniettata (fullscreen esclusivo)

La DLL viene caricata nel processo del gioco (`CreateRemoteThread` + `LoadLibraryW`) e
aggancia `IDXGISwapChain::Present`/`Present1`; prima di ogni Present disegna il mirino nel
backbuffer del gioco con D3D11.

- Funziona anche quando il gioco ha il controllo esclusivo del display, perché il mirino fa
  parte del frame del gioco.
- Supporta i giochi **D3D11** (la grande maggioranza: CS2, VALORANT/UE4, Apex, Fortnite,
  ecc. quando usano D3D11).
- **Non** disegna nei giochi solo D3D12 o Vulkan: il backbuffer D3D12 non è utilizzabile da
  un device D3D11. Per quei giochi usa l'overlay esterno o il borderless.
- Gli anti-cheat (Vanguard, VAC, EAC, BattlEye) possono bloccarla o rilevarla. ReCrosshair
  rifiuta l'iniezione se rileva un anti-cheat noto o un gioco protetto; non è una garanzia.
  Su giochi competitivi usa l'overlay esterno.
- Se il gioco gira come amministratore, avvia ReCrosshair come amministratore.
- Solo processi a 64 bit.

## Limiti noti

- L'overlay esterno non appare nel **fullscreen esclusivo** vero (limite di Windows, non del
  programma); usa l'iniezione o il borderless.
- L'iniezione non supporta D3D12/Vulkan, né processi a 32 bit.
- Gli stili CS2 "Static Quad" (archi) sono approssimati con un cerchio; il contorno "half" è
  disegnato pieno ma più sottile.
- I codici VALORANT non contengono la risoluzione di origine: ReCrosshair li interpreta come
  pixel assoluti, che è il comportamento del gioco.
- I codici CS2 legacy v1 usano le vecchie unità (frazioni di 480 px): la conversione è
  volutamente approssimata.
- La posizione è il centro del monitor + offset; non c'è ancora un editor drag-and-drop.
- L'iniezione è bloccata per i giochi/anti-cheat noti; la lista è best-effort, non esaustiva,
  e non garantisce che un overlay esterno non venga rilevato.
- L'icona della tray può finire nel cassetto delle icone nascoste: trascinala sulla barra
  delle applicazioni se vuoi averla sempre visibile.

## Anti-cheat e sicurezza

ReCrosshair **non legge e non scrive la memoria del gioco**, non modifica file del gioco, non
automatizza input e non invia dati in rete. L'overlay esterno è una normale finestra topmost
click-through; l'overlay iniettato è una DLL dentro al processo e può essere rilevato.

Per ridurre i falsi positivi:

- l'overlay esterno è la modalità predefinita e non inietta nulla nel gioco;
- prima di un'iniezione ReCrosshair controlla i processi anti-cheat noti (Vanguard, EAC,
  BattlEye, FACEIT, ESEA, PunkBuster, GameGuard, XignCode, ...);
- rifiuta l'iniezione nei giochi protetti più comuni (Valorant, CS2/CS:GO, Fortnite, Apex,
  Rainbow Six, Destiny 2, Rust, PUBG, Call of Duty, Overwatch, League of Legends, Genshin,
  Tarkov, ...);
- chiede una conferma esplicita prima di ogni iniezione;
- non tenta di nascondersi o aggirare gli anti-cheat.

**Nessun overlay può garantire l'assenza di falsi positivi**: gli anti-cheat possono
rilevare anche una finestra esterna e le liste sono best-effort, non esaustive. Sei tu il
responsabile dell'uso e del rispetto delle regole del gioco, del torneo e dell'anti-cheat.
Su giochi competitivi usa l'overlay esterno e verifica che i overlay siano consentiti.

## Struttura del progetto

```text
CMakeLists.txt
src/common/       modello condiviso, IPC, rasterizzatore, decoder codici
src/app/          UI Win32, anteprima, overlay esterno, iniezione, impostazioni
src/overlay/      DLL: hook DXGI Present/Present1 + renderer D3D11
src/tests/        test unitari e test end-to-end dell'hook
docs/TECNICA.md   spiegazione dettagliata di hook, fullscreen, D3D11, formati
```

La [guida tecnica](docs/TECNICA.md) spiega passo per passo come funzionano l'hook, il
salvataggio dello stato D3D11, la memoria condivisa, il rasterizzatore e i formati dei
codici.

## Stato dei test

Nell'ambiente di sviluppo (Windows 11, Visual Studio 2026, x64):

- `recrosshair_tests` → tutti i test superati: decoder VALORANT, CS2 2026 (vettore ufficiale),
  legacy v1/v4, base57/checksum, immagini BMP via WIC, rasterizzatore e premultiplied alpha.
- `recrosshair_hook_test` → **PASS**: la DLL aggancia la vtable DXGI, disegna il mirino nel
  backbuffer (pixel centrale `FF00FFFF`) e lo sfondo resta intatto.
- Test UI/tray → **PASS**: avvio, icona tray presente, chiusura con processo attivo e finestra
  nascosta, riapertura, menu tray scuro con “Attiva/Disattiva crosshair” (ON: 88 pixel ciano,
  OFF: 0 a finestra nascosta), overlay esterno visibile e dropdown scuri.
- Test standalone → **PASS**: copiando solo `ReCrosshair.exe` in una cartella vuota, l'app
  parte ed estrae `ReCrosshairHook_<hash>.dll` (213.504 byte) in `%LOCALAPPDATA%\ReCrosshair`.
- `recrosshair_safety_test` → **PASS**: riconosce i giochi protetti e i nomi simili; su questa
  macchina rileva `vgtray.exe` (Vanguard) e l'iniezione viene bloccata prima della conferma.
- Log della DLL durante il test hook: nessuna eccezione.

## Disclaimer

Progetto indipendente, non affiliato a Riot Games, Valve, Microsoft o Crosshair X. VALORANT
e Counter-Strike sono marchi dei rispettivi proprietari. Il software è fornito così com'è,
senza garanzie; usalo a tuo rischio.
