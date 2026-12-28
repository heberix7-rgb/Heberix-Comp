# HEBERIX COMP

Compresor y limitador VST3 (C++17, JUCE 9.0.7).

## Compilar en Windows
Requisitos: Visual Studio 2022 o posterior con "Desarrollo para el escritorio con C++", CMake 3.22+ y Git.

    cmake -S . -B build -A x64
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release --output-on-failure

Instalar: copiar la carpeta completa `build\HeberixComp_artefacts\Release\VST3\HEBERIX COMP.vst3`
a `C:\Program Files\Common Files\VST3\` (pide permisos de administrador) y volver a escanear plugins en el DAW.

## Compilar con GitHub Actions
Subir el contenido de esta carpeta (incluida `.github`) a la raiz de un repositorio nuevo.
En la pestana Actions, al terminar, descargar el artefacto `HEBERIX-COMP-VST3-win64`.

## Senal
Entrada -> detector (HPF, pico/RMS, enlace) -> curva con rodilla -> ataque/liberacion -> Feel
-> Warm -> Output Gain -> Mix -> Trim -> limitador (1.5 ms de anticipacion) -> bypass.

## Caracteres (tratamientos digitales propios, no emulan ningun circuito)
- Clean (ningun boton activo): sin color.
- Smooth: rodilla +6 dB, ataque x1.5, liberacion x1.25 y suavizado extra de 4 ms en la envolvente.
- Electro: ataque x0.35 y liberacion x0.4, mas rapida cuanto mayor es la reduccion
  (con Auto Release activo manda la liberacion adaptativa).
- Warm: saturacion tanh asimetrica suave mezclada al 60 %, sin componente continua.
- Auto Release: dos envolventes, una rapida y otra lenta; se usa la de mayor reduccion.

## Uso
- Pulsar el modo activo vuelve a Clean. Doble clic en un control restaura su valor.
- Upward Expand sube lo que supera el umbral (hasta +24 dB).
- Deshacer/rehacer solo registra cambios hechos a mano, no la automatizacion.
- Presets propios: archivos .hbcomp (boton Save; cargar desde el menu Presets).

## Limitaciones
- El limitador controla picos de muestra, no picos reales (true peak). Para entregas, dejar el techo en -1 dB.
- Sin sobremuestreo: Warm y las constantes muy rapidas pueden producir algo de aliasing.
- Solo mono y estereo; sin entrada de sidechain externa.
- Deshacer no restaura el nombre del preset.
- Probado solo en Linux; falta compilar en Windows y probar en un DAW.
