# FPS Unlock

Plugin de [Aroma](https://aroma.foryour.cafe) para Wii U que quita el límite de fps de un juego y muestra los
fps reales en pantalla.

*English: [README.md](README.md)*

## Qué hace

Se abre dentro del juego con **L + cruceta abajo + Menos** → *FPS Unlock*. El modo se recuerda por juego.

| Modo | Efecto |
|---|---|
| Original (no tocar) | El juego como es (viene puesto) |
| Tope de 60 fps | Sin sincronización vertical y nunca por encima de 59,94. Si el juego da 25, salen 25 |
| Sin límite | Sin sincronización y sin tope: se ve lo que de verdad da la consola |

La tele sigue a 60 Hz: por encima no se ven más imágenes, solo cortes (tearing). Los juegos cuya lógica va
ligada a los fps irán acelerados. **No lo uses jugando online.** *Breath of the Wild* no es compatible: en él
el plugin solo muestra los fps.

## Instalar

Copia `FpsUnlock.wps` (está en las [releases](../../releases)) a `sd:/wiiu/environments/aroma/plugins/` y
reinicia la consola. Está compilado con WUPS 0.9.1: si no aparece, actualiza Aroma.

## Medido en una consola real

*Minecraft: Wii U Edition*, del registro que escribe el plugin (`sd:/wiiu/fpsunlock.log`), con una versión de
prueba 0.2 que tiene el mismo código de fps. Mínimo y máximo son de ventanas de un segundo; las medias
incluyen menús y cargas.

| Modo | Tiempo | Media | Mínimo | Máximo |
|---|---|---|---|---|
| Original | 31 s | 57,9 | 14,8 | 62,0 |
| Tope de 60 | 9 s | 58,7 | 55,9 | 59,9 |
| Sin límite | 7 min | **111,5** | 61,7 | 328,5 |

## Cómo se descubrió

La investigación y el código se hicieron con [Claude](https://claude.com/claude-code) (una IA de Anthropic);
las pruebas en consola las hizo quien mantiene el repositorio.

1. **Cómo lo hacen los emuladores.** Cemu no tiene un desbloqueo general: los
   [graphic packs de la comunidad](https://github.com/cemu-project/cemu_graphic_packs) reescriben instrucciones
   PowerPC de cada juego. [CodePatchPlugin](https://github.com/theawesomecoder61/CodePatchPlugin) demostró que
   esos parches se pueden aplicar en una consola real.
2. **Una vía genérica.** En vez de buscar direcciones en cada juego, el plugin intercepta dos funciones de GX2
   con el [Wii U Plugin System](https://github.com/wiiu-env/WiiUPluginSystem): `GX2SetSwapInterval` (cuántos
   refrescos de la tele dura cada imagen, declarada en [wut](https://github.com/devkitPro/wut)) y
   `GX2SwapScanBuffers` (se llama una vez por fotograma; sirve para contar).
3. **Probar sin consola.** El plugin se ejecuta en [Cemu](https://cemu.info) con un Aroma simulado
   (`tests/cemu`).
4. **Lo que enseñó la consola.** El primer modo de 60 mantenía la sincronización y caía a menudo a 20 fps: un
   fotograma de poco más de 33 ms espera hasta los 50. El registro lo confirmó y se cambió por un tope con
   temporizador y sin sincronización.
5. **Menú HOME.** Sin sincronización, al volver del menú HOME la imagen a veces dejaba de refrescarse. Pasar a
   Original y volver lo arreglaba a mano, así que ahora el plugin lo hace durante 60 fotogramas. La causa no se
   conoce y el arreglo **aún no está confirmado en consola**.

También se probó en privado una corrección de velocidad para *Breath of the Wild* basada en el pack FPS++. **No
está incluida**: sus autores no permiten redistribuirlo, ni partes de él, sin permiso.

## Compilar

Con devkitPro instalado, desde su terminal MSYS2: `./compilar.sh`. Descarga y compila dentro del proyecto las
versiones fijadas de las librerías. Pruebas: `make` en `tests/cemu` y después `verificar.ps1 -Cemu <carpeta>`.

## Fuentes y créditos

- [cemu_graphic_packs](https://github.com/cemu-project/cemu_graphic_packs): cómo desbloquea fps Cemu.
- [CodePatchPlugin](https://github.com/theawesomecoder61/CodePatchPlugin), de theawesomecoder61, inspirado en
  [CafeLoader](https://github.com/aboood40091/CafeLoader): parchear código en consola.
- [Aroma](https://github.com/wiiu-env/Aroma), [Wii U Plugin System](https://github.com/wiiu-env/WiiUPluginSystem)
  y [libnotifications](https://github.com/wiiu-env/libnotifications), de Maschell y colaboradores.
- [wut](https://github.com/devkitPro/wut) y [devkitPPC](https://devkitpro.org).

GPL-3.0-or-later ([LICENSE](LICENSE)); ver [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
