# TR Mod Map

Mappa e minimappa per **Tomb Raider I-III Remastered**: mostrano i luoghi che Lara ha già visto. È una mod per TR Mod Loader.

Versione 1.15.

## Giochi

La stessa DLL funziona con tutti e tre i giochi.

| Gioco | Cartella | Stato |
|---|---|---|
| Tomb Raider I | `1` | funziona, provata nel gioco (build Steam 25209630) |
| Tomb Raider II | `2` | funziona, provata nel gioco (build Steam 25209630) |
| Tomb Raider III | `3` | funziona, provata nel gioco (build Steam 25209630) |

## Installare

Scarica lo zip dell'ultima versione dalle [Release](../../releases/latest) ed estrailo in una cartella qualsiasi, non in quella del gioco.

Serve prima **TR Mod Loader 0.15.0 o successivo** (repository `tr-mod-loader`). Poi, a gioco chiuso:

1. copia il contenuto di `dist\1` nella cartella `1` del gioco per Tomb Raider I, quello di `dist\2` nella `2` per il II
   e quello di `dist\3` nella `3` per il III: `map.dll` finisce in `mods`;
2. avvia il gioco, premi F11, apri "Loader e mod" e accendi `map.dll`;
3. riavvia il gioco.

## Usarla

La mappa parte vuota: il pavimento compare man mano che Lara lo vede, e muri, piani alti e soffitti bassi le bloccano la vista.
Le pareti sono linee chiare, i dislivelli linee scure; i piani più lontani dal suo sono sfumati. In
Tomb Raider III molti riquadri sono divisi in due triangoli ad altezze diverse, e la mappa li disegna così.

Il colore di una casella dice che cosa ci fa Lara:

- **sabbia**: ci cammina, anche sopra una botola chiusa o un ponte. Più è in alto, più è chiara;
- **sabbia grigiastra con una freccia**: è troppo ripida, e Lara scivola dove indica la freccia;
- **azzurro**: acqua bassa, dove cammina lentamente. Anche le paludi del III;
- **blu scuro**: acqua dove nuota. Nel I è sempre così, perché lì Lara nuota anche nell'acqua bassa;
- **nero**: un foro; **marrone scuro**: il soffitto è troppo basso per starci.

Su alcune caselle c'è anche un segno: una **freccia** dove Lara scivola, o nell'acqua dove una corrente la spinge (nella direzione che prende
all'inizio, calcolata come fa il gioco); una **T** dove c'è una trappola che sta ferma al suo posto; una **S** dove c'è un segreto. In ogni
casella c'è un segno solo: prima la S, poi la T, poi la freccia. Si spengono tutti insieme con "Lettere e frecce", e i colori restano.

| | Tastiera e mouse | Controller |
|---|---|---|
| Aprire e chiudere | M (anche Esc per chiudere) | dal menu, "Apri la mappa"; B per chiudere |
| Spostarsi | trascinare, W A S D o frecce | levetta sinistra |
| Zoom | rotella, + / - | LT / RT |
| Cambiare piano | Pag su e Pag giù, o Maiusc + rotella | RB e LB |
| Tornare a Lara | clic destro, Spazio | A |
| Mettere un segnalino, cambiarne il simbolo | P o Invio | X |
| Togliere un segnalino | Canc | Y |

La mappa si apre al piano di Lara. Se in ciò che ha visto ci sono altri piani, sotto il titolo c'è scritto quale stai guardando: +1 è il
primo sopra il suo, -1 il primo sotto. Il piano scelto è a colori pieni e gli altri quasi spariscono. Tornando a Lara, o riaprendo
la mappa, si torna al suo. La minimappa resta sempre al piano di Lara.

Le pareti che Lara può scalare (nel II e nel III) hanno una fila di pioli verdi sul loro lato, vista dal pavimento o da un piano più in
alto. Dove nel III può appendersi al soffitto, la casella è attraversata da sbarre verdi. Si spengono con "Pareti da scalare".

I nemici sono gocce rosse e gli alleati gocce verdi con un punto chiaro, con la punta dove sono rivolti. Ci sono solo quelli che Lara o la
telecamera hanno in vista, fino a 20 caselle di distanza: non chi è dietro un muro, una porta o una botola chiusa, e nemmeno chi non si è
ancora svegliato, come le statue che prendono vita. Quando escono dalla vista restano ancora un secondo. Se un nemico in vista è oltre il
bordo della minimappa, lì c'è una freccia rossa. Sono alleati i monaci del II, finché Lara non ne ferisce uno; nel III i soldati del Luogo
dello Schianto, i prigionieri e le guardie con il lanciafiamme, ognuno finché lei non lo ferisce (le guardie sono nemiche nella Caverna del
Meteorite e in Nuova partita+); e Winston. Nel I non ce ne sono. Si spengono con "Nemici e alleati" (nel I "Nemici").

I segnalini li metti tu, al centro della mappa: quando la apri è il punto in cui sta Lara, e se la sposti lo indica un piccolo mirino.
Premendo di nuovo sullo stesso segnalino cambia il simbolo: **?** per un posto in cui tornare, **!** per uno in cui stare attenti, **✓** per
uno finito, **×** per uno dove non c'è niente. Si vedono anche sulla minimappa, e quelli con ? e ! hanno una freccia sul suo bordo quando sono
lontani. Ogni livello ne tiene fino a 100. Si nascondono con "I tuoi segnalini".

Un ponte si vede quando Lara è alla sua altezza o più in alto; da sotto si vede ciò che c'è sotto. Il ponte levatoio del II compare quando
è abbassato.

Scritte e bordi hanno i colori del menu: oro in Tomb Raider I, verde nel II, azzurro e arancione nel III. Con la grafica classica le scritte
sono nelle lettere originali del gioco, su riquadri come i suoi, e cambiano insieme alla grafica; ci pensa il loader. Mentre la mappa è
aperta il livello resta fermo. La minimappa sta in un angolo durante il gioco e sparisce con i menu e in modalità foto.
Serrature, incastri, leve, porte e oggetti compaiono dopo che Lara li ha visti: non attraverso porte e botole chiuse, muri e pavimenti. Ciò che si può usare è evidenziato, anche con una freccia sul bordo della minimappa se è lontano.

I veicoli hanno un volante come simbolo: motoslitta e motoscafo nel II; kayak, motoscafo, quad, carrello e sottomarino nel III. Il simbolo
resta dove Lara lascia il veicolo e sparisce mentre lo guida. La motoslitta di un nemico compare quando lui è morto. Si spengono con
"Veicoli" (che nel I non c'è).

I blocchi da spingere sono quadrati di pietra con quattro frecce. Se Lara ne sposta uno, la mappa lo segue. Si spengono con
"Blocchi da spingere".

I segreti si vedono dopo che Lara ha visto il posto. Nel II sono i draghi, con una stella dorata che sparisce quando li raccoglie. Nel I
e nel III sono caselle del pavimento, dorate e con una S al centro finché il segreto è da trovare: quando è preso tornano caselle comuni.
Siccome possono svelare un segreto prima che lo trovi, in partenza sono spenti: si accendono con "Segreti".

I pavimenti che uccidono Lara appena li tocca sono rossi: la lava, ma anche altro, come le rapide della Gola di Madubu. Quelli con i puntoni,
che la uccidono se ci cade sopra, sono viola. Si spengono con "Pericoli".

La T segna i puntoni e le altre trappole fisse: lame, lanciadardi, porte che si chiudono di colpo, ventole, seghe, trampolini, pavimenti e
soffitti che crollano, ghiaccioli, campi elettrici, mine. È sul pavimento sotto la trappola; quella dei rulli chiodati copre tutto il loro
percorso. Sparisce quando la trappola è consumata, per esempio un pavimento già crollato, o quando una leva o altro la spegne; se si
riaccende, torna. Resta sulle trappole che scattano all'arrivo di Lara e su quelle che si fermano solo mentre lei è lontana. Massi, muri
chiodati che avanzano e altre cose che si spostano non ce l'hanno. Anche la T si spegne con "Pericoli".

Le botole sono una cornice chiara finché sono chiuse, e allora ci si cammina sopra come su ogni pavimento, verde quando sono aperte. Il
simbolo in mezzo dice che cosa le apre.

Gli oggetti che Lara ha visto e non ha ancora raccolto hanno un simbolo quadrato: chiavi, pezzi, armi, medikit, munizioni e torce.
Spariscono quando li raccoglie, e compaiono anche quelli lasciati dai nemici. Si spengono con "Oggetti".

Tasti, angolo, dimensione, area mostrata e distanza di vista si cambiano nella pagina "Mappa" del menu; senza menu, in
`mods\map.ini`.

## La mappa e i salvataggi

La mappa si salva insieme alla partita. Se carichi un salvataggio, anche dopo la morte di Lara, torna com'era in quel momento, leve
e segnalini compresi; ciò che hai visto o segnato dopo l'ultimo salvataggio si perde, come il resto. Una nuova partita o un livello ricominciato partono
vuoti e non toccano le mappe degli altri salvataggi.

I salvataggi del gioco vengono solo letti: la mod non li apre e non li cambia mai. Le mappe sono file suoi in `mods\map`, uno per
salvataggio. Se un salvataggio non c'è più (di solito perché ne hai fatto un altro sopra), la sua mappa viene messa da parte e
cancellata dopo una settimana; se nel frattempo ricompare, torna anche la mappa. La pulizia si fa al primo livello di ogni avvio e dopo
ogni salvataggio.

I salvataggi fatti prima della 1.5 non hanno una mappa propria: usano quella che la versione precedente teneva per il livello, se
c'è, e ne avranno una dal salvataggio successivo. Fino alla 1.7 la mappa segnava anche cose dietro porte e botole chiuse: caricando
quei salvataggi spariscono da sole, finché Lara non le vede davvero.

## Lingue

È tradotta nelle 20 lingue del gioco e segue quella scelta lì, anche se la cambi mentre giochi. I nomi dei livelli sono quelli
ufficiali, letti dai file del gioco. I testi sono in `lang\`, un file per lingua con righe `inglese = traduzione`, e finiscono
nella DLL quando la compili. Le traduzioni non sono ancora state rilette da chi parla quelle lingue.

## Compilare

Serve solo PowerShell 7.

    .\build.ps1          # crea map.dll in dist\1\mods, dist\2\mods e dist\3\mods
    .\build.ps1 -Test    # la crea ed esegue le prove

Il compilatore è quello di `tr-mod-loader`, se quella repository è nella cartella accanto e l'ha già scaricato; altrimenti
viene scaricato in `.toolchain\` (circa 180 MB, 700 su disco). Non installa nulla: per toglierlo basta cancellare la cartella.

Le prove lavorano su copie in `build\run-...`; la cartella del gioco viene solo letta. Se il gioco c'è, la mappa viene provata
su alcuni livelli veri di ogni gioco (le immagini finiscono in `build\run-...\map-1-LEVEL1`, `map-2-WALL`,
`map-3-JUNGLE`...) e i pavimenti di tutti i livelli vengono confrontati con quelli che calcola il gioco.
Se c'è anche il loader compilato, la mod viene caricata lì dentro. Quello che manca viene saltato.

In `dist` c'è una cartella per gioco, come nel gioco. Oggi la DLL è la stessa nelle tre: riconosce da sola in quale gioco si
trova. Se un giorno servisse una versione dedicata a uno solo, il suo posto c'è già.

`sdk\` è una copia di quella del loader, così la mod si compila da sola. Per aggiornarla, con le due repository affiancate:
`.\tools\update-sdk.ps1`. Una mod compilata con un SDK più nuovo del loader installato non parte, e il menu lo dice.

## Pubblicare una versione

1. Cambia la versione in `src\map.cpp` (`TRML_MOD`), in `src\map.rc` (due volte) e in questo README ("Versione ..."): se non coincidono, `build.ps1` si ferma e lo dice.
2. Prova con `.\build.ps1 -Test` e nel gioco: su GitHub il gioco non c'è, e le prove che ne hanno bisogno vengono saltate.
3. Fai il commit e il push su `main`.

GitHub compila, esegue le altre prove e pubblica la versione tra le [Release](../../releases), con il tag `v<versione>`, lo zip di
`dist` e l'elenco dei commit dalla versione precedente. Un push che non cambia la versione non pubblica nulla. Il lavoro è in
[release.yml](.github/workflows/release.yml); lo stesso zip si fa qui con `.\tools\package.ps1`, che lo mette in `build\`.

## Cartelle

| | |
|---|---|
| `src` | la mod; gli indirizzi dei giochi sono in `games.h` |
| `lang` | le traduzioni |
| `sdk` | l'interfaccia con il loader |
| `tests` | le prove |
| `tools` | il compilatore, il controllo delle traduzioni, la versione e lo zip, `update-sdk.ps1` |

## Crediti

L'ispirazione viene da [Tomb Raider Remastered Remastered](https://github.com/linerec/tr1-remastered-remastered) di
[linerec](https://github.com/linerec): da lì arrivano la mappa e la minimappa, che qui sono diventate una mod a sé, e gli indirizzi di Tomb Raider I.
Grazie per averlo pubblicato come progetto open source.

## Licenza

MIT. La mappa e gli indirizzi del gioco derivano da Tomb Raider Remastered Remastered di linerec (MIT).
