# Sourced by the build scripts: configures a build directory with Ninja, which the
# C++ modules require. A directory configured earlier with another generator
# (Unix Makefiles before the modules) makes CMake abort, so its generator state is
# discarded first; downloaded sources under _deps/*-src are kept.
# Usage: afs_configure_ninja <build directory> [further cmake arguments]

afs_discard_foreign_generator()
{
    local build_dir="$1" generator
    [ -f "${build_dir}/CMakeCache.txt" ] || return 0  # sed would fail on a fresh directory and end callers running under set -e
    generator="$(sed -n 's/^CMAKE_GENERATOR:INTERNAL=//p' "${build_dir}/CMakeCache.txt" 2>/dev/null)"
    [ -n "${generator}" ] && [ "${generator}" != Ninja ] || return 0
    echo "${build_dir} wurde mit „${generator}“ konfiguriert - wird für Ninja neu eingerichtet." >&2
    rm -rf "${build_dir}/CMakeCache.txt" "${build_dir}/CMakeFiles" "${build_dir}"/_deps/*-subbuild "${build_dir}"/_deps/*-build  # each FetchContent subbuild carries its own cache with the old generator
}

afs_configure_ninja()
{
    local build_dir="$1"
    shift
    afs_discard_foreign_generator "${build_dir}"
    cmake -S "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)" -B "${build_dir}" -G Ninja "$@"
}
