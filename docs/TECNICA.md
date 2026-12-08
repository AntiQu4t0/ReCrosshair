# ReCrosshair — come funziona

Questa guida spiega il "come" e il "perché" delle scelte tecniche di ReCrosshair: overlay
trasparente, hook DXGI, rendering D3D11, memoria condivisa, rasterizzazione e decodifica dei
codici. È pensata per chi vuole capire, modificare o estendere il programma.

## 1. Il problema: overlay sopra un gioco

Su Windows un'applicazione normale non può semplicemente "stare sopra" a un gioco in
fullscreen. Ci sono tre scenari:

1. **Finestra / borderless fullscreen** — il gioco è una normale finestra senza bordi;
   DWM (Desktop Window Manager) compone tutte le finestre e una finestra `WS_EX_TOPMOST`
   trasparente appare sopra al gioco. È il caso più semplice.
2. **Fullscreen con "Ottimizzazioni schermo intero" (FSO)** — il gioco chiede il fullscreen
   esclusivo, ma Windows 10/11 lo converte in un flip model composto da DWM. Una finestra
   topmost viene ancora composta sopra, anche se può interrompere l'independent flip. È il
   comportamento predefinito per la maggior parte dei giochi moderni.
3. **Fullscreen esclusivo vero (legacy)** — il gioco prende il controllo del display
   (`SetFullscreenState`, cambio modalità video) e DWM non compone più il desktop. Nessuna
   finestra esterna può apparire. L'unico modo è disegnare **dentro** il frame del gioco,
   cioè agganciare la sua API di presentazione.

ReCrosshair implementa entrambe le strade: la finestra layered per 1 e 2, la DLL con hook DXGI
per 3 (e per chi preferisce un overlay che faccia parte del frame).

## 2. Overlay esterno: finestra layered

La finestra è creata così:

```text
WS_POPUP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW
```

- `WS_EX_LAYERED` + `UpdateLayeredWindow` permettono il disegno per-pixel con alpha
  premultiplied.
- `WS_EX_TRANSPARENT` rende i click trasparenti; `WM_NCHITTEST` restituisce `HTTRANSPARENT`
  e `WM_MOUSEACTIVATE` restituisce `MA_NOACTIVATE`.
- `WS_EX_NOACTIVATE` e `WS_EX_TOOLWINDOW` evitano che la finestra rubi il focus o compaia in
  Alt+Tab.
- `WS_EX_TOPMOST` più un timer ogni 2 secondi che riporta la finestra in cima
  (`SetWindowPos(HWND_TOPMOST, ...)`) per difendersi dai giochi che si mettono in primo piano
  da soli.

Il contenuto è un DIB a 32 bit BGRA **premultiplied**, grande esattamente quanto il mirino e
centrato sul monitor scelto. `UpdateLayeredWindow` copia il DIB nel layer della finestra e
aggiorna posizione/dimensione. Non serve ridisegnare l'intero schermo: la finestra è piccola
e cambia solo quando cambia la configurazione.

La finestra è un `WS_POPUP` senza bordo: la dimensione del client coincide con il bitmap.
Il processo è **PerMonitorV2** e le coordinate sono in pixel fisici, così il mirino è 1:1
sullo schermo indipendentemente dal DPI.

Limite intrinseco: quando un gioco entra in fullscreen esclusivo, la composizione DWM viene
bypassata e la finestra sparisce. Non c'è modo di aggirarlo dall'esterno.

### Tray e chiusura in background

`WM_CLOSE` non distrugge la finestra: salva le impostazioni, chiama `ShowWindow(SW_HIDE)` e
mostra un balloon informativo una sola volta. L'app resta nel processo e l'overlay continua a
funzionare. L'icona è creata con `Shell_NotifyIconW(NIM_ADD)` e `uCallbackMessage = WM_APP + 1`;
il callback apre un menu `TrackPopupMenu` con "Apri ReCrosshair", "Attiva/Disattiva crosshair"
(`MF_CHECKED` se attivo) ed "Esci". Il toggle invoca la stessa `ToggleOverlay()` del pulsante,
quindi aggiorna la memoria condivisa e l'overlay anche a finestra nascosta. `TaskbarCreated`
ricrea l'icona se Explorer si riavvia; non viene registrata alcuna hotkey globale.

## 3. Iniezione della DLL

Per il fullscreen esclusivo ReCrosshair carica `ReCrosshairHook.dll` nel processo del gioco:

1. Se il gioco non è ancora partito: `CreateProcessW` con `CREATE_SUSPENDED`, così la DLL
   entra prima che il gioco crei il device grafico.
2. `VirtualAllocEx` + `WriteProcessMemory` per scrivere il percorso della DLL nel processo
   remoto.
3. `CreateRemoteThread(LoadLibraryW, percorso)` e attesa della fine del thread.
4. `ResumeThread` per far partire il gioco.

Per un gioco già avviato si apre il processo con `OpenProcess` e si esegue lo stesso
`CreateRemoteThread`. Servono i diritti `PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION |
PROCESS_VM_WRITE | PROCESS_VM_READ`: se il gioco è elevato, ReCrosshair deve essere elevato.

La DLL ha lo stesso bitness del gioco: ReCrosshair è x64 e quindi supporta solo giochi x64. Il
controllo `IsWow64Process` blocca i processi a 32 bit prima di tentare l'iniezione.

`DllMain` non fa nulla di pesante: crea un thread che inizializza il logging, apre la memoria
condivisa e installa l'hook. È importante perché `DllMain` gira sotto il loader lock e
chiamare D3D lì dentro è una cattiva idea.

## 4. Hook di DXGI Present

La DLL non usa un hook inline con trampolino: patcha la **vtable** degli oggetti
`IDXGISwapChain` del processo. È una tecnica più semplice e sufficiente.

### Trovare la vtable

La DLL crea due swapchain "dummy" nascoste, una con `DXGI_SWAP_EFFECT_DISCARD` (modello
bitblt) e una con `DXGI_SWAP_EFFECT_FLIP_DISCARD` (modello flip), per intercettare entrambe
le possibili vtable di DXGI. Per ognuna:

```cpp
void** vtable = *reinterpret_cast<void***>(swapChain);
```

Gli indici usati sono quelli di `IDXGISwapChain`:

| Indice | Metodo |
| --- | --- |
| 8 | `Present` |
| 22 | `Present1` (da `IDXGISwapChain1`) |

La vtable è un array di puntatori a funzione in `dxgi.dll`, condiviso da tutte le swapchain
della stessa classe nel processo. Patchare la vtable **funziona anche se il gioco ha già
creato la sua swapchain**, perché il puntatore alla vtable è lo stesso. Non serve iniettare
prima della creazione del device (anche se è comunque meglio).

### Patch e chiamata dell'originale

`VirtualProtect` rende scrivibile la pagina della vtable, si salvano i puntatori originali,
si sostituiscono le due entry con `HookPresent`/`HookPresent1`, poi si ripristina la
protezione. L'hook è per processo, non globale: non tocca altri giochi.

Ogni detour deve chiamare la funzione originale. Poiché possono esistere vtable distinte, la
DLL tiene un piccolo array (massimo 4) di `{vtable, originalPresent, originalPresent1}` e
cerca l'originale in base al `*reinterpret_cast<void***>(swapChain)` dell'oggetto ricevuto:

```cpp
HRESULT HookPresent(IDXGISwapChain* swap, UINT sync, UINT flags) {
    RenderSafely(swap);
    return FindPresent(swap)(swap, sync, flags);
}
```

Il rendering è protetto da `__try/__except`: un crash nel disegno non deve far cadere il
gioco. L'access violation viene loggata (fino a 3 volte) e si prosegue chiamando l'originale.

Perché non `MinHook`? Un hook inline richiede un trampolino e la copia delle istruzioni; la
vtable è già un array di puntatori, quindi la patch è di poche righe e ha meno parti mobili.
Lo svantaggio è che funziona solo per le chiamate virtuali (che è esattamente come i giochi
chiamano `Present`), mentre un hook inline intercetterebbe anche le chiamate dirette.

### `Present1` e `ResizeBuffers`

`Present1` è patchato perché molti motori (UE4 in primis) lo usano con descrittori di
presentazione. `ResizeBuffers` **non** è agganciato: il renderer non tiene riferimenti al
backbuffer tra un frame e l'altro (crea e rilascia la RTV ogni volta), quindi il gioco può
ridimensionare la swapchain senza ricevere `DXGI_ERROR_INVALID_CALL` per riferimenti
pendenti.

## 5. Renderer D3D11

Il renderer non crea un device proprio: usa **il device del gioco**, così può scrivere nel
suo backbuffer senza condivisione di texture tra device.

### Ottenere device e contesto

Dal backbuffer:

```cpp
ID3D11Texture2D* backbuffer;
swap->GetBuffer(0, IID_PPV_ARGS(&backbuffer));

IDXGISurface* surface;
backbuffer->QueryInterface(IID_PPV_ARGS(&surface));

ID3D11Device* device;
surface->GetDevice(IID_PPV_ARGS(&device));   // QI a ID3D11Device
device->GetImmediateContext(&context);
```

Se `GetDevice(IID_ID3D11Device)` fallisce, il gioco usa un'altra API (tipicamente D3D12): il
renderer si disattiva e logga il motivo. Non tenta di aprire il backbuffer D3D12 con D3D11,
perché non è possibile: le risorse sono legate al device che le ha create.

### Pipeline

- Vertex shader con `SV_VertexID`: quattro vertici di un triangolo strip, nessun vertex
  buffer. Le coordinate sono in pixel; il constant buffer contiene centro, dimensione,
  dimensioni viewport e padding.
- Pixel shader: campiona la texture del mirino.
- Sampler point (la texture è già 1:1), clamp.
- Blend premultiplied: `SrcBlend = ONE`, `DestBlend = INV_SRC_ALPHA`, `SrcBlendAlpha = ONE`,
  `DestBlendAlpha = INV_SRC_ALPHA`.
- Rasterizer: cull none, scissor off, depth clip on.
- Nessun depth buffer: si imposta `OMSetRenderTargets(1, &rtv, nullptr)`.

Gli shader sono compilati a runtime con `D3DCompile`, caricando `d3dcompiler_47.dll` da
`System32` con il percorso assoluto. La DLL del compilatore **non viene scaricata**: gli
`ID3DBlob` hanno la vtable dentro quella DLL e un `FreeLibrary` troppo presto provoca un
access violation (bug trovato e corretto durante lo sviluppo, vedi i test).

### Salvataggio dello stato

Disegnare sul contesto immediato del gioco significa condividere il suo stato. Prima del
disegno si salvano e dopo si ripristinano:

- viewport (fino a 16);
- render target e depth stencil;
- blend state, blend factor, sample mask;
- rasterizer state;
- input layout, primitive topology, vertex buffer, index buffer;
- vertex shader, pixel shader;
- shader resource e sampler dello slot 0.

Senza questo salvataggio il gioco potrebbe disegnare il frame successivo con la pipeline
sbagliata. Il test end-to-end verifica che l'angolo dello schermo resti del colore di clear
originale mentre il centro diventa ciano.

### Cache della texture

La texture del mirino (BGRA premultiplied, `DXGI_FORMAT_B8G8R8A8_UNORM`) viene ricreata solo
quando cambia la `revision` della memoria condivisa o l'altezza del backbuffer. Ogni frame
costerebbe una decodifica WIC e una upload: inutile. La revisione viene incrementata dall'app
a ogni modifica di configurazione.

### Limiti D3D12/Vulkan

Per D3D12 servirebbe una pipeline D3D12 sul device del gioco, con la sua command queue e
sincronizzazione; per Vulkan servirebbe un layer/overlay hook dedicato. Sono estensioni
possibili, ma non banali e non necessarie per la maggior parte dei giochi competitivi
(D3D11). L'overlay esterno copre questi casi quando il gioco è in finestra, borderless o FSO.

## 6. Comunicazione app ↔ DLL

L'app crea una memoria condivisa con nome:

```text
Local\ReCrosshair_Shared_v1
```

Contiene un `SharedState`:

```cpp
struct SharedState {
    volatile LONG revision;   // seqlock: dispari = scrittura in corso
    volatile LONG visible;
    CrosshairConfig config;   // POD, nessun puntatore
};
```

La scrittura usa un seqlock: `revision` viene incrementata prima e dopo la copia della
config, con `MemoryBarrier()`. Il lettore (la DLL, a ogni Present) legge `revision`, copia la
config, rilegge `revision`: se è cambiata o è dispari, riprova. Nessun lock, nessuna attesa
nel thread di rendering del gioco.

La DLL apre la mappatura in sola lettura (`FILE_MAP_READ`), quindi non può corrompere lo
stato dell'app. `visible` è `true` solo quando l'overlay è attivo **e** la modalità è
"iniettata": in modalità esterna la DLL non disegna, per evitare due mirini sovrapposti.

La configurazione contiene anche il percorso dell'immagine: la DLL la carica con WIC al
cambio di revisione. COM viene inizializzato MTA sul thread di rendering la prima volta che
serve (WIC non richiede un apartment particolare, ma `CoCreateInstance` sì).

## 7. Rasterizzazione del mirino

Il mirino è disegnato su CPU in un `Bitmap` BGRA **premultiplied**, poi caricato come texture
o usato per `UpdateLayeredWindow`.

Modello geometrico:

- `ArmSet` per linee interne ed esterne: `enabled`, `length`, `lengthVertical`, `thickness`,
  `gap`, `opacity`.
- Quattro bracci (alto, destro, basso, sinistro), con stile T che elimina il braccio alto.
- Punto centrale quadrato (CS2 e VALORANT usano un punto quadrato).
- Cerchio: anello con raggio esterno `gap + thickness`, larghezza `max(thickness - 1, 1)`.
- Quadrato: quattro barre attorno a un buco quadrato di lato `2 × gap`.
- Contorno: tutte le forme vengono espanse di `outlineSize` e disegnate **prima** dei
  riempimenti, così il contorno di una barra non copre un'altra barra. Il colore del
  contorno ha la sua alpha (VALORANT ha un'opacità separata).
- Opacità: ogni forma moltiplica la propria alpha per `opacity`; il colore base ha la sua
  alpha.

Antialiasing: si disegna a 3× (supersampling) su un canvas trasparente e si fa il downsample
mediando i valori premultiplied. Il risultato ha bordi morbidi senza bisogno di shader
particolari.

Scala:

```text
fattore = scale × (targetHeight / referenceHeight)     // resolutionMode = scale
fattore = scale                                        // resolutionMode = absolute
```

- CS2 usa `scale` (le misure sono px a `screenHeight`).
- VALORANT usa `absolute` (le misure sono px assoluti).
- La modalità si può cambiare con la casella "Scala con la risoluzione".

Le immagini vengono decodificate con WIC in `GUID_WICPixelFormat32bppPBGRA` (premultiplied
BGRA), ridimensionate con un filtro bilineare e composte con lo stesso modello. Il lato più
lungo parte da 240 px a 1080p, moltiplicato per `scale`.

L'anteprima dell'app viene renderizzata a 2160 px di riferimento, cioè 2× rispetto al 1080p,
per mostrare i dettagli; le etichette lo indicano.

## 8. Decodifica dei codici

### VALORANT

Il parser divide la stringa per `;`, trova la sezione `P` (primaria) e legge le coppie
chiave/valore fino a `A` o `S`. I default del gioco vengono applicati alle chiavi mancanti.
La palette è:

| `c` | Colore | Hex |
| --- | --- | --- |
| 0 | bianco | `#FFFFFF` |
| 1 | verde | `#00FF00` |
| 2 | giallo-verde | `#7FFF00` |
| 3 | verde-giallo | `#DFFF00` |
| 4 | giallo | `#FFFF00` |
| 5 | ciano | `#00FFFF` |
| 6 | rosa | `#FF00FF` |
| 7 | rosso | `#FF0000` |
| 8 | custom | `u;RRGGBBAA` |

`h/t/o` sono contorni (on/off, spessore, opacità), `d/z/a` il punto, `0x`/`1x` le linee
interne/esterne. Le unità sono pixel assoluti: la conversione in ReCrosshair è diretta, con
`referenceHeight = 1080` e modalità assoluta.

### CS2 2026 e legacy

Il container è un numero in base 57 con alfabeto di 57 caratteri. I caratteri sono scritti
dalla cifra meno significativa alla più significativa; per decodificare si accumula il numero
partendo dall'ultimo carattere e si converte in byte big-endian. Il byte 0 è il checksum, il
byte 1 la versione.

**Nuovo formato `cs2-v1` (32 byte, prefisso `CS`)**:

| Byte | Contenuto |
| --- | --- |
| 0 | checksum (`sum(byte 1..31) % 256`) |
| 1 | versione = 1 |
| 2–3 | `screen_height` (uint16 LE) |
| 4 | stile (5 bit), recoil, dot, T |
| 5–8 | colore RGBA |
| 9–12 | colore contorno RGBA |
| 13 | spessore (6 bit) + outline mode (2 bit) |
| 14–15 | gap int16 LE |
| 16 | lunghezza |
| 17 | dynamic spread limit |
| 18–21 | bitfield: split distance, alpha split, ratio, flag mirino |
| 22 | `scope_dot_scale` |

L'importer attuale usa altezza schermo, stile/flag, colori, spessore, gap e lunghezza; gli
altri campi della specifica non influenzano ancora il disegno.

**Legacy `legacy-v4` (18 byte)**: stile/flag nel byte 2, RGBA nei byte 3–6, gap byte 7,
lunghezza byte 8, spread byte 9, bitfield 10–13 (split, alpha, ratio, spessore,
outline mode), `screen_height` nei byte 14–15. La v3 è identica tranne il contorno
(on/off) e l'assenza del "half outline" e dello stile Static Square. La v1 (CS:GO) usa
invece unità a decimi e uno schermo di riferimento alto 480 px per `size`, `thickness` e
`gap`; ReCrosshair le converte a 1080p con il fattore `1080/480`.

Gli stili 0–9 vengono mappati così: cross per 0/2/4/5/7, cerchio per 1/3/9, punto per 6,
quadrato per 8. Gli archi dello stile 9 sono approssimati con un anello.

Tutte le misure vengono normalizzate a 1080p:

```text
valore_1080 = valore_px × 1080 / screenHeight
```

Poi il renderer moltiplica per `targetHeight / 1080`, riproducendo la scalatura di CS2.
Per la v1: `valore_1080 = decimi/10 × 1080/480`.

## 9. Perché l'iniezione è "sicura" ma non invisibile

La DLL:

- non legge né scrive la memoria del gioco;
- non modifica file, non cattura input, non automatizza nulla;
- intercetta solo `Present`/`Present1` e disegna un quad con una texture;
- salva e ripristina lo stato D3D11 che tocca.

Ciò nonostante è una DLL estranea nel processo: un anti-cheat può vederla, bloccarla o
considerarla una manomissione. Vanguard, VAC, EAC e BattlEye hanno politiche diverse. Per
questo la modalità predefinita è quella esterna e la modalità iniettata è esplicita,
separata e documentata. Non usare ReCrosshair per ottenere vantaggi competitivi: un mirino
personalizzato è cosmetico, ma le regole di gioco/torneo possono comunque vietarlo.

ReCrosshair non tenta di nascondere la DLL o l'overlay. Prima di iniettare controlla i
processi anti-cheat noti (Vanguard, EAC, BattlEye, FACEIT, ESEA, PunkBuster, GameGuard,
XignCode, ...) e i nomi dei giochi protetti più comuni; se li trova, rifiuta l'iniezione e
lascia disponibile l'overlay esterno. La lista è best-effort e non garantisce l'assenza di
falsi positivi.

## 10. Debug e test

- Log della DLL: `%TEMP%\ReCrosshairHook.log` (caricamento, hook, errori, eccezioni).
- Test unitari: `build\Release\recrosshair_tests.exe` o `ctest`.
- Test end-to-end: `recrosshair_hook_test.exe` crea una swapchain D3D11, carica la DLL e verifica
  il pixel centrale. È il test che ha trovato il bug del `FreeLibrary` del compilatore.
- Test anti-cheat: `recrosshair_safety_test.exe` verifica il riconoscimento dei giochi
  protetti (CS2, VALORANT, Fortnite, Apex, League of Legends) e dei nomi simili.
- Test esterno: avvio dell'app, chiusura nella tray, menu con toggle Attiva/Disattiva,
  cattura schermo e conteggio dei pixel ciano.

### Exe standalone e release

`cmake/embed_hook.cmake` genera una risorsa `RCDATA` con `ReCrosshairHook.dll`, quindi
`ReCrosshair.exe` è autosufficiente. All'avvio, se la DLL non è accanto all'exe, viene
extratta in `%LOCALAPPDATA%\ReCrosshair\ReCrosshairHook_<hash>.dll` e usata per l'iniezione.
Il nome include un hash FNV-1a del contenuto, così una nuova build non sovrascrive una DLL
ancora caricata da un gioco.

Il workflow `.github/workflows/release.yml` compila su tag `v*` e pubblica solo l'exe nella
release. In CI girano i test unitari e anti-cheat; il test D3D11 dell'hook richiede una GPU
e va eseguito in locale.

Se l'overlay iniettato non compare:

1. controlla che il gioco sia D3D11 (non D3D12/Vulkan);
2. controlla che il processo sia x64;
3. avvia ReCrosshair come amministratore se il gioco è elevato;
4. guarda `%TEMP%\ReCrosshairHook.log`;
5. se l'anti-cheat blocca `CreateRemoteThread`, usa l'overlay esterno.

## 11. Possibili estensioni

- Hook inline con MinHook per intercettare anche `Present` chiamato per via diretta.
- Supporto D3D12 (command queue del gioco) e Vulkan (layer).
- Editor drag-and-drop del mirino con più profili e scorciatoie configurabili.
- Supporto processi a 32 bit compilando una DLL x86 e un launcher x86.
- Firma del codice e un installer per evitare falsi positivi degli antivirus.
- Anteprima WYSIWYG sullo sfondo del gioco invece del pannello scuro.

## Riferimenti

- Layout dei codici CS2: specifica pubblica `csgo-sharecode` (akiver) e `cs2-crosshair`
  (setposgg), inclusa la transizione al formato `cs2-v1` del 30/09/2026.
- Documentazione Microsoft: `UpdateLayeredWindow`, `IDXGISwapChain::Present`,
  `ID3D11DeviceContext`, `IWICImagingFactory`.
- VALORANT: formato dei codici e palette ricostruiti dalla community.
