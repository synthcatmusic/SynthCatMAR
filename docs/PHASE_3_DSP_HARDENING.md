# Estabilización del DSP de la Fase 3

La base de trabajo es `730771afeba6c2d1148bc67d85e926c98d448841` de `audit/phase-3-transition`. La versión sigue siendo 0.3.0 y la rama de revisión es `audit/phase-3-dsp-hardening`. Se conservaron el arnés EBU, la política de CI y las correcciones de compilación de la transición. La Fase 3 sigue siendo el alcance de este trabajo. [Auditoría de transición](PHASE_3_AUDIT.md)

## Loudness integrado

El histograma anterior decidía la membresía mediante el centro del bin de 0,01 LU. En el caso adversarial, 100 bloques de −30,006 LUFS quedaban por debajo del umbral −30,0055 LUFS, aunque su centro de bin quedaba por encima. Entraban los 101 bloques y el resultado era **−20,005500 LUFS**. La referencia de bloque completo acepta uno y da **−0,415031 LUFS**. La nueva puerta seleccionó ese mismo bloque y reprodujo la referencia dentro de 10⁻¹⁰ LU. También se comprobó que un bloque a +60 LUFS sigue siendo válido, donde el histograma anterior saturaba. [Regresiones y referencia](../Source/Tests/IntegratedLoudnessGateTests.cpp)

Para cada bloque que supera la puerta absoluta, se inserta su energía lineal `z` como clave en un AVL preasignado. Cada nodo guarda la multiplicidad, la suma de energías y esos dos agregados para su subárbol. Con `N` bloques aptos y suma `S`, la puerta relativa de −10 LU equivale a `T = (S/N) × 0,1`. La consulta acumula los nodos con `z > T` y sus subárboles enteros cuando corresponde. Se convierte a LUFS una vez, después de promediar las energías seleccionadas.

| Solución evaluada | Precisión y coste |
| --- | --- |
| Histograma fino | Mantiene memoria fija, pero cualquier bin finito puede agrupar muchos bloques a ambos lados de la puerta. La resolución en LU del bin no acota por sí sola el error en LU de salida. El histograma anterior reservaba 132 kB para integrada y recorría los bins en cada hop. |
| Vector de todos los bloques y exploración | Es el método de referencia, con acumulación en `long double` y comparación de todas las energías originales. Requiere O(N) memoria y O(N) por lectura. Preasignar una duración finita resolvería las asignaciones, aunque el peor coste por hop seguiría creciendo hasta ese límite. |
| AVL preasignado con reserva para agrupación | La inserción y la consulta tienen coste O(log U), con `U` claves distintas y altura máxima 22 para la reserva actual. Reiniciar descarta la raíz en O(1). La rama exacta conserva energías y duplicados, con redondeo de aritmética de doble precisión. |

La capacidad exacta es de **65 536 energías distintas**, unos **109 minutos** a diez bloques distintos por segundo. Repetir una clave existente permite conservar la precisión durante más tiempo. Una vez agotada la capacidad, solo se agrupan las claves nuevas en 9400 bins suplementarios de 0,05 LU entre −70 y +400 LUFS. Los sumatorios, la puerta global y los recuentos siguen incluyendo todos los bloques. Las claves agrupadas se clasifican por el centro del bin, de modo que el error de membresía puede volver en sesiones que agoten la reserva. El medidor muestra `approx. (gate capacity)` desde la primera agrupación hasta el reset. La exactitud indefinida ante un flujo arbitrario de energías distintas requeriría memoria sin límite. El histograma de LRA conserva su comportamiento.

El test de referencia comparó en cada prefijo 768 lecturas ordenadas, inversas y aleatorias, además de los casos adversarial, empate estricto en la puerta, nivel alto, agotamiento y reset. Los tests existentes contra NumPy/SciPy siguen pasando a 44,1, 48 y 96 kHz, con diferencia integrada inferior a 0,00001 LU a la resolución del registro. [Implementación](../Source/DSP/LoudnessMeter/IntegratedLoudnessGate.cpp) · [Pruebas del procesador](../Source/Tests/LoudnessMeterTests.cpp)

## True Peak

La pérdida original combina atenuación del FIR en su transición cerca de Nyquist y muestreo del máximo sobre una rejilla finita. El barrido compara funciones analíticas de pico unitario, con un seno a Fs/4 y bancos de tonos en cinco bandas entre 0,104 y 0,498 veces Fs. Cada banco se evalúa en 17 posiciones de fase, de 0 a 0,5 muestras. Dado que el filtro usa frecuencia normalizada, las bandas cambian en Hz al variar Fs. El runner C++ comprueba además la señal original a 44,1, 48, 88,2, 96, 176,4 y 192 kHz. [Barrido NumPy](../tools/reference/true_peak_sweep.py) · [Regresión C++](../Source/Tests/TruePeakTests.cpp)

| Geometría | MAC por muestra/canal | Error original, fase 0,375 | Peor error en las 17 fases de esa banda |
| --- | ---: | ---: | ---: |
| Base 4×, soporte 49, β=9 | 196 | −0,9851 dB | −1,780 dB |
| 8×, soporte 49, β=9 | 336 | −0,9852 dB | −1,780 dB |
| 4×, soporte 97, β=3 | 288 | −0,4900 dB | −0,644 dB |
| **4×, soporte 161, β=3** | **480** | **−0,1889 dB** | **−0,191 dB** |
| 4×, soporte 193, β=5 | 576 | −0,2406 dB | −0,271 dB |
| 8×, soporte 161, β=3 | 1120 | −0,1023 dB | −0,140 dB |
| 8×, soporte 257, β=5 | 1792 | −0,0542 dB | −0,089 dB |
| Base 2×, soporte 65, β=9 | 130 | −0,9852 dB | −1,780 dB |
| **2×, soporte 129, β=3** | **128** | **−0,3709 dB** | **−0,561 dB** |
| 1× desde 192 kHz, sin cambios | 0 | −0,9852 dB | −1,780 dB |

Las cifras de la tabla corresponden al modelo de convolución periódica. Los MAC cuentan el producto escalar, sin incluir acceso a memoria o comparación de picos. En C++, 4× midió **−0,1888 dB** en el caso de 48 kHz. Aumentar solo el factor dejó intacto el fallo original. El soporte más largo con β=3 estrecha la transición, a costa de mayor rizado que β=5. En el barrido seleccionado a 4× se observó hasta +0,010 dB en otra banda y hasta −1,385 dB en la más próxima a Nyquist, 0,491–0,498 Fs. El paso de 4× a 8× reduce la pérdida de rejilla, con un coste mayor y una mejora más pequeña en el caso objetivo.

La fase entera usa la muestra retardada exacta como cota inferior. Solo se evalúan las fases fraccionarias. Se omite el coeficiente exterior que tiene peso cero y se normaliza cada fase a ganancia DC unitaria. Cuatro sumas parciales reducen la cadena de dependencias del producto escalar. El retardo de **medición** pasa de 24 a 80 muestras a 4×, y de 32 a 64 a 2×. Son 1,67 ms a 48 kHz y 0,67 ms a 96 kHz. Se conserva la latencia de audio y la comparación de los eventos inter-muestra con la muestra retardada correspondiente. [Interpolador](../Source/DSP/TruePeakMeter/TruePeakInterpolator.cpp)

Se mantuvo la selección de factores y la política 1× desde 192 kHz. Allí un seno Fs/4 con fase de 45° todavía pierde 3,010 dB frente a su pico analítico. También siguen influyendo la proximidad a Nyquist y la cola FIR al terminar el último bloque. Los casos EBU regenerados 15–23 pasaron sus tolerancias existentes y las cuatro señales periódicas de referencia mantuvieron su tolerancia de 0,03 dB. Los valores de la tabla acotan solo los estímulos evaluados.

## Concurrencia del historial

En la base, publicar el contador de escritura con release no impedía que, durante la lectura, el escritor reutilizase una posición del anillo o reiniciase el contador. Un lector podía ver escalas de publicaciones distintas en un mismo punto o juntar dos cronologías, aunque cada escalar fuese atómico. El fallo era de coherencia lógica y se reprodujo con **15 copias incoherentes de 31 081** en una ejecución acelerada sobre la base.

El único escritor delimita cada `push` y `clear` con revisiones impar y par. La revisión, el contador y los escalares usan operaciones atómicas secuencialmente consistentes. Si ambas lecturas de revisión observan el mismo valor par, la copia completa queda entre publicaciones en el orden total. `clear` también cambia la revisión, aunque repita el valor del contador. Una copia rechazada tampoco accede concurrentemente a memoria ordinaria compartida. Los tipos atómicos requeridos tienen verificación estática de que son lock-free.

El escritor nunca espera al lector. El lector intenta hasta dos veces y devuelve un estado de contención si no logra una copia. La interfaz intercambia su buffer activo con el temporal únicamente tras una copia coherente. Conserva la gráfica anterior durante la contención y la vacía cuando recibe un reset coherente. Se conserva el número de puntos expuestos tras la primera vuelta del anillo. El protocolo requiere un único escritor y el ciclo de vida ya exigía serializar `prepare` con el audio. El historial y el triple buffer de medidores siguen siendo publicaciones independientes. [Historial](../Source/DSP/Metering/LoudnessHistory.h) · [Interfaz](../Source/GUI/Meters/LoudnessPanel.cpp) · [Prueba de estrés](../Source/Tests/HistoryStress.h)

La prueba alterna lecturas de 64 puntos y del anillo completo mientras escribe 48 secuencias de 6128 puntos y resetea entre ellas. La suite observó copias aceptadas y rechazos por contención con **cero copias incoherentes**. GCC ThreadSanitizer ejecutó el mismo arnés de historial y terminó sin diagnósticos. Esa ejecución aceptó 8 copias, rechazó 21 755 por contención y encontró 0 incoherentes. El recuento depende de la planificación. El alcance de TSan fue este componente y su arnés concurrente. Una segunda ejecución aceptó 69 545 copias, rechazó 87 530 y volvió a obtener 0 incoherentes.

## Coste y validación

| Memoria controlada | Base | Revisión |
| --- | ---: | ---: |
| Puerta integrada, reserva dinámica en `prepare` | 132 000 B | 4 196 472 B por medidor |
| Histograma LRA | 132 000 B | 132 000 B |
| FIR 4× recién preparado | 1176 B/canal | 3208 B/canal |
| FIR 2× recién preparado | 1040 B/canal | 1544 B/canal |
| Historial del procesador, `sizeof` en Linux x64 | 72 008 B | 72 016 B |
| Listado de puntos del editor abierto | 72 000 B | 144 000 B |

Las cifras de las tablas excluyen el overhead del asignador y otras estructuras del procesador y de la GUI. Los FIR pueden mantener capacidad ya reservada al cambiar la tasa. El tamaño de la reserva exacta es el compromiso principal para proyectos con muchas instancias. Las pruebas de asignaciones de `processBlock`, cadena, metering, cambios de umbral y reset siguen pasando con cobertura Linux `FULL`. La puerta y el FIR operan sobre almacenamiento reservado en `prepare`. Una sonda con AddressSanitizer y UndefinedBehaviorSanitizer llenó el árbol exacto y los 9400 bins suplementarios, y ejercitó cambios de tasa del FIR, sin diagnósticos. El audio sigue libre de operaciones de E/S, espera del lector y asignaciones en las rutas comprobadas.

Medición pareada en Debian 13.7 x86_64, GCC 14.2.0, Release y JUCE 8.0.8. Cada valor es la mediana de tres ejecuciones alternas de la prueba del motor de metering completo. Usa tonos estéreo de 997 Hz durante 10 s, en bloques de 512 muestras. Son porcentajes de tiempo de procesamiento sobre tiempo de audio, sin GUI. El ahorro de la puerta compensa los productos escalares adicionales en este ensayo. Los tiempos por callback en un DAW y la ocupación de memoria con muchas instancias quedan por medir.

| Fs | Base | Revisión |
| --- | ---: | ---: |
| 44,1 kHz | 0,93 % | 0,70 % |
| 48 kHz | 0,92 % | 0,76 % |
| 96 kHz | 1,46 % | 0,53 % |
| 192 kHz | 0,30 % | 0,30 % |

| Validación | Tests | Comprobaciones | Fallos | Omisiones |
| --- | ---: | ---: | ---: | ---: |
| Base Linux Release `730771a` | 84 | 1285 | 0 | 1 |
| Revisión Linux Release | 90 | 3730 | 0 | 1 |
| Pruebas Python de preparación EBU | 6 | — | 0 | 0 |
| Arnés EBU con WAV sintéticos | 64 WAV | 118 mediciones | 0 | 0 |

La geometría que esperaba el test del interpolador se actualizó al nuevo soporte. Se conservaron los casos y tolerancias anteriores y la prueba de 192 kHz. Los tests de compatibilidad de estados 0.1/0.2 y de restauración de parámetros pasaron. Se conservan IDs, formato de estado y latencia del plugin. La revisión también compiló el VST3 Linux y JUCE pudo cargarlo y generar su manifiesto 0.3.0.

La omisión en ambas suites corresponde al corpus original de EBU. El intento de descarga devolvió 403 desde este entorno. Los 64 WAV sintéticos ejercitan el mismo arnés, incluida la comparación True Peak, y se generan temporalmente durante las pruebas. Los resultados oficiales de la auditoría anterior se atribuyen al commit que se evaluó entonces. Antes de integrar esta revisión queda pendiente ejecutar los jobs Windows y EBU con los originales, además de validar el retardo de indicación en un DAW. Las mediciones de esta revisión no establecen conformidad normativa.

## Reproducción

Desde la raíz del repositorio, con JUCE 8.0.8 y las dependencias del entorno activadas:

```bash
source /workspace/synthcat-linux/env.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 cmake -S . -B build-phase3-audit -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/workspace/synthcat-linux/JUCE \
  -DCMAKE_PREFIX_PATH="$synthcat_root/usr"
cmake --build build-phase3-audit --parallel 4 --target SynthCatTests SynthCatMasteringToolkit_VST3
runner=build-phase3-audit/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests
"$runner" --fail-on-skip --allow-missing-ebu
ctest --test-dir build-phase3-audit --output-on-failure
python3 tools/reference/true_peak_sweep.py
python3 -m unittest discover -s scripts -p test_prepare_ebu_test_set.py
```

Para el ensayo de CPU, compilar también `730771a` con las mismas opciones en otro directorio y alternar tres ejecuciones de cada runner. Comparar las líneas `% of one core`. Para el estrés con TSan:

```bash
cat > /tmp/synthcat-history-tsan.cpp <<'CPP'
#include "Tests/HistoryStress.h"
#include <iostream>
int main() {
    const auto r = synthcat::test::stressLoudnessHistory();
    std::cout << r.accepted << " accepted, " << r.rejected << " rejected, "
              << r.inconsistent << " inconsistent\n";
    return !(r.accepted > 0 && r.rejected > 0 && r.inconsistent == 0);
}
CPP
g++ -g -O1 -std=c++17 -fsanitize=thread -pthread -ISource \
  /tmp/synthcat-history-tsan.cpp -o /tmp/synthcat-history-tsan
TSAN_OPTIONS=halt_on_error=1 /tmp/synthcat-history-tsan
```

Para los originales se aplica la [preparación EBU y ejecución estricta](MEASUREMENT.md#official-ebu-test-files) de la transición. Los archivos EBU se obtienen de su fuente oficial.
