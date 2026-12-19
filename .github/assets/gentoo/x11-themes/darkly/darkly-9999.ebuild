# Copyright 2026 Gentoo Authors
# Distributed under the terms of the GNU General Public License v2

EAPI=8

KFMIN=6.10.0
QTMIN=6.7.0
inherit ecm

DESCRIPTION="A modern style for Qt applications (fork of Lightly/Breeze)"
HOMEPAGE="https://github.com/Bali10050/Darkly"

if [[ ${PV} == 9999 ]]; then
	inherit git-r3
	EGIT_REPO_URI="https://github.com/Bali10050/Darkly.git"
else
	SRC_URI="https://github.com/Bali10050/Darkly/archive/refs/tags/v${PV}.tar.gz -> ${P}.tar.gz"
	S="${WORKDIR}/Darkly-${PV}"
	KEYWORDS="~amd64 ~arm64"
fi

LICENSE="GPL-2+"
SLOT="0"
IUSE="+decorations"

DEPEND="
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
	decorations? ( kde-plasma/kdecoration:6 )
"
RDEPEND="${DEPEND}
	!x11-themes/darkly-bin
"
# Only needed to build the KWin effect
DEPEND+="
	decorations? (
		>=kde-plasma/kwin-6.7:6
		dev-util/vulkan-headers
	)
"

src_configure() {
	local mycmakeargs=(
		-DBUILD_QT5=OFF
		-DBUILD_QT6=ON
		-DBUILD_TESTING=OFF
		-DWITH_DECORATIONS=$(usex decorations)
	)
	ecm_src_configure
}
