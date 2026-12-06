"""Standalone build provenance regression; needs CMake, Git and C++ compiler."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import sys

script = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'cmake/WriteBuildRevision.cmake'
checks = 0

def check(value):
    global checks
    assert value
    checks += 1

def run(*args, cwd):
    return subprocess.check_output(args, cwd=cwd, text=True, stderr=subprocess.STDOUT).strip()

cmake_source = '''cmake_minimum_required(VERSION 3.22)
project(RevisionProbe LANGUAGES CXX)
find_package(Git QUIET)
set(revision_header "${CMAKE_CURRENT_BINARY_DIR}/generated/SynthCatBuildRevision.h")
add_custom_target(SynthCatBuildRevision
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUTPUT_HEADER=${revision_header}" "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildRevision.cmake"
    BYPRODUCTS "${revision_header}" VERBATIM)
add_executable(probe probe.cpp)
add_dependencies(probe SynthCatBuildRevision)
target_include_directories(probe PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
'''
for generator in ('Ninja', 'Unix Makefiles'):
    with tempfile.TemporaryDirectory(prefix='mar revision ') as folder:
        src = Path(folder) / 'source tree'
        src.mkdir()
        (src / 'cmake').mkdir()
        shutil.copyfile(script, src / 'cmake/WriteBuildRevision.cmake')
        (src / 'CMakeLists.txt').write_text(cmake_source)
        (src / 'probe.cpp').write_text('#include "SynthCatBuildRevision.h"\n#include <iostream>\nint main(){std::cout << SYNTHCAT_BUILD_REVISION;}\n')
        (src / 'notes.txt').write_text('initial\n')
        run('git', 'init', '-q', cwd=src)
        run('git', 'add', '.', cwd=src)
        def commit(message):
            run('git', '-c', 'user.name=Test', '-c', 'user.email=test@example.invalid', 'commit', '-qm', message, cwd=src)
            return run('git', 'rev-parse', '--short=12', 'HEAD', cwd=src)
        first = commit('initial')
        build = Path(folder) / 'build tree'
        run('cmake', '-S', str(src), '-B', str(build), '-G', generator, cwd=src)
        header = build / 'generated/SynthCatBuildRevision.h'
        binary = build / 'probe'
        def rebuild(expected):
            run('cmake', '--build', str(build), '--parallel', '4', cwd=src)
            check(run(str(binary), cwd=src) == expected)
        rebuild(first)
        before = (header.stat().st_mtime_ns, binary.stat().st_mtime_ns)
        rebuild(first)
        check(before == (header.stat().st_mtime_ns, binary.stat().st_mtime_ns))
        (src / 'notes.txt').write_text('changed\n')
        rebuild(first + '-dirty')
        run('git', 'add', 'notes.txt', cwd=src)
        second = commit('docs only')
        check(first != second)
        rebuild(second)
        run('git', 'checkout', '--detach', first, cwd=src)
        rebuild(first)
        # Untracked local build artefacts do not change tracked-source status.
        (src / 'untracked.txt').write_text('temporary\n')
        rebuild(first)
        # A Git-less archive cannot silently use the parent repository revision.
        archive = src / 'archive'
        archive.mkdir()
        output = build / 'archive/SynthCatBuildRevision.h'
        run('cmake', f'-DSOURCE_DIR={archive}', f'-DOUTPUT_HEADER={output}', f'-DGIT_EXECUTABLE={shutil.which("git")}', '-P', str(script), cwd=src)
        check('"unknown"' in output.read_text())
        print(generator + ': PASS')
print(f'{checks} checks passed')
