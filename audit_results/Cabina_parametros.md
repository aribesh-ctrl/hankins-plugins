# Axial Compressor: parámetros

| ID | Nombre | MÃ­nimo | MÃ¡ximo | Por defecto | Unidad | Pasos | Texto (mÃ­n / defecto / mÃ¡x) | Texto â valor |
|---|---|---|---|---|---|---|---|---|
| comp_mode | Modo | 0 | 4 | 0 |  | 5 | Cabina / Cabina / Formación | OK |
| comp_mix | Mezcla | 0 | 100 | 100 |  | 0 | 0 % / 100 % / 100 % | OK |
| cb_thr | Cabina: umbral | -60 | 0 | 0 | dB | 0 | -60,0 dB / 0,0 dB / 0,0 dB | OK |
| cb_ratio | Cabina: ratio | 1 | 20 | 4 |  | 0 | 1,0:1 / 4,0:1 / 20:1 | OK |
| cb_knee | Cabina: rodilla | 0 | 24 | 0 | dB | 0 | 0,0 dB / 0,0 dB / 24,0 dB | OK |
| cb_att | Cabina: ataque | 0.01 | 250 | 10 | ms | 0 | 10 µs / 10 ms / 250 ms | OK |
| cb_rel | Cabina: release | 5 | 2500 | 100 | ms | 0 | 5,0 ms / 100 ms / 2500 ms | OK |
| cb_auto | Cabina: release automático | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| cb_hold | Cabina: hold | 0 | 500 | 0 | ms | 0 | 0 µs / 0 µs / 500 ms | OK |
| cb_range | Cabina: rango | 0 | 60 | 60 | dB | 0 | 0,0 dB / 60,0 dB / 60,0 dB | OK |
| cb_look | Cabina: lookahead | 0 | 20 | 0 | ms | 0 | 0 µs / 0 µs / 20 ms | OK |
| cb_style | Cabina: estilo | 0 | 6 | 0 |  | 7 | Limpio / Limpio / Bombeo | OK |
| cb_sc_hpf | Cabina: sidechain, corte de graves | 20 | 500 | 20 | Hz | 0 | 20 Hz / 20 Hz / 500 Hz | OK |
| cb_sc_lpf | Cabina: sidechain, corte de agudos | 1000 | 20000 | 20000 | Hz | 0 | 1,0 kHz / 20,0 kHz / 20,0 kHz | OK |
| cb_gain | Cabina: ganancia | -12 | 24 | 0 | dB | 0 | -12,0 dB / 0,0 dB / 24,0 dB | OK |
| nv_model | Nivelador: modelo | 0 | 2 | 1 |  | 3 | LA-2 / LA-2A Gray / LA-2A Silver | OK |
| nv_peak | Nivelador: reducción de picos | 0 | 100 | 0 |  | 0 | 0 / 0 / 100 | OK |
| nv_gain | Nivelador: ganancia | -10 | 30 | 0 | dB | 0 | -10,0 dB / 0,0 dB / 30,0 dB | OK |
| nv_limit | Nivelador: limitar | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| nv_emph | Nivelador: énfasis | 0 | 10 | 0 |  | 0 | 0,0 / 0,0 / 10,0 | OK |
| ff_rev | Sesenta y Siete: revisión | 0 | 3 | 1 |  | 4 | Rev A (Bluestripe) / Rev E (Blackface LN) / Rev H (Silverface) | OK |
| ff_in | Sesenta y Siete: entrada | -20 | 40 | 0 | dB | 0 | -20,0 dB / 0,0 dB / 40,0 dB | OK |
| ff_out | Sesenta y Siete: salida | -40 | 20 | 0 | dB | 0 | -40,0 dB / 0,0 dB / 20,0 dB | OK |
| ff_att | Sesenta y Siete: ataque | 1 | 7 | 4 |  | 7 | 1 / 4 / 7 | OK |
| ff_rel | Sesenta y Siete: release | 1 | 7 | 4 |  | 7 | 1 / 4 / 7 | OK |
| ff_ratio | Sesenta y Siete: ratio | 0 | 4 | 0 |  | 5 | 4:1 / 4:1 / Todos | OK |
| mu_in | Mustang: entrada | -20 | 20 | 0 | dB | 0 | -20,0 dB / 0,0 dB / 20,0 dB | OK |
| mu_thr | Mustang: umbral | 0 | 10 | 0 |  | 0 | 0,0 / 0,0 / 10,0 | OK |
| mu_tc | Mustang: constante de tiempo | 1 | 7 | 2 |  | 7 | 1 / 2 / 7 | OK |
| mu_trans | Mustang: transitorios | 0 | 30 | 0 | ms | 0 | 0 µs / 0 µs / 30 ms | OK |
| mu_ms | Mustang: lateral / vertical (M/S) | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| mu_out | Mustang: salida | -20 | 20 | 0 | dB | 0 | -20,0 dB / 0,0 dB / 20,0 dB | OK |
| bu_thr | Formación: umbral | -30 | 15 | 0 | dB | 0 | -30,0 dB / 0,0 dB / 15,0 dB | OK |
| bu_ratio | Formación: ratio | 0 | 2 | 0 |  | 3 | 2:1 / 2:1 / 10:1 | OK |
| bu_att | Formación: ataque | 0 | 5 | 5 |  | 6 | 0,1 ms / 30 ms / 30 ms | OK |
| bu_rel | Formación: release | 0 | 4 | 4 |  | 5 | 0,1 s / Auto / Auto | OK |
| bu_gain | Formación: ganancia | -5 | 20 | 0 | dB | 0 | -5,0 dB / 0,0 dB / 20,0 dB | OK |
| bu_hpf | Formación: filtro del sidechain | 0 | 3 | 0 |  | 4 | Apagado / Apagado / 150 Hz | OK |
| comp_link | Clave | 0 | 8 | 0 |  | 9 | Propia / Propia / Escucha 4 | OK |
| bu_sat | Formación: saturación VCA | 0 | 100 | 0 |  | 0 | 0 % / 0 % / 100 % | OK |
| bypass | Bypass | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| autogain | Auto-ganancia | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| delta | Delta | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| phase | Fase invertida | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| channel | Canal | 0 | 4 | 0 |  | 5 | Estéreo / Estéreo / Derecha | OK |
| quality | Calidad | 0 | 1 | 0 |  | 2 | Eco / Eco / Alta | OK |
| live | Directo (sin latencia) | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
