pkgname=c200-studio
pkgver=$(<"$startdir/VERSION")
pkgrel=1
pkgdesc='Anker PowerConf C200 camera controls for Linux'
arch=('x86_64')
license=('MIT')
depends=('qt6-declarative' 'qt6-multimedia' 'qt6-multimedia-ffmpeg' 'qt6-svg' 'qt6-wayland')
makedepends=('cmake' 'qt6-base')
options=('!debug')

build() {
    cmake -S "$startdir" -B "$srcdir/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build "$srcdir/build" --parallel "$(nproc)"
}

check() {
    ctest --test-dir "$srcdir/build" --output-on-failure --no-tests=error
}

package() {
    local qt_version
    qt_version=$(qmake6 -query QT_VERSION)
    depends+=("qt6-base>=$qt_version")
    DESTDIR="$pkgdir" cmake --install "$srcdir/build"
}
