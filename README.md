# Baba Is You – porting 3DS: cose da fare

Stato attuale: il gioco compila e gira su Azahar. Funzionano livelli, regole, movimento,
undo, restart, vittoria, salvataggi, mappa con cursore, menu principale, slot e crediti.
Gli sprite si vedono con i colori della palette.

Legenda priorità: **P1** = blocca il gioco · **P2** = esperienza completa · **P3** = rifinitura

---

## 1. Bug da verificare (P1)

- [x] **Sblocco della mappa**: dopo le correzioni (`UNITNAME = "path"` e `LEVELFILE` sui
      sentieri, ordine `openlevels()` → `revealpaths()`), verificare con uno slot nuovo che
      vincere il livello 0 apra il sentiero verso il livello 1.
  - ✅ *Verificato in simulazione* (port Python di `openlevels`/`hiddendata`/`unlocklevels`
    su `106level.ld`): vincendo `0level` si aprono i sentieri (11,16) e (11,15) e diventa
    accessibile `1level` (11,14); vincendo anche `1level` si aprono `189level` e `3level`.
  - [x] Manca solo la conferma su Azahar/console.
- [x] **Bandiera che non dà la vittoria al secondo ingresso**: verificare dopo
      `objects_clear_level()`. *Confermato funzionante su Azahar (vittoria e "return to map").*
  - ✅ **Causa trovata** (segnalata anche come "return to map non funziona"): continuando uno
    slot in cui il livello 0 è già vinto, `firstlevel()` imposta la mappa ma lascia vuoto
    l'albero dei livelli (nel gioco originale lo ripristinava l'MMF dal salvataggio). Entrando
    in un livello l'albero aveva profondità 1, quindi alla vittoria `uplevel()` restituiva un
    livello vuoto e `level_load("")` falliva (si restava nel livello), e "return to map" era
    disattivato. Ora `slot_start()` crea la radice con `sublevel(<start>)` e rimette il cursore
    sull'ultimo livello giocato (`Previous` del salvataggio); in `game_turn()` c'è una rete di
    sicurezza che riporta alla mappa iniziale se l'albero è vuoto (log `DIAG win: empty level tree`).
    Limite: continuando, si riparte sempre dalla mappa radice, anche se si era in una sotto-mappa.
  - ✅ Trovato e corretto anche un altro possibile responsabile: `clearunits()` non svuotava il buffer
    di undo (in Lua `undobuffer = {}`; `undo_reset()` esisteva ma non veniva mai chiamata).
    Entrando in un livello, l'undo poteva riapplicare righe del livello o della mappa
    precedenti, ricreando o spostando oggetti.
  - ✅ Aggiunti i log di diagnostica (prima mancavano nel codice), tutti con prefisso `DIAG`.
  - [ ] Ricompilare e testare (entrare, uscire, rientrare e vincere; provare anche con undo
    a inizio livello). Se persiste, controllare `log.txt`:
    - compare `DIAG MF_win` ma non `DIAG level_load 106level` → problema nel ritorno alla mappa;
    - compare `DIAG win blocked: ... float X vs Y` → YOU e bandiera hanno `FLOAT` diversi;
    - non compare nessuno dei due → la regola WIN non viene trovata (`findfeature`/`findtype` in `block()`).
- [ ] Togliere i log di diagnostica (cercare `DIAG` in `blocks.c`, `level3ds.c`,
      `objects3ds.c`) quando tutto funziona.
- [ ] Verificare l'ordine delle operazioni di fine turno in `MF_update()` (ricostruito,
      non presente negli script originali). Testare livelli con FALL, MORE, MAKE, TELE, conversioni.
  - ✅ La fine di `movecommand()` corrisponde al Lua: `doupdate` → `code` → `conversion` →
    `doupdate` → `code` → `moveblock` (SHIFT, TELE, FOLLOW).
  - ✅ Corretto: dopo `fallblock` mancava un controllo, quindi un oggetto caduto su una
    bandiera/lava/teschio veniva risolto solo all'input successivo. Ora l'ordine è
    `block(false)` → `fallblock` → **`block(true)`** → `levelblock` → `code` → `findplayer` →
    `newundo`. `block(true)` è il passaggio ridotto già presente nel codice (solo distruzione e
    WIN, senza MORE/MAKE/DONE/HIDE) che non veniva mai chiamato.
  - [ ] Test su Azahar. Livelli più semplici per ogni meccanica (trovati analizzando i `.l`):

    | Meccanica | Livelli |
    |---|---|
    | FALL | `293level` "huh?", `291level` "avalanche", `80level` "please hold my key" |
    | MORE | `110level` "lava flood", `60level` "lonely sight", `14level` "the very locked hallway" |
    | MAKE | `94level` "thicket", `300level` "cannon", `86level` "lift" |
    | TELE | `297level` "mutual feelings", `175level` "broken", `194level` "haunt" |

    Casi da provare: oggetto FALL che atterra su WIN (vittoria nello stesso turno), su
    DEFEAT/SINK/HOT (distrutto subito); supporto distrutto sotto un oggetto FALL; MORE che si
    espande ogni turno; MAKE che crea oggetti una volta per turno.
  - [ ] Questi livelli sono avanzati: serve un modo per caricarli direttamente
    (es. selettore di livello di debug), altrimenti vanno raggiunti giocando.
- [ ] Verificare undo dopo conversioni (`X IS Y`) e dopo `MAKE`.
  - ✅ Registrazione corretta: la conversione salva `U_REMOVE` (vecchia unità, col suo ID) e
    `U_CREATE` (nuova unità); `MAKE`/`MORE` passano da `create()` che salva `U_CREATE`.
    L'undo riapplica le righe al contrario, quindi ricrea la vecchia unità e cancella la nuova.
  - ✅ Corretto: le unità ricreate dall'undo passavano da `addunit()` → `statusblock(…, false)`,
    che ricalcolava `FLOAT` e direzione dalle regole correnti (es. con `BABA IS RIGHT` Baba
    tornava girato a destra invece che nella direzione salvata) e registrava nuove righe di
    undo mentre se ne stava riapplicando una. Ora l'undo usa `addunit_ex(id, true)`, come
    `addunit(id, undoing)` del Lua.
  - [ ] Test su Azahar: formare `BABA IS KEKE` (o simili) e fare undo; con `X IS RIGHT/UP/…`
    attivo, convertire e fare undo e controllare la direzione; nei livelli MAKE della tabella
    sopra fare undo dopo la creazione (l'oggetto creato deve sparire, nessun duplicato).
- [x] **Conversioni bloccate dopo `X IS X`** (segnalato su Azahar, il lago, livello 9
      "changeless" = `236level`): rotto `X IS X` e formato `X IS Y`, l'oggetto non cambiava più.
  - La protezione `X IS X` (`postrules()`) era corretta: le regole vengono ricostruite da zero a
    ogni `code()`. La causa è il flag `CONVERTED`: `convert()` salta le unità che lo hanno, e le
    unità create da una conversione nascono con il flag acceso (per non riconvertirsi nello
    stesso passaggio). Gli script non lo spengono mai: lo faceva l'engine MMF. Un oggetto nato da
    una conversione (o riportato indietro da un undo) restava quindi immutabile per sempre.
  - `game_turn()` ora spegne `CONVERTED` su tutte le unità all'inizio di ogni turno.
  - [ ] Test su Azahar: "changeless" (rompere `X IS X`, formare `X IS Y` → l'oggetto cambia),
    convertire due volte di seguito lo stesso oggetto (`A IS B`, poi `B IS C`), undo e riconversione.

## 2. Mappa e progressione (P1/P2)

- [ ] **Animazione di sblocco** al ritorno sulla mappa: collegare `unlockeffect()`,
      `mapunlock()` e `gateunlock()` (`map.c`) al ciclo principale, impostando
      `UNLOCK`/`UNLOCKTIMER` e bloccando l'input con `IGNORE` durante l'animazione.
  - ✅ `unlockeffect()` e `gateunlock()` collegati con `map_anim_update()` (`level3ds.c`),
    chiamata a ogni fotogramma dal ciclo principale:
    - alla prima vittoria `game_turn()` salva il livello in `host_newclear`;
    - `level_load()` della mappa esclude quel livello da `openlevels()`, salva soltanto i
      dintorni (`unlocklevels(…, false, false)` + `hiddendata(…, false)`) e avvia `UNLOCK = 2`
      con `IGNORE = 1`; i sentieri compaiono un passo alla volta (`revealpaths()` a ogni fotogramma);
    - finita l'animazione, `getgates()` → `UNLOCK = 7` apre i cancelli il cui requisito è soddisfatto;
    - con `IGNORE = 1` sono bloccati movimento, A, undo e restart (la pausa resta disponibile);
      cambiare livello azzera sempre lo stato dell'animazione.
  - ✅ Simulato su `106level`: vincendo `0level` lo stato finale è identico a prima
    (sentieri (11,16) e (11,15), `1level` accessibile), ma rivelato in 3 passi.
  - [ ] `mapunlock()` (stati 4–6, mappa completata → sblocchi su altre mappe) resta scollegata:
    richiede `MAPCLEAR` (punto successivo) e `MF_loop("transition")` (stub).
  - [ ] Per ora si vedono solo le caselle che compaiono: premio (`Prize`), `Victorytext`,
    particelle, suoni e scossa (`SHAKE`) non vengono disegnati (sezioni 3 e 4).
  - [ ] Test su Azahar: slot nuovo, vincere il livello 0 → sulla mappa l'input resta bloccato
    ~1 s, poi i sentieri compaiono in sequenza e il livello 1 si apre.
- [ ] **Contatore delle mappe completate** (`<mondo>_clears` → `total`): incrementarlo quando
      una mappa raggiunge il suo `unlockcount`. Alcuni cancelli lo richiedono.
  - ✅ `check_mapclear()` (`level3ds.c`), chiamata da `level_load()` per ogni mappa: se i livelli
    completati sono ≥ `unlockcount` e la mappa non era già completata, salva la mappa con stato 3,
    incrementa `<mondo>_clears` e imposta `MAPCLEAR` (log `DIAG map clear`). Corregge anche i
    salvataggi che avevano già raggiunto la soglia.
  - ✅ Prima lo stato 3 delle mappe non veniva mai salvato: **la progressione oltre le aree della
    mappa principale era bloccata**. Simulato su `106level`: completare "the lake" (`177level`)
    apre 7 sentieri, "solitary island" e i livelli 5 e 6; i cancelli di `106level` richiedono
    3, 5 e 7 mappe completate.
  - ✅ L'icona della mappa completata viene animata sulla mappa genitore al successivo
    caricamento (`host_mapclear`, stessa animazione dei livelli). È un'approssimazione: nel gioco
    originale `mapunlock()` portava subito sulla mappa genitore e poi indietro, con
    `MF_loop("transition")` (stub). Anche la scritta "clear" (`Victorytext`) non viene disegnata.
  - [ ] Test su Azahar: completare 8 livelli di "the lake", tornare alla mappa del lago
    (log `DIAG map clear 177level`), poi alla mappa principale: i sentieri intorno all'icona
    del lago devono comparire in sequenza.
- [ ] **Bonus** (`MF_bonus` → `host_bonus`): salvare `<mondo>_bonus` → `total`.
  - ✅ `game_turn()` ora legge `host_bonus` (prima non lo leggeva nessuno): salva
    `<mondo>_bonus` → `<livello> = 1` e incrementa `total` una sola volta per livello, subito
    alla raccolta (undo o restart non lo tolgono; raccoglierlo di nuovo non conta doppio).
    Log `DIAG bonus`.
  - ✅ Dati: BONUS compare in 3 livelli, "a prize well earned" (`294level`), "orb" (`306level`)
    e "?" (`78level`), che hanno anche WIN; l'unico cancello di tipo 3 (`304level`) ne richiede 3.
  - [ ] Da confermare: la chiave per livello dentro `<mondo>_bonus` è una scelta del port
    (l'MMF originale non è disponibile); conta solo che `total` sia corretto.
  - [ ] Test su Azahar: raccogliere il bonus, fare undo e raccoglierlo di nuovo → il totale nel
    menu di pausa sale di 1 sola unità.
- [ ] **Conversione dei livelli** (`LEVEL IS X`): `MF_levelconversion()` è uno stub;
      collegare `handleconvertedlevels()`.
  - ✅ Prima `LEVEL IS X` non veniva nemmeno rilevato: `convert()` raccoglie le conversioni del
    livello solo con `conversion(true)`, ma l'unica chiamata è `conversion(false)` in
    `movecommand()` (il chiamante originale di `conversion(true)` non è negli script). Aggiunta
    `levelconversion_check()` (`convert.c`), chiamata da `MF_update()` dopo `code()`: raccoglie
    solo le regole `LEVEL IS <oggetto>` / `LEVEL IS TEXT` (non ripete le conversioni delle unità,
    che con `X IS ALL` creerebbero doppioni) e chiama `dolevelconversions()`. Non agisce sulle mappe.
  - ✅ `MF_levelconversion()` ora segnala a `game_turn()` di tornare alla mappa genitore
    (`dolevelconversions()` ha già salvato la conversione e chiamato `uplevel()`); ha priorità su
    una vittoria nello stesso turno. Log `DIAG levelconversion`.
  - ✅ `level_load()` riapplica a ogni caricamento della mappa le conversioni salvate in
    `<mondo>_<mappa>_convert` con `handleconvertedlevels()` (log `DIAG apply conversion`); il
    cursore riparte anche sull'oggetto in cui è stata convertita l'icona.
  - ✅ Il bonus ora usa il livello in cui si gioca, salvato a inizio turno (una conversione
    cambia `CURRLEVEL` durante il turno).
  - [ ] Manca la transizione animata (`MF_loop("transition")`, stub): il ritorno alla mappa è immediato.
  - [ ] Test su Azahar. Livelli che contengono la parola LEVEL (non tutti la usano per una
    conversione): `303level` "just no", `265level` "living lands", `277level` "the box",
    `245level` "fragile existence", `296level` "x is y 2", `261level` "cleaning service".
    Formare `LEVEL IS <oggetto>` → si torna alla mappa e l'icona del livello è diventata
    l'oggetto; uscire e rientrare nella mappa → la conversione resta.
- [ ] **Icone dei livelli**: sostituire i quadrati con gli sprite indicati in `[icons]` del
      `.ld`, e gli stili di `VISUALSTYLE` (numeri, lettere, puntini, icona).
  - ✅ `draw_level_icon()` (`render3ds.c`): sfondo con lo sprite `default_1..3` (ondeggia con
    il wobble) nel colore del livello (`COLOUR`, `CLEARCOLOUR` se completato, grigio se bloccato);
    sopra, in scuro: stile 0 numero, 1 lettera (0 → a), 2 puntini; stile -1 disegna da solo lo
    sprite `[icons] <n>file` della mappa (`icon_lake_1`, …). Nuovo `sprite_named()`
    (`sprites3ds.c`) per gli sprite `<nome>.spr` senza fotogramma.
  - [ ] Interpretazione da verificare col gioco originale: stile 2 usa `number` 0–9 come 1–10
    puntini; `number = 10` (18 casi, solo livelli speciali come `304level`, `203level`, "?")
    è disegnato come un puntino solo. Numeri, lettere e puntini ora sono le **immagini originali**
    (oggetto `Editor_levelnum`, vedi sotto "Testi lunghi" nella sezione 6).
- [x] **Sprite del cursore** della mappa (ora è un contorno rosa).
  - Lo sprite originale del selettore è un asset MMF, non presente in `Data/`: ora sono quattro
    angoli nel colore del cursore che pulsano col wobble (`draw_cursor()`), al posto del contorno.
- [x] **Nome del livello sotto il cursore**, mostrato sullo schermo inferiore.
  - `map_cursor_info()` (`level3ds.c`): identificativo (numero, lettera, "extra N", oppure il
    `mapid` del `.ld` come "?" e "???") e nome, sopra l'elenco delle regole. Letto dal `.ld` solo
    quando il cursore passa su un altro livello. Funziona anche sulle icone convertite (`LEVEL IS X`).
- [ ] Livelli speciali: `305level` (galleria, `MF_setart`), livelli "best" e "?".
  - ✅ Galleria: `MF_setart()` non è più uno stub; la didascalia dell'immagine scelta con
    `IMAGE IS ONE`, … compare sullo schermo inferiore. Le immagini non fanno parte dei dati
    copiati in `romfs/` (non c'è una cartella con le illustrazioni), quindi si vede solo il testo.
  - ✅ "?" e "???": nessuna logica speciale, l'identificativo viene dal `mapid` del `.ld`
    (gestito da `getlevelid()` e dal nome sotto il cursore).
  - [ ] "best": l'unico trattamento è l'effetto di particelle di BEST (`doeffect`), che rientra
    nelle particelle della sezione 4.
- [ ] Test su Azahar (sezione 2): icone con sfondo che ondeggia, numeri/lettere/puntini leggibili
  alla scala della mappa (~12 px), icone delle aree sulla mappa principale, cursore, nome sotto
  il cursore, didascalie nella galleria.

## 3. Audio (P2)

Tutto il codice è in `source/audio3ds.c` (gli stub audio sono stati tolti da `stubs3ds.c`).
✅ **Verificato su Azahar**: musica ed effetti si sentono (con il `dspfirm.cdc` segnaposto, vedi
sotto). Restano da provare i singoli casi (ultima voce) e la console vera.

**Per attivare l'audio:**
1. `dkp-pacman -S 3ds-libvorbisidec` (Tremor, per la musica). Il Makefile lo rileva da solo
   (`-DHAVE_VORBIS`); senza, il gioco compila e suona solo gli effetti.
2. Effetti: `python tools/extract_sounds.py <cartella del gioco>/Assets.dat --named-only`
   (usa i nomi di `tools/sound_names.txt`; non serve ffmpeg).
   Musica: funziona già copiando `Data/Music` in `romfs/Data/Music`; opzionale ma consigliato
   per Old 3DS ridurla con ffmpeg: `python tools/convert_audio.py romfs/Data`.
3. Serve `sdmc:/3ds/dspfirm.cdc`. Anche **Azahar lo richiede**: `ndspInit()` di libctru legge
   comunque il file, anche se l'emulatore simula l'audio in HLE. Senza, il menu principale
   mostra in basso "no sound: sdmc:/3ds/dspfirm.cdc is missing".
   - **Ora (solo Azahar)**: in `%APPDATA%\Azahar\sdmc\3ds\dspfirm.cdc` c'è un **segnaposto finto**
     (1 KB, un testo che lo dichiara finto + `DSP1` a 0x100, nessun codice Nintendo). L'HLE di
     Azahar non esegue il firmware, quindi dovrebbe bastare. **Sulla console vera non funziona**:
     non copiarlo mai sulla SD del 3DS.
   - **Da fare su console vera** (quando si ha un 3DS con homebrew, es. Homebrew Launcher o
     custom firmware):
     1. scaricare `DSP1.3dsx` (o la versione `.cia`) dalla pagina releases del progetto DSP1
        (zoogie/DSP1 su GitHub) e copiarlo in `sdmc:/3ds/`;
     2. avviarlo dall'Homebrew Launcher: in pochi secondi crea `sdmc:/3ds/dspfirm.cdc`
        (il firmware DSP della propria console) ed esce;
     3. lasciare il file lì: il gioco lo trova da solo, non serve ricompilare;
     4. (facoltativo) copiare lo stesso file in `%APPDATA%\Azahar\sdmc\3ds\dspfirm.cdc`,
        sostituendo il segnaposto.
     Non usare copie del firmware scaricate da Internet: va estratto dalla propria console.

**Diagnosi con `log.txt`** (`sdmc:/3ds/babaisyou/log.txt`; su Azahar
`%APPDATA%\Azahar\sdmc\3ds\babaisyou\log.txt`). Prima il log restava vuoto se il gioco veniva
chiuso senza uscire dal menu (le righe restavano nel buffer); ora viene scritto a ogni fotogramma.
All'avvio deve comparire:
- `audio: ndsp ok, music enabled (Tremor)` → tutto pronto; poi `DIAG audio: music menu, …`;
- `audio: ndspInit failed …` → manca `dspfirm.cdc` (o Azahar ha rifiutato il segnaposto);
- `audio: ndsp ok, but built without Tremor …` → installare `3ds-libvorbisidec` e ricompilare
  (il Makefile disattiva la musica in silenzio se la libreria non c'è);
- `DIAG audio: music … not found` → file mancante in `romfs/Data/Music`;
- nessuna riga `audio:` → l'eseguibile non è stato ricompilato con le modifiche audio.

- [x] Inizializzare `ndsp` (richiede il dump del firmware DSP sulla console: `sdmc:/3ds/dspfirm.cdc`).
  - `audio_init()`: se `ndspInit()` fallisce il gioco prosegue senza audio (riga nel log).
- [x] Formato: convertire i file di `Data/Music` e `Data/Sounds` con uno script Python
      (PCM 16 bit per gli effetti, OGG con `3ds-libvorbisidec` per la musica),
      oppure tutto in PCM se lo spazio lo consente.
  - `tools/convert_audio.py` (usa ffmpeg): effetti → `romfs/Data/Sounds/<nome>.pcm` (intestazione
    `SND1` + PCM16 mono 22050 Hz); musica → `romfs/Data/Music/<nome>.ogg` (Vorbis mono 32 kHz,
    qualità 2). Opzioni `--stereo-music`, `--music-rate`, `--music-quality`. Stampa le dimensioni
    totali. Tutta la musica in PCM occuperebbe centinaia di MB, quindi la musica resta OGG.
  - [ ] Eseguire lo script (serve ffmpeg, non installato: `winget install ffmpeg`). Se gli originali sono già in `romfs/Data/Music` e
    `romfs/Data/Sounds`, passare `romfs/Data`: la musica viene sostituita sul posto, gli effetti
    diventano `.pcm` accanto agli `.ogg` (poi gli `.ogg` di `Sounds` si possono cancellare).
- [x] Effetti: suonare `TURNSOUND` e `REMOVALSOUND` di `generaldata2` a fine turno,
      e i suoni diretti (`MF_playsound`, `_freq`, `_full`).
  - 15 canali `ndsp` a rotazione; suoni caricati alla prima richiesta e tenuti in cache.
    `MF_playsound_freq(nome, f)` suona a `f / frequenza originale` della velocità: lo script
    salva la frequenza originale nell'intestazione del `.pcm` (se manca: 48 kHz, quella dei file
    del gioco); `MF_stopsound` ferma i canali con quel suono (es. `roll`).
  - ✅ **Gli effetti sono dentro `Assets.dat`** (il gioco non ha `Data/Sounds`): 153 flussi Ogg
    Vorbis stereo 48 kHz (16,5 MB, 335 s in tutto), ciascuno preceduto da `u32 tipo = 2, u32
    dimensione`, elencati da una tabella di offset u32. `tools/extract_sounds.py` (solo Python, niente
    ffmpeg) trova la tabella da solo e li scrive in `romfs/Data/Sounds/<nome>.ogg`. Verificato:
    153 file completi e validi.
  - ✅ Il gioco suona gli effetti direttamente dagli `.ogg`: `sound_load_ogg()` li decodifica con
    Tremor al primo uso, in mono alla frequenza originale; cache di 8 MB con eliminazione dei meno
    usati che non stanno suonando (decodificati tutti sarebbero ~32 MB). Il primo uso di un effetto
    lungo (fino a 14 s) può causare un breve scatto.
  - ✅ **Nomi ricavati disassemblando l'eseguibile** (Windows, Chowdren, PE 32 bit). Catena:
    tabella di registrazione dei binding Lua (`0x577868`: `MF_playsound` → `0x4e6110`) → evento
    compilato `0x4e16b0` (legge il nome, chiama `0x499b00` "play by name") → `get_sound_id`
    `0x492460`: **hash perfetto gperf** (`0x4923c0`: `len + asso[s[13]] + asso[s[8]] + asso[s[4]] +
    asso[s[3]] + asso[ultimo] + asso[s[0]]`, posizioni oltre la lunghezza saltate, tabella `asso` a
    `0x6e8a40`) e switch hash → id. Le stringhe non esistono nel file perché gperf qui non le
    confronta. 152 id validi (1–152) = indice del flusso in `Assets.dat` (confermato dalle durate:
    `rule` 0,5 s, `roll` 3 s, `ending_rumble_quiet` 11,7 s; con `id-1` non tornano).
  - ✅ `tools/sound_names.txt`: **86 nomi** (`<id> <nome>`), usati di default da `extract_sounds.py`.
    Senza il confronto finale anche un nome inesistente può cadere su un id valido (~28%), quindi
    sono tenuti solo i nomi che il gioco chiede e con uno schema coerente (famiglie su id
    consecutivi e durate uguali, nessuna collisione): `pop1-5`, `plop1-4`, `move1-6`, `move_hi1-6`,
    `tele1-4`, `lock1-4`, `burn1-6`, `done1-4`, `whoosh_quiet1-5`, `intro_flower_1-7`,
    `pop/tele/lock/burn1-N_short`, più `rule`, `roll`, `gate`, `clear`, `bonus`, `winnery_fast`,
    `themetune`, `dididi`, `doneall_c`, `whoooooosh(_loud)`, suoni di intro e finale.
  - Scartati come falsi positivi: `move_hi*_short` (tutti sullo stesso id, un suono di 12 s),
    `plop*_short`, `intro_flower_*_short`; `whoosh_alt1-5` e `move1-6_short` cadono sugli stessi
    id e il primo di entrambe le famiglie non esiste: in questa versione dell'eseguibile c'è
    `whoosh_quiet`, non `whoosh_alt`. `turn` non esiste. Questi nomi, se richiesti dal codice del
    port, vengono solo registrati nel log.
  - ✅ Estratti in `romfs/Data/Sounds` con `--named-only` (86 file, 8,6 MB, ignorati da git).
    `Assets.dat` e l'eseguibile non servono più nel progetto.
  - Un suono mancante viene registrato una volta sola nel log (`DIAG audio: sound … not found`).
  - **Precaricamento in background** (`audio_preload()`): un thread a priorità più bassa del
    principale decodifica gli effetti che una sequenza sta per usare, sfruttando il tempo in cui
    il thread principale aspetta il fotogramma; i risultati entrano nella cache in
    `audio_update()`. Se un suono serve prima che sia pronto: tolto dalla coda e decodificato
    subito, oppure atteso se è già in decodifica. Usato da intro, finale e ALL IS DONE (dopo la
    prova: l'intro scattava a ogni suono nuovo). Da verificare che `linearAlloc` sia sicuro tra
    thread (libctru lo protegge con un lock).
- [x] Musica del livello/mappa (chiave da individuare nel `.ld` / `world_data.txt`),
      `MF_playmusic`, `MF_musicstate` (musica attenuata quando non c'è nessun YOU).
  - Chiave `music=` del `.ld` (burn, forest, stars, float, cave, garden, factory, ruin,
    mountain, noise). 94 livelli non ce l'hanno: la mappa iniziale suona `map`, gli altri `baba`;
    il menu principale `menu`. ✅ Confermato: `Data/Music` contiene esattamente questi 14 brani
    (più `ending` per il finale).
  - Gli originali sono OGG stereo 48 kHz a ~500 kbps (85 MB in tutto). Funzionano anche così,
    ma su Old 3DS la decodifica è pesante: conviene convertirli (mono 32 kHz q2, circa 10 MB).
    Lo script converte anche sul posto: `python tools/convert_audio.py romfs/Data`
    (eseguirlo **una volta sola**, altrimenti ricomprime file già compressi).
  - Streaming in un thread (Tremor, 3 buffer da 4096 campioni, riavvolge a fine brano); lo stesso
    brano non riparte cambiando livello. `MF_musicstate(1)` abbassa la musica al 35%,
    `MF_channelvolume(1, v)` regola il canale musica (usato dal finale).
- [x] Applicare i volumi delle impostazioni (`music`, `sound`).
  - Letti a ogni fotogramma da `audio_update()`, quindi gli slider hanno effetto subito.
- [x] Rimettere `Data/Music` e `Data/Sounds` nella romfs.
  - Sono in `romfs/Data/` (musica originale, effetti estratti) e in `.gitignore` (dati del gioco).
    Con la musica non convertita il `.3dsx` pesa circa 99 MB.
- [ ] Test (audio di base ✅): suoni di movimento/distruzione, musica che cambia tra mappa e aree, musica più bassa
  senza YOU, slider del volume, prestazioni su Old 3DS (decodifica nel thread).

## 4. Grafica mancante (P2)

- [x] **Font originale**: usare le lettere-sprite del gioco al posto del font di sistema
      (rimuovere poi `ui_glyph()`). Verificare in `Data/Sprites` come si chiamano le lettere.
  - Il font non è in `Data/Sprites` (lì ci sono solo le parole-lettera `text_a`…, senza j k p q y
    z né cifre): è l'oggetto MMF `Letter`, dentro **`Assets.dat`**. Formato trovato: tabella di
    1864 offset u32 a `3728` (subito prima di quella dei suoni), ogni immagine = `i16 w, h,
    hotspot x/y, action x/y`, `u32`, `u32 dimensione compressa` + blocco **LZ4** → RGBA8.
  - `python tools/extract_images.py <cartella del gioco>/Assets.dat` → `romfs/Data/Font/<hex>.spr`
    (61 glifi, `41.spr` = `A`; stesso formato `.spr` degli sprite; cartella in `.gitignore`).
    I glifi non sono contigui nel file: gli indici sono stati riconosciuti a vista e sono nella
    tabella `GLYPHS` dello script.
  - Glifi 8×24 (visibili 7×13, hotspot al centro), solo maiuscole (le minuscole usano gli stessi),
    cifre, `. , : ? ! ' - _ & ( ) / + < >`, `Ä Ö Ë Æ Š`. `sprite_glyph()` in `sprites3ds.c`
    li carica una volta sola (fuori dalla cache dei livelli).
  - Le icone delle etichette degli slot sono glifi dello stesso font (14×24, colorati):
    `£` orologio (tempo), `@` fiore rosa (premi), `¤` albero giallo (mappe completate),
    `{` bandiera (gioco finito), `}` Baba (tutto completato). [ ] Le ultime tre sono dedotte:
    confrontare con lo slot di un salvataggio completo nel gioco PC.
  - `render3ds.c`: `font_text()` / `font_char()` (avanzamento 10 px come `writetext()`, scala
    intera); usati per gli oggetti `Letter` dei menu e per il pannello in basso durante il gioco
    (nome del livello, regole, didascalia della galleria, pulsanti touch). `ui_glyph()` rimossa.
    Un carattere senza glifo (`"`, `#`, `%`…) usa ancora il font di sistema.
  - Numeri/lettere sulle icone della mappa: ora immagini originali (sezione 6). Resta col font di
    sistema solo l'avviso audio.
  - [ ] Test su Azahar: menu principale, slot con le icone, pausa, nome del livello sulla mappa.
- [x] **Icone dei pulsanti nei tutorial** (`createcontrolicon`, oggetti `ControlIcon`):
      ora non vengono disegnate. Il font di sistema 3DS ha i glifi dei tasti
      (U+E000 = A, U+E001 = B, U+E002 = X, U+E003 = Y, U+E004 = L, U+E005 = R).
  - `draw_control_icon()` in `render3ds.c`, disegnate con le primitive di citro2d (non con i glifi
    del font di sistema, per avere dimensioni prevedibili). L'icona dipende dall'**azione**
    (`BUTTONNAME`), non dai valori `gamepad` delle impostazioni: sul 3DS i tasti sono fissi
    (`BTN_*` in `platform3ds.h`). idle/confirm → A, undo → B (undo2 → L), restart → Y,
    pause → START (pillola), movimento → croce direzionale (con una tacca scura sul braccio se
    l'azione è una direzione singola).
  - In gioco: special `controls,<azione>` del `.ld`, creata da `handlespecial()` al centro della
    casella; dato che il 3DS conta come gamepad, right/left/up non vengono create e down diventa
    `move` (una croce sola), come nel gioco originale con il controller. Dimensione 1,2 caselle,
    almeno 16 px (sotto, la lettera non si legge). Disegnate anche nei menu (righe dei comandi).
  - [ ] Test su Azahar: livelli 0 "baba is you" (croce), 1 "where do i go?" (START e B),
    3 "out of reach" (B), 7 "catch the thief!" e 10 "affection" (A), mappa 106 (croce e A).
  - `UndoTooltip` (icone di undo/restart dopo la morte) resta scollegato: è la voce
    "Tooltip undo/restart" più sotto.
- [x] **Regole bloccate**: disegnare la croce sulle parole delle regole annullate
      (oggetti `Ingame_blocked`).
  - Gli oggetti esistevano già: `code()` li cancella e `ruleblockeffect()` li ricrea su ogni parola
    di una regola con la condizione `never` (es. `BABA IS YOU` annullata da `BABA IS NOT YOU`).
    Mancava solo il disegno: `draw_level()` li disegna sopra le parole, nel colore UI `blocked`
    (2,2: rosso), con il fotogramma di ondeggiamento corrente.
  - La croce è un'immagine MMF: trovata in `Assets.dat` cercando le immagini con i pixel sulle
    diagonali → 593, 603, 606 (24×24, tre fotogrammi). Lo script, rinominato
    **`tools/extract_images.py`**, estrae ora anche le immagini di interfaccia (tabella
    `UI_IMAGES`) in `romfs/Data/UI/<nome>.spr` (in `.gitignore`); `sprite_ui()` le carica una volta
    sola. Senza i file disegna una croce con due linee.
  - [ ] Test su Azahar: in un livello con NOT, formare `X IS NOT Y` mentre esiste `X IS Y`
    → croce rossa sulle tre parole di `X IS Y`; spezzare il NOT → la croce sparisce.
- [x] **Particelle** (`MF_particles`, `MF_particle`, `doparticles`): vittoria, distruzione,
      fumo, TELE, effetti WIN/BEST/HOT/SLEEP (`doeffect`).
  - `source/particles3ds.c`. Gli script chiedono solo le particelle (`MF_particles(nome, x, y,
    quantità, c1, c2, …)`, x/y in caselle); nell'originale erano oggetti MMF `effect_<nome>`.
  - ✅ **Immagini e animazioni originali**, prese da `Assets.dat` e dall'eseguibile: le stringhe
    `effect_*` → costruttore dell'oggetto (`mov [esi+0x5c], <nome>`) → caricamento immagini
    (`call 0x474680` con l'indice, uguale agli indici di `Assets.dat`) → tabella animazioni
    (`[esi+0x70]`: per ogni animazione velocità, ripetizioni, numero di fotogrammi). Tabella
    `EFFECTS` in `tools/extract_images.py` → `romfs/Data/UI/effect_<nome>_<anim>_<n>.spr`
    (87 immagini). 12 effetti: destroy, eat, bling, smoke, hot, glow, win, bonus, unlock, wonder,
    tear, sleep (`effect_poof` esiste ma il Lua non lo usa).
  - L'animazione 0 gira in ciclo, la 1 (MMF 11/12, "scomparsa") chiude la particella; smoke e hot
    hanno invece due varianti alternative. Velocità come in MMF: percentuale di fotogramma per
    tick (25 = un fotogramma ogni 4 tick).
  - **Movimento ricostruito**: era negli eventi MMF, non nei dati. Esplosione verso l'esterno
    (destroy/eat), deriva (glow/bling), salita (smoke/hot/win/unlock/bonus/sleep), caduta (tear),
    fermo (wonder). Durata del ciclo di animazione 0 a caso (20–60 tick, stimata).
  - Massimo 512 particelle (oltre vengono scartate), cancellate al cambio di livello, ferme
    durante la pausa. Senza i file `.spr` viene disegnato un puntino.
  - **Effetti continui**: `effects(timer)` (WIN, BEST, TELE, HOT, BONUS, WONDER, SAD, SLEEP, END)
    non veniva mai chiamata; ora a ogni fotogramma (`particles_effects()`), saltando i fotogrammi
    con `IGNORE` o `INEDITOR` attivi come faceva l'evento MMF (es. durante lo sblocco sulla mappa).
  - `MF_particle()` (una particella, da `doeffect`) restituisce 0: l'id serviva solo all'effetto
    "inwards" del finale per guidare la particella, e il Lua gestisce già lo 0.
  - [ ] Test su Azahar: distruzione (DEFEAT/SINK/lava), vittoria sulla bandiera, sblocco sulla
    mappa, scintille continue sulla bandiera (WIN), TELE, SLEEP/SAD se presenti; fluidità su
    livelli con molte particelle.
- [x] **Oggetti animati** (trovato insieme alle particelle): `animate()` non veniva mai chiamata,
      quindi gli oggetti con tiling 3/4 (es. `bubble`, `bat`) restavano sul primo fotogramma.
  - Dall'eseguibile: non è a tempo. L'evento di fine turno chiama `newundo` e poi `animate`,
    quello di undo chiama `undo`, `doupdate`, `smallclear`, `setunitmap` e poi `animate`. Ora
    `game_turn()` e `game_undo()` la chiamano dopo il turno / l'undo (un fotogramma per mossa).
  - [ ] Test su Azahar: un livello con oggetti animati; i fotogrammi avanzano a ogni mossa,
    anche se il giocatore resta fermo (A = attendi); con SLEEP si fermano.
- [x] **Particelle del livello** (`levelparticles`: neve, bolle, nuvole…).
  - **Effetti sul movimento**: verificato che nell'originale non ce ne sono. Il Lua crea particelle
    solo per distruzione, vittoria, sblocchi, TELE, EAT…; nell'eseguibile tutte le particelle
    passano dalla funzione generica di creazione per nome (`0x57c700`), nessun evento ne crea da
    solo, e `effect_poof` non viene mai richiesto. Lo scorrimento fluido degli oggetti è la voce
    "Animazione di movimento" più sotto.
  - `levelparticles()` esisteva ma non veniva mai chiamata: ora `level_load()` la chiama con la
    chiave `particles=` del `.ld` (139 livelli: soot, pollen, bubbles, dust, smoke, snow, sparks).
  - Immagini dall'eseguibile: oggetto `Level_particle`, una sola animazione (velocità 12, 3
    fotogrammi) con una **direzione MMF per tipo**, quella che `levelparticles()` imposta in
    `direction`: 0 bolle (anello), 1 soot/sparks/dust/snow (puntino), 2 nuvole, 3 fumo (sbuffo
    vuoto), 4 fiore (non usato), 5 polline ("Y"). `tools/extract_images.py` (`LEVEL_PARTICLES`)
    → `romfs/Data/UI/levelparticle_<dir>_<n>.spr`.
  - Movimento (in `particles3ds.c`) ricostruito dai valori che imposta il Lua, perché gli eventi
    MMF non sono stati trovati: `XVEL`/`YVEL` in pixel per tick per caselle da 24 px (scalati
    alla casella del 3DS), scala, `DIR` = fase dell'ondeggiamento delle bolle (0–259) o velocità
    di rotazione del fumo; escono da un lato della stanza e rientrano dall'altro. Disegnate
    dietro gli oggetti, tranne la neve (`INFRONT`) che sta davanti. Ferme durante la pausa.
  - [ ] Test su Azahar: 4 "pillar yard" (bolle), 7 "catch the thief!" (fumo), 17 "unreachable
    shores" (polvere), 100 "love at first sight" (neve), 179 "volcanic cavern" (scintille).
    Da valutare la velocità (stimata) e le prestazioni su Old 3DS.
- [x] **Sfondi** (`[images]` nel `.ld`, `MF_loadbackimage`).
  - Usati solo dalla mappa principale (106: `island` + `island_decor`), da 200level "???"
    (`flower`) e dal finale (`island,island_decor`, poi `island_full` spostato con
    `MF_movebackimage`). Le immagini erano già convertite in `Data/Worlds/baba/Images/<nome>_<1-3>.spr`
    (tre fotogrammi di ondeggiamento), **già colorate** (palette default): disegnate senza tinta.
  - `background_from_level()` (chiamata da `level_load()`) legge `[images]`; `MF_loadbackimage()`
    e `MF_movebackimage()` sono in `render3ds.c` (tolti da `stubs3ds.c`); `sprite_image()` in
    `sprites3ds.c` le carica nella cache del livello (liberate al cambio di livello).
  - Posizione: le immagini sono 792×432 = 33×18 caselle da 24 px, mentre le stanze sono 35×20 →
    coprono l'interno, dalla prima casella dentro il bordo (confermato dal finale, che sposta
    `island_full` di −24 px per coprire anche il bordo). Scala = casella 3DS / 24.
  - Memoria: ogni immagine è una texture 1024×512 RGBA8 (2 MB), quindi la mappa usa fino a
    12 MB (2 immagini × 3 fotogrammi) e la decompressione al ritorno sulla mappa può causare una
    breve pausa su Old 3DS. Se serve: caricare un solo fotogramma o usare un formato a 16 bit.
  - [ ] Test su Azahar: mappa principale (isola sotto i livelli e i sentieri, allineata alla
    griglia), fluidità del ritorno alla mappa.
- [x] **Animazione di movimento**: ora gli oggetti scattano di casella in casella;
      interpolare `x`/`y` verso la posizione (`POSITIONING`).
  - `POSITIONING` è un contatore che il Lua imposta e l'engine MMF faceva avanzare: 0 quando un
    oggetto cambia casella (`update()`, undo), 20 per gli oggetti che non devono scorrere (nuovi,
    bordi), 7 per il cursore della mappa dopo un undo e per gli oggetti DONE. Quindi: scorre
    finché `POSITIONING < 7`, poi è fermo. L'evento MMF che muove gli oggetti non è stato trovato
    nell'eseguibile: la curva è ricostruita (metà della distanza rimasta per tick, a 7 si ferma
    sulla casella, ~0,1 s).
  - `positions_update()` in `objects3ds.c`, a ogni fotogramma durante il gioco, per le unità e il
    cursore della mappa; la posizione disegnata (`px`, `py` in caselle) sta in `HostObj`, così
    `XPOS`/`YPOS` restano quelle logiche. Un oggetto visto per la prima volta (caricamento,
    restart, oggetti ricreati dall'undo) viene messo subito al suo posto. `draw_level()` usa
    `px`/`py` per oggetti, icone dei livelli e cursore.
  - Particelle, croci delle regole bloccate e icone dei tutorial usano ancora la casella logica
    (compaiono già nella posizione finale).
  - [ ] Test su Azahar: movimento, spinte in fila, FALL, TELE (anche il teletrasporto scorre: da
    confrontare con l'originale), undo (scorre all'indietro), cursore della mappa.
- [x] **Oggetti FLOAT**: piccolo spostamento verso l'alto/ondeggiamento.
  - `poscorrect()` imposta la `y` solo degli oggetti con `FLOAT` = 0: per quelli con 1 la
    lasciava all'engine, che li teneva sollevati e ondeggianti. In `draw_level()`: 1/8 di casella
    più in alto e un'oscillazione di ±1/16 di casella, con una fase diversa per oggetto (valori
    ricostruiti). Fermi durante la pausa.
- [x] **Oggetti DONE** (trovato insieme a FLOAT): `FLOAT` = 2, `EFFECTCOUNT` a caso (−10..10) e
      `DEAD`; l'oggetto esce dalle liste ma **non viene distrutto**, e l'undo rimette lo stesso
      oggetto azzerando `angle`, `VAL_A` e `VISUALLEVEL`. Quindi l'engine lo animava con quei
      valori e poi lo nascondeva soltanto. Prima non veniva più disegnato (spariva di colpo).
  - `done_update()` in `objects3ds.c`: `VAL_A` conta i tick; sale di 0,03 caselle per tick, ruota
    (velocità = `EFFECTCOUNT`) e svanisce in 60 tick (`DONE_TICKS`), poi resta invisibile pronto
    per l'undo, che lo fa scorrere di nuovo al suo posto. Movimento ricostruito.
  - [ ] Test su Azahar: un livello con FLOAT (oggetti sollevati che ondeggiano) e uno con DONE
    (`X IS DONE` → l'oggetto sale ruotando e svanisce; undo → torna).
- [x] **Rotazione del livello** (`LEVEL IS UP/LEFT/RIGHT`, `MF_levelrotation`) e
      scorrimento (`LEVEL IS MOVE/FALL`, `MF_scrollroom`).
  - **Scorrimento**: il Lua sposta la stanza di `tilesize` (16) per casella, ma sul 3DS la casella
    è `16 × TILEMULT` px: `MF_scrollroom()` ora applica la scala (prima il livello finiva tra due
    caselle). La vista disegnata segue `Xoffset`/`Yoffset` con un'interpolazione (il livello
    scorre o cade invece di saltare); quando l'offset è impostato direttamente (`layout_level()`,
    `MF_setroomoffset()`, quindi anche l'undo) la vista salta subito (`render_snap_view()`).
  - **Rotazione**: `MF_levelrotation()` (in `render3ds.c`, tolto da `stubs3ds.c`) imposta
    `ROOMROTATION`, che nessuno impostava ma che `poscorrect()` e gli effetti leggono.
    `draw_level()` disegna tutto (sfondo, oggetti, particelle, cursore) con la trasformazione di
    vista di citro2d: rotazione attorno al centro della stanza; a 90°/270° la stanza viene
    rimpicciolita per stare nei 400×240 dello schermo. Verso: il fondo del livello va a destra con
    RIGHT, come calcola `poscorrect()`. Azzerata a ogni caricamento di livello (`startblock()` lo
    fa solo se il nuovo livello ha regole LEVEL).
  - Restano senza animazione: la rotazione è immediata (l'originale probabilmente ruotava in
    modo graduale); il finale usa `MF_scrollroom` con differenze in pixel PC, ora scalate:
    converge comunque, più lentamente.
  - [ ] Test su Azahar: formare `LEVEL IS RIGHT/UP/LEFT` (verificare il verso della rotazione e
    che i comandi restino coerenti), `LEVEL IS MOVE` (scorre di una casella per turno, allineato
    alla griglia), `LEVEL IS FALL` (cade fuori dallo schermo), `LEVEL IS YOU`, undo di ciascuno.
- [x] **Transizione** tra livelli (`dotransition`).
  - `source/transition3ds.c`. Nell'originale l'engine MMF chiudeva lo schermo con dei "blob"
    scuri, cambiava livello mentre era coperto e lo riapriva; il Lua chiama `dotransition()` solo
    nel finale. Disposizione presa da `dotransition()`: 36 blob piccoli in cerchio a 1,5× metà
    schermo, 12 grandi a 1,8× più 4 negli angoli, tutti verso il centro (i piccoli con velocità
    leggermente diverse), colore (1,0) della palette. Immagini dall'eseguibile (`Transition_blob`
    → 234, cerchio 128 px; `Transition_bigblob` → 572, 320 px, ×1,15), estratte da
    `tools/extract_images.py`. Tempi (24 tick per chiudere e 24 per aprire) e curva ricostruiti.
  - `transition_level(livello)` sostituisce `level_load()` per entrare in un livello dalla mappa,
    vincere, `LEVEL IS X` e "return to map"; il restart resta immediato. Durante la transizione
    l'input è ignorato. Senza le immagini il cambio resta immediato.
  - `MF_loop("transition")` (completamento di una mappa, stati 5/6 di `mapunlock()`, non ancora
    collegati) avvia una transizione senza cambio di livello e imposta `TRANSITIONED = 1` a
    schermo coperto, come si aspetta `map.c`. `MF_loop` è stato tolto da `stubs3ds.c`.
  - **Formato di `Assets.dat` corretto**: dopo l'intestazione c'è `u32 dimensione totale` e poi
    blocchi LZ4 da massimo 64 KB di uscita, ognuno preceduto dalla sua dimensione (il secondo u32
    è la dimensione del primo blocco). Le immagini usate finora stavano in un blocco solo;
    `tools/extract_images.py` ora legge tutti i blocchi (verificato su tutte le 1864 immagini).
  - [ ] Test su Azahar: entrare in un livello, vincere, "return to map", `LEVEL IS X`; nessun
    tasto deve avere effetto durante la transizione.
- [x] **Impostazione "grid"**: disegnare la griglia.
  - L'opzione era già nel menu impostazioni (`settings` → `grid`, predefinito 0) ma nessuno la
    disegnava. `draw_level()`: linee di 1 px tra le caselle dell'interno (bordo escluso), nel
    colore `edge` (1,0), sopra lo sfondo e sotto gli oggetti; ruota con il livello.
  - [ ] Test su Azahar: attivare la griglia dalle impostazioni, controllare l'allineamento con
    gli oggetti e la leggibilità (colore da confrontare con l'originale).
- [x] **Tooltip undo/restart** (`undotooltip`), mostrato dall'engine dopo che il giocatore muore.
  - Logica presa dagli eventi MMF nell'eseguibile (valori di `generaldata2`): `UNDOTOOLTIPTIMER`
    torna a 0 mentre si gioca con uno YOU (`MODE` 0, `NOPLAYER` 0) e conta i tick senza; a
    **160 tick** (~2,7 s) `UNDOTOOLTIP` = 1 e `undotooltip(1)`; quando torna sotto 160 (uno YOU
    ricompare, es. dopo un undo) `undotooltip(0)`. In `main3ds.c` (`undotooltip_update()`),
    azzerato a ogni caricamento di livello.
  - Sulle mappe (`leveltype` 1) non conta mai: non c'è uno YOU (solo il cursore) e il suggerimento
    compariva sulla mappa. L'evento MMF faceva anche un confronto di stringhe non decodificato
    prima di contare, quasi certamente lo stesso controllo.
  - `MF_loadsprite()` (in `objects3ds.c`, tolto da `stubs3ds.c`) salva il nome dello sprite
    nell'oggetto `customsprite`: qui `button_undo_0` / `button_restart_0` (le parole "undo" e
    "restart", 48×24, già in `Data/Sprites`).
  - Disegno (`draw_undotooltip()`): le coordinate sono dello schermo di gioco (320 px, in alto al
    centro). Prima disegnato in alto sullo schermo superiore; ora sullo schermo inferiore sopra i
    pulsanti touch (vedi "Sovrapposizioni", sezione 6). Icone B e Y con `draw_control_icon()`.
  - Le particelle "glow" che `undotooltip()` creava attorno ai pulsanti finivano fuori posto:
    tolte (sezione 6, "Sovrapposizioni").
  - [ ] Test su Azahar: distruggere l'unico YOU (es. `BABA IS YOU` rotto o Baba nella lava),
    aspettare ~3 s → compaiono B "undo" e Y "restart"; undo → spariscono.

## 5. Sequenze di intro e finale (P2)

Il codice Lua delle tre sequenze era già convertito (`ending.c`: `dointro()`, `ending()`,
`allisdone()`), ma nessuno lo chiamava e mancava tutta la parte dell'engine MMF: i trigger erano
stub, e gli oggetti che le sequenze creano (fiori, tessere dei crediti, "the end", blob) non
venivano né animati né disegnati. Ora è tutto in **`source/sequences3ds.c`**. Come per le
particelle: **immagini e fotogrammi originali** presi dall'eseguibile (costruttori degli
oggetti → `tools/extract_images.py`, tabelle `SEQUENCE_OBJECTS` e `ENDING_CREDITS`),
**movimenti, dimensioni e tempi degli eventi MMF ricostruiti**.

- [x] **Intro** (`dointro`, `MF_intro`): fiori, rivelazione delle parole al primo avvio.
  - `MF_intro()` (chiamata da `firstlevel()` su uno slot nuovo) prenota l'intro;
    `sequences_level_loaded()` alla fine di `level_load()` la avvia: parole nascoste, oggetti
    grigi e sospesi (FLOAT) finché `settle_unit()` non dà loro colore e livello. Poi
    `dointro()` a ogni fotogramma fino alla fase 7; input bloccato per tutta la durata.
  - Oggetto `Flower_center` + `Flower_petal`: centro e anelli di petali (6 + 2 per anello,
    `values[8]` = anelli), compaiono crescendo con l'animazione "appear" dei petali, ruotano
    piano, si chiudono rimpicciolendo (`values[6]` = 2). Colore della parola corrispondente
    (`text_<tipo>`), oppure `strings[1]` "c1,c2".
  - I fiori si posizionano su `u->x`/`u->y` delle unità: `positions_update()` ora tiene queste
    coordinate sul centro della casella disegnata (prima erano 0), come faceva l'MMF.
  - ✅ Provata su Azahar: funziona. Scattava "in certi momenti": ogni suono nuovo (fiori, whoosh,
    reverse baba) veniva decodificato per intero sul thread principale al primo uso. Ora
    `MF_intro()` li fa precaricare in background (vedi sezione 3); lo stesso per finale e ALL IS
    DONE. Alcuni suoni dell'intro (`intro_reveal_*`, `intro_disappear_2-4`) non sono tra i nomi
    ricavati dall'eseguibile, quindi restano muti.
  - ✅ Ottimizzazione confermata su Azahar.
  - Scintille del tremolio (`shake_units()`) fuori posto: il Lua riconvertiva la posizione in
    caselle con `(u->x - Xoffset) / tilesize`, senza `TILEMULT` e contando due volte il centro
    della casella. Ora usa la casella dell'unità (`XPOS`/`YPOS`). Le scintille del suggerimento
    undo/restart, con lo stesso errore, sono state tolte (sezione 6).
  - [ ] Test su Azahar: le scintille devono comparire sulle caselle che tremano.
- [x] **Finale** (`ending`): regole END, fasi 1–6, crediti a tessere
      (`MF_hack_removecredit` / `MF_hack_movecredit` sono stub), oggetti `Flower_center`,
      `Ending_credits`, `Ending_theend`. Contiene la riga aggiunta "conversion (lua-c): drice".
  - `MF_end(giocatore, obiettivo)` (era un flag mai letto): avvia `ending()`; il giocatore è
    "ended" (`values[3]`, sparisce nel fumo e diventa il fiore YOU), l'oggetto END è "ender"
    (`values[4]`). Salva `end = 1` (icona bandiera nello slot) e blocca l'input.
  - Fase 1: le parole diventano **blossom**, che volano al fiore. `blossom` non è nella lista
    oggetti degli script (era un oggetto MMF): aggiunto in `values.c` con lo sprite `flower`
    rosa, altrimenti `doconvert_unit()` falliva e la fase veniva saltata.
  - Fasi 2–3: `dotransition()` ora usa la transizione del 3DS (`transition3ds.c`), che resta
    **chiusa** finché il Lua non rimette `TRANSITIONED` a 0 dopo aver cambiato scena (stesso
    meccanismo per il completamento delle mappe). `MF_loop("clear")` (prima stub) rimuove
    fiori, oggetti del finale, particelle e sfondo. Isola con il fiore finale e i fiori delle
    altre aree completate; "THE END" (`Ending_theend`: 16 fotogrammi di scrittura, poi ciclo;
    ombra nel colore 1,2; pannello nero `Ending_theend_back` dietro).
  - Fase 4: tessere da 96 px (`Ending_credits`, 29 immagini ×3 fotogrammi, `direction` =
    tessera); `MF_hack_movecredit()` le sposta di caselle da 96 px (scorrono fino al posto) e ne
    cambia l'immagine, `MF_hack_removecredit()` le rimpicciolisce e le toglie. Riga "conversion
    (lua-c): drice" a timer 1100.
  - Fase 5: **crediti che scorrono** sullo schermo superiore (da `credits.txt`, vedi sotto)
    insieme alle tessere degli oggetti (keke, teschio, bandiera, chiave, razzo). Finiti i
    crediti → fase 6: Baba che dorme e "thank you for playing!" (lettere normali invece di quelle
    da 24 px, che su 400 px non stavano). Dopo 4 s un tasto torna al menu principale.
  - Durante le sequenze `screenw`/`screenh` passano allo schermo superiore (le coordinate del Lua
    sono in pixel di schermo) e tornano a quello inferiore alla fine; lo schermo inferiore resta
    vuoto.
  - **Audio**: `MF_playsound_musicvolume(nome, 4)` suonava al 4% del volume (il 4 è un canale
    MMF, non un volume) e `MF_channelvolume(1, 0)` azzerava la musica appena partita quella del
    finale (i canali 1 e 2 sono di effetti): corretti in `audio3ds.c`.
  - Ricostruiti/approssimati: posizione dei fiori del finale (il Lua usa coordinate senza
    l'offset della stanza, tranne "otherarea": aggiunto l'offset), velocità dei crediti
    (1 px per fotogramma, righe ogni 36 px, così il razzo arriva verso la fine), crescita del blob.
  - [ ] Test su Azahar: serve arrivare a un livello con END (o un salvataggio avanzato).
- [x] **ALL IS DONE** (`allisdone`, `MF_allisdone`).
  - `MF_allisdone()` avvia `allisdone()` e salva `done = 1` (icona Baba nello slot). Fase 2: il
    livello esce dallo schermo, `island_full` scorre, fumo, `Ending_done_blob` che cresce nel
    colore dello sfondo fino a coprire tutto; fase 3: invece del menu "endcredits" (che non
    esiste negli script) scorrono i crediti "rovinati" di `credits_short2.txt`, poi menu
    principale (anche con B/START).
  - [ ] Test su Azahar: formare `ALL IS DONE`.
- [x] **Crediti completi**: aggiungere tester e ringraziamenti trascrivendoli dal gioco PC
      (non sono nei file di dati).
  - In realtà **sono nei dati**: `Data/Worlds/baba/credits.txt` ha tester, consulenti audio,
    aiuti, ringraziamenti, musica, suoni, estensioni. Ora i crediti del menu principale (schermo
    inferiore) e quelli del finale usano quel file: `#chiave` → `langtext`, `$c1,c2` → colore,
    tutto minuscolo come nel gioco; le righe troppo lunghe vengono divise ai separatori tra i
    nomi. In fondo: "nintendo 3ds port" / "conversion (lua-c): drice".
  - Font: aggiunte le minuscole accentate Latin-1 (ä, ö… → glifi maiuscoli) per i nomi dei
    crediti; i caratteri senza glifo (é, å…) vengono saltati.
  - [ ] Test su Azahar: Credits dal menu principale (scorrono tutti, colori, un tasto esce).

## 6. Adattamento ai due schermi (P2/P3)

### Schermo superiore (400×240): il livello
- [ ] **Scala degli sprite**: con una mappa 33×18 la casella è di circa 12 px, quindi gli sprite
      da 24 px vengono ridotti a 0,5×. Con fattori non interi (es. 0,48) i pixel diventano
      irregolari. Opzioni:
  - generare nello script di conversione versioni già ridotte (12 px, 8 px) con filtro
    "area" e scegliere quella più vicina;
  - oppure usare `GPU_LINEAR` solo quando la scala è < 1.
  - **Provato e scartato** (test su Azahar): mipmap calcolate al caricamento (media 2×2 pesata
    sull'alpha). Con filtro lineare gli sprite erano sfocati e comparivano righe scure tra le
    caselle dei muri (il filtro leggeva i pixel trasparenti attorno allo sprite); con filtro
    "nearest" non cambiava nulla di visibile e i caricamenti erano un po' più lenti. Tolte del
    tutto: si resta al campionamento "nearest" originale, che a giudizio della prova si vede
    meglio. Se si riprova: solo versioni ridotte generate offline, e confronto su console vera
    (Azahar ricampiona a risoluzione interna più alta).

- [x] **Livelli grandi** (es. 35×20, 52×30): con 400 px le caselle scendono sotto i 10 px e le
      parole diventano illeggibili. Aggiungere una **modalità zoom** (L/R) con telecamera
      che segue gli oggetti YOU, rispettando l'impostazione "disable zooming".
  - **R** (o ZR sul New 3DS) attiva/disattiva lo zoom durante il gioco (`BTN_ZOOM`,
    `zoom_toggle()` in `render3ds.c`). Le caselle diventano esattamente 24 px (sprite 1:1,
    nitidi): una stanza 33×18 va ×2 e se ne vedono ~16×10 caselle. La telecamera segue il centro
    degli oggetti YOU (sulla mappa il cursore), con movimento morbido, senza uscire dalla stanza.
    È la parte più esterna della trasformazione di vista: sfondo, oggetti, particelle, icone
    dei tutorial seguono lo zoom; il suggerimento undo/restart no.
  - Nessun effetto con caselle già ≥ 20 px (stanze piccole), con il livello ruotato
    (`LEVEL IS UP/LEFT/RIGHT`) e durante intro e finale. Lo zoom resta attivo cambiando livello.
  - L'impostazione "disable zooming" del gioco riguarda il ridimensionamento della finestra su
    PC (predefinita 1 nel port): non viene usata per questa modalità, che è manuale.
  - [ ] Test su Azahar: R in un livello normale e in uno grande (es. 35×20), muovere Baba
    vicino ai bordi (la telecamera si ferma al bordo della stanza), più YOU distanti, mappa.
- [x] Valutare una **modalità a due schermi** per i livelli alti: righe superiori sullo
      schermo di sopra, inferiori su quello di sotto (sacrificando il pannello regole).
  - **Valutata e scartata.** Gli schermi hanno larghezze diverse (400 e 320 px): la griglia o
    viene tagliata ai lati sotto, o rimpicciolita a 320 px anche sopra, perdendo proprio la
    leggibilità che si cercava. Tra i due schermi c'è la cornice fisica, che spezzerebbe a metà
    le regole e gli oggetti a cavallo. Si perderebbero anche il pannello regole, i pulsanti
    touch e il suggerimento undo/restart. La modalità zoom (R, voce sopra) risolve meglio la
    leggibilità dei livelli grandi.
- [x] Bordo del livello: usare lo sprite del bordo invece del colore pieno.
  - **Verificato: lo sprite non esiste.** Nell'originale il bordo è disegnato dall'estensione MMF
    "Tile Map" (`MF_setmaptile` per le caselle del bordo), con un solo colore; nel gioco PC è una
    fascia piatta. Nei dati e nell'eseguibile non c'è uno sprite del bordo (i file `hedge_*`
    sono la siepe). Il disegno attuale, caselle piene nel colore `edge` (1,0), corrisponde già.

- [x] **Sovrapposizioni** (segnalato durante il test delle icone dei tutorial): organizzare
      meglio dove compaiono pulsanti, icone dei comandi e selezioni, in modo che non si coprano
      a vicenda né coprano il livello (es. icone dei tutorial ingrandite a 16 px rispetto a
      caselle da ~12 px, cursore della mappa, etichette). Da progettare insieme alla scala degli
      sprite e ai livelli grandi (voci sopra).
  - Icone dei tutorial: ora grandi **esattamente una casella** (prima almeno 16 px, sporgevano
    sugli oggetti vicini). Con lo zoom (R) diventano 24 px e usano il font del gioco; senza,
    la lettera usa il font di sistema, che si ridimensiona.
  - Suggerimento undo/restart: spostato dallo schermo superiore (copriva la cima del livello)
    a quello **inferiore, sopra i pulsanti touch undo/restart** a cui si riferisce; l'elenco
    regole e la didascalia della galleria gli lasciano spazio. Tolte le particelle "glow" che
    `undotooltip()` creava attorno ai pulsanti: vivevano nel livello e finivano fuori posto.
  - Il cursore della mappa resta dentro la sua casella (angoli che pulsano di 1 px), le
    etichette della mappa sono sullo schermo inferiore.
  - [ ] Test su Azahar: livello 1 "where do i go?" (START e B non coprono più le parole),
    perdere lo YOU (il suggerimento compare in basso sopra i pulsanti), zoom con un'icona.

### Schermo inferiore (320×240): informazioni e comandi
- [x] **Pannello regole**: ora mostra solo "X is Y" senza condizioni. Usare il formato di
      `writerules()` (con ON, NEAR, LONELY, NOT…), su più colonne e con scorrimento
      se le regole sono molte.
  - Il testo di una regola è stato estratto da `writerules()` in **`rule_text()`** (`editor.c`):
    pannello e menu di pausa mostrano esattamente lo stesso testo (condizioni con parametri,
    condizioni-prefisso come LONELY, NOT, `&`). Con `TEXT IS HIDE` il pannello resta vuoto,
    come l'elenco della pausa.
  - Una colonna invece di più: con 32 caratteri per riga due colonne non bastano nemmeno per
    "baba on rock is you". Le regole lunghe vanno a capo con il seguito rientrato.
  - **Scorrimento con il pennino**: trascinando sopra i pulsanti touch l'elenco scorre
    (`rules_scroll_by()`, da `input3ds.c`); frecce piccole a destra quando c'è altro sopra o sotto.
    SELECT continua a nascondere/mostrare il pannello.
- [x] **Intestazione**: numero e nome del livello in alto.
  - Numero (grigio) e nome con la stessa regola di `pause_enter()` (il numero solo quando
    `LEVELNUMBER_NAME` è un numero vero); sulla mappa resta il livello sotto il cursore.
- [x] Pulsanti touch con icone e dimensione ≥ 40 px; eventualmente "zoom" e "regole".
  - 100×40 px, con l'icona del tasto vero a sinistra (B undo, Y restart, START menu) disegnata
    da `draw_control_icon()`. "zoom" e "regole" non aggiunti: hanno già R e SELECT, e una
    quarta colonna renderebbe i pulsanti troppo stretti per le etichette.
  - [ ] Test su Azahar (pannello inferiore): un livello con condizioni (es. ON, NEAR, LONELY) e
    molte regole (trascinare per scorrere), intestazione con numero, pulsanti touch, il
    suggerimento undo/restart che compare sopra i pulsanti.

### Menu
- [x] **Pausa**: con molti livelli l'elenco regole di `writerules()` esce dallo schermo.
      Spostarlo sullo schermo superiore con `MF_uiscreen(1)` (come per gli slot).
  - Non con `MF_uiscreen(1)`: sullo schermo superiore in pausa c'è il livello, e le lettere del
    menu ci finirebbero sopra illeggibili; inoltre `writerules()` impagina in colonne da 160 px,
    troppo strette per le regole con condizioni. Ora `pause_enter()` non chiama più
    `writerules()` (sotto restano solo i pulsanti) e `draw_pause_rules()` (`render3ds.c`)
    scrive le regole **sullo schermo superiore, sopra il livello scurito**: titolo "rules:", le
    righe di `rule_text()` in una colonna da 38 caratteri, due da 19 se non bastano, "..." se
    neanche così. Le righe sono costruite da `rule_lines()`, condivisa con il pannello inferiore.
    Con `TEXT IS HIDE` l'elenco è vuoto, come nell'originale.
  - Correzioni dopo la prova su Azahar:
    - in pausa le icone dei tutorial del livello (`ControlIcon` "InGame") comparivano sullo
      schermo inferiore: `draw_ui()` disegnava tutte le `ControlIcon`; ora salta quelle del
      livello e del suggerimento undo/restart (le disegnano `draw_level()` e il pannello);
    - **profondità**: citro2d disegna con il depth test attivo, quindi vince la profondità più
      alta, non l'ordine. Il testo era sempre a 0,5: l'elenco regole finiva sotto il velo (0,95)
      e le lettere delle icone (B, START) sotto il loro cerchio/pillola (0,85), invisibili. Ora
      `text_depth` alza il testo dove serve (lettere delle icone, regole della pausa).
  - [ ] Test su Azahar: pausa nei livelli 1 e 3 (nessuna icona sotto, regole visibili sopra),
    pausa con molte regole, lettere B/START dentro le icone dei tutorial.
- [x] **Impostazioni**: verificare che le etichette degli slider ("input repeat delay:") non
      escano a sinistra; eventualmente accorciarle o spostare gli slider a destra.
  - Verificato: non uscivano a sinistra ma **finivano sopra gli slider** (disposizione PC pensata
    per caselle da 24 px: con caselle da 16 e lettere da 10 px l'etichetta arrivava a ~200 px e
    lo slider iniziava a 80). Ora `settings_enter()`: etichette dal bordo sinistro (fino a 20
    lettere, "input repeat delay:" ne ha 19), slider da 6 caselle allineati al bordo destro.
    Gli slider si regolano con la croce, quindi la posizione non cambia i comandi.
- [x] **Pulsanti dei menu** (segnalato dopo la prova delle impostazioni, vale per tutti i menu):
  - **Segni scuri sotto le lettere**: il depth test è attivo e ogni lettera è un'immagine alta
    24 px, quasi tutta trasparente, che scrive comunque la sua profondità; disegnata prima del
    pulsante sottostante, ci "bucava" la propria sagoma. `draw_ui()` ora disegna in due passate:
    prima tutti i rettangoli (pulsanti, slider, cornici), poi lettere e icone.
  - **Altezza**: pulsanti da 18 px invece di 16 (si toccavano, perché i menu PC li impilavano a
    una casella di distanza); `menudata.c` usa `MSTEP` = 22 px tra i pulsanti impilati (menu
    principale, pausa, impostazioni; titolo delle impostazioni più in alto per farci stare tutto).
  - **Selezione**: cornice di 2 px disegnata **sopra** il pulsante (prima era un rettangolo più
    grande dietro, visibile solo ai bordi e bucato dalle lettere).
  - **Slider**: anche lo slider selezionato ha la sua cornice (prima non si vedeva dove fosse il
    cursore).
  - **Larghezza**: un pulsante è largo almeno quanto la sua scritta (`label_halfwidth()`, dalle
    lettere che gli appartengono): "start the game" usciva dal pulsante da 8 caselle.
  - Cornice degli slider ridotta (4 px di margine): usciva dallo schermo a destra.
  - **Larghezza uguale**: tutti i pulsanti di uno schermo larghi come il più largo (scritta
    compresa), per un aspetto più ordinato.
  - [ ] Test su Azahar: menu principale, pausa, impostazioni (scorrere tutto con la croce,
    slider compresi), scelta slot, conferme.
- [x] **Testi lunghi** (`intro_mmf2`, alcune lingue): andare a capo automaticamente
      (32 caratteri per riga sullo schermo inferiore, 40 su quello superiore).
  - In `writetext()`: i testi liberi centrati (non le etichette dei pulsanti, non i crediti) più
    lunghi di 32 lettere (40 se in creazione sullo schermo superiore, `MF_uiscreen_top()`)
    vanno a capo sugli spazi, una riga per casella; i codici colore `$c1,c2` non contano.
    In inglese: `restart_confirm`, `restart_tip`, `erase_confirm`, `erase_tip`, `please_restart`,
    `lang_restart`, `intro_mmf2`.
  - Dopo la prova su Azahar: nelle conferme (restart, cancellazione slot) domanda e suggerimento
    erano a una riga di distanza e, andando a capo, si sovrapponevano. Ora ognuno ha due righe di
    spazio (domanda a y 40, suggerimento a 80, pulsanti a 136 e 168).
  - Bug trovato insieme: cancellato uno slot, tornando alla lista lo slot sembrava ancora pieno
    (le etichette del menu `slots` erano state create prima della cancellazione). Ora il ritorno
    da `slots_erase` ricostruisce `slots`.
  - **Numeri dei livelli sulla mappa**: erano ancora col font di sistema. Sono le immagini
    dell'oggetto MMF `Editor_levelnum`: un fotogramma fisso 16×16 per valore, con la direzione
    = `VISUALSTYLE` (0 numeri 00–99 più "?" a 100, 1 lettere a–z, 2 puntini 1–10).
    `tools/extract_images.py` (`LEVELNUM`) → `UI/levelnum_<stile>_<n>.spr`; `draw_level_icon()`
    le disegna nel colore scuro sopra la macchia, scalate come gli sprite.
  - [ ] Test su Azahar: conferma del restart (disattivare "do not prompt on restart"),
    cancellazione di uno slot (anche tornando alla lista), numeri/lettere/puntini sulla mappa.
- [x] **Schermo superiore nei menu**: ora è nero; mostrare logo o titolo.
  - Il titolo della versione PC, preso dall'eseguibile: oggetti `Title_b`, `Title_a`, `Title_i`,
    `Title_s`, `Title_y`, `Title_o`, `Title_u` (lettere 36×120 con 3 fotogrammi di
    ondeggiamento) e `Title_background` (scena di un livello 792×432; solo il primo
    fotogramma, 2 MB). `tools/extract_images.py` → `UI/title_*`. `draw_title()` disegna lo
    sfondo (adattato all'altezza, leggermente scurito) e "BABA IS YOU" (BABA e YOU rosa, IS
    bianco), solo se il menu non usa lo schermo superiore (gli slot di salvataggio).
  - [ ] Test su Azahar: menu principale, impostazioni, crediti (titolo visibile), scelta dello
    slot (solo gli slot, senza titolo sotto).
- [x] **Finale e crediti a tessere**: usano tessere da 96 px pensate per schermi grandi:
      ridurle (scala 0,5) o mostrarle sullo schermo superiore.
  - Già fatto nella sezione 5: tutto il finale è sullo schermo superiore (`screenw`/`screenh`
    passano a 400×240), le tessere da 96 px stanno a scala 1 ("made by arvi teikari" occupa
    384 px); il testo finale usa lettere normali invece di quelle da 24 px.
- [x] **Transizioni e particelle**: rivedere le dimensioni (pensate per risoluzioni PC).
  - Già fatto nelle sezioni 4 e 5: particelle, particelle del livello ed effetti scalati con la
    casella del 3DS (immagini pensate per caselle da 24 px); blob della transizione a 0,5×
    sullo schermo da 400×240.

### Extra
- [x] **3D stereoscopico** (opzionale): regole e parole leggermente "in avanti", oggetti
      al livello del piano, sfondo indietro.
  - `gfxSet3D(true)` e una seconda destinazione per l'occhio destro (`top_right`). Con il
    cursore 3D alzato lo schermo superiore viene disegnato due volte e ogni strato è spostato
    orizzontalmente in versi opposti, in proporzione al cursore (`stereo_k` = cursore × 3 px per
    unità di profondità): sfondo −1,5, particelle del livello −0,5, oggetti e bordo 0, effetti
    e cursore della mappa +0,6, **parole +1**, croci delle regole bloccate e icone dei tutorial
    +1, neve +1,2; nei menu sfondo del titolo −1,5 e "BABA IS YOU" +1; in pausa l'elenco regole
    +1. Cursore a 0 (o 2DS): un solo disegno, come prima.
  - Lo spostamento è la trasformazione **più esterna** della vista (`level_view_matrix()`), così
    resta orizzontale anche con zoom e rotazione del livello. Per questo la vista è stata divisa
    in aggiornamento (scorrimento, telecamera dello zoom: una volta per fotogramma) e matrice
    (ricostruita per ogni profondità, `level_depth()`); durante il disegno del secondo occhio
    nessuno stato avanza (`second_eye`).
  - Capacità di citro2d raddoppiata (`C2D_DEFAULT_MAX_OBJECTS × 2`): lo schermo superiore
    disegnato due volte raddoppia gli oggetti per fotogramma.
  - **Bug trovato**: `sprites_wobble_frame()` faceva avanzare l'ondeggiamento a ogni chiamata e
    alcune schermate la chiamano più volte per fotogramma, quindi l'ondeggiamento andava più
    veloce in certi schermi (e il 3D l'avrebbe raddoppiato). Ora avanza una volta per fotogramma
    (`sprites_tick()` in `render_frame()`).
  - [ ] Test su Azahar (impostare lo stereoscopico in Grafica, es. anaglifo o affiancato) e su
    console: profondità percepita, nessuno sdoppiamento dei testi del pannello inferiore,
    fluidità su Old 3DS con il 3D attivo (doppio disegno).

## 7. Stabilità e prestazioni (P2)

- [x] **Salvataggio sicuro**: scrivere su SD anche quando si preme HOME o si chiude il
      coperchio (`aptHook` con `APTHOOK_ONSUSPEND` / `APTHOOK_ONEXIT`).
  - `aptHook()` in `main3ds.c`: con HOME (`ONSUSPEND`) e all'uscita (`ONEXIT`) scrive subito
    (l'hook gira nel thread principale, dentro `aptMainLoop()`); chiudendo il coperchio
    (`ONSLEEP`, che può arrivare da un altro thread) alza solo un flag e il ciclo principale
    scrive al fotogramma dopo. In più una scrittura al minuto (`periodic_flush()`): il tempo di
    gioco cambia ogni secondo e prima finiva su SD solo alla fine di un livello.
  - **Scrittura atomica** (`storage_flush()`): il file va prima in `<file>.tmp`; solo se scritto
    tutto (niente errori su `fprintf`/`fclose`) sostituisce il vecchio (`remove` + `rename`, sulla
    SD `rename` non sovrascrive). Se manca il file ma c'è il `.tmp` (corrente persa proprio tra
    le due operazioni) viene letto quello. Un salvataggio non resta mai scritto a metà;
    cancellando uno slot si toglie anche l'eventuale `.tmp`.
- [x] **New 3DS**: attivare la CPU veloce con `osSetSpeedupEnable(true)`.
  - In `main()`, subito dopo `gfxInitDefault()` (804 MHz e cache L2; nessun effetto sui modelli
    vecchi).
- [x] **Old 3DS**: misurare i tempi di `code()` nei livelli con molte parole;
      evitare il `qsort` di tutte le unità a ogni fotogramma (riordinare solo quando cambia).
  - `MF_update()` misura `code()` con `svcGetSystemTick()` e scrive nel log solo quando supera
    8 ms (mezzo fotogramma): `DIAG slow code(): X ms, N rules, M units, level L`. Serve a trovare
    i livelli da ottimizzare giocando su console, senza riempire il log.
  - `qsort`: su qualche centinaio di unità costa ~0,2 ms, non vale la complessità di un riordino
    "solo quando cambia". Ora però si ordina **una volta per fotogramma** (il secondo occhio del
    3D riusa l'elenco) e con **spareggio sull'id**: `qsort` non è stabile, e due oggetti sullo
    stesso strato potevano scambiarsi di posto da un fotogramma all'altro (sfarfallio).
  - [ ] Su Old 3DS: giocare livelli con molte parole e cercare `DIAG slow code()` in `log.txt`.
- [x] **Memoria**: `MAX_STRINGS = 16` in `baba.h` per gli oggetti; limitare la cache degli
      sprite (LRU) se i livelli grandi la riempiono.
  - `MAX_STRINGS` era salito a 32 (×256 byte = 8 KB per oggetto, e ogni lettera dei menu è un
    oggetto). L'indice più alto usato è 10 (`COLOUR`, `GRID_TILE`), nessun ciclo sull'intero
    array: riportato a **16** (4 KB per oggetto).
  - Cache degli sprite: già liberata a ogni cambio di livello (`sprites_new_level()`), quindi un
    livello tiene in memoria solo i propri sprite (piccoli); gli sfondi da 2 MB sono solo sulla
    mappa principale. Una LRU non serve; da rivalutare solo se la console andasse in errore di
    memoria su livelli grandi.
- [x] Ridurre i messaggi `MF_alert` ripetitivi nel log (debug rimasto dal codice originale).
  - Ogni messaggio diverso viene scritto **una volta sola** (fino a 64 messaggi distinti).
- [ ] Test complessivo su console vera (Old e New 3DS): salvataggio con HOME e coperchio,
  `log.txt` dopo una sessione lunga, fluidità con il 3D attivo.

## 8. Stub dell'engine da implementare o confermare

| Funzione | Stato | Note |
|---|---|---|
| `MF_loop("clear"/"new"/"transition")` | ✅ `transition3ds.c` | "new" non serve (lo fa `level_load()`); sezioni 4 e 5 |
| `MF_levelconversion` | ✅ `main3ds.c` | vedi sezione 2 |
| `MF_intro`, `MF_allisdone`, `MF_end`, `MF_hack_*credit` | ✅ `sequences3ds.c` | vedi sezione 5 |
| `MF_setart` / `MF_gateeffect` | ✅ `level3ds.c` / stub | galleria; effetto cancelli ancora stub |
| `MF_changesprite`, `MF_restoredefaults`, `MF_defaultsprite` | stub | gli sprite cambiati funzionano già via cache; servono per le icone |
| `MF_particles`, `MF_particle` | ✅ `particles3ds.c` | immagini originali, movimento ricostruito (sezione 4) |
| `MF_levelrotation`, `MF_scrollroom` | ✅ `render3ds.c`, `objects3ds.c` | vedi sezione 4 |
| `MF_playsound*`, `MF_playmusic`, `MF_channelvolume` | ✅ `audio3ds.c` | vedi sezioni 3 e 5 |
| `MF_loadbackimage`, `MF_movebackimage`, `MF_loadsprite` | ✅ `render3ds.c`, `objects3ds.c` | sezione 4 |
| `MF_filelist`, `MF_dirlist`, `MF_sublayer` | stub | solo editor / livelli custom |

## 9. Fuori dal porting (per ora)

- [ ] Editor di livelli e livelli personalizzati (menu nascosti dal profilo `"n"`).
- [ ] Lingue diverse dall'inglese (servirebbero i glifi nel font).
- [ ] Secondo giocatore (`YOU2`).
- [x] Pacchetto `.cia` con banner e installazione nel menu HOME (`makerom`, `bannertool`).
  - Preparato: `make cia`, `cia/babaisyou.rsf`, `tools/make_banner.py`; passaggi nella
    sezione 11 (da provare con i due tool installati).

## 10. Distribuzione

- Distribuire **solo il codice** (sorgenti C, Makefile, script Python), mai i file del
  gioco (`Data/`: sprite, livelli, musica). Ognuno deve usare la propria copia di
  Baba Is You: copiare `Data/` in `romfs/` ed eseguire `convert_png.py`.
- Scrivere un `README.md` con: requisiti (devkitPro, Python + Pillow), struttura delle
  cartelle, conversione, compilazione e crediti
  (gioco di Arvi Teikari; conversione Lua-C: DrIce).

## 11. Compilazione, installazione e test su 3DS

### Requisiti
- **devkitPro** con il gruppo `3ds-dev` (devkitARM, libctru, citro2d/citro3d, tools come
  `3dsxtool`, `smdhtool`, `3dslink`) e **`3ds-libvorbisidec`** per la musica:
  `dkp-pacman -S 3ds-dev 3ds-libvorbisidec` (dalla shell MSYS2 di devkitPro).
- **Python 3** con **Pillow** (`pip install pillow`) per gli script di `tools/`.
- La **propria copia** di Baba Is You per PC (cartella `Data/` e `Assets.dat`).

### Dati del gioco (una volta, non vanno su git)
1. `Data/` del gioco → `romfs/Data/` (sprite, livelli, palette già convertiti, vedi sezioni 1–2).
2. Musica: `Data/Music` → `romfs/Data/Music` (opzionale ma consigliato per Old 3DS:
   `python tools/convert_audio.py romfs/Data`, serve ffmpeg).
3. Effetti sonori: `python tools/extract_sounds.py <gioco>/Assets.dat --named-only`.
4. Font, interfaccia, particelle, finale, titolo, numeri della mappa:
   `python tools/extract_images.py <gioco>/Assets.dat`.
5. Solo per il CIA: `python tools/make_banner.py <gioco>/Assets.dat` (banner del menu HOME).

### Compilare il `.3dsx`
Dalla shell MSYS2 di devkitPro (`C:\devkitPro\msys2\usr\bin\bash.exe -l`), nella cartella
del progetto: `make` → **`babaisyou.3dsx`** (circa 100 MB, la romfs è inclusa nel file).
Se sono cambiati solo i file di `romfs/`, il Makefile non se ne accorge: cancellare prima
`babaisyou.3dsx` (`rm -f babaisyou.3dsx && make`). `make clean` cancella tutto.

### Provare su 3DS **senza** CIA (basta il `.3dsx`)
Il CIA **non serve** per provare il gioco: il `.3dsx` si avvia dall'**Homebrew Launcher**.
Serve una console con homebrew (custom firmware **Luma3DS**, guida: 3ds.hacks.guide).
1. **Firmware audio**: la prima volta avviare **DSP1** sulla console, che crea
   `sdmc:/3ds/dspfirm.cdc` (senza, il gioco parte ma muto; vedi sezione 3).
2. **Copiare** `babaisyou.3dsx` sulla SD in `sdmc:/3ds/babaisyou/babaisyou.3dsx` (o direttamente
   in `sdmc:/3ds/`).
3. Aprire l'**Homebrew Launcher** (con Luma3DS: menu Rosalina L+↓+SELECT → "Miscellaneous
   options" → "Switch the hb. title to the current app", poi aprire quell'applicazione; oppure
   come indicato dalla propria installazione) e scegliere **Baba Is You**.
4. In alternativa, **senza togliere la SD**: nell'Homebrew Launcher premere **Y** (NetLoader),
   poi sul PC `3dslink babaisyou.3dsx` (o `3dslink -a <ip della console> babaisyou.3dsx`).
   Con ~100 MB il trasferimento via Wi-Fi è lento: per prove ripetute conviene la SD.
- Salvataggi e log in `sdmc:/3ds/babaisyou/` (`log.txt`: righe `DIAG`, vedi sezioni 3 e 7).

### Creare e installare il `.cia` (icona nel menu HOME)
1. Scaricare **makerom** (progetto Project_CTR, releases su GitHub) e **bannertool** (releases
   su GitHub): non fanno parte di devkitPro. Mettere i due `.exe` in `C:\devkitPro\tools\bin`
   (già nel PATH della shell di devkitPro) oppure passarli a make:
   `make cia MAKEROM=/percorso/makerom BANNERTOOL=/percorso/bannertool`.
2. Generare il banner una volta: `python tools/make_banner.py <gioco>/Assets.dat`
   (`cia/banner.png` con il titolo del gioco, `cia/banner.wav` silenzioso).
3. `make cia` → **`babaisyou.cia`** (compila anche il `.3dsx` se serve). Impostazioni in
   `cia/babaisyou.rsf`: titolo, `UniqueId` 0xBABA1 (cambiarlo se va in conflitto con un altro
   titolo installato), 64 MB su Old 3DS / 124 MB e 804 MHz su New 3DS, romfs da `romfs/`.
4. Copiare `babaisyou.cia` sulla SD, aprire **FBI** sulla console → SD → `babaisyou.cia` →
   "Install CIA" (oppure "Install and delete CIA"). Il gioco compare nel menu HOME.
- Il CIA usa le stesse cartelle del `.3dsx` (salvataggi in `sdmc:/3ds/babaisyou/`, firmware
  audio in `sdmc:/3ds/dspfirm.cdc`). Per aggiornarlo basta reinstallare il nuovo CIA.
- [ ] Il target `make cia` è stato verificato solo a secco (`make -n cia`): makerom e bannertool
  non erano installati. Da provare la prima creazione reale e l'installazione con FBI.
