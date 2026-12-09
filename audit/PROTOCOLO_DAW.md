# Protocolo de pruebas en Ableton Live y Logic Pro (Hankins Studio · beta 0.13)

Para hacerlo en el Mac del estudio. Anota cada prueba como **PASS**, **FAIL** (y qué pasó), **NOT TESTED** o **N/A**.
Tiempo aproximado: 2 h la primera vez (los 19 plugins en Logic y Ableton), 40 min en las siguientes.

## 0. Preparación (una vez)
1. Instala con el `.pkg` de la colección. Comprueba que en `/Library/Audio/Plug-Ins/Components` y en `/Library/Audio/Plug-Ins/VST3` están los 19.
2. En Terminal: `auval -a | grep -i hankins`: deben salir los 19. Después, para cada uno, `auval -v aufx <código> Hnks`: debe terminar en **AU VALIDATION SUCCEEDED**.
3. Lanza `audit/run_pluginval.sh /ruta/a/pluginval /Library/Audio/Plug-Ins` y guarda la carpeta `audit/logs`.
4. Prepara una sesión de prueba a 48 kHz y buffer 256, con estas pistas:
   - una voz,
   - una batería multipista (bombo, caja, charles),
   - un bajo,
   - una mezcla estéreo,
   - una pista mono.

## 1. Pruebas comunes (en cada plugin, en los dos DAW)
| # | Prueba | Cómo | Correcto si |
|---|---|---|---|
| 1 | Carga | Insertar en pista estéreo y en pista mono | Se abre sin cuelgues; en mono no hay error |
| 2 | En blanco | Insertar sin tocar nada; invertir fase de una copia de la pista sin plugin | Silencio total (nulo) |
| 3 | Bypass | Activar bypass del plugin y el del DAW | Sin clic; el nulo con la pista original se mantiene |
| 4 | Latencia | Duplicar pista, plugin en una, invertir fase de la otra | Nulo con el plugin en blanco (la compensación del DAW funciona) |
| 5 | Automatización | Grabar 3 mandos en modo Latch; reproducir | Se mueven igual; sin saltos ni clics |
| 6 | Guardar y reabrir | Guardar sesión, cerrar DAW, reabrir | Mismos valores, preset y modo; A/B conservados |
| 7 | Presets | Recorrer 5 presets con las flechas; guardar uno propio | Cambio sin clic; el propio aparece en «Mis presets» |
| 8 | Deshacer | Mover un mando, ⌘Z del plugin y ⌘Z del DAW | Vuelve al valor anterior |
| 9 | Escribir valores | Doble clic en la caja de un mando y escribir «6 kHz», «-3,5 dB», «Auto» | Se aplica el valor escrito |
| 10 | Fase Ø, Delta, Auto-ganancia, Estéreo/Mid/Side/L/R, HQ, DIRECTO | Activar cada uno con música | Hace lo que dice su tooltip; sin clics |
| 11 | Ventana | Escalas 100/125/150/175 %, cerrar y abrir el editor 10 veces | Sin cortes de texto ni cuelgues |
| 12 | Tema | Botón luna/sol | Todo legible en los dos temas |
| 13 | Exportar | Bounce/Export offline y en tiempo real | Idénticos al oído y en nulo |
| 14 | Frecuencias | Repetir 2 y 4 a 44,1 y 96 kHz | Igual que a 48 kHz |
| 15 | Buffer | Repetir 5 con buffer 32 y 2048 | Igual |
| 16 | Carga de CPU | 32 instancias en pistas distintas | Sin cortes; anota el % del medidor del DAW |

## 2. Específicas de Logic Pro
- Formato AU. Abrir con «Controls» (vista genérica): los nombres de parámetro salen en español y los valores con coma.
- Desactivar «Low Latency Mode» y activarlo: los plugins con latencia (Flight EQ fase lineal, Niebla, Turbulencia) se apagan o compensan sin clic.
- Track Stack / Summing: insertar Canal Hankins CH en el bus.
- Sidechain de Cabina C y de Pista Libre GT (si usas «Escucha grupo N»): dos pistas sincronizadas.
- Offline bounce de la canción completa con 10 plugins distintos: comparar con bounce en tiempo real.

## 3. Específicas de Ableton Live
- Formato VST3 (y AU si lo usas). Botón «Configure» para la automatización.
- Freeze y Flatten de una pista con Flight EQ en fase lineal: sin desfase con las demás.
- Grupos y racks: Pista Libre GT en un Drum Rack en cada pad; enlace entre instancias con «Grupo 1».
- Cambiar la frecuencia de muestreo con la sesión abierta: el plugin sigue sonando y la latencia se reajusta.

## 4. Qué enviarme si algo falla
- DAW y versión, macOS, frecuencia y buffer.
- Plugin, modo y preset.
- Pasos exactos y una captura o un vídeo corto.
- Si se cuelga, el informe de fallo de macOS (Consola → Informes de fallos).
