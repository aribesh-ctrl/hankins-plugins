# Canal Hankins CH: banco de auditoría

PASS 21 · FAIL 0 · otros 1

| Prueba | Estado | Detalle |
|---|---|---|
| A. 44,1-192 kHz x bloques 16-16384: sin NaN, sin saltos, latencia estable | PASS | 42/42 |
| A2. Mismo resultado con bloques de 64 y 2048 que con 512 | PASS | peor diferencia -300.0 dB () |
| B. Bloques variables (1-2048) y de longitud cero | PASS | diferencia con bloque fijo -300.0 dB |
| C. Latencia medida con impulso = declarada (en blanco) | PASS | medida 0, declarada 0 muestras |
| C2. Latencia con el primer preset (correlacion con ruido rosa) | NOT TESTED | medida 3, declarada 0 (efecto que cambia la fase/tiempo: revisar a mano) |
| D. Bypass: cancelacion con la entrada retrasada | PASS | residuo -600.0 dBFS |
| E. Pista mono (1 entrada / 1 salida) | PASS | pico -7.6 dBFS |
| E2. Configuracion no soportada (5.1) rechazada con seguridad | PASS | rechazada |
| F. Silencio tras senal fuerte: la cola se apaga | PASS | ultimo medio segundo -600.0 dBFS (cola declarada 0.0 s) |
| F2. CPU en silencio (sin denormales) | PASS | 1.57 % de un nucleo |
| G. Recuperacion tras NaN / infinitos en la entrada | PASS | salida valida 2 s despues |
| H. Senales extremas (+40 dBFS y -200 dBFS) | PASS | +40 dBFS: pico 39.3 dB, CPU 1.6 %  -200 dBFS: pico -192.0 dB, CPU 1.4 %   |
| I. Guardar y cargar el estado en otra instancia | PASS | 36 parametros, 0 distintos  |
| I2. Estados corruptos, truncados, vacios o ajenos | PASS | sin fallos; el plugin sigue funcionando |
| J. Instancias independientes (1-64) con parametros distintos | PASS | la primera no cambia |
| J2. CPU total con 1 / 8 / 16 / 32 / 64 instancias (un nucleo) | PASS | 1: 1.6 %  8: 13.3 %  16: 27.7 %   |
| K. Inventario de parametros y escritura de valores (texto -> valor) | PASS | 36 parametros |
| L. Valores extremos combinados al azar: sin NaN ni infinitos | PASS | salida siempre valida |
| L2. Pico maximo con mandos al extremo (entrada -6 dBFS) | PASS | 15.6 dBFS |
| M. En blanco: barrido, ruido rosa y multitono sin cambios | PASS | residuo -300.0 dBFS |
| N. Sin reservar memoria en el hilo de audio (proceso continuo) | PASS | 0 reservas en 1 s |
| N2. Sin reservar memoria al automatizar todos los mandos | PASS | 0 reservas en 1 s con cambios cada 8 bloques |
