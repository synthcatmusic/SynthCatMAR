# Auditoría de transición de SynthCat Mastering Toolkit v0.3.0

Este informe conserva las mediciones de la transición. La estabilización posterior se registra en un [informe separado](PHASE_3_DSP_HARDENING.md).

La compilación Release de Linux x64 y la suite del commit de referencia se reprodujeron. La revisión amplía el arnés EBU, convierte las omisiones imprevistas en fallos de CI y documenta tres límites observados en el DSP existente. La evidencia de los WAV originales, Windows x64 y FL Studio procede del informe externo comunicado por el propietario.

## Base y condiciones de trabajo

- Repositorio `synthcatmusic/SynthCatMasteringToolkit`. La ref remota `integration/phase-3` y `refs/pull/1/head` apuntaban a `35d5f3cf9f95d7ccf31a024fc0db91ab6437f087`. La rama local `audit/phase-3-transition` parte de ese SHA. El `CMakeLists.txt` y `CMAKE_PROJECT_VERSION` confirmaron **0.3.0**.
- Debian 13.7, x86_64, glibc 2.41, GCC 14.2.0, C++17, CMake 3.31.6, Ninja 1.12.1 y JUCE 8.0.8 (`d6181bde38d858c283c3b7bf699ce6340c050b5d`). La comprobación de referencias usó Python 3.12.14, NumPy 2.3.5, SciPy 1.17.0 y pyloudnorm 0.1.1.
- Se aplicó el diff a una rama de revisión local. Los parámetros, formato de estado, rutas de audio y algoritmos de medición conservan su comportamiento. La Fase 4 queda fuera de esta transición.

## Evidencia

| Lectura | Tests | Comprobaciones | Fallos | Omisiones |
| --- | ---: | ---: | ---: | ---: |
| Linux Release del commit de referencia, reproducido | 82 | 1268 | 0 | 1 |
| Linux Release con las correcciones, reproducido | 84 | 1285 | 0 | 1 |
| Windows x64 MSVC Release del commit de referencia, externo | 82 | 1267 | 0 | 1 |
| Windows x64 MSVC Debug CRT del commit de referencia, externo | 82 | 1268 | 0 | 1 |
| Núcleo DSP C++ con WAV originales EBU v5.0, externo | 64 WAV | 118 | 0 | — |

Los totales de tests son los que muestra el runner, incluida la entrada omitida. En Linux, la única omisión fue el corpus EBU original. El arnés local evaluó 64 WAV sintéticos en 118 comparaciones, incluida la reconstrucción independiente de True Peak 20–23 y los sucedáneos de dos programas. También pasó la prueba de archivos ausentes, duplicados e ilegibles. CTest ejecutó su entrada `SynthCatTests` (1/1). La sonda DSP independiente también se ejecutó con AddressSanitizer y UndefinedBehaviorSanitizer sin diagnósticos. El VST3 de Release resolvió las dependencias ELF, exportó `GetPluginFactory`, `ModuleEntry` y `ModuleExit` y el helper de JUCE generó un manifiesto 0.3.0.

El propietario comunicó **8/8** pruebas funcionales superadas en FL Studio y una comparación satisfactoria con Youlean Loudness Meter 2. También facilitó resultados de una compilación directa del núcleo DSP C++ sin JUCE con GCC 14.2.0 en Linux x64. Esa ejecución usó los 64 WAV originales, incluidos True Peak 20–23. La lectura del PR por API devolvió `Forbidden` y su vista web devolvió 404 desde esta instancia. Se pudo verificar su ref Git. Los datos externos se registran tal como los facilitó el propietario. [PR #1](https://github.com/synthcatmusic/SynthCatMasteringToolkit/pull/1)

| Programa original | I esperado y resultado externo | LRA esperado y resultado externo |
| --- | --- | --- |
| `seq-3341-7_seq-3342-5-24bit.wav` | −23,0 ±0,1 LUFS. Una pasada −22,986, repetido −22,989 | 5 ±1 LU. Con 1,5 s de silencio 4,980, repetido 4,970 |
| `seq-3341-2011-8_seq-3342-6-24bit-v02.wav` | −23,0 ±0,1 LUFS. Una pasada −22,998, repetido −22,997 | 15 ±1 LU. Con 1,5 s de silencio 14,990, repetido 14,960 |

## Revisión de fases 1 y 2

| Área | Observación y evidencia |
| --- | --- |
| Ganancia y bypass | El procesador admite mono y estéreo con entrada y salida del mismo tamaño. El camino a unidad usa una salida temprana sin multiplicar. La automatización usa los valores atómicos de APVTS y rampas de 20 ms. Las pruebas cubren unidad exacta, canales, tamaños de bloque, señales de nivel bajo, continuidad y bypass alineado. |
| Latencia y reordenación | La cadena fija la latencia como suma de módulos durante `prepare`. El bypass por módulo usa el buffer seco retardado y mantiene caliente el camino procesado. El cambio de orden cruza al seco global, reordena y reinicia el estado, espera el relleno y cruza de vuelta. Los tests cubren latencia sumada, anclas, permutaciones válidas, planes inválidos, transiciones y ausencia de asignaciones en esos casos. |
| Concurrencia | La permutación cabe en un atómico de 64 bits y se publica con release/acquire. Los flags y las ganancias cruzan mediante atómicos. El registro de módulos y `prepare` dependen de que el host no los solape con audio activo. Las automatizaciones se observan al comienzo de la llamada correspondiente y las fases internas de las rampas se cuentan en muestras. |
| Memoria y coste | El anfitrión puede entregar bloques grandes y la cadena los divide en secciones de hasta 2048 muestras. Los arrays, buffers secos y líneas de retardo se asignan antes de procesar. El bypass caliente mantiene el coste de los módulos. Reordenar ejecuta `reset` y borra retardos en el callback, por lo que módulos futuros con retardos grandes necesitan un presupuesto por callback. En 0.3.0 solo están registradas las dos ganancias, con latencia 0. |
| Estado y GUI | Los IDs congelados de ganancia y bypass conservan sus versiones. El nodo `CHAIN` restaura y sanea orden. El cargador rechaza raíces distintas. Los tests confirman la lectura de estados 0.1/0.2, con valores por defecto para los parámetros de metering. APVTS y XML pueden bloquear y asignar en callbacks de estado y permanecen fuera de `processBlock`. El editor off-screen se verificó en varios tamaños. |

Archivos de referencia: [PluginProcessor](../Source/PluginProcessor.cpp), [parámetros](../Source/Parameters.h), [ModuleChain](../Source/DSP/Chain/ModuleChain.cpp), [estado](../Source/State/PluginState.cpp), [tests de cadena](../Source/Tests/ChainTests.cpp) y [arquitectura](ARCHITECTURE.md).

## Revisión de fase 3

### BS.1770 y EBU Tech 3341/3342

- El filtro K aplica dos biquads en doble precisión, un shelf y un paso alto RLB. Las dos bandas tienen estados independientes por canal. A 48 kHz, los coeficientes del script reproducen la tabla BS.1770 con una diferencia máxima de **8,88×10⁻¹⁶** y la ganancia a 997 Hz fue **0,6910 dB**. Se regeneró `ReferenceData.h` byte a byte, en un archivo temporal. A otras tasas, el generador Python reutiliza el prototipo del filtro, de modo que la comparación del diseño es más independiente a 48 kHz. pyloudnorm aporta un contraste de implementación con distinta normalización RLB. [KWeighting](../Source/DSP/LoudnessMeter/KWeighting.cpp) · [Referencia SciPy](../tools/reference/make_golden.py)
- Momentary usa 400 ms completos, Short-term 3 s y máximos hasta reset. El valor LUFS usa la suma de energías K ponderadas de uno o dos canales y la constante −0,691. RMS y crest factor se calculan sobre energía sin ponderar. Una señal duplicada en estéreo incrementa la lectura unos 3,01 LU frente a un solo canal. Los tests ejercitan calibración, silencio, mono, tasas entre 44,1 y 192 kHz, finales de ventana, máximos y el cálculo relativo frente al modelo de referencia. [LoudnessMeter](../Source/DSP/LoudnessMeter/LoudnessMeter.cpp) · [Tests de loudness](../Source/Tests/LoudnessMeterTests.cpp)
- La integrada usa bloques de 400 ms a intervalos de 100 ms, puerta absoluta estricta a −70 LUFS y relativa a −10 LU. LRA muestrea la ventana S cada 100 ms, aplica puerta absoluta a −70 LUFS y relativa a −20 LU y calcula P95−P10 con el rango redondeado de Tech 3342. LRA puede aparecer desde 3 s y se marca en asentamiento hasta 60 s. El redondeo de la ventana a muestras fija la rejilla a partir del reset. [LoudnessMeter](../Source/DSP/LoudnessMeter/LoudnessMeter.cpp) · [Histograma](../Source/DSP/LoudnessMeter/LoudnessHistogram.cpp)
- **Cuantización reproducida.** El histograma guarda sumas de energía con doble precisión y 11 000 bins de 0,01 LU entre −70 y aproximadamente +40 LUFS. Una prueba de 101 bloques, con 100 situados a −30,006 LUFS frente a una puerta a −30,0055, seleccionó los 101 con el histograma. Una puerta exacta selecciona solo el fuerte. Resultados **−20,005500 frente a −0,415031 LUFS**, diferencia **−19,590469 LU** para esta distribución adversarial. Un único bloque a +60 LUFS también dio una lectura inválida por saturación del bin superior. Para percentiles con la misma población y dentro del rango, la diferencia de dos redondeos puede alcanzar 0,01 LU. El cambio de población en la puerta tiene otro orden de magnitud. [Sonda reproducible](../tools/reference/phase3_edge_probe.cpp)
- El alcance comprobado comprende mono/estéreo y los tests enumerados. Tech 3341 caso 6 usa 5.0 y queda fuera de los layouts soportados. Quedan por contrastar BS.2217, layouts multicanal e inmersivos, ponderación por posición, LFE y tasas distintas de las enumeradas. La evidencia no permite afirmar conformidad integral ni certificación. [ITU-R BS.1770](https://www.itu.int/rec/R-REC-BS.1770/en) · [EBU Tech 3341](https://tech.ebu.ch/publications/tech3341) · [EBU Tech 3342](https://tech.ebu.ch/publications/tech3342)

### True Peak y contadores

El FIR polifásico usa sinc con ventana Kaiser β=9, corte a Nyquist de entrada, 49 coeficientes por fase a 4× y 65 a 2×. La normalización se aplica al prototipo completo. El desplazamiento auditable es de 24 muestras a 4× y 32 a 2×. La rama 1× activa a partir de 192 kHz devuelve el pico de muestra. El medidor libera la cola con ceros al evaluar archivos offline. En un DAW, la aparición de esa cola depende de los bloques entregados después del último audio. [Interpolador](../Source/DSP/TruePeakMeter/TruePeakInterpolator.cpp) · [Tests True Peak](../Source/Tests/TruePeakTests.cpp)

| Sonda analítica | Medición | Diferencia frente a la referencia |
| --- | ---: | ---: |
| Seno Fs/4 a 45°, 48 kHz, 4× | −0,000019 dBTP | −0,000019 dB |
| Seno Fs/4 a 45°, 96 kHz, 2× | −0,000041 dBTP | −0,000041 dB |
| Seno Fs/4 a 45°, 192 kHz, 1× | −3,010300 dBTP | −3,010300 dB |
| 22 tonos coherentes de 22,75 a 23,80 kHz, tasa 48 kHz, 4× | −0,985150 dBTP | −0,985150 dB |

Las referencias son funciones analíticas evaluadas en una rejilla 128×, con máximo 0 dBTP en estos casos. La pérdida cerca de Nyquist combina la transición del FIR con la rejilla finita. Los casos regenerados 20–23 se mantienen dentro de su tolerancia y la evidencia externa original confirma esos cuatro casos concretos. Las cifras de la sonda muestran por qué esa evidencia no acota cualquier señal. [Sonda reproducible](../tools/reference/phase3_edge_probe.cpp)

El detector cuenta por canal muestras sobre umbral y rachas de clips. Las excursiones inter-muestra comparan el frame interpolado con su muestra retardada y tienen su propio contador de rachas. En modo 1×, ambos valores coinciden y no se detectan excursiones inter-muestra. Al cambiar el umbral, los totales anteriores permanecen y la siguiente llamada clasifica con el valor nuevo. La conmutación del umbral y la latencia del FIR importan al comparar eventos con una automatización rápida. [ClipDetector](../Source/DSP/ClippingDetector/ClipDetector.h) · [MeteringEngine](../Source/DSP/Metering/MeteringEngine.cpp)

### Tiempo real, concurrencia y rendimiento

- **Ruta de audio.** El metering lee el resultado posganancias y posbypass. Las pruebas de integración comprueban que no se modifica el audio, que el medidor sigue ganancia de salida y que el reset reinicia el historial y que los estados antiguos recuperan los valores por defecto de metering. Se descartan NaN, Inf y amplitudes absurdas antes de que lleguen a los filtros. El criterio aplica a la señal de medición. La ruta de audio conserva las muestras del host según su política de ganancias. `processBlock` consulta el playhead del host para auto-reset. La implementación del host queda fuera de la garantía de tiempo real del plugin. [PluginProcessor](../Source/PluginProcessor.cpp) · [Tests del procesador](../Source/Tests/MeteringProcessorTests.cpp)
- **Asignaciones y latencia de callback.** Pasaron las pruebas de asignación de `processBlock`, cadena y `MeteringEngine`, incluidos reordenación y resets, con cobertura `FULL` del ejecutable Linux. La instrumentación cubre las llamadas interceptadas en el hilo medido y no establece ausencia global de bloqueos, asignaciones en bibliotecas o fallos de plazo. Los dos histogramas ocupan unos 264 kB de datos y se recorren durante las actualizaciones de puerta y percentiles cada 100 ms. Un reset borra los bins en el hilo de audio. Los callbacks de alta carga y el comportamiento al acumular instancias merecen perfilado de percentiles, no solo de media. [Cobertura de asignaciones](ALLOCATION_TRACKING.md) · [LoudnessMeter](../Source/DSP/LoudnessMeter/LoudnessMeter.cpp)
- **Coste medido.** Una ejecución del binario revisado registró **0,86 %, 0,91 %, 1,46 % y 0,31 %** de un núcleo para el medidor estéreo a 44,1, 48, 96 y 192 kHz respectivamente. Son porcentajes de tiempo total frente a tiempo de audio del test, en este runner compartido. El FIR realiza 196 multiplicaciones por muestra/canal a 4× o 130 a 2× antes de optimizaciones. El tramo 1× evita ese coste. [Prueba de CPU](../Source/Tests/MeteringEngineTests.cpp)
- **Instantánea.** El triple buffer intercambia índices con acquire/release y tiene un productor y un lector. Los tests existentes estresan dos hilos. La GUI consume copia por valor. Las referencias directas al medidor son para consultas sin cambio de estado concurrente. Los picos simples usan intercambio atómico y compare/exchange. [TripleBuffer](../Source/DSP/LockFreeSnapshot.h) · [AtomicPeak](../Source/DSP/LockFree.h)
- **Historial.** Cada escalar es atómico, pero el gráfico carga tres valores por punto y los copia en una sola pasada. El margen de 64 entradas empieza tras el primer giro y no cubre un reset concurrente ni una pausa del lector. La sonda acelerada observó **2 de 1000** copias con al menos un punto mezclado o desordenado en una ejecución. Es una prueba de estrés deliberada y el número depende de la planificación. Su efecto visible es una posible inconsistencia transitoria en el gráfico. La coherencia de la instantánea principal es independiente del historial. La GUI puede copiar aproximadamente 6000 puntos a 20 Hz desde su hilo. [Historial](../Source/DSP/Metering/LoudnessHistory.h) · [GUI](../Source/GUI/Meters/LoudnessPanel.cpp) · [Sonda](../tools/reference/phase3_edge_probe.cpp)

## Correcciones y política de CI

- El fallo previo de `windows-ebu-official-files` fue reportado por el propietario como dos descargas fallidas y cero WAV evaluados. El workflow anterior absorbía los errores del paso PowerShell y toleraba el fallo de todo el job.
- El nuevo script obtiene de la página de publicación el enlace HTTPS de EBU para v5 y exige el SHA-256 **`9cc500b4df83f7c21855c74dce795ef5209a752bf884253ae57d0ce512efb062`** comunicado con la auditoría externa. Admite `--archive` con la misma verificación. Descarga a un directorio temporal, valida integridad y encabezados y publica la carpeta temporal solo después de validar cada WAV. Un checksum distinto, ZIP corrupto o nombre duplicado devuelve error. CI no guarda el ZIP/WAV como artefacto ni en caché. Las pruebas Python ejercitan descubrimiento, rechazo de URL ambigua o externa, digest erróneo, ZIP con nombres duplicados, WAV inválido y preparación correcta de un fixture sintético. [Script](../scripts/prepare_ebu_test_set.py) · [Tests](../scripts/test_prepare_ebu_test_set.py)
- Los nombres de los dos programas originales están asociados cada uno a cuatro comparaciones. Las pruebas de integrada usan una y dos copias consecutivas. LRA usa 1,5 s de silencio inicial y una o dos copias consecutivas. El runner valida cobertura de 64 WAV/118 comparaciones y emite diagnósticos por entrada ausente, ilegible, duplicada o fuera de tolerancia. [Arnés](../Source/Tests/EbuOfficialFilesTests.cpp) · [Casos](../Source/Tests/EbuCases.h)
- Release y Debug CRT usan `--fail-on-skip --allow-missing-ebu`. Se permite exclusivamente la ausencia declarada del corpus cuando no existe la variable. Con carpeta provista, los problemas del corpus son fallos. El job oficial usa estrictamente `--fail-on-skip`; también deja fallar la preparación. Se retiró `continue-on-error` de Debug CRT y del job oficial. Se verificaron el parseo del YAML y las opciones de los tres jobs localmente. Obligarlo para merge depende de las reglas del repositorio y de la decisión del propietario. [Workflow](../.github/workflows/build.yml)
- Se retiró la definición privada redundante de `JUCE_STANDALONE_APPLICATION` del runner y se conservó la heredada del plugin. La comprobación de ganancia unitaria sigue siendo exacta mediante `juce::exactlyEqual`. Se renombró el puntero local del playhead para eliminar `-Wshadow`. GCC aún informa comparaciones exactas deliberadas en otros tests de la fase 3.

## Reproducción

Desde el repositorio, con las dependencias activas. La instancia cloud usa el prefijo local que preparó el onboarding.

```bash
source /workspace/synthcat-linux/env.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 cmake -S . -B build-phase3-audit -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/workspace/synthcat-linux/JUCE \
  -DCMAKE_PREFIX_PATH="$synthcat_root/usr"
cmake --build build-phase3-audit --parallel 4 --target SynthCatTests SynthCatMasteringToolkit_VST3

runner=build-phase3-audit/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests
"$runner" --fail-on-skip --allow-missing-ebu
ctest --test-dir build-phase3-audit --output-on-failure

python3 -m unittest discover -s scripts -p test_prepare_ebu_test_set.py
python3 tools/reference/kweight_check.py
python3 tools/reference/make_golden.py > /tmp/synthcat-phase3-reference.h
diff -u Source/Tests/ReferenceData.h /tmp/synthcat-phase3-reference.h

g++ -O3 -std=c++17 -pthread -ISource/DSP tools/reference/phase3_edge_probe.cpp \
  Source/DSP/LoudnessMeter/LoudnessHistogram.cpp Source/DSP/TruePeakMeter/TruePeakInterpolator.cpp \
  -o /tmp/synthcat-phase3-edge-probe
/tmp/synthcat-phase3-edge-probe
```

Sin corpus, `"$runner" --fail-on-skip` debe salir con **3**. Con `SYNTHCAT_EBU_TEST_DIR` apuntando a una carpeta existente vacía, debe salir con **1** incluso con `--allow-missing-ebu` e informar 0/64 WAVs. Con corpus oficial, usar los [comandos de preparación y ejecución estricta](MEASUREMENT.md#official-ebu-test-files).

## Pendientes para revisión del propietario

1. Ejecutar los tres jobs Windows en un runner con acceso a EBU y confirmar el enlace descubierto, el SHA-256 y la ejecución estricta en Release. La instancia local devolvió 403 al acceder a la página de EBU. La reproducción local usó fixtures sintéticos.
2. Priorizar una solución de memoria acotada para la clasificación en bordes del histograma y la saturación de bins, con una referencia sin cuantización y casos de regresión. Decidir los objetivos de True Peak para contenido cerca de Nyquist y a partir de 192 kHz antes de modificar el filtro o la política de sobremuestreo.
3. Comprobar historia/reset con concurrencia real, presupuestos de callback con varios plugins y ventanas de latencia en DAW. Validar portabilidad Linux y los hosts REAPER/Ableton. Los resultados de FL Studio corresponden al commit base y a la validación externa.
4. Revisar el diff antes de integrar. La aprobación de la integración corresponde al propietario.
