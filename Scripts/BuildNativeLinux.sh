#!/usr/bin/env bash
set -euo pipefail
# Development build only. No Python or installer is shipped to plugin users.
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
sdk=$(realpath -- "${1:?Supply a clean pinned CyMCPSDK checkout}")
cyui=$(realpath -- "${2:?Supply a clean pinned CyUI checkout}")
build=${CYUE_LINUX_BUILD:-$root/Builds/NativeLinux}
plugin="$root/Plugins/CyUEMCPSDK"
pin="$plugin/Resources/Native/Versions.json"
for dependency in sdk cyui; do
    source=${!dependency}
    expected=$(jq -r ".${dependency}_commit" "$pin")
    test "$(git -C "$source" rev-parse HEAD)" = "$expected"
    test -z "$(git -C "$source" status --porcelain)" || { echo "Dirty upstream checkout: $source" >&2; exit 2; }
done
cmake -S "$root/Native" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCYMCP_SOURCE_DIR="$sdk" -DCYMCP_CYUI_SOURCE_DIR="$cyui" -DBUILD_TESTING=ON \
    "${@:3}"
cmake --build "$build" --parallel "${CYUE_BUILD_JOBS:-4}"
ctest --test-dir "$build" --parallel "${CYUE_TEST_JOBS:-4}" --output-on-failure
cmake --install "$build" --prefix "$plugin" --component Native
native="$plugin/Source/ThirdParty/CyMCPSDK/Linux"
cp -R -- "$root/Documentation" "$native/"
# SDL and stb are only used by the Linux host; the upstream notices describe them.
cp -- "$sdk/LICENSE" "$plugin/LICENCES/CyMCPSDK-MIT.txt"
cp -- "$sdk/THIRD_PARTY_NOTICES.md" "$plugin/LICENCES/CyMCPSDK-ThirdParty.txt"
cp -- "$sdk/third_party/curl/COPYING" "$plugin/LICENCES/curl-COPYING.txt"
cp -- "$cyui/third_party/stb/LICENSE" "$plugin/LICENCES/stb.txt"
cp -- "$cyui/third_party/imgui-sdl3/LICENSE.txt" "$plugin/LICENCES/ImGuiSDL3-MIT.txt"
if [[ -z ${SDL3_SOURCE_DIR:-} || ! -f $SDL3_SOURCE_DIR/LICENSE.txt ]]; then
    echo 'Set SDL3_SOURCE_DIR to the source used by the static SDL3 package (licence/provenance).' >&2; exit 2
fi
cp -- "$SDL3_SOURCE_DIR/LICENSE.txt" "$plugin/LICENCES/SDL3-zlib.txt"
gcc_major=$(c++ -dumpversion | cut -d. -f1)
gcc_notice=${GCC_RUNTIME_NOTICE:-/usr/share/doc/gcc-$gcc_major-base/copyright}
cp -- "$gcc_notice" "$plugin/LICENCES/GCC-Runtime.txt"
curl_library=$(jq -r .library "$build/curl-Release.json")
code_mode=false; insight=false
grep -q '^CYMCP_BUILD_CODE_MODE:BOOL=ON$' "$build/CMakeCache.txt" && code_mode=true
grep -q '^CYMCP_ENABLE_INSIGHT:BOOL=ON$' "$build/CMakeCache.txt" && insight=true
if [[ $insight == false ]]; then
    # This file is an optional generated dependency in the SDK-owned output directory.
    rm -f -- "$native/libCyInsightLib.so"
fi
jq --argjson code_mode "$code_mode" --argjson insight "$insight" --arg hash "$(sha256sum "$native/libCyUEModel.so" | cut -d' ' -f1)" \
   --arg curl_hash "$(sha256sum "$curl_library" | cut -d' ' -f1)" \
   --arg curl_version "$(jq -r .version "$build/curl-Release.json")" \
   --arg glibc "$(objdump -T "$native/libCyUEModel.so" | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1)" \
   --arg sdl "$(sed -n 's/^#define SDL_\(MAJOR\|MINOR\|MICRO\)_VERSION  *\([0-9]*\).*/\2/p' "$SDL3_SOURCE_DIR/include/SDL3/SDL_version.h" | paste -sd.)" \
   '. + {platform:"Linux", architecture:"x86_64", library_sha256:$hash, curl_version:$curl_version,
         curl_library_sha256:$curl_hash, sdl_version:$sdl, minimum_glibc:$glibc,
         code_mode_compiled:$code_mode, insight_enabled:$insight,
         quickjs_revision:(if $code_mode then "d7215b0ad3fc2c562e8317fd9bca058fd4863804" else null end),
         insight_revision:(if $insight then "bc844721f2c1be0d037cc506be4f7d0d921329a4" else null end),
         cxx_runtime:"static libstdc++/libgcc; hidden symbols"}' \
   "$pin" > "$plugin/Resources/Native/Versions_Linux.json"
readelf -d "$native/libCyUEModel.so" > "$build/elf-dependencies.txt"
nm -D --defined-only "$native/libCyUEModel.so" > "$build/elf-exports.txt"
echo "Linux native library staged: $native/libCyUEModel.so"
