# Registro de cambios

[English](CHANGELOG.md) · **Español** · [日本語](CHANGELOG.ja.md)

## 1.2.6 — 2026-12-23

- **Un equipo apagado se ve en gris:** cuando la respuesta de un equipo trae `"off":true`, su reloj conserva los últimos
  números en gris y dice cuándo se midieron. Los colores vuelven con la siguiente respuesta normal.
- Una respuesta puede decir cuándo se tomaron sus números (`"measured"`, en tiempo Unix), y Faro muestra esa antigüedad.

## 1.2.5 — 2026-12-20

- **Los pings de sesión compensan una ventana abierta a otra hora:** cuando un ping encuentra una
  ventana abierta, calcula el día que sigue y, si un ping más en el minuto siguiente al vencimiento da más límites
  nuevos en el horario de trabajo que el plan solo, deja ese ping en una tarea que corre una sola vez y que Windows borra después. El registro dice `open 06:00 retry 06:01` y
  la configuración muestra la hora del ping extra. Cambiar el plan lo quita.

## 1.2.4 — 2026-12-16

- **Los pings de sesión siguen las ventanas de Claude al minuto:** una ventana de 5 horas ahora se reinicia cinco horas
  después del mensaje que la abre, no en la hora en punto, y el reloj y las horas sugeridas la cuentan así.
- **Medir un equipo Windows por SSH ya no se cuelga:** Faro le pasa la sonda a PowerShell en la línea de comandos y no
  por su entrada, que el cliente SSH de Windows no siempre cerraba.
- **Nombres en cualquier idioma en un `faro.ini` existente:** un archivo de configuración creado por una versión anterior
  se convierte una vez a UTF-16 al arrancar Faro; el archivo tal como estaba queda al lado como `faro.ini.ansi.bak`.
- Una versión publicada como `2.1` y otra como `2.1.0` cuentan como la misma, como en Faro para Linux.

## 1.2.3 — 2026-12-16

- **Actualizaciones más seguras:** la firma del autor ahora cubre el programa y su versión además del archivo, así que
  Faro instala únicamente la versión que te ofreció. Una versión publicada sin la firma nueva (`.sigv2`) solo ofrece la
  página de descarga.
- **Pings de sesión para cada usuario de Windows:** la tarea programada ahora lleva el nombre de su usuario, así que
  varios usuarios de un mismo equipo pueden tener cada uno los suyos. Faro reemplaza solo la tarea anterior.
- **Restablecer la posición** pone el widget en la esquina de la pantalla donde está, no en la de la principal.
- **Una copia portable ya no se inicia con Windows:** la opción queda desactivada en la configuración, que dice por qué.

## 1.2.2 — 2026-12-16

- **Los pings de sesión gastan menos:** cada uno ejecuta Claude Code sin tu configuración ni tus hooks y no guarda la
  sesión, así que es solo la palabra que dice ser. En un equipo que acaba de despertar, el ping espera un poco a que
  haya red en vez de fallar.
- **La búsqueda diaria de versiones nuevas** también se hace cuando Faro queda abierto varios días, y si falla por falta
  de red se repite una hora después.
- **Motivos más claros cuando falla una medición:** un inicio de sesión revocado dice que hay que ejecutar
  `claude auth login`, y un equipo Windows sin red lo dice. Un aviso que Claude Code escriba mientras renueva el inicio
  de sesión ya no hace fallar la medición.
- **Pantallas con escalas distintas:** los botones del widget y sus nombres responden donde están dibujados, y la
  configuración, un equipo, los pings de sesión y Acerca de toman la escala de la pantalla a la que se mueven. Cuando
  cambian las pantallas, el widget queda a la vista, y vuelve a su lugar cuando vuelve su pantalla.
- Los nombres y los archivos de llave con caracteres de cualquier idioma se guardan tal cual en un `faro.ini` nuevo.
- «Averiguarlo solo» también reconoce un equipo Windows cuyo servidor SSH abre PowerShell.
- Los equipos que se miden a la vez ya no se demoran entre sí, y una medición que tarda demasiado se detiene junto con
  todo lo que inició.
- **Pings de sesión** guarda el plan recién cuando Windows aceptó la programación, y la casilla con el final de tu
  horario muestra la hora a la que Faro la corrigió.
- Abrir la configuración desde el menú ya no descarta el equipo que se está editando; **Medir cada** y **Fondo**
  muestran la opción más cercana cuando `faro.ini` tiene otro número; Acerca de se cierra con Enter y Esc; y
  **Examinar...** ya no deja en uso la carpeta elegida.

## 1.2.1 — 2026-12-14

- **Dos temas de alto contraste**, negro y blanco: fondo sólido, texto a pleno y colores vivos para el uso bajo, medio
  y alto, en la configuración y en el menú.

## 1.2.0 — 2026-12-14

- **Pings de sesión**, en la configuración: una palabra a Claude a las horas que elijas, de lunes a viernes o los días
  que quieras, para que las ventanas de 5 horas se abran antes de tu día y se reinicien dentro de él. Un reloj de 24
  horas dibuja tu horario y las ventanas que abren los pings, cada una de su color, con cuántos límites nuevos tiene tu
  horario; sus puntos y los extremos de tu horario se arrastran, y **Sugerir** elige las horas para tu horario. Los
  pings corren desde el Programador de tareas de Windows, y cada uno mide primero este equipo y no envía nada si ya hay
  una ventana abierta.
- **El indicador de pings** en el widget, antes de los botones: la hora del próximo ping, o «ping apagado»; un clic
  abre los pings de sesión.
- **Ventanas que cambian de tamaño:** configuración, un equipo, pings de sesión y Acerca de crecen desde cualquier
  borde o esquina hasta un tercio más que su tamaño normal, nunca menos que él y nunca más allá de su pantalla. Acerca
  de es ahora una ventana propia, con el enlace a la página del proyecto.

## 1.1.1 — 2026-12-14

- **La opacidad del fondo**, en la configuración: la del tema, sólido, o del 90 % al 30 %.
- **Dos temas Retro**, oscuro y claro, dibujados como la pantalla de una consola portátil de antes: píxeles duros,
  letra monoespaciada, un panel con marco, y barras y anillos hechos de bloques.
- **Colores**, en la configuración: los tres colores del uso bajo, medio y alto, los del tema o uno de seis juegos.

## 1.1.0 — 2026-12-14

- **El tamaño del widget en cada pantalla**, del 75 % al 200 %, en la configuración: se elige la pantalla y después
  su tamaño. Cambia al instante, y cada copia en otra pantalla toma el tamaño elegido para su propia pantalla. Un
  widget que al agrandarse pasa el borde de su pantalla vuelve a quedar adentro.
- Guías de usuario con imágenes a mayor resolución.

## 1.0.0 — 2026-12-14

Primera versión.

- Un widget de escritorio que muestra, para cada equipo de su lista, cuánto se usó del plan de Claude con sesión
  iniciada allí: la sesión de 5 horas, la semana y el límite semanal de cada modelo (Fable, por ejemplo), con dos
  anillos y la hora de los próximos reinicios.
- Mide este equipo directamente y otros equipos (Windows, Linux, macOS) por SSH; el token de inicio de sesión nunca sale
  de su equipo, y solo vuelven porcentajes y horas. El orden de los equipos en el widget lo eliges tú.
- Avisa con tres días de anticipación que el inicio de sesión de Claude Code en un equipo está por vencer.
- Interfaz en inglés, español y japonés; cuatro temas (Noche, Océano, Papel, Arena) y un ícono en seis colores.
- Opcionalmente en todas las pantallas: una copia del widget en cada pantalla, cada una recordada donde quedó;
  Restablecer la posición las vuelve a poner a la vista.
- Arranca con Windows, queda sobre las demás ventanas si se pide, se oculta en el área de notificación y se cierra por
  completo.
- Instalador para el usuario solo (sin permisos de administrador) o para todos los usuarios, con la guía de usuario en
  su idioma; se actualiza solo, comprobando la firma del autor de cada instalador nuevo.
