# FPS Unlock

Plugin de [Aroma](https://aroma.foryour.cafe) para Wii U que quita el límite de fps de un juego y muestra los
fps reales en pantalla.

*English: [README.md](README.md)*

## Qué hace

Se abre dentro del juego con **L + cruceta abajo + Menos** → *FPS Unlock*. El modo se recuerda por juego.

| Modo | Efecto |
|---|---|
| Original (no tocar) | El juego como es (viene puesto) |
| 30 fps reales | Sin sincronización vertical y nunca por encima de 29,97. Para juegos de 30 fps: si una imagen tarda de más, baja a 28 o 25 en vez de caer a 20. Un juego de 60 fps puede ir a cámara lenta |
| 60 fps con vsync (desde la 0.5) | Sin cortes. Para juegos de 30 fps poco exigentes: una imagen que llega tarde espera al siguiente refresco de la tele. Con unas pocas tardías la media baja algo (a 50, por ejemplo); si lo son casi todas, según el juego puede caer a 30 o a 20. No sale en *Breath of the Wild* |
| Tope de 60 fps | Sin sincronización vertical y nunca por encima de 59,94. Si el juego da 25, salen 25 |
| Sin límite | Sin sincronización y sin tope: se ve lo que de verdad da la consola |

La tele sigue a 60 Hz: por encima no se ven más imágenes, solo cortes (tearing). Los juegos cuya lógica va
ligada a los fps irán acelerados. **No lo uses jugando online.**

### Breath of the Wild (experimental, desde la 0.4)

En este juego el plugin ajusta además el reloj interno para que no vaya acelerado, y también *Sin límite* se queda en
60 fps. **En una consola solo se ha probado un rato**, con la versión europea: haz copia de tu partida. Hace falta la
v208. Con el tope de 60, la primera partida dio 35 fps de media en 7 minutos; *30 fps reales* evita además las caídas a
20 del juego original.

Se sabe que por encima de 30 fps los temporizadores del sonido (por ejemplo, los fundidos) van rápidos, y que algunas
cosas avanzan lo mismo en cada imagen sea cual sea la velocidad, entre ellas algunos personajes que recorren caminos;
puede haber más. Si el plugin no reconoce el reloj, no cambia nada. Si una sesión no dura unos 5 minutos ni se cierra
con normalidad, la siguiente empieza en *Original*.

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

### Breath of the Wild sin parchear el juego

1. **El juego ya sabe hacerlo.** La [descompilación pública](https://github.com/zeldaret/botw) de la versión de
   Switch documenta en su motor un reloj de paso variable (`ksys::VFR`): guarda cuántos refrescos dura cada imagen y
   una proporción respecto a los 30 fps de diseño.
2. **Encontrarlo.** El objeto contiene 18 punteros hacia sí mismo. El plugin recorre la memoria del juego un poco en
   cada fotograma hasta dar con esa forma. En el ejecutable v208 europeo las posiciones son las esperadas, y en el juego
   en marcha en Cemu solo hay una coincidencia, la correcta.
3. **Ajustarlo.** Una vez por fotograma se escribe la proporción medida. No se modifica ninguna instrucción. La interfaz
   solo entiende refrescos enteros, así que se reparten para que la media sea exacta: a 45 fps, 1, 1, 2, 1, 1, 2...
   Por encima de 60 fps no hay reparto posible, y por eso el tope.
4. **El límite de 30.** En cada fotograma, el juego repite `GX2WaitForVsync` y `GX2GetSwapStatus` hasta que se ha
   mostrado todo lo entregado. El plugin intercepta las dos: se salta la espera y responde que no queda nada pendiente.
5. **Medido con el juego en Cemu**, escribiendo el reloj desde fuera porque Cemu no carga plugins:
   - Durante el arranque, a 60 fps: sin ajustar, los 8 contadores observados iban al doble; ajustado, 5 volvieron a su
     ritmo. Los otros 3 son del sonido.
   - Durante el arranque, a 45 fps: el juego y la interfaz van a su velocidad, con menos de un 1 % de error.
   - En la partida, imponiendo el paso de 20, 30 y 60 fps (el PC de pruebas solo daba unos 13): el salto de Link dura
     siempre 0,40 s de juego y su carrera va siempre a 5,56 m/s. Con el paso de 60 el salto sube un 7 % menos que con
     el de 30.
6. **Lo que queda.** El sonido recorta la proporción a un mínimo de 1. Las dos formas encontradas de evitarlo se han
   descartado: cambiar los fps de diseño del reloj, que otras partes usan para pasar segundos a fotogramas, y bajar esa
   constante, que el sonido también usa para otras cosas.

En privado se probó antes otra corrección, basada en el pack FPS++. **No está incluida**: ni su código ni sus
direcciones, porque sus autores no permiten redistribuirlo, ni partes de él, sin permiso.

## Compilar

Con devkitPro instalado, desde su terminal MSYS2: `./compilar.sh`. Descarga y compila dentro del proyecto las
versiones fijadas de las librerías. Pruebas, contra un juego simulado: `make` en `tests/vfr` (sin emulador), y `make`
en `tests/cemu` seguido de `verificar.ps1 -Cemu <carpeta>`.

## Fuentes y créditos

- [cemu_graphic_packs](https://github.com/cemu-project/cemu_graphic_packs): cómo desbloquea fps Cemu.
- [zeldaret/botw](https://github.com/zeldaret/botw): cómo funciona el reloj de *Breath of the Wild*.
- [CodePatchPlugin](https://github.com/theawesomecoder61/CodePatchPlugin), de theawesomecoder61, inspirado en
  [CafeLoader](https://github.com/aboood40091/CafeLoader): parchear código en consola.
- [Aroma](https://github.com/wiiu-env/Aroma), [Wii U Plugin System](https://github.com/wiiu-env/WiiUPluginSystem)
  y [libnotifications](https://github.com/wiiu-env/libnotifications), de Maschell y colaboradores.
- [wut](https://github.com/devkitPro/wut) y [devkitPPC](https://devkitpro.org).

GPL-3.0-or-later ([LICENSE](LICENSE)); ver [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
