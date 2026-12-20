<p align="center"><img src="docs/images/icon_blue.png" width="128" alt="Faro"></p>

<h1 align="center">Faro</h1>
<p align="center"><b>Cuánto te queda de tu plan de Claude, en cada equipo que usas.</b></p>

<p align="center"><a href="README.md">English</a> · <b>Español</b> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/widget_es.png" width="460" alt="El widget de Faro con tres equipos"></p>

Gabriel Castiglia · versión 1.2.5 · GPL-2.0-only

> **Hecho para Windows 10 (versión 1809 o posterior) y Windows 11, solo x64; probado en Windows 11 Pro.**
> Faro no está hecho ni avalado por Anthropic. Lee el uso a través de un endpoint que Anthropic no documenta (el que
> usa el propio Claude Code para `/usage`), que puede cambiar o desaparecer sin aviso; si pasa, Faro lo dice y no
> muestra nada hasta que una versión nueva lo siga.

Faro es un pequeño widget de escritorio que muestra, para cada equipo de su lista, cuánto se usó del plan de Claude con
sesión iniciada allí: la sesión de 5 horas, la semana y el límite semanal de un modelo cuando el plan lo tiene (Fable,
por ejemplo). Mide este equipo directamente y otros equipos por SSH (Windows, Linux o macOS), cada pocos minutos, y el
orden de los equipos en el widget lo eliges tú. Su interfaz está en inglés, español y japonés, con ocho temas de
color. Versión para Linux: [github.com/Gabriel-Castiglia/faro-linux](https://github.com/Gabriel-Castiglia/faro-linux).

## Qué muestra el widget

- **Un bloque por equipo**, en el orden de la lista de la configuración: su nombre y su plan (Pro, Max 5x, Team 5x...).
- **Sesión 5 h:** cuánto se usó de la ventana de 5 horas en curso y cuándo se reinicia. «Sin sesión abierta» cuando no
  hay ninguna en marcha.
- **Semana:** cuánto se usó del límite semanal y cuándo se reinicia.
- **Una fila por cada modelo con un límite semanal propio**, cuando el plan lo tiene: Fable, por ejemplo.
- **Los dos anillos:** afuera la semana, adentro la sesión, con el porcentaje de la sesión en el centro. Verde por debajo
  del 50 %, ámbar desde el 50 %, rojo desde el 80 %.
- **La línea de estado:** cuándo se midieron los números; por qué falló la última medición (los números de arriba son
  entonces los últimos buenos); y, con tres días de anticipación, que el inicio de sesión de Claude Code en ese equipo
  está por vencer, con lo que hay que ejecutar allí (`claude auth login`).
- **El indicador de pings**, en la cabecera: un punto verde y la hora del próximo ping de sesión (con el día si no es
  hoy), o un punto gris y «ping apagado». Un clic abre [Pings de sesión](#pings-de-sesión).
- **La cabecera:** Medir ahora, Configuración, Ocultar (al área de notificación) y Cerrar, que termina Faro. Al pasar el
  puntero por un botón, dice cuál es.

El widget se puede arrastrar a cualquier lugar: cualquier parte que no sea un botón lo mueve, y Faro vuelve a abrirse
ahí. Un clic derecho abre su menú; el ícono del área de notificación abre el mismo menú, y un clic en él muestra u
oculta el widget.

## Descargar e instalar

- **Instalador:** `Faro-Setup-<versión>.exe` desde [Releases](https://github.com/Gabriel-Castiglia/faro-windows/releases/latest).
  Pregunta su idioma (inglés, japonés o español), instala solo para tu usuario sin permisos de administrador (la
  primera página ofrece también todos los usuarios) y agrega Faro y la guía de usuario al menú Inicio, y un acceso en
  el escritorio que puedes desmarcar. Faro arranca en el idioma elegido para el instalador, y arranca con Windows (la
  configuración puede cambiarlo).
- **Desinstalar:** Configuración → Aplicaciones → Aplicaciones instaladas → Faro → Desinstalar. Cierra Faro, quita todo
  lo que instaló y el arranque con Windows, y pregunta si borrar también tu configuración.
- **Portable:** copia `faro.exe` con un `faro.ini` vacío al lado (un pendrive, una carpeta compartida); la configuración
  queda en ese archivo. Una copia portable no se actualiza sola ni se inicia con Windows.
- **Guías de usuario** (PDF; Word en [`docs/`](docs)): [English](docs/faro_guide_en.pdf) ·
  [Español](docs/faro_guide_es.pdf) · [日本語](docs/faro_guide_ja.pdf). El instalador instala la de su idioma.

## Equipos

El primer arranque muestra este equipo. **Configuración → Agregar...** agrega otro; **Editar...** (o un doble clic)
cambia uno; **Subir** y **Bajar** fijan el orden en el widget; **Quitar** lo saca de la lista.

<p align="center"><img src="docs/images/settings_es.png" width="560" alt="La ventana de configuración"></p>

<p align="center"><img src="docs/images/editor_es.png" width="460" alt="Edición de un equipo al que se llega por SSH"></p>

- **Este equipo:** Faro ejecuta aquí un pequeño script, en Windows PowerShell. Claude Code tiene que tener la sesión
  iniciada aquí con una cuenta de Claude (Pro, Max o Team), como queda cuando `claude` entra con tu suscripción.
- **Otro equipo, por SSH:** su nombre o dirección IP, el usuario (vacío: el tuyo), el puerto y un archivo de llave
  (vacío: tu llave de siempre). Faro usa el cliente OpenSSH que trae Windows, con una llave sin frase de contraseña o ya
  cargada en el agente de OpenSSH: `ssh usuario@equipo` ya tiene que entrar sin preguntar nada. La primera conexión a
  un equipo guarda su llave de host, y una llave que cambie después se rechaza. Ese equipo necesita Claude Code con la
  sesión iniciada, y python3 si es Linux o macOS; un equipo Windows necesita su servidor OpenSSH y `curl.exe`, que
  viene con Windows.
- **Su sistema:** «Averiguarlo solo» se lo pregunta al equipo una vez por sesión; Windows, o Linux y macOS, se lo saltea.
- **Probar** mide con lo que tiene la ventana en ese momento, antes de guardarlo, y dice qué volvió o por qué falló.

## Configuración

Las ventanas de configuración, de un equipo, de pings de sesión y Acerca de cambian de tamaño desde cualquier borde
o esquina: desde su tamaño normal (nunca más chicas, así ningún texto queda cortado) hasta un tercio más grandes, y
nunca más allá de la pantalla en la que están.

| Opción | Qué hace |
|---|---|
| Idioma | Inglés, japonés o español, al instante. |
| Tema | Noche, Océano, Retro y Alto contraste (oscuros), Papel, Arena, Retro y Alto contraste (claros). Los dos de alto contraste son negro o blanco puro, con el texto a pleno y colores vivos. Los dos Retro parecen la pantalla de una consola portátil de antes: píxeles duros, letra monoespaciada y barras de bloques. También en el menú. |
| Fondo | Cuánto se ve el escritorio a través del widget: el del tema (apenas transparente), sólido, o una opacidad del 90 % al 30 %. Cambia en el acto. |
| Colores | Los tres colores del uso bajo, medio y alto: los del tema, o uno de seis juegos (verde · amarillo · rojo, azul · amarillo · rojo, azul · naranja · rojo, celeste · amarillo · magenta, turquesa · naranja · rosa, violeta · naranja · rojo). Retro oscuro toma su tinte del primer color, y es azul si no se elige otro juego. |
| Medir cada | 1, 2, 5, 10, 15, 30 o 60 minutos. Medir ahora mide en cualquier momento. |
| Ícono | El color del fondo del ícono: noche, azul, verde azulado, ámbar, rojo o violeta. |
| Tamaño en la pantalla, Tamaño | El tamaño del widget en cada pantalla, del 75 % al 200 %: se elige la pantalla (de entrada, la del widget) y después su tamaño. Cambia al instante; cada copia en otra pantalla tiene el tamaño elegido para su propia pantalla. |
| Iniciar Faro cuando entro a Windows | Agrega Faro a los programas que inicia Windows (`HKCU\...\Run`). No está disponible en una copia portable, cuya unidad puede no estar cuando Windows arranca. |
| Mantener el widget sobre las demás ventanas | Apagado: el widget queda en el escritorio, debajo de las ventanas. |
| Mostrar el widget en todas las pantallas | Una copia del widget en cada una de las otras pantallas. Cada copia se arrastra por su cuenta, y Faro recuerda dónde quedó en cada pantalla; en una pantalla que se conecta después aparece una copia al instante. |
| Buscar versiones nuevas de Faro una vez al día | Ver [Actualizaciones](#actualizaciones). |
| Restablecer la posición | Vuelve a poner el widget (y cada copia) cerca de la esquina superior derecha de su pantalla, para uno que quedó fuera de la vista. También en el menú. |
| Pings de sesión... | Abre la ventana que programa los pings de sesión: ver [Pings de sesión](#pings-de-sesión). |

<p align="center"><img src="docs/images/themes_es.png" width="620" alt="Los ocho temas: Noche, Océano, Papel, Arena, Retro oscuro, Retro claro, Alto contraste negro y Alto contraste blanco"></p>

El ícono en seis colores, cada uno también a 256 px en [`docs/images`](docs/images) (`icon_<color>.png`) para quien
quiera usarlo:

<p align="center"><img src="docs/images/icon_palette.png" width="620" alt="El ícono en sus seis colores"></p>

## Pings de sesión

La ventana de 5 horas del plan se abre con el primer mensaje y se reinicia cinco horas después, al minuto.
**Configuración → Pings de sesión...** envía ese primer mensaje a las horas que elijas, para que las ventanas se abran
antes de tu día y se reinicien dentro de él: cada reinicio trae un límite nuevo.

<p align="center"><img src="docs/images/pings_es.png" width="620" alt="La ventana de pings de sesión, con su reloj"></p>

- **Abrir las ventanas de 5 horas a horas fijas, desde este equipo** lo enciende; la primera vez, Faro sugiere las
  horas para tu horario.
- **Días** y **Tu horario**: los días en que corren los pings y las horas en que trabajas.
- **Pings:** hasta seis horas. Cada línea dice qué ventana abre y cuánto de ella cae en tu horario; un ping que llega
  con una ventana ya abierta dice que no envía nada. **Sugerir** hace que la primera ventana se reinicie una hora
  después de empezar tu día y pone cada ping siguiente un minuto o más después de un reinicio: para 09:00 a 18:00,
  05:00, 10:01 y 15:03, que dan tres límites nuevos en vez de dos.
- **El reloj** muestra un día, con la medianoche arriba: la banda verde es tu horario, y por dentro van las ventanas
  de 5 horas, cada una de su color, intensa donde cubre tu horario; en gris, una ventana que abre tu propio primer
  mensaje. La aguja roja y la hora en rojo bajo los números son el reloj de este equipo, que es el que siguen los pings. En el centro, cuántos límites nuevos tiene tu horario con los pings y sin
  ellos. Arrastra un punto para mover su ping (de a cinco minutos; la casilla de hora bajo la lista pone cualquier
  minuto), arrastra un extremo de la banda verde para cambiar tu horario, y haz doble clic en el reloj para agregar un
  ping.
- **Aceptar** guarda el plan y lo programa en el Programador de tareas de Windows como `Faro session pings - <usuario>`, una tarea por cada usuario de Windows, que ejecuta
  `faro.exe /ping` a cada hora mientras tienes la sesión de Windows iniciada, y despierta el equipo de la suspensión
  si su configuración de energía permite los temporizadores de reactivación (casi siempre, solo enchufado). Un ping que se pierde con el equipo apagado no se envía después: abriría la ventana a una hora equivocada.
- **Cada ping mide primero este equipo** y no envía nada si ya hay una ventana abierta, así dos equipos con la misma
  cuenta nunca lo envían dos veces. Si no, ejecuta `claude -p hi --model haiku`: una palabra, con el modelo más
  pequeño, sin tu configuración ni tus hooks y sin guardar la sesión. En un equipo que acaba de despertar, espera un
  poco a que haya red.
- **Si la ventana que encuentra abierta vence a mala hora**, el ping calcula el día que sigue, contando una ventana
  desde tu primer mensaje a cualquier hora del horario de trabajo. Si un ping más, en el minuto siguiente al
  vencimiento, da más límites nuevos en ese horario que el plan solo, lo deja programado en una tarea que corre una
  sola vez (`Faro session pings - <usuario> - once`) y que Windows borra después. Cambiar el plan lo quita. El
  registro dice entonces `open 06:00 retry 06:01`, y la configuración muestra esa hora.
- Bajo el reloj, el último ping (`pings.log`, al lado de `faro.ini`): enviado, no envió nada porque había una ventana abierta hasta tal hora, o
  falló y por qué. Al desinstalar Faro se borra la tarea.

## Privacidad y cómo mide Faro

- Cada equipo mide **su propia** cuenta de Claude. Faro le manda un script corto (PowerShell para Windows, Python para
  Linux y macOS) por la entrada estándar del programa; el script lee el inicio de sesión de Claude Code en ese equipo
  (`.credentials.json` en `~/.claude` o en la carpeta que indique `CLAUDE_CONFIG_DIR`, o el llavero de macOS), le pide el uso a `api.anthropic.com` desde ahí y devuelve
  **solo porcentajes y horas**, en una línea de JSON. El token de inicio de sesión nunca sale de su equipo, y allí no se
  escribe nada.
- Cuando el token está por vencer, el script lo renueva como lo hace Claude Code, ejecutando `claude -p /usage` en ese
  equipo (un comando local que no gasta nada del plan).
- Medir no gasta nada del plan. Los pings de sesión, si los enciendes, son los únicos mensajes que Faro le envía a
  Claude: una palabra cada uno, a través de Claude Code, y solo si no hay una ventana abierta. Faro no habla con ningún otro servidor, salvo GitHub para buscar actualizaciones si lo
  permites, y solo pregunta el número de la última versión.
- `faro.ini` (en `%APPDATA%\Faro`, o al lado de un `faro.exe` portable) guarda la configuración y la lista de equipos
  (nombres, direcciones, usuarios, puertos y las rutas de los archivos de llave; nunca una llave, una contraseña ni un
  token). Se escribe en UTF-16, así que guarda nombres en cualquier idioma; uno escrito en la página de códigos ANSI por
  una versión anterior se convierte una vez, y el archivo tal como estaba queda al lado como `faro.ini.ansi.bak`.

## Actualizaciones

- **Buscar actualizaciones** en el menú le pregunta a GitHub por la última versión publicada; si dijiste que sí cuando
  Faro arrancó por primera vez (la configuración puede cambiarlo), Faro lo hace solo una vez al día.
- Si la versión es más nueva, una sola pregunta: **Actualizar ahora**, **Novedades** (abre la página de la versión) o
  **Más tarde**.
- **Actualizar ahora** descarga `Faro-Setup-<versión>.exe` y la firma del autor, `Faro-Setup-<versión>.exe.sigv2`
  (ECDSA P-256, comprobada con dos llaves que trae Faro). La firma es para este programa, esta versión y este mismo
  archivo, así que tampoco pasa el instalador de otro programa ni el de otra versión; un archivo que la firma no valida
  se borra y nunca se ejecuta. Después el instalador corre en silencio con las opciones elegidas antes, espera a que
  Faro se cierre y lo vuelve a abrir.
- Una copia **portable** solo ofrece la página de descarga, y lo mismo pasa con una versión publicada sin esa firma.

## Línea de comandos

| Opción | Qué hace |
|---|---|
| `/lang:en`, `/lang:ja` (o `jp`), `/lang:es` | El idioma de la interfaz, que queda guardado en `faro.ini`. El instalador pasa el suyo. |
| `/theme:night`, `ocean`, `paper`, `sand`, `retro-dark`, `retro-light`, `contrast-black` o `contrast-white` | El tema, que queda guardado en `faro.ini`. |
| `/opacity:<porcentaje>` | La opacidad del fondo, de 20 a 100 (sólido); `0` vuelve a la del tema. Queda guardada en `faro.ini`. |
| `/colours:<n>` | El juego de colores, de 1 a 6 en el orden de la configuración; `0` vuelve a los del tema. Queda guardado en `faro.ini`. |
| `/demo` | Muestra tres equipos inventados con números inventados, al lado de un Faro que ya esté abierto; no mide nada, y su configuración va a un archivo descartable. Las imágenes de este README se sacaron con esta opción. |
| `/ping` | Mide este equipo y, si no hay una ventana de 5 horas abierta, envía el ping de sesión; escribe el resultado en `pings.log`. Lo ejecuta la tarea programada. |
| `/picture <archivo.png>` | Dibuja el widget con los equipos inventados de `/demo` en un PNG al doble de tamaño, y termina. |
| `/selftest <registro>` | Comprueba sin ventana la lectura de las respuestas de las sondas, las horas, los nombres de los planes, los nombres para ssh, las ventanas de los pings de sesión, las versiones, los datos de la versión publicada y las firmas; escribe el resultado en el registro. Código de salida = fallas. |
| `/updated` | Lo pasa el instalador después de una actualización; deja activada la búsqueda diaria de versiones nuevas. |

<!-- end of the user guide -->

## Compilar

Hace falta GCC de mingw-w64 en el `PATH` (con su `windres`), e Inno Setup 6 para el instalador:

```bat
python tools\make_installer.py
rem -> build\faro.exe y out\Faro-Setup-<versión>.exe
```

`tools\build.py` compila solo `faro.exe`. La versión está escrita solo en `src/version.h`; el programa, el instalador y
las guías la leen de ahí. Las dos sondas (`src/probe_windows.ps1`, `src/probe_posix.py`) van dentro de `faro.exe` como
recursos. Los íconos los dibuja `tools/make_icon.py` desde `assets/icon.svg` (Microsoft Edge sin ventana dibuja el SVG;
Pillow escribe los íconos), las imágenes del instalador `tools/make_wizard.py`, y las guías `tools/make_guide.py`
(python-docx, y después LibreOffice para el PDF).

Una versión publicada lleva el instalador y dos firmas suyas, cada una en base64 de una firma ECDSA P-256 / SHA-256
(r||s):

- `Faro-Setup-<versión>.exe.sigv2`, la que comprueba Faro, firma la línea `faro-windows <versión> <sha256>` en UTF-8,
  con un espacio entre sus partes y sin salto de línea al final: la versión es la del tag sin la `v`, y `<sha256>` es
  el SHA-256 del instalador en hexadecimal minúscula;
- `Faro-Setup-<versión>.exe.sig`, la que comprueban Faro 1.2.2 y anteriores, firma los bytes del instalador.

Probado con Windows 11 Pro x64; compilado con GCC de mingw-w64 16.2.0 y binutils (windres) 2.47 (WinLibs r3); Inno
Setup 6.7.3; Python 3.14.8 con Pillow 12.3.0, numpy 2.5.2 y python-docx 1.2.1; Microsoft Edge 159.0.4402.55 (íconos);
LibreOffice 26.8.3.1 (guías a PDF); OpenSSH 10.6p1.

## Comprobaciones

| Comprobación | Qué demuestra |
|---|---|
| `faro.exe /selftest <registro>` | Las partes que no necesitan red ni ventana: las respuestas de las sondas (buenas, con límites por modelo, sin sesión, cada error), horas ISO con desfases y años bisiestos, nombres de planes, los nombres permitidos en una línea de ssh (no se puede colar ninguna opción), las ventanas que abren los pings de sesión (contadas desde el minuto en que se abren, uno dentro de una ventana abierta que no hace nada, la ventana de la noche todavía abierta después de medianoche, el ping extra que deja una ventana abierta solo cuando suma un límite nuevo), el nombre de la tarea programada de cada usuario, el lugar que Restablecer la posición le da al widget, que una copia portable nunca se inicie con Windows, la comparación de versiones, el JSON de la versión publicada y la firma del autor (firmas conocidas; un byte cambiado, otro programa, otra versión u otro instalador se rechazan). |
| `tools/audit_sources.py` | La cabecera de copyright y licencia (GPL-2.0-only, SPDX) en cada archivo fuente, comentarios en inglés, finales de línea, la versión escrita solo en `src/version.h`, cada texto de la interfaz en los tres idiomas y con los mismos marcadores, la misma tarea programada y el mismo AppId en el instalador que en el programa, y ninguna función ni variable global sin usar. |

## Licencia

Software libre bajo la **GNU General Public License, versión 2 únicamente** (GPL-2.0-only), sin garantía: ver
[`LICENSE`](LICENSE). © 2026 Gabriel Castiglia. C y la API Win32, sin código de terceros.
Ícono: un faro dibujado para Faro (2026), bajo la GPL-2.0 como el resto.
