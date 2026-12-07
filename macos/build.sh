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

case "${1:-all}" in
    --deps) build_deps ;;
    --app)  shift; build_app "$@" ;;   # extra args go to cmake, e.g. -DBUILD_TESTING=ON
    --run)  shift; run_app "$@" ;;
    all)    build_deps; build_app ;;
    *) echo "usage: $0 [--deps|--app|--run]" >&2; exit 2 ;;
esac
