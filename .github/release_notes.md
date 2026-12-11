# ReCrosshair — pacchetto portabile

Scarica **ReCrosshair-1.1.0-win64.zip**, scompattalo in una cartella e avvia
`ReCrosshair.exe`. Non serve installazione: il pacchetto contiene l'exe, le DLL di Qt e la
DLL dell'hook.

Nella release c'è anche `ReCrosshair.exe` da solo: serve all'aggiornamento automatico delle
versioni già installate (le DLL di Qt restano quelle del pacchetto).

## Novità

- **Aggiornamenti automatici**: nessun pulsante. All'avvio l'app cerca una versione nuova su
  GitHub e, se c'è, chiede se installarla. Con **Sì** scarica l'exe, sostituisce il file e
  riavvia; le impostazioni restano. Funziona anche se l'API di GitHub è limitata: in quel caso
  usa il redirect della pagina Releases.
- **Interfaccia rifatta in Qt**: finestra senza cornice con angoli arrotondati, schede con
  indicatore animato, pannelli separati per sorgente, aspetto ed extra, pulsanti con hover
  animato, slider e switch animati, pallino di stato pulsante, credit in basso a sinistra.
- **Anteprima a dimensione reale**: il mirino si disegna alla risoluzione del monitor scelto,
  quindi a 1:1 è identico all'overlay. I pulsanti 2× e 4× lo ingrandiscono solo per vederlo
  meglio.
- **Overlay esterna più pulita**: l'elenco processi e i pulsanti di iniezione compaiono solo
  con la modalità iniettata.
- **Versione da una sola fonte**: `CMakeLists.txt` genera la versione dell'exe (proprietà del
  file `1.1.0`) e quella mostrata nell'app.
- **CI/CD**: build Release e Debug con avvisi come errori, test, controllo versione/exe,
  CodeQL e release automatica su tag con `SHA256SUMS.txt`.

## Uso

- Interfaccia scura, tray, chiusura in background e toggle del crosshair.
- Overlay esterno consigliato; l'iniezione viene bloccata se viene rilevato un anti-cheat
  noto o un gioco protetto.
- Windows 10/11, 64 bit.
- Impostazioni in `%APPDATA%\ReCrosshair`.

Aggiornamento da una versione precedente: scompatta lo zip in una cartella nuova. Dalla
1.1.0 in poi l'app si aggiorna da sola, con la tua conferma.

**Nota:** l'exe non è firmato; Windows SmartScreen può chiedere conferma. Nessun overlay può
garantire l'assenza di falsi positivi degli anti-cheat: usa ReCrosshair solo dove è
consentito, preferendo l'overlay esterno sui giochi competitivi.
