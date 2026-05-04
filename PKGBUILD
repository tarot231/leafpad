# Maintainer: Your Name <your.email@example.com>
# Contributor: Tarot Osuji <tarot@sdf.org>

pkgname=leafpad-git
_pkgname=leafpad
pkgver=0.8.19.r15.g3b1a2c2
pkgrel=1
pkgdesc="GTK+ based simple text editor with duplicate finder feature"
arch=('i686' 'x86_64')
url="https://github.com/tarot231/leafpad"
license=('GPL2')
depends=('gtk2')
makedepends=('git' 'intltool' 'autoconf' 'automake' 'gcc' 'make' 'pkg-config')
provides=('leafpad')
conflicts=('leafpad')
source=("git+https://github.com/tarot231/leafpad.git")
sha256sums=('SKIP')

pkgver() {
    cd "$_pkgname"
    git describe --long --tags | sed 's/\([^-]*-g\)/r\1/;s/-/./g'
}

build() {
    cd "$_pkgname"
    autoreconf -i
    ./configure --prefix=/usr
    make
}

package() {
    cd "$_pkgname"
    make DESTDIR="$pkgdir/" install
}
