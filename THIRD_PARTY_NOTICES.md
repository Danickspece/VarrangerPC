# Avisos de terceros

## JUCE 8.0.12

Este programa usa los módulos JUCE `juce_audio_utils`, `juce_audio_devices` y `juce_gui_extra`, obtenidos desde el repositorio oficial en el commit `29396c22c93392d6738e021b83196283d6e4d850`.

JUCE declara sus módulos dual-licensed bajo AGPLv3 y una licencia comercial. VarrangerPC elige AGPLv3. JUCE incorpora dependencias con avisos y licencias propios; consultar el archivo [LICENSE.md de JUCE 8.0.12](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md) y los archivos de licencia distribuidos junto con la fuente de JUCE.

## TinySoundFont

Se integra TinySoundFont desde el commit `a3621a19c6504885cd9583e6e26c35bc954fc8ec`, bajo licencia MIT. El encabezado y el texto completo de su licencia están en `ThirdParty/TinySoundFont/`. La biblioteca declara limitaciones de compatibilidad: no implementa moduladores de SoundFont 2 ni los envíos de chorus/reverb.

El usuario selecciona su propio archivo `.sf2`. No se redistribuyen bancos de muestras, plugins, modelos ni contenido musical.

## Windows Media Foundation

En Windows se utiliza la API multimedia incluida con el sistema mediante JUCE para leer formatos de audio disponibles en el equipo, incluido MP3 cuando los componentes multimedia de Windows lo permiten. No se empaqueta un códec externo.
