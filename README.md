# PALMO

**Una galassia di mondi vivi, tra le tue mani.** Gioco VR per Meta Quest, con controller o a mani nude, nella tua stanza o nel cosmo.

![Una galassia di mondi vivi](docs/galassia.jpg)

Si apre un portale nell'aria e ne esce un pianeta spento, grande come un melone. Lo prendi, lo giri, e lo riporti in vita: una nuvola tenuta sopra la terra fa piovere, il sole si sposta con la mano. Crescono boschi, villaggi, fari, balene.

Poi lo **schiacci tra le mani**, e il mondo prende il suo posto in una galassia. Lì un pizzico nel vuoto ne fa nascere un altro, spoglio, e tocca a te farlo crescere. Ogni mondo resta: lo allarghi con due mani e ci sei di nuovo dentro.

- **Il clima lo decide la stella.** Vicino è deserto o lava, in mezzo giungla e oceani, lontano pini e ghiaccio. Spostando un mondo, le sue piante cambiano sotto i tuoi occhi.
- **La vita si trapianta.** Pizzica un bosco, tiralo via, posalo altrove. I mondi più vivi mandano semi da soli.
- **Dove la vita è piena spunta una pianta più grande del pianeta**, e due mondi vicini si tengono con un ponte di rami.
- **Premi piano due mondi uno contro l'altro**: diventano uno solo, con piante che prima non esistevano.
- **Ogni mondo ha la sua voce.** Il clima sceglie lo strumento, la vita il numero di note, l'orbita quanto acute.
- **Le lune muovono il mare**, e di notte aprono fiori che altrimenti non si vedono.

![La natura cresce davvero](docs/natura.jpg)
![Nebulose e costellazioni](docs/nebulosa.jpg)

Nella **nebulosa** il gas si muove con le mani: stringilo in un pugno e nasce una stella del colore che hai mescolato. Le **costellazioni** le disegni tu, col dito, sul fondo del cielo. E se stringi tutta la galassia tra i pugni ti resta in un palmo: puoi crearne altre.

## Installare

Scarica `palmo-0.1.2.apk` dalle [Releases](../../releases), poi con SideQuest oppure:

```
adb install -r palmo-0.1.2.apk
```

Nel visore: Libreria → Origini sconosciute → **Palmo**. Serve la modalità sviluppatore.

Senza visore: `palmo-browser.html` (sempre nelle Releases) è lo stesso gioco in un solo file, da aprire nel browser e giocare col mouse.

## Comandi

**I pulsanti sono nel palmo sinistro:** gira la mano verso di te e compaiono. Si premono con l'indice destro. Con i controller li apre anche A, B, X o Y.

Per il resto c'è una regola sola: **le dita toccano la vita, la mano intera porta.**

| Gesto | Cosa fa |
|---|---|
| Pugno (impugnatura) su un mondo | lo prende e lo sposta |
| Pizzico (grilletto) su un mondo | lo fa girare; tirando via stacca un pizzico di bosco |
| Due mani su un mondo | allargandole si entra, schiacciandolo si torna nella galassia |
| Pizzico nel vuoto, nella galassia | nasce un mondo; breve e accanto a un altro, nasce una luna; lunghissimo, una stella |
| Un mondo per mano, premuti piano | si incrociano |
| Due pugni nel vuoto, da stringere | tutta la galassia in un palmo |
| Pugno nel vuoto, girando il polso | il tempo corre, rallenta o si ferma |
| Battere le mani | temporale |
| Un dito che gira in tondo sopra un mondo | ciclone, che porta in giro i semi |
| Dita che si sfregano sopra un mondo, come col sale | neve |
| Palmo accostato a un mondo | gli fa buio, e il bosco si accende |

Il pulsante GESTI li ripete uno alla volta. Nel browser: clicca e trascina, e usa la rotella per entrare e uscire dai mondi; il temporale, la neve, il buio, la manopola del tempo, i trapianti e gli incroci sono solo nel visore.

Si gioca da seduti o in piedi, senza spostamenti artificiali: non dà nausea. Tutto si salva da solo. I mondi delle versioni precedenti si riaprono, e quelli schiacciati in passato tornano come pianeti, con le loro terre.

## Stato reale: cosa è stato provato

| Cosa | Come | Esito |
|---|---|---|
| Mondo, prese, meteore, comfort, una partita intera | prove automatiche con una mano simulata | ✅ |
| Ogni gesto della tabella qui sopra | prove automatiche con controller finti e mani nude finte, dito per dito | ✅ |
| Crescita, climi, trapianti, incroci, ponti, maree, musica, nebulosa, costellazioni, più galassie | prove automatiche | ✅ |
| Salvataggi delle versioni precedenti | prova automatica: stesso mondo, vecchi mondi recuperati con le stesse terre | ✅ |
| Audio sintetizzato | prove automatiche su volume e distorsione | ✅ |
| Grafica | vista nel browser (WebGL2) e su Android 14 (emulatore, modalità schermo) | ✅ |
| Strato OpenXR (due occhi, controller, mani, passthrough, pausa, ricentraggio, uscita) | contro un runtime finto che controlla ogni chiamata | ✅ |
| Quest 3S: versione 0.1.1 | sul visore, giocata da una persona; 72 Hz senza fotogrammi persi a visore fermo | ✅ |
| **Quest 3S: versione 0.1.2** | – | ❌ **non ancora verificata sul visore** |
| Quest 2, 3, Pro | – | ❌ **non ancora** |

Da misurare sul visore: fluidità con molti mondi e dentro la nebulosa, quanto bene le telecamere riconoscono i gesti veri, distanza e grandezza dei pulsanti nel palmo. Il gioco scrive un piccolo diario nel log (`adb logcat -s PALMO`): cosa prendono le mani, quali gesti riconosce, quanto c'è da disegnare.

## Com'è fatto

C++17, OpenXR e OpenGL ES 3. Nessun motore, nessun file grafico o sonoro: modelli, cieli, lettere, musica ed effetti nascono dal codice. L'APK pesa 0,8 MB.

| File | |
|---|---|
| `src/game.cpp` | il mondo in mano: 10 242 celle con acqua, luce e vita |
| `src/worlds.cpp` | climi, crescita, meteo, trapianti; il passaggio tra mondo grande e piccolo |
| `src/galaxy.cpp` | orbite, incroci, semi, ponti di rami, orchestra |
| `src/hands.cpp`, `src/gestures.cpp` | cosa fanno le mani, i pulsanti nel palmo, il meteo coi gesti |
| `src/sky.cpp` | nebulosa, costellazioni, galassie viste da fuori |
| `src/save.cpp` | salvataggi, compresi quelli delle versioni vecchie |
| `src/render.cpp`, `src/meshes.cpp` | shader e modelli |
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
