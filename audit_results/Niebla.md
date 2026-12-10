# Niebla NR: banco de auditoría

PASS 20 · FAIL 1 · otros 1

| Prueba | Estado | Detalle |
|---|---|---|
| A. 44,1-192 kHz x bloques 16-16384: sin NaN, sin saltos, latencia estable | PASS | 66/66 |
| A2. Mismo resultado con bloques de 64 y 2048 que con 512 | PASS | peor diferencia -300.0 dB () |
| B. Bloques variables (1-2048) y de longitud cero | PASS | diferencia con bloque fijo -300.0 dB |
| C. Latencia medida con impulso = declarada (en blanco) | PASS | medida 2048, declarada 2048 muestras |
| C2. Latencia con el primer preset (correlacion con ruido rosa) | NOT TESTED | medida 512, declarada 2048 (efecto que cambia la fase/tiempo: revisar a mano) |
| D. Bypass: cancelacion con la entrada retrasada | FAIL | residuo -11.0 dBFS |
| E. Pista mono (1 entrada / 1 salida) | PASS | pico -11.6 dBFS |
| E2. Configuracion no soportada (5.1) rechazada con seguridad | PASS | rechazada |
| F. Silencio tras senal fuerte: la cola se apaga | PASS | ultimo medio segundo -600.0 dBFS (cola declarada 0.0 s) |
| F2. CPU en silencio (sin denormales) | PASS | 2.12 % de un nucleo |
| G. Recuperacion tras NaN / infinitos en la entrada | PASS | salida valida 2 s despues |
| H. Senales extremas (+40 dBFS y -200 dBFS) | PASS | +40 dBFS: pico 40.5 dB, CPU 1.8 %  -200 dBFS: pico -196.2 dB, CPU 1.8 %   |
| I. Guardar y cargar el estado en otra instancia | PASS | 17 parametros, 0 distintos  |
| I2. Estados corruptos, truncados, vacios o ajenos | PASS | sin fallos; el plugin sigue funcionando |
| J. Instancias independientes (1-64) con parametros distintos | PASS | la primera no cambia |
| J2. CPU total con 1 / 8 / 16 / 32 / 64 instancias (un nucleo) | PASS | 1: 1.9 %  8: 16.7 %  16: 33.9 %  32: 73.2 %  64: 153.3 %   |
| K. Inventario de parametros y escritura de valores (texto -> valor) | PASS | 17 parametros |
| L. Valores extremos combinados al azar: sin NaN ni infinitos | PASS | salida siempre valida |
| L2. Pico maximo con mandos al extremo (entrada -6 dBFS) | PASS | 3.1 dBFS |
| M. En blanco: barrido, ruido rosa y multitono sin cambios | PASS | residuo -136.5 dBFS |
| N. Sin reservar memoria en el hilo de audio (proceso continuo) | PASS | 0 reservas en 1 s |
| N2. Sin reservar memoria al automatizar todos los mandos | PASS | 0 reservas en 1 s con cambios cada 8 bloques |
