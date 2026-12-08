set shell := ["bash", "-eu", "-o", "pipefail", "-c"]

build_dir := env_var_or_default("MONOLIZER_BUILD_DIR", "build")
build_type := env_var_or_default("MONOLIZER_BUILD_TYPE", "Release")
output_dir := env_var_or_default("MONOLIZER_OUTPUT_DIR", "output")

default:
    @just --list

# Configure the project. The first run downloads the pinned DPF revision.
configure:
    cmake -S . -B {{build_dir}} -G Ninja \
        -DCMAKE_BUILD_TYPE={{build_type}} \
        -DMONOLIZER_BUILD_PLUGIN=ON \
        -DMONOLIZER_OUTPUT_DIR={{quote(justfile_directory() / output_dir)}}

# Build everything. The finished VST3, CLAP, LV2, and Audio Unit bundles go to `output/`.
build: configure
    cmake --build {{build_dir}}

# Delete everything that a build creates: the build directory and `output/`.
clean:
    rm -rf {{quote(build_dir)}} {{quote(output_dir)}}

# Build and run all tests.
test: build
    ctest --test-dir {{build_dir}} --output-on-failure

# Build and open the standalone editor. It plays a built-in test signal.
ui: configure
    cmake --build {{build_dir}} --target MonolizerPreview-jack
    exec {{quote(build_dir)}}/bin/MonolizerPreview

# Write a full-resolution PNG of every editor state to `dest` (see tools/screenshots.sh).
screenshots dest="docs/screenshots": configure
    tools/screenshots.sh {{quote(build_dir)}} {{quote(dest)}}

# macOS: move the editor window between displays and write a PNG after each move (see tools/display_test.sh).
display-test dest="" positions="400,300;4200,300;400,300;4200,300": configure
    tools/display_test.sh {{quote(build_dir)}} {{ if dest == "" { "\"$(mktemp -d)\"" } else { quote(dest) } }} {{quote(positions)}}

# Run a strict compiler warning pass over the headers. It writes no file.
warnings:
    #!/usr/bin/env bash
    set -euo pipefail
    for test in tests/*_test.cpp; do
        clang++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -fsyntax-only \
            -I plugin -I dsp -I tests "$test"
    done

# Install the macOS VST3, CLAP, LV2, and Audio Unit bundles for the current user.
install: build
    #!/usr/bin/env bash
    set -euo pipefail
    [ "$(uname)" = Darwin ] || { echo "install is macOS only"; exit 1; }
    install_all() {
        mkdir -p "$2"
        for bundle in {{quote(output_dir)}}/*."$1"; do
            [ -e "$bundle" ] || continue
            target="$2/$(basename "$bundle")"
            rm -rf "$target"
            cp -R "$bundle" "$target"
            echo "$target"
        done
    }
    install_all vst3 "$HOME/Library/Audio/Plug-Ins/VST3"
    install_all clap "$HOME/Library/Audio/Plug-Ins/CLAP"
    install_all component "$HOME/Library/Audio/Plug-Ins/Components"
    install_all lv2 "$HOME/Library/Audio/Plug-Ins/LV2"

# Validate the LV2 bundle and, on macOS, install the plugin and validate the Audio Unit with auval.
validate: build
    #!/usr/bin/env bash
    set -euo pipefail
    command -v lv2_validate >/dev/null 2>&1 || {
        echo "lv2_validate is required; install lv2 and sord." >&2
        exit 1
    }
    lv2_validate tools/lv2_dpf_extensions.ttl {{quote(output_dir)}}/Monolizer.lv2/*.ttl
    if [ "$(uname)" = Darwin ]; then
        just install
        # A new component is visible only after the registry starts again.
        killall -9 AudioComponentRegistrar 2>/dev/null || true
        sleep 3
        auval -v aufx Mnlz Hlgs
    fi

# Run pluginval at strictness 10 on the VST3 and the Audio Unit, and clap-validator on the CLAP bundle. Tools that are not installed are skipped.
validate-hosts: install
    #!/usr/bin/env bash
    set -euo pipefail
    pluginval="$(command -v pluginval || true)"
    [ -n "$pluginval" ] || pluginval=/Applications/pluginval.app/Contents/MacOS/pluginval
    if [ -x "$pluginval" ]; then
        "$pluginval" --strictness-level 10 --validate-in-process \
            --validate {{quote(output_dir)}}/Monolizer.vst3 | tail -1
        if [ "$(uname)" = Darwin ]; then
            "$pluginval" --strictness-level 10 --validate-in-process \
                --validate "$HOME/Library/Audio/Plug-Ins/Components/Monolizer.component" | tail -1
        fi
    else
        echo "pluginval not found: skipped (brew install --cask pluginval)"
    fi
    if command -v clap-validator >/dev/null 2>&1; then
        clap-validator validate --only-failed {{quote(output_dir)}}/Monolizer.clap | tail -1
    else
        echo "clap-validator not found: skipped (github.com/free-audio/clap-validator)"
    fi

# Sign the macOS bundles in `output/` with a Developer ID identity and the hardened runtime.
sign identity:
    #!/usr/bin/env bash
    set -euo pipefail
    [ "$(uname)" = Darwin ] || { echo "sign is macOS only"; exit 1; }
    cd {{quote(output_dir)}}
    # LV2 has plain libraries. The other formats are bundles.
    for item in Monolizer.lv2/*.dylib Monolizer.vst3 Monolizer.clap Monolizer.component; do
        [ -e "$item" ] || continue
        codesign --force --timestamp --options runtime --sign {{quote(identity)}} "$item"
        codesign --verify --strict "$item"
        echo "signed $item"
    done

# Send the signed bundles to the Apple notary service and staple the tickets. `profile` is a keychain profile from `xcrun notarytool store-credentials`.
notarize profile:
    #!/usr/bin/env bash
    set -euo pipefail
    [ "$(uname)" = Darwin ] || { echo "notarize is macOS only"; exit 1; }
    cd {{quote(output_dir)}}
    archive="$(mktemp -d)/Monolizer-macOS.zip"
    zip -qry "$archive" Monolizer.vst3 Monolizer.clap Monolizer.component Monolizer.lv2
    xcrun notarytool submit "$archive" --keychain-profile {{quote(profile)}} --wait
    # A ticket can be stapled to a bundle, not to a plain library.
    for bundle in Monolizer.vst3 Monolizer.clap Monolizer.component; do
        xcrun stapler staple "$bundle"
    done
