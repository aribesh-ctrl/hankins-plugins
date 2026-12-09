# Hankins Studio Collection

Plugins de audio propios de Hankins Studio (AU, VST3 y AAX para Mac), hechos con JUCE 8.

| Plugin | Qué hace | Estado |
|---|---|---|
| **Vuelo EQ** | EQ con tres modos: **Vuelo** (8 bandas con dinámica, fase cero/lineal/mixta, carácter analógico y analizador), **Pulso** (pasiva de válvulas tipo Pultec EQP-1A + MEQ-5) y **Lancaster** (consola británica tipo 1073 / 1084 / 1081) | Beta 0.13 |
| **Vuelo Raso BX** | Plugin de graves con dos modos: **Low Pass** (armónicos para que el grave se oiga en cualquier altavoz) y **Below Zero** (subarmónicos a −1 y −2 octavas que siguen el tono de la señal) | Beta 0.13 |
| **Axial Compressor** (medidor de turbina en beta, pendiente de revisión) | Todos los compresores en un plugin con cinco modos: **Cabina** (moderno con estilos, forma de onda, lookahead y sidechain), **Nivelador** (óptico LA-2 / Gray / Silver), **Sesenta y Siete** (FET con revisiones A, E, F y H), **Mustang** (variable-mu con 6 constantes + Constante 7 Hankins, transitorios y M/S) y **Formación** (bus VCA con saturación). 59 presets | Beta 0.13 |
| **Altitud Máxima L** | Limitador de máster con true peak, ocho estilos, pre-clipper, enlace estéreo, dither, audición al mismo nivel, medidas LUFS y simulador de streaming (escucha cómo quedará en Spotify, Apple Music, YouTube...). 18 presets | Beta 0.13 |
| **Roger Vocal** (antes Locutor VX) | Procesador vocal de tres mandos (puerta suave, compresión con compensación automática y ganancia contra un limitador que nunca recorta) con tipo de voz: cantada, hablada, rap, radio y coros. 16 presets | Beta 0.13 |
| **Caja Negra** | Medidor de sonoridad (LUFS momentánea, corto plazo e integrada, LRA, true peak, PLR), historial, espectro, goniómetro y correlación de fase, con 17 perfiles de entrega (Spotify, Apple, Netflix, TV europea y americana, cine...), veredicto, diagnóstico de la mezcla e informe exportable | Beta 0.13 |
| **Niebla NR** | Reducción de ruido: ruido de fondo constante (botón Aprender o modo adaptativo que lo sigue solo, sin comerse las notas sostenidas), zumbido de 50/60 Hz con hasta 10 armónicos y modo Voz casi sin latencia. 13 presets | Beta 0.13 |
| **Brissa** | De-esser con tres modos (Banda, Banda ancha y Espectral), umbral absoluto o relativo, escucha de la sibilancia y enlace estéreo. 13 presets | Beta 0.13 |
| **Kármán CP** (antes Techo CP) | Declipper: detecta los tramos recortados (techo manual o automático) y reconstruye la onda con interpolación autorregresiva. 11 presets | Beta 0.13 |
| **Cavok** | Limpieza de voz: baja respiraciones, repara clicks de boca y quita pops de p y b solo mientras duran; escucha de lo eliminado. 13 presets | Beta 0.13 |
| **Hangar RB** | Reverb algorítmica con cuatro espacios (Sala, Habitación, Placa y Hangar), caída exacta, reflexiones tempranas, modulación, color de la cola, anchura, congelar y ducking. 17 presets | Beta 0.13 |
| **Eco Charlie DL** | Delay con tres caracteres (Digital, Cinta y Analógico), sincronía al tempo con tresillos y puntillos, estéreo / ping-pong / mono, filtros en las repeticiones, saturación, wow y ducking. 16 presets | Beta 0.13 |
| **Carga Pesada FT** | Engordador: un mando de peso con color, cuatro caracteres (Clásico, Válvula, Cinta y Bruto), compresión rápida, protección de graves y mezcla en paralelo. 14 presets | Beta 0.13 |
| **Chispa XC** | Excitador: genera armónicos a partir de una frecuencia, con tres modos (Cálido, Brillante y Aire) y escucha de lo añadido. 14 presets | Beta 0.13 |
| **Damper Resonances** | Resonancias dinámicas: baja solo las frecuencias que sobresalen en cada momento, con selectividad, rango, inclinación y enlace estéreo. 13 presets | Beta 0.13 |
| **Sonrisa RS** | Efecto de un mando para transiciones: Subida, Bajada, Tensión y Espacio (filtro, phaser, reverb, puerta al tempo y anchura). 12 presets | Beta 0.13 |
| **Pista Libre GT** | Puerta para batería: detección por tambor (bombo, caja arriba y abajo, toms, charles, libre), umbral automático que aprende la diferencia entre golpes y sangrado, lookahead de 5 ms, notas fantasma por huella espectral, quitar sangrado respetando el ataque y umbral que se arrastra en la pantalla. 14 presets | Beta 0.13 |
| **Canal Hankins CH** | Tira de canal con los motores de la colección: puerta, EQ Lancaster (1073 / 1084 / 1081) con saturación, compresor de Cabina con sus estilos y de-esser. Orden EQ/compresor intercambiable. 12 presets | Beta 0.13 (nuevo) |
| **Tuning** | Afinador con aguja o estroboscopio, referencia de 415 a 466 Hz, notación, transposición (Si♭, Mi♭, Fa) y silencio para afinar. 11 presets | Beta 0.13 |

**Común a todos:** se abren en blanco (no tocan el sonido); presets de fábrica por Instrumento / Estilo / Tarea (también en el menú de presets del DAW) y propios en `~/Library/Audio/Presets/Hankins Studio`; deshacer y rehacer; comparación A/B; bypass sin clics enlazado al del DAW; auto-ganancia; escucha Delta; fase invertida (Ø); modo de canal (Estéreo, Mid, Side, Izquierda, Derecha); medidores de entrada y salida; ayudas en español; tema claro u oscuro (botón redondo arriba a la derecha, se recuerda para todos); tamaño de ventana del 100 al 175 %.

**En algunos:** HQ (más sobremuestreo en la saturación: Vuelo EQ, Cabina, Carga Pesada, Canal Hankins) y DIRECTO (sin latencia para grabar: Vuelo EQ, Cabina, Brisa, Pista Libre GT). Pista Libre GT y Cabina se pueden enlazar entre pistas: las puertas aprenden el sangrado de las demás y Cabina comprime con lo que suena en otra pista sin rutear sidechain. Vuelo EQ propone una curva a partir de un tema de referencia. Caja Negra exporta el informe en PDF.

La hoja de ruta, la auditoría y lo que queda por decidir está en el documento "Hankins Studio Collection — Hoja de ruta".

---

## Opción A: instalador automático (sin instalar nada en tu Mac)

1. Crea una cuenta gratuita en GitHub y un repositorio **privado** nuevo.
2. Sube a él el contenido de esta carpeta (en la web de GitHub: "Add file" → "Upload files", arrastrando todo).
3. En la pestaña **Actions** verás "Instalador Mac" compilándose (unos 20–30 minutos la primera vez).
4. Cuando termine, entra en esa ejecución y descarga **Hankins-Studio-Collection-mac** en "Artifacts".
5. Descomprímelo y abre el `.pkg`. Como no está firmado con un certificado de Apple, macOS lo bloqueará la primera vez: ve a **Ajustes del Sistema → Privacidad y seguridad** y pulsa **"Abrir igualmente"**.

## Opción B: compilar en tu Mac

### 1. Herramientas (una sola vez, unos 20 minutos)
1. Instala **Xcode** desde la App Store y ábrelo una vez.
2. En **Terminal**: `xcode-select --install`
3. Instala **Homebrew** (https://brew.sh) y después: `brew install cmake ninja`

### 2. Crear el instalador
En Terminal, entra en la carpeta del proyecto: escribe `cd `, con un espacio, y arrastra la carpeta a la ventana. Luego:
```
./scripts/build_mac_installer.sh
```
La primera vez descarga JUCE y tarda un rato. El instalador aparece en `dist/Hankins Studio Collection 0.1.0.pkg`. Ábrelo, elige los formatos que quieras y reinicia tu DAW.

Si solo quieres probar rápido, `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` y `cmake --build build` compilan e instalan el AU y el VST3 en tu usuario directamente.

### 3. Comprobar que Logic los acepta
```
auval -a | grep Hnks
```
Debe listar los tres plugins de "Hankins Studio". En Logic, si alguno no aparece: Logic → Ajustes → Plug-in Manager → "Restablecer y volver a explorar".

## Pro Tools (AAX)
Pro Tools normal solo carga plugins firmados por PACE. Para uso propio:
1. Date de alta gratis como desarrollador AAX en https://developer.avid.com/aax
2. Pide el código de **Pro Tools Developer** a devauth@avid.com y descárgalo desde tu cuenta de Avid.
3. En el instalador marca la opción **AAX** (viene desmarcada) o copia `build/AAX/*.aaxplugin` a `/Library/Application Support/Avid/Audio/Plug-Ins`.

Para usarlos en el Pro Tools habitual hay que firmarlos. Las herramientas de firma son gratuitas: escribe a audiosdk@avid.com con el asunto "PACE Eden Signing Tools Request".

## Pruebas (opcional)
```
cmake -B build -DHS_BUILD_TESTS=ON
cmake --build build --target TheEQTests BassTests
./build/TheEQTests_artefacts/Release/TheEQTests
./build/BassTests_artefacts/Release/BassTests
```
Con `--target TheEQChecks TheBassChecks TorreChecks CabinaChecks AltitudChecks LocutorChecks NieblaChecks BrisaChecks TechoChecks CleanerChecks HangarChecks EcoChecks LoudnessTests DynamicsTests LimiterTests LocutorTests RepairTests EffectsTests` se comprueba además en cada plugin: arranque en blanco, todos los presets, bypass, Delta, auto-ganancia y guardado de la sesión.

Las pruebas tienen que terminar con `TODAS LAS PRUEBAS SUPERADAS`.

---

## Uso rápido

**Vuelo EQ**
- Arrastra un nodo para cambiar frecuencia y ganancia; con Mayús, el ajuste es fino.
- Con la rueda del ratón cambias la Q.
- Doble clic en una zona vacía crea una banda; doble clic en un nodo la apaga.
- Clic derecho en un nodo: tipo, canal (Estéreo/Mid/Side/L/R) y dinámica.

**Vuelo Raso BX, modo Low Pass**
- **Frecuencia**: por debajo de ella se generan armónicos. Ponla cerca de la fundamental del bajo o del bombo; arrastra la línea naranja en el visor.
- **Intensidad**: cuántos armónicos se añaden.
- **Color**: de armónicos pares (más cálido, "octava") a impares (más presente, "duro").
- **Grave original**: si lo apagas, quita el grave real y deja solo los armónicos. Libera espacio en mezclas densas o para altavoces pequeños.
- **Solo armónicos**: escucha solo lo que genera, para ajustar.

**Vuelo Raso BX, modo Below Zero**
- **Rango mín/máx** (o arrastrar MIN y MAX en el visor): banda de la que se toma la nota. Ajústala a la fundamental del bombo o del bajo.
- **Sub −1 / Sub −2**: nivel de las octavas inferiores. Arriba a la derecha ves la nota detectada y las frecuencias generadas.
- **Drive**: satura el sub para que se perciba también en altavoces pequeños.
- **Dinámica**: bajo, subs cortos que siguen el golpe; alto, subs largos y más uniformes.
- **Mezcla**: 0 % seco, 50 % original más sub, 100 % solo el sub (útil para ajustar).

## Mapa del código
| Carpeta | Contenido |
|---|---|
| `Common/` | Código compartido: filtros, motores de graves, analizador, presets, bypass y auto-ganancia (HSCommon, PresetBar), perfiles de medición de Caja Negra, estilo e interfaz Hankins |
| `Plugins/TheEQ`, `Plugins/TheBass` | Vuelo EQ y Vuelo Raso BX |
| `Resources/` | Logotipo, avioneta y tipografía Montserrat (licencia OFL) |
| `Tests/` | Pruebas numéricas y capturas de la interfaz |
| `scripts/` | Creación del instalador para Mac |

## Limitaciones conocidas (beta 0.11)
- **Vuelo EQ**: en fase lineal o mixta, las bandas dinámicas se actualizan unas 30 veces por segundo. En un bounce offline más rápido que el tiempo real pueden ir con algo de retraso.
- **Modo Below Zero**: sigue bien una nota cada vez (bombo, bajo). Con acordes graves o mezclas completas puede dudar entre notas: es mejor usarlo en pistas o buses de graves.
- **Vuelo Raso BX**: el sub y los armónicos se generan en mono, que es lo recomendable en graves.

## Licencias
JUCE 8 es gratuito para uso personal y para facturaciones de menos de 50.000 $ al año (licencia "Starter"). Montserrat: SIL OFL (`Resources/OFL.txt`).
