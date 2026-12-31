/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "iconitem.h"

#include <KIconColors>
#include <KIconLoader>

#include <QPainter>
#include <QUrl>

namespace Darkly
{

IconItem::IconItem(QQuickItem *parent)
    : PaintedItem(parent)
{
    connect(KIconLoader::global(), &KIconLoader::iconLoaderSettingsChanged, this, &QQuickItem::polish);
}

void IconItem::setSource(const QString &source)
{
    if (m_source != source) {
        m_source = source;
        Q_EMIT sourceChanged();
        updateIcon();
    }
}

void IconItem::setColor(const QColor &color)
{
    if (m_color != color) {
        m_color = color;
        Q_EMIT colorChanged();
        updateIcon();
    }
}

void IconItem::setMode(const int mode)
{
    if (m_mode != mode) {
        m_mode = mode;
        Q_EMIT modeChanged();
        polish();
    }
}

void IconItem::setDecoration(const QVariant &decoration)
{
    if (m_decoration != decoration) {
        m_decoration = decoration;
        Q_EMIT decorationChanged();
        updateIcon();
    }
}

void IconItem::updateIcon()
{
    m_icon = QIcon();
    if (m_decoration.canConvert<QIcon>()) {
        m_icon = m_decoration.value<QIcon>();
    } else if (m_decoration.canConvert<QPixmap>()) {
        m_icon = QIcon(m_decoration.value<QPixmap>());
    }
    if (!m_icon.isNull()) {
        if (!m_supported) {
            m_supported = true;
            Q_EMIT supportedChanged();
        }
        polish();
        return;
    }

    const QUrl url(m_source);
    const bool isResource(url.scheme() == QLatin1String("qrc"));
    const bool isFile(url.isLocalFile() || isResource || m_source.startsWith(QLatin1Char('/')));
    const bool supported(m_color.alpha() == 0 && (isFile || !m_source.contains(QLatin1Char(':'))));
    if (supported && isFile) {
        m_icon = QIcon(isResource ? QLatin1Char(':') + url.path() : (url.isLocalFile() ? url.toLocalFile() : m_source));
    }

    if (m_supported != supported) {
        m_supported = supported;
        Q_EMIT supportedChanged();
    }
    polish();
}

bool IconItem::hasContents() const
{
    return m_supported && (!m_source.isEmpty() || !m_icon.isNull());
}

void IconItem::paint(QPainter *painter, const QRect &rect)
{
    // see Helper::coloredIcon
    const QIcon icon(m_icon.isNull() ? KDE::icon(m_source, KIconColors(StyleManager::self()->iconPalette(theme(), colorSet(), colorGroup(), inheritsColors())))
                                     : m_icon);
    const auto mode(isEnabled() ? static_cast<QIcon::Mode>(m_mode) : QIcon::Disabled);
    const QPixmap pixmap(icon.pixmap(rect.size(), painter->device()->devicePixelRatio(), mode));
    if (pixmap.isNull()) {
        return;
    }

    // see QStyle::drawItemPixmap
    const QSize size((QSizeF(pixmap.size()) / pixmap.devicePixelRatio()).toSize());
    painter->drawPixmap(rect.x() + (rect.width() - size.width()) / 2, rect.y() + (rect.height() - size.height()) / 2, pixmap);
}

}

#include "moc_iconitem.cpp"
