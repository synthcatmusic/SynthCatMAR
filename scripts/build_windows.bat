@echo off
rem Build the VST3 and run the tests with Visual Studio 2022 (run from a "x64 Native Tools" or any cmd with CMake on PATH).
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || exit /b 1
cmake --build build --config Release --target SynthCatTests --parallel || exit /b 1
build\Source\Tests\SynthCatTests_artefacts\Release\SynthCatTests.exe || exit /b 1
cmake --build build --config Release --target SynthCatMasteringToolkit_VST3 --parallel || exit /b 1
echo.
echo VST3 bundle: build\SynthCatMasteringToolkit_artefacts\Release\VST3\SynthCat Mastering Toolkit.vst3
echo Copy it to C:\Program Files\Common Files\VST3\
