# VarrangerPC

Arreglista virtual para Windows, en desarrollo. La aplicación está publicada bajo **GNU Affero General Public License v3.0 (AGPL-3.0-only)**. Consulta [LICENSE](LICENSE).

## Estado actual

La Fase 1 se instaló y el usuario confirmó que suena con un controlador M-VAVE y un SoundFont `.sf2`; también confirmó que Windows reconoce la M-Track Solo. El acompañamiento integrado ofrece cuatro patrones originales Main A–D, fills al cambiar de variación, Break, tres intros y tres endings, en 3/4 y 4/4. Los patrones y transiciones son propios de VarrangerPC y no pretenden reproducir contenido Yamaha. El lector inicial de `.sty` detecta SFF1/SFF2 y reproduce Main A/B con transposición básica; **no interpreta todavía CASM/NTT ni ofrece intros/fills/endings de estilos importados, por lo que no demuestra compatibilidad completa con estilos Yamaha**. La app guarda/restaura ajustes básicos y mezclas en archivos `.vpcsong`. El módulo inicial de stems acepta archivos ya separados, excluye voz y permite una transcripción heurística de batería a MIDI; la detección de tempo/notas necesita revisión manual y aún no hay editor piano-roll. TinySoundFont no implementa todos los moduladores ni chorus/reverb de SoundFont 2, así que algunos bancos pueden sonar distinto a su diseño original.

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
