# Canal Hankins CH: parámetros

| ID | Nombre | MÃ­nimo | MÃ¡ximo | Por defecto | Unidad | Pasos | Texto (mÃ­n / defecto / mÃ¡x) | Texto â valor |
|---|---|---|---|---|---|---|---|---|
| ch_gate_thr | Puerta: umbral | -80 | 0 | -50 | dB | 0 | -80,0 dB / -50,0 dB / 0,0 dB | OK |
| ch_gate_range | Puerta: reducción | 0 | 60 | 0 | dB | 0 | 0,0 dB / 0,0 dB / 60,0 dB | OK |
| ch_gate_rel | Puerta: cierre | 10 | 1000 | 120 | ms | 0 | 10 ms / 120 ms / 1000 ms | OK |
| la_model | Lancaster: modelo | 0 | 2 | 0 |  | 3 | 1073 / 1073 / 1081 | OK |
| la_hpf | Lancaster: filtro de graves | 0 | 5 | 0 |  | 6 | 0 / 0 / 5 | OK |
| la_lpf | Lancaster: filtro de agudos | 0 | 5 | 0 |  | 6 | 0 / 0 / 5 | OK |
| la_lo_freq | Lancaster: graves, frecuencia | 0 | 4 | 1 |  | 5 | 0 / 1 / 4 | OK |
| la_lo_gain | Lancaster: graves, ganancia | -18 | 18 | 0 | dB | 0 | -18,0 dB / 0,0 dB / +18,0 dB | OK |
| la_lo_peak | Lancaster: graves en campana | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| la_lm_freq | Lancaster: medios graves, frecuencia | 0 | 9 | 3 |  | 10 | 0 / 3 / 9 | OK |
| la_lm_gain | Lancaster: medios graves, ganancia | -18 | 18 | 0 | dB | 0 | -18,0 dB / 0,0 dB / +18,0 dB | OK |
| la_lm_hiq | Lancaster: medios graves, Hi-Q | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| la_mid_freq | Lancaster: medios, frecuencia | 0 | 9 | 2 |  | 10 | 0 / 2 / 9 | OK |
| la_mid_gain | Lancaster: medios, ganancia | -18 | 18 | 0 | dB | 0 | -18,0 dB / 0,0 dB / +18,0 dB | OK |
| la_mid_hiq | Lancaster: medios, Hi-Q | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| la_hi_freq | Lancaster: agudos, frecuencia | 0 | 4 | 0 |  | 5 | 0 / 0 / 4 | OK |
| la_hi_gain | Lancaster: agudos, ganancia | -18 | 18 | 0 | dB | 0 | -18,0 dB / 0,0 dB / +18,0 dB | OK |
| la_hi_peak | Lancaster: agudos en campana | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| la_drive | Lancaster: saturación | 0 | 100 | 0 |  | 0 | 0 % / 0 % / 100 % | OK |
| la_output | Lancaster: salida | -18 | 12 | 0 | dB | 0 | -18,0 dB / 0,0 dB / 12,0 dB | OK |
| ch_comp_thr | Compresor: umbral | -50 | 0 | 0 | dB | 0 | -50,0 dB / 0,0 dB / 0,0 dB | OK |
| ch_comp_ratio | Compresor: ratio | 1 | 20 | 4 |  | 0 | 1,0:1 / 4,0:1 / 20,0:1 | OK |
| ch_comp_att | Compresor: ataque | 0.1 | 100 | 10 | ms | 0 | 0,1 ms / 10 ms / 100 ms | OK |
| ch_comp_rel | Compresor: release | 10 | 2000 | 150 | ms | 0 | 10 ms / 150 ms / 2000 ms | OK |
| ch_comp_style | Compresor: estilo | 0 | 6 | 0 |  | 7 | Limpio / Limpio / Bombeo | OK |
| ch_comp_makeup | Compresor: ganancia | -6 | 24 | 0 | dB | 0 | -6,0 dB / 0,0 dB / 24,0 dB | OK |
| ch_ds_freq | De-esser: frecuencia | 3000 | 12000 | 6500 |  | 0 | 3,0 kHz / 6,5 kHz / 12,0 kHz | OK |
| ch_ds_amount | De-esser: cantidad | 0 | 12 | 0 | dB | 0 | 0,0 dB / 0,0 dB / 12,0 dB | OK |
| ch_order | Orden | 0 | 1 | 0 |  | 2 | EQ primero / EQ primero / Compresor primero | OK |
| bypass | Bypass | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| autogain | Auto-ganancia | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| delta | Delta | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| phase | Fase invertida | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
| channel | Canal | 0 | 4 | 0 |  | 5 | Estéreo / Estéreo / Derecha | OK |
| quality | Calidad | 0 | 1 | 0 |  | 2 | Eco / Eco / Alta | OK |
| live | Directo (sin latencia) | 0 | 1 | 0 |  | 2 | Off / Off / On | OK |
