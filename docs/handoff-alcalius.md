# Traspaso: Switch Hero Alcalius Edition (0.5.0)

Nota para continuar el proyecto en un chat nuevo. Estado al 8 de diciembre de 2026.

## Qué es
Fork de R-drg/switch-hero (homebrew de Switch, C++17 + SDL2), retocado por Alcalius.
La edición se llama **Alcalius Edition**, versión **0.5.0** (antes "Mixtape Edition" 0.4.1).
Créditos: Switch Hero by R-drg · career & stage by RBonaldi · Alcalius Edition.

## Dónde está el código
- Rama `mixtape-ui` de este repositorio. Todos los commits de abajo son locales
  hasta que se suban al fork de Alcalius en GitHub (Alcalius/switch-hero).
- Para subirlos: clonar fresco el fork en GitHub Desktop, copiar este repo encima o
  traer esta rama, y hacer push. Nunca forzar push. Descartar cambios de permisos
  (file mode) en `tools/*.sh` que GitHub Desktop en Windows marca como cambios.
- No incluir partidas guardadas en la distribución (`settings.cfg`, `band-*.cfg`,
  `library.cache`): son del usuario.

## Compilar y probar
- Escritorio: `cmake --build build --parallel 8`, `ctest --test-dir build` (12 pruebas).
- Switch: `docker run --rm -v "$PWD:/work" -w /work devkitpro/devkita64:latest bash -lc 'bash tools/build-switch.sh'`
  → `build-switch/switch-hero.nro`.
- Capturas sin consola: `xvfb-run` + `--screenshot FILE.bmp` con `SWITCH_HERO_OPEN=`
  menu | library | select | career | shop | character | slots | options | lobby |
  battle | sections | download | welcome | calibrate | multi.
  Partida: `--smoke --screenshot`; `SWITCH_HERO_HUDTEST=1|power|pause|results|sections`
  viste el final de la corrida para capturas del HUD.
- Las notas (gemas) se hornean: cambiar `gem3d::render()` en `src/look.cpp`, subir
  `RenderVersion` y correr `switch-hero --bake-gems assets/gems.bin`.
- Fuentes: `python3 tools/make_fonts.py` (Big Shoulders Display Black, Barlow
  Condensed SemiBold y Bold Italic → `assets/fonts/*.font`).
- Arte del menú: `tools/menu-art/` (Playwright). `gen_iso.py` hace el tocadiscos
  isométrico; `look::deck::project()` en `src/look.cpp` es la misma proyección.

## Lo que se hizo en 0.5.0 (rediseño premium)
- Tipografía nueva en todo el juego; paneles de cristal oscuro, fondo de luces de
  escenario, listas numeradas con degradado dorado, píldoras y chips
  (kit en `src/main.cpp`: label, header, pill, chip, libraryChip, rows, cover, menu).
- Partida: notas en cápsula con tapa cromada, botones de traste en cápsula, tema
  de highway NEON STAGE (por defecto) con medidores de rock y star power en los
  rieles, HUD nuevo (tarjeta de canción, puntaje, anillo multiplicador, progreso
  de canción y estrellas, avisos de racha grandes), fuego más bajo.
- Menú principal: tocadiscos isométrico pre-renderizado (`assets/menu/`), disco
  girando con texto curvo, brazo en 3D dibujado en código que baja y recorre el
  disco, botones en relieve, logo inclinado, biblioteca y jugadores conectados.
- Lista de canciones, instrumento/dificultad, pausa y resultados rehechos a mano.
- Resto de pantallas con el estilo nuevo vía las piezas compartidas (card, plate,
  tape, highlight, sticker, wall).
- Imagen limpia: líneas y granulado ahora son la opción "Old TV filter", apagada.
- Tienda y creador: sin público, zapatos con talón y puntera, camisa sin parpadeo.
- Multijugador en portátil hasta 4, Batalla en la página de multijugador, menús
  con stick y con cualquier control.

## Pendiente
1. Que Alcalius pruebe el último .nro en su Switch.
2. Opcional: rehacer a mano pantallas que conservan acomodo viejo (casetes de
   guardado como tarjetas con el guitarrista, pantalla de carrera y aviso del
   promotor, lobby, opciones), siguiendo las maquetas "Etapa 3" del lienzo de
   diseño (artefacto "Switch Hero — Estilos de menú").
3. Pantalla dividida de multijugador: aún usa sus medidores anteriores.
4. Subir a GitHub y crear el release v0.5.0; actualizar README (sección de
   novedades, capturas) y el zip de distribución (`switch-hero-0.5.0-alcalius.zip`
   con .nro, `songs/First-Light`, INSTALL.txt y LICENSE.txt).
5. Guitarras: cuando Alcalius compre una guitarra de Wii (con Wiimote original),
   preparar MissionControl con el parche de `integrations/missioncontrol/` y
   probar con Options → Controls → Controller test. Una guitarra PS3/PC con
   receptor USB solo podría funcionar con sys-con y sin garantía.

## Preferencias de Alcalius
- Escribe en español; le gusta ver maquetas antes de implementar.
- Estilo propio, premium, no realista; nada que se vea "hecho por IA" obvio.
- No crecer el juego en funciones hasta tener retroalimentación real; sí pulir.
