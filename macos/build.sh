#!/usr/bin/env bash
# Build KorinaFM on macOS.
#
# Homebrew provides Qt 6, extra-cmake-modules, karchive and libarchive. The remaining
# KDE Frameworks are not packaged for macOS, so this script builds them from source
# (once) into $KF_PREFIX, then builds KorinaFM as an .app bundle.
#
# Usage:  macos/build.sh            # deps (if missing) + app
#         macos/build.sh --deps     # (re)build frameworks only
#         macos/build.sh --app [-D...]  # app only, extra cmake args allowed
#         macos/build.sh --run      # start the built app
#         macos/build.sh --bundle   # self-contained KorinaFM.app + .dmg in build-macos/dist
set -euo pipefail

KF_VERSION="${KF_VERSION:-6.32.0}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${WORK:-$ROOT/macos/.work}"
KF_PREFIX="${KF_PREFIX:-$WORK/kf6}"
BREW="$(brew --prefix)"
JOBS="$(sysctl -n hw.ncpu)"

# Dependency order matters.
FRAMEWORKS=(
    kcoreaddons kconfig ki18n kwidgetsaddons kcodecs kguiaddons kcolorscheme
    kconfigwidgets kcompletion kitemviews kwindowsystem kdbusaddons kcrash
    kauth kservice solid knotifications kjobwidgets breeze-icons kiconthemes kbookmarks
    kxmlgui kio sonnet syntax-highlighting ktextwidgets kparts ktexteditor
)

export PATH="$BREW/opt/gettext/bin:$BREW/opt/bison/bin:$PATH"
PREFIX_PATH="$KF_PREFIX;$BREW;$BREW/opt/qt;$BREW/opt/libarchive;$BREW/opt/gettext"

cmake_common=(
    -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_PREFIX_PATH="$PREFIX_PATH"
    -DCMAKE_INSTALL_RPATH="$KF_PREFIX/lib"
    -DKDE_INSTALL_BUNDLEDIR="$KF_PREFIX/Applications"
    -DBUILD_TESTING=OFF
    -DBUILD_PYTHON_BINDINGS=OFF
    -DBUILD_DESIGNERPLUGIN=OFF
    -DBUILD_QCH=OFF
    -DWITH_X11=OFF
    -DWITH_WAYLAND=OFF
    -DWITH_ICON_GENERATION=OFF  # breeze-icons: avoids needing python lxml
    -DSKIP_INSTALL_ICONS=ON     # breeze-icons: icons ship inside libKF6BreezeIcons
)

build_deps() {
    mkdir -p "$WORK/src" "$WORK/build"
    for fw in "${FRAMEWORKS[@]}"; do
        if [[ -f "$WORK/build/$fw/.installed-$KF_VERSION" ]]; then
            echo "== $fw: already installed"; continue
        fi
        echo "== $fw $KF_VERSION"
        if [[ ! -d "$WORK/src/$fw" ]]; then
            git clone --depth 1 --branch "v$KF_VERSION" \
                "https://invent.kde.org/frameworks/$fw.git" "$WORK/src/$fw"
        fi
        cmake -S "$WORK/src/$fw" -B "$WORK/build/$fw" "${cmake_common[@]}" \
            -DCMAKE_INSTALL_PREFIX="$KF_PREFIX"
        cmake --build "$WORK/build/$fw" -j "$JOBS"
        cmake --install "$WORK/build/$fw"
        touch "$WORK/build/$fw/.installed-$KF_VERSION"
    done
}

build_app() {
    cmake -S "$ROOT" -B "$ROOT/build-macos" "${cmake_common[@]}" \
        -DCMAKE_INSTALL_PREFIX="$WORK/app" "$@"
    cmake --build "$ROOT/build-macos" -j "$JOBS"
    echo
    echo "Built: $ROOT/build-macos/bin/korinafm.app  (start it with: $0 --run)"
}

# KIO workers are plugins: kio_file etc. live in the frameworks prefix, kio_libarchive
# in the build tree.
run_app() {
    QT_PLUGIN_PATH="$KF_PREFIX/lib/plugins:$ROOT/build-macos/bin" \
        exec "$ROOT/build-macos/bin/korinafm.app/Contents/MacOS/korinafm" "$@"
}

# Makes a self-contained copy of the app: KDE's runtime pieces go where KIO and Qt look
# for them inside a bundle, then macdeployqt copies in every library they link to
# (Qt, KF6, libarchive and its compressors) and rewrites the load paths.
bundle_app() {
    local app="$ROOT/build-macos/bin/korinafm.app"
    local dist="$ROOT/build-macos/dist"
    local out="$dist/KorinaFM.app"
    [[ -d "$app" ]] || { echo "build the app first: $0 --app" >&2; exit 1; }

    rm -rf "$dist"
    mkdir -p "$dist"
    cp -R "$app" "$out"

    # KIO runs workers through this helper and looks for it next to the executable first.
    cp "$KF_PREFIX/lib/libexec/kf6/kioworker" "$out/Contents/MacOS/"

    # KDE plugins (KIO workers, URL filters, icon engine, spell checkers, katepart). Qt adds
    # Contents/PlugIns to the library paths, which is where KDE looks them up. KAuth is left
    # out: its privileged helper cannot work from an unsigned bundle.
    mkdir -p "$out/Contents/PlugIns"
    rsync -a --exclude 'kf6/kauth' "$KF_PREFIX/lib/plugins/" "$out/Contents/PlugIns/"
    cp "$ROOT/build-macos/bin/kf6/kio/kio_libarchive.so" "$out/Contents/PlugIns/kf6/kio/"

    # Data files, found through QStandardPaths in the bundle's Resources folder.
    mkdir -p "$out/Contents/Resources"
    for d in kf6/searchproviders mime locale; do
        mkdir -p "$out/Contents/Resources/$(dirname "$d")"
        cp -R "$KF_PREFIX/share/$d" "$out/Contents/Resources/$d"
    done

    local extra=(-executable="$out/Contents/MacOS/kioworker")
    while IFS= read -r -d '' f; do
        extra+=(-executable="$f")
    done < <(find "$out/Contents/PlugIns/kf6" "$out/Contents/PlugIns/kiconthemes6" \
                 \( -name '*.so' -o -name '*.dylib' \) -print0)

    "$BREW/opt/qtbase/bin/macdeployqt" "$out" "${extra[@]}" \
        -libpath="$KF_PREFIX/lib" -verbose=1

    # Build-machine rpaths survive macdeployqt; drop them so a Mac that happens to have
    # Homebrew or this build tree never loads libraries from outside the bundle.
    while IFS= read -r -d '' f; do
        file -b "$f" | grep -q Mach-O || continue
        otool -l "$f" | awk '/LC_RPATH/{getline; getline; print $2}' | while read -r rp; do
            if [[ "$rp" == /* ]]; then install_name_tool -delete_rpath "$rp" "$f"; fi
        done
    done < <(find "$out" -type f -print0)

    # Ad-hoc signature (required on Apple Silicon), inside out: nested code first.
    find "$out/Contents" \( -name '*.dylib' -o -name '*.so' -o -path '*/Contents/MacOS/*' \) -type f \
        -exec codesign --force --sign - {} + 2>/dev/null
    find "$out/Contents/Frameworks" -name '*.framework' -maxdepth 1 \
        -exec codesign --force --sign - {} +
    codesign --force --sign - "$out"
    codesign --verify --deep --strict "$out"

    hdiutil create -quiet -fs HFS+ -format UDZO -volname KorinaFM \
        -srcfolder "$out" "$dist/KorinaFM.dmg"

    echo
    echo "Bundle: $out"
    echo "Disk image: $dist/KorinaFM.dmg"
}

case "${1:-all}" in
    --deps) build_deps ;;
    --app)  shift; build_app "$@" ;;   # extra args go to cmake, e.g. -DBUILD_TESTING=ON
    --run)  shift; run_app "$@" ;;
    --bundle) bundle_app ;;
    all)    build_deps; build_app ;;
    *) echo "usage: $0 [--deps|--app|--run|--bundle]" >&2; exit 2 ;;
esac
