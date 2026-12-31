/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef ICONITEM_H
#define ICONITEM_H

#include "painteditem.h"

#include <QIcon>

namespace Darkly
{

/**
 * Icon of a control. It has the same effects and colors as in QtWidgets if it is disabled, hovered or selected.
 *
 * This is only possible for the icons of a theme and for local files. There has to be a Kirigami.Icon for all others
 */
class IconItem : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* name or url
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)

    //* Qt::DecorationRole of a model, it is used instead of the source
    Q_PROPERTY(QVariant decoration READ decoration WRITE setDecoration NOTIFY decorationChanged)

    //* custom color for monochrome icons, or a transparent one
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)

    //* QIcon::Mode
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)

    //* false if a Kirigami.Icon is needed
    Q_PROPERTY(bool supported READ isSupported NOTIFY supportedChanged)

public:
    explicit IconItem(QQuickItem *parent = nullptr);

    QString source() const
    {
        return m_source;
    }
    void setSource(const QString &source);

    QVariant decoration() const
    {
        return m_decoration;
    }
    void setDecoration(const QVariant &decoration);

    QColor color() const
    {
        return m_color;
    }
    void setColor(const QColor &color);

    int mode() const
    {
        return m_mode;
    }
    void setMode(int mode);

    bool isSupported() const
    {
        return m_supported;
    }

Q_SIGNALS:
    void sourceChanged();
    void decorationChanged();
    void colorChanged();
    void modeChanged();
    void supportedChanged();

protected:
    bool hasContents() const override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    void updateIcon();

    QString m_source;
    QVariant m_decoration;
    QColor m_color = Qt::transparent;
    int m_mode = QIcon::Normal;
    bool m_supported = true;
    QIcon m_icon;
};

}

#endif
