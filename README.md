# PALMO

**Un mondo nel palmo della mano.** Gioco VR per Meta Quest, con controller o a mani nude, nel cosmo o nella tua stanza.

![Gli abitanti vengono a conoscerti](docs/finale.jpg)

Davanti a te galleggia un pianeta spento, grande come un melone. Lo prendi, lo giri, e lo riporti in vita:

- **Afferra una nuvola** e tienila sopra la terra: piove. Le nuvole si ricaricano sul mare.
- **Sposta il sole**: la vita cerca acqua e luce. Troppo vicino, però, brucia.
- Crescono prati, boschi, palme. Poi arrivano villaggi, barche, balene, mongolfiere, fari che girano nella notte.
- **Prendi le meteore al volo**, poi apri la mano sul mondo: polvere di stelle, e tutto fiorisce. Oppure dalle uno schiaffo.
- Se te ne prendi cura abbastanza, qualcuno laggiù si accorge di te.
- **Schiaccia il mondo tra le mani** per un Big Bang e uno nuovo. Quelli completati restano a brillare in cielo.

C'è anche un segreto. Riguarda la luna.

![Notte](docs/notte.jpg)
![Ogni mondo ha i suoi colori](docs/mondi.jpg)

## Installare

Scarica `palmo-0.1.1.apk` dalle [Releases](../../releases), poi con SideQuest oppure:

```
adb install -r palmo-0.1.1.apk
```

Nel visore: Libreria → Origini sconosciute → **Palmo**. Serve la modalità sviluppatore.

Senza visore: `palmo-browser.html` (sempre nelle Releases) è lo stesso gioco in un solo file, da aprire nel browser e giocare col mouse.

## Comandi

| | Controller | Mani nude | Browser |
|---|---|---|---|
| Afferrare | grilletto o impugnatura | pizzico o pugno | clicca e trascina |
| Girare / spostare il mondo | afferralo | afferralo | trascinalo |
| Ingrandirlo, rimpicciolirlo | afferralo con due mani | idem | – |
| Big Bang | schiaccialo con due mani e tieni premuto | idem | – |
| Stanza ↔ cosmo | B / Y, oppure l'anello in basso a destra | l'anello | – |

Si gioca da seduti o in piedi, senza spostamenti artificiali: non dà nausea. Il mondo si salva da solo.

## Stato reale: cosa è stato provato

| Cosa | Come | Esito |
|---|---|---|
| Simulazione, prese, meteore, salvataggio, Big Bang, comfort | prove automatiche, compresa una partita intera giocata da una mano simulata | ✅ |
| Audio sintetizzato | prove automatiche su volume e distorsione | ✅ |
| Grafica | vista nel browser (WebGL2) e su Android (emulatore) | ✅ |
| Strato OpenXR (due occhi, controller, mani, vibrazione, passthrough, pausa, ricentraggio, uscita) | contro un runtime finto che controlla ogni chiamata | ✅ |
| Installazione, avvio, tocco, pausa e ripresa dell'APK | emulatore Android 14, modalità schermo | ✅ |
| Quest 3S: avvio, immagine nei due occhi, partita vera | sul visore, giocata da una persona | ✅ |
| Quest 3S: 72 Hz senza fotogrammi persi | misurato con la 0.1.0, a visore fermo | ✅ |
| Quest 3S: 90 Hz (richiesti dalla 0.1.1) | – | ❌ **non ancora misurati** |
| Quest 2, 3, Pro | – | ❌ **non ancora** |

Da misurare sul visore: 90 Hz durante il gioco, distanze a portata di mano, precisione del pizzico, passthrough. Il gioco scrive un piccolo diario nel log (`adb logcat -s PALMO`): quando vede le mani, cosa prendono e cosa mancano.

## Com'è fatto

C++17, OpenXR e OpenGL ES 3. Nessun motore, nessun file grafico o sonoro: modelli, cieli, lettere, musica ed effetti nascono dal codice. L'APK pesa 0,7 MB.

| File | |
|---|---|
| `src/game.cpp` | simulazione e regole: 10 242 celle con acqua, luce e vita |
| `src/render.cpp` | shader e modelli |
| `src/audio.cpp` | sintetizzatore, musica che si riempie man mano che il mondo vive |
| `src/xr.cpp` | OpenXR: occhi, mani, controller, passthrough |
| `src/main_android.cpp`, `src/main_web.cpp`, `src/flat.cpp` | ingressi per visore, browser e schermo |
| `tests/` | prove di gioco e runtime OpenXR finto |

### Compilare

Servono Python 3, un JDK e l'SDK Android con NDK (niente Gradle). Per browser e prove serve Emscripten: va bene quello incluso nel modulo WebGL di Unity.

```
python tools/build.py apk      # dist/palmo-<versione>.apk
python tools/build.py web      # build/web/index.html
python tools/build.py test     # prove di gioco
python tools/build.py xrtest   # build/xrtest/index.html, da aprire nel browser
```

L'APK è firmato con la chiave di debug Android del PC che compila: per aggiornare il gioco senza disinstallarlo, usa sempre la stessa (o imposta `PALMO_KEYSTORE`).

## Componenti di terzi

Loader e header [OpenXR](https://github.com/KhronosGroup/OpenXR-SDK) di Khronos, licenza Apache 2.0 (`third_party/openxr/LICENSE`).
