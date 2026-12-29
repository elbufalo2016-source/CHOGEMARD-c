# CHOGEMARD PREMIUM EQUALIZER

## Compilar sin instalar nada (GitHub)
1. Crea un repositorio y sube el contenido de esta carpeta (incluida la carpeta oculta .github).
2. Abre la pestaña Actions y espera a que termine "build".
3. Descarga CHOGEMARD-windows-latest o CHOGEMARD-macos-latest.

## Compilar en tu PC
Instala CMake, Git y Visual Studio 2022 (C++) o Xcode:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

## Instalar en FL Studio
Windows: copia el .vst3 a C:\Program Files\Common Files\VST3
macOS: /Library/Audio/Plug-Ins/VST3 (AU: /Library/Audio/Plug-Ins/Components)
Después: Options > Manage plugins > Find installed plugins.

## Uso
Arrastra los puntos (frecuencia y ganancia), rueda del ratón para Q. Clic en la estrella para favoritos.
"Guardar" crea tus presets personalizados (.chog).
