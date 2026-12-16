# VarrangerPC

Arreglista virtual para Windows, en desarrollo. La aplicación está publicada bajo **GNU Affero General Public License v3.0 (AGPL-3.0-only)**. Consulta [LICENSE](LICENSE).

## Estado actual

El prototipo Python anterior verifica el WK-200 como entrada MIDI. La aplicación C++/JUCE de Fase 1 enumera entradas MIDI, permite conectar el teclado, muestra notas sostenidas, permite elegir dispositivo de audio y generar tonos de prueba. Incluye TinySoundFont para cargar un archivo `.sf2` elegido por el usuario. La reproducción MIDI y la salida con M-Track Solo aún requieren pruebas de escucha con el equipo conectado. TinySoundFont no implementa todos los moduladores ni chorus/reverb de SoundFont 2, por lo que esta primera versión es básica, no un sintetizador GM completo certificado.

## Compilar en Windows

Requisitos de desarrollo: Visual Studio 2022 Build Tools con **Desktop development with C++**, CMake 3.22 o posterior y acceso a Internet para descargar JUCE 8.0.12 durante la primera configuración. JUCE queda fijado a su commit oficial `29396c22c93392d6738e021b83196283d6e4d850`; no se mantiene una copia duplicada en el proyecto.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

El instalador se construye mediante `.github/workflows/windows.yml` después de publicar el código en un repositorio GitHub y ejecutar el flujo de Windows. El ejecutable es software AGPL: si se entrega a otros, se debe proporcionar el código fuente correspondiente y cumplir los avisos y términos de AGPL.

## Licencias de dependencias

- **JUCE 8.0.12**: módulos duales bajo AGPLv3 o licencia comercial. Este proyecto elige AGPLv3. JUCE contiene componentes con licencias propias; su inventario está en [JUCE LICENSE.md](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md). En esta aplicación se usan módulos de audio, dispositivos de audio, GUI y utilidades; no se incluyen SoundFonts, VST, modelos de IA ni archivos de contenido de terceros.
- **CMake y compilador MSVC**: herramientas de desarrollo, no se copian dentro del instalador.
- **Inno Setup**: herramienta usada para generar el instalador en CI; no se distribuye dentro de la aplicación.
- **TinySoundFont**: biblioteca C de un solo encabezado, licencia MIT; su código y licencia están en `ThirdParty/TinySoundFont`. Se carga el SoundFont `.sf2` que el usuario seleccione; no se distribuye ningún banco de muestras.

Revisa el inventario y las licencias cuando se agregue cada dependencia o contenido. No se incluye aún ningún banco de sonidos.

## Flujo de trabajo

La separación de stems no forma parte de este software. Las funciones planeadas y el orden de fases se irán incorporando después de que la fase activa compile y pase sus comprobaciones de aceptación.
