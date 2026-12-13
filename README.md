# Dengue Birds

Versión 0.2.4.

En Windows y Linux, la interfaz comprueba las nuevas versiones en la página oficial al abrirse y cada seis horas. Marca la casilla de actualización automática para instalar al cerrar el programa cuando la carpeta lo permita.

Instrumento de Licenciado Dengue para tocar grabaciones de aves con notas MIDI. Incluye VST3 y aplicación independiente. En Windows, abrí **Dengue Birds** desde la carpeta **CODEX APPS** o ejecutá `Dengue Birds.exe` de la carpeta portátil. Conservá `Dengue Birds.bank` junto al ejecutable. El VST3 lleva una copia del banco en su propia carpeta `Contents/Resources`.

## Idioma

Elegí tu idioma en el selector de la cabecera, junto al título y las marcas de Smegmo Company y Licenciado Dengue. El cambio se aplica de inmediato al editor. Cada proyecto del DAW recuerda su idioma y las instancias nuevas usan tu última selección. En la primera apertura, el instrumento consulta el idioma del sistema. El catálogo de traducciones y los nombres de aves viajan dentro del instrumento y funcionan sin conexión. Cuando una especie carece de nombre común documentado para el idioma elegido, el selector muestra su nombre científico.

## Tocar

Elegí un ave y mantené una tecla del piano o el botón **Mantener para oír**. El canto arranca con el acento elegido para esa especie. La frase se repite y el ave sigue moviéndose mientras sostenés la nota. Al soltarla, el control de liberación determina la caída. Si usás un pedal de sustain, la nota sigue hasta que levantes el pedal. En reposo podés seguir viendo el modelo del ave.

La nota MIDI 60 reproduce el canto a su altura original. Las otras notas lo transponen. El instrumento ofrece doce voces, sensibilidad a la velocidad y rueda de pitch de dos semitonos. El panel XY tiene su propia superficie para tocar. La posición horizontal elige la nota y la vertical controla el timbre.

Subí o bajá los pajaritos de los controles para ajustar el volumen, timbre, saturación, color vocal, deslizamiento de altura, vibrato, eco y reverberación. También podés ajustar el ataque y la liberación. En el VST3, el host guarda la especie y los parámetros con la sesión. La aplicación independiente permite elegir la salida de audio y la entrada MIDI en sus opciones.

## Catálogo y atribución

El banco se abre como ZIP. `catalog.json` incluye una ficha por archivo con especie, autor, fuente, licencia, modificaciones, SHA-256 y evidencia de identificación. `CREDITS.txt` reúne los créditos, y `licenses/` incluye el aviso de cada derivado con licencia Creative Commons. Las grabaciones CC BY-SA conservan individualmente su licencia ShareAlike. En los fuentes, las fichas y los WAV se encuentran en `assets/catalog-*/`. El paquete incluye además los archivos de consulta directa `CREDITOS.txt` y `AUDITORIA.json`.

Las grabaciones proceden de las colecciones de sonidos del National Park Service, del Tierstimmenarchiv del Museum für Naturkunde Berlin y de registros individuales de Freesound, Wikimedia Commons, iNaturalist y PLOS. La ficha del ñandú documenta el llamado de un juvenil. El ibis escarlata y la bandurria austral tienen grabaciones y perfiles propios.

El código del instrumento usa AGPL-3.0. JUCE 9.0.4 se usa bajo AGPL-3.0. VST es una marca de Steinberg Media Technologies GmbH. Las condiciones del software se encuentran en `LICENSE.txt` y `docs/licenses/`. Las licencias de audio se detallan por archivo en el banco.

Los créditos y las licencias de los nombres de aves están en `docs/BIRD-NAMES-CREDITS.txt` dentro de la distribución y en `assets/i18n/BIRD-NAMES-CREDITS.txt` en los fuentes. La matriz `assets/i18n/bird-names.json` identifica la procedencia de cada nombre común.

## Reproducir la compilación

Se requiere CMake 3.24 o posterior, Python 3.9 o posterior y un compilador C++17. El proyecto usa el mismo commit de JUCE que Dengue Power, `3fb5cbc0340758596dac39f7c8de47d562b4896e`. Para compilar con herramientas locales en Windows, definí `DENGUE_TOOLCHAIN_ROOT` con la ruta que contiene `deps/JUCE` y `toolchain`. Ejecutá desde la raíz del proyecto.

```powershell
./tools/build.ps1 -Action Configure
./tools/build.ps1 -Action Build
./tools/build.ps1 -Action Test
python tools/package.py
```

CMake valida el banco antes de enlazar los entregables. Comprueba archivos y hashes, unicidad de especies y contenido, formato PCM, nivel, cantidad mínima y presencia de cada obligatoria. Los tests nativos comparan el audio que emite el instrumento con los archivos de referencia. Si pluginval está disponible, se incluye la validación del VST3.

Ejecutá `python tests/check_bird_names.py` para revisar el catálogo y sus 176 opciones de idioma. Después de compilar, `ctest --test-dir build --output-on-failure` incluye las pruebas nativas y los validadores de VST3 disponibles.

Para medir cobertura, usá Clang con su runtime de perfil, `llvm-profdata` y `llvm-cov` de la misma versión. En Windows, ejecutá estos comandos con el entorno x64 de Visual Studio y seleccioná `clang-cl` como compilador de C y C++. Si la distribución de Clang no incluye el runtime, indicá el directorio de sus fuentes con `-DBIRDS_PROFILE_SOURCE`.

```sh
cmake -S . -B build/coverage -G Ninja -DCMAKE_BUILD_TYPE=Release -DBIRDS_COVERAGE=ON
cmake --build build/coverage --target birds_coverage
```

En Linux sin pantalla, ejecutá el segundo comando dentro de una sesión Xvfb con Openbox. El objetivo falla si una prueba falla o si LLVM mide menos de 100 % en líneas, regiones, funciones o ramas de `src/`. Las bibliotecas externas, el código generado de JUCE y los arneses de pruebas no forman parte del porcentaje. GitLab valida el catálogo en los pushes y merge requests. Los trabajos nativos se seleccionan al lanzar un pipeline de `main` con `CI_BIRDS_LINUX_COVERAGE=1` o `CI_BIRDS_PACKAGE_MACOS=1`.

La primera versión que incluye las comprobaciones se instala desde el ZIP oficial. Para empaquetar Windows se usa PyInstaller 6.21.0. En Linux, el actualizador utiliza el Python 3.11 o posterior del sistema.
