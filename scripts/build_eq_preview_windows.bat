@echo off
setlocal
rem Explicit EQ preview; does not install or overwrite the normal distribution.
rem Optional: set SYNTHCAT_JUCE_DIR=C:\path\to\JUCE-8.0.8 before running.
pushd "%~dp0.." || exit /b 1
set "BUILD=build-eq-preview"
cmake -S . -B "%BUILD%" -G "Visual Studio 17 2022" -A x64 -DSYNTHCAT_BUILD_VST3=ON -DSYNTHCAT_BUILD_STANDALONE=OFF -DSYNTHCAT_BUILD_TESTS=ON -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=SELECTABLE -DSYNTHCAT_EXPERIMENTAL_EQ=OFF -DSYNTHCAT_EXPERIMENTAL_EQ_FIXED=OFF -DSYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON "-DSYNTHCAT_JUCE_DIR=%SYNTHCAT_JUCE_DIR%" || goto :failed
cmake --build "%BUILD%" --config Release --target SynthCatTests --parallel || goto :failed
set "SYNTHCAT_SCREENSHOT_DIR=%CD%\%BUILD%\screenshots"
if defined SYNTHCAT_EBU_TEST_DIR (
    "%BUILD%\Source\Tests\SynthCatTests_artefacts\Release\SynthCatTests.exe" --fail-on-skip || goto :failed
) else (
    "%BUILD%\Source\Tests\SynthCatTests_artefacts\Release\SynthCatTests.exe" --fail-on-skip --allow-missing-ebu || goto :failed
)
cmake --build "%BUILD%" --config Release --target SynthCatMasteringToolkit_VST3 --parallel || goto :failed
if not exist "%BUILD%\SynthCatMasteringToolkit_artefacts\Release\VST3\SynthCat Mastering Toolkit.vst3" goto :failed
echo Preview built: %BUILD%\SynthCatMasteringToolkit_artefacts\Release\VST3\SynthCat Mastering Toolkit.vst3
echo WARNING: same VST3 identity as 0.7.1. Back up the stable bundle before any manual installation.
popd
exit /b 0
:failed
echo EQ Preview build or tests failed. Do not install an earlier artifact from this directory.
popd
exit /b 1
