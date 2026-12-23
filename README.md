# Genesys Deckbuilder

Minor client modifications to support the Genesys banlists in the EDOPro deckbuilder.

![client.png](client.png)

1. Support for point-based banlists
2. Point costs are displayed on each card
3. The total point cost of the deck is maintained on the top right of the screen
4. ATK/DEF filters are compressed together in a single Stats label
5. New points filter, with 2 independent inputs to achieve conditions of the type `A < x < B`

## Download

Vai alla pagina [Releases](../../releases) di questo repository e prendi
l'ultimo tag pubblicato.

<!-- artifacts:start -->
Ogni release allega questi file (generato da
`tools/release/artifacts.json`, non modificare a mano qui sotto):

- **`Fedelex-Setup-Windows.exe`** (Windows, da scaricare a mano; release pubblica)
  Installatore Windows (Inno Setup, per utente in %LOCALAPPDATA%\Fedelex, senza amministratore): porta il client, texture e font dell'interfaccia e le licenze. SmartScreen puo' avvisare finche' l'eseguibile non e' firmato con un certificato.
- **`Fedelex-Setup-Linux.run`** (Linux, da scaricare a mano; release pubblica)
  Installatore Linux in un file solo (makeself): installa sotto $HOME senza sudo e lancia install.sh. Serve renderlo eseguibile (chmod +x) o aprirlo con doppio clic dove il sistema lo permette.
- **`Fedelex-Android.apk`** (Android, da scaricare a mano; release pubblica)
  Client Android: APK firmato, da installare a mano la prima volta (serve consentire l'installazione da questa fonte). Stessa chiave e stesso contenuto di fedelex-android.apk del canale degli aggiornamenti.
- **`edopro-custom-linux-x64.zip`** (Linux, SOLO per l'aggiornatore integrato — non scaricarlo a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Stesso eseguibile Linux di sopra, impacchettato nel solo formato che il ClientUpdater integrato sa installare da solo (ZIP). Non scaricarlo a mano: e' per il manifesto di aggiornamento firmato.
- **`edopro-custom-windows-x86.zip`** (Windows, SOLO per l'aggiornatore integrato — non scaricarlo a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Stesso eseguibile Windows di sopra, impacchettato nel solo formato che il ClientUpdater integrato sa installare da solo (ZIP). Non scaricarlo a mano: e' per il manifesto di aggiornamento firmato.
- **`ygoprodll`** (Linux, SOLO per il launcher — non scaricarlo a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Simulatore Linux nudo, letto dal launcher (launcher_files del manifesto firmato): confrontato per hash e installato sotto bin/. Non scaricarlo a mano.
- **`ygoprodll.exe`** (Windows, SOLO per il launcher — non scaricarlo a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Simulatore Windows nudo, SOLO per il launcher (D244, ALLEGATI_LAUNCHER): confrontato per hash e installato da fedelex-launcher sotto bin/. Non scaricarlo a mano: non ha licenze ne' istruzioni allegate.
- **`fedelex.conf`** (Linux, SOLO per il launcher — non scaricarlo a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Le stringhe di questo fork (etichette del filtro punti), SOLO per il launcher (D244, ALLEGATI_LAUNCHER, role 'strings'): installa sia su Linux che su Windows, il campo 'sistema' qui sopra e' nominale. Non scaricarlo a mano.
- **`fedelex-android.apk`** (Android, SOLO per l'aggiornatore integrato — non scaricarlo a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  APK Android letto dall'aggiornatore (manifesto firmato, os "android"). Stesso file di Fedelex-Android.apk del canale pubblico. Gli aggiornamenti sono accettati da Android solo se firmati con la stessa chiave: non cambia mai.
- **`ygoprodll.debug`** (Linux, da scaricare a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Informazioni di debug del simulatore Linux (FASE 66, D247 punto 6), staccate dal binario distribuito per farlo scendere da 67 a ~10 MB. Non serve per giocare: scaricalo solo se devi leggere un crash con gdb (va messo accanto al binario che e' andato in crash, stesso nome con .debug).
- **`SHA256SUMS`** (tutti i sistemi, da scaricare a mano; canale degli aggiornamenti (repo fedelex-aggiornamenti))
  Hash SHA-256 degli altri allegati di questo canale. Per verificare: `sha256sum -c --ignore-missing SHA256SUMS`.
<!-- artifacts:end -->

Le istruzioni d'installazione per ciascun file sono nel `LEGGIMI.txt` dentro
il pacchetto stesso (dove esiste) o nella sezione **Installation** sotto.

## Installation

Every mentioned path is relative to your preexisting edopro installation (the folder where you have your `EDOPro` executable).

- Generate the banlist file and move the generated `genesys.lflist.conf` inside `/lflists`.

```bash
python3 generate_genesys_banlist.py
```

- Add the these lines to `/config/strings.conf`:

```
!system 3315 Points:
!system 3316 Stats:
```

- Compile this project following the official [instructions](https://github.com/edo9300/edopro/wiki/1.-Prerequisites), except for the repository you're cloning:

```bash
git clone https://github.com/efinauri/edopro.git edopro_genesys
cd edopro_genesys
git submodule update --init --recursive
./travis/install-premake5.sh windows|linux|osx
```

- Take the `ygoprodll` executable and place it in the same directory as the `EDOPro` executable.

## Maintaining the banlist

You can rerun the script every time the official [cardlist](https://registration.yugioh-card.com/genesys/CardList/) updates.

Pay attention to the script ouput, as it lists the cards that could not be matched against EDOPro's current card database.
For example, at the time of writing, DOOD is still not promoted as a TCG set, and as such the cards from that set with a point cost cannot be automatically added:

```
[!] 2 cards were not found in the database:
  - Dominus Spiral 10
  - K9-04 Noroi 10
```

If you need to modify it manually, you can add entries in the form of `<card id> <maximum copies> <point cost>`. Here's the first lines of a Genesys banlist for reference:

```
!Genesys
21044178 3 100
9464441 3 20
62320425 3 50
38811586 3 33
[...]
```
