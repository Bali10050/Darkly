# Copyright 2026 Gentoo Authors
# Distributed under the terms of the GNU General Public License v2

EAPI=8

# Minimum versions the binary was built against.
# .github/workflows/gentoo.yml rewrites these three lines on every release.
QTMIN=6.12
KFMIN=6.32
PLASMAMIN=6.7

DESCRIPTION="A modern style for Qt applications (prebuilt binary)"
HOMEPAGE="https://github.com/Bali10050/Darkly"
SRC_URI="https://github.com/Bali10050/Darkly/releases/download/v${PV}/darkly-${PV}-gentoo-x86_64.gpkg.tar"
S="${WORKDIR}"

LICENSE="GPL-2+"
SLOT="0"
KEYWORDS="-* ~amd64"
RESTRICT="mirror strip"

RDEPEND="
	>=dev-qt/qtbase-${QTMIN}:6[dbus,gui,widgets]
	>=dev-qt/qtdeclarative-${QTMIN}:6
	>=kde-frameworks/frameworkintegration-${KFMIN}:6
	>=kde-frameworks/kcmutils-${KFMIN}:6
	>=kde-frameworks/kcolorscheme-${KFMIN}:6
	>=kde-frameworks/kconfig-${KFMIN}:6
	>=kde-frameworks/kconfigwidgets-${KFMIN}:6
	>=kde-frameworks/kcoreaddons-${KFMIN}:6
	>=kde-frameworks/kguiaddons-${KFMIN}:6
	>=kde-frameworks/ki18n-${KFMIN}:6
	>=kde-frameworks/kiconthemes-${KFMIN}:6
	>=kde-frameworks/kirigami-${KFMIN}:6
	>=kde-frameworks/kwindowsystem-${KFMIN}:6
	>=kde-plasma/kdecoration-${PLASMAMIN}:6
	!x11-themes/darkly
"
BDEPEND="app-arch/zstd"

QA_PREBUILT="*"

src_unpack() {
	# A gpkg is a plain tar holding <PF>-<build-id>/image.tar.<compression>
	tar -xf "${DISTDIR}/${A}" -C "${WORKDIR}" || die
	local image=( "${WORKDIR}"/*/image.tar.* )
	[[ -f ${image[0]} ]] || die "no image tarball found in ${A}"
	mkdir "${WORKDIR}/root" || die
	tar -xf "${image[0]}" -C "${WORKDIR}/root" || die
}

src_install() {
	local root="${WORKDIR}/root"
	[[ -d ${root}/image ]] && root+="/image"

	# Docs in the binary are already compressed: reinstall them so Portage compresses them itself
	if [[ -d ${root}/usr/share/doc ]]; then
		find "${root}/usr/share/doc" -type f -name '*.bz2' -exec bunzip2 {} + || die
		dodoc "${root}"/usr/share/doc/*/*
		rm -r "${root}/usr/share/doc" || die
	fi

	cp -a "${root}"/. "${ED}"/ || die
}
