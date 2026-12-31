/* SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
 * SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later
 */

#include "iconlabellayout.h"
#include "iconlabellayout_p.h"

#include <QGuiApplication>
#include <QIcon>

#include <cmath>
#include <unordered_map>

void IconLabelLayoutPrivate::setIconSource()
{
    // a decoration can be the name of an icon as well
    const bool isDecoration = icon.nameOrSource().isEmpty();
    const bool isName = decoration.typeId() == QMetaType::QString;
    iconItem->setProperty("source", isDecoration && isName ? decoration.toString() : icon.nameOrSource());
    iconItem->setProperty("decoration", isDecoration && !isName ? decoration : QVariant());
}

bool IconLabelLayoutPrivate::createIconItem()
{
    Q_Q(IconLabelLayout);
    if (iconItem)
        return false;

    iconItem = qobject_cast<QQuickItem *>(iconComponent->create());
    iconItem->setParentItem(q);
    iconItem->setObjectName(QStringLiteral("iconItem"));
    setIconSource();
    iconItem->setProperty("implicitWidth", icon.width());
    iconItem->setProperty("implicitHeight", icon.height());
    iconItem->setProperty("color", icon.color());
    iconItem->setProperty("cache", icon.cache());
    iconItem->setProperty("mode", iconMode);
    iconItem->setProperty("flat", flat);
    return true;
}

bool IconLabelLayoutPrivate::destroyIconItem()
{
    if (!iconItem)
        return false;

    iconItem->deleteLater();
    iconItem = nullptr;
    return true;
}

bool IconLabelLayoutPrivate::updateIconItem()
{
    Q_Q(IconLabelLayout);
    if (!q->hasIcon())
        return destroyIconItem();
    return createIconItem();
}

void IconLabelLayoutPrivate::syncIconItem()
{
    if (!iconItem || (icon.isEmpty() && !decoration.isValid()))
        return;

    setIconSource();
    iconItem->setProperty("implicitWidth", icon.width());
    iconItem->setProperty("implicitHeight", icon.height());
    iconItem->setProperty("color", icon.color());
    iconItem->setProperty("cache", icon.cache());
}

void IconLabelLayoutPrivate::updateOrSyncIconItem()
{
    Q_Q(IconLabelLayout);
    if (!updateIconItem()) {
        syncIconItem();
    }
    q->relayout();
}

bool IconLabelLayoutPrivate::createLabelItem()
{
    Q_Q(IconLabelLayout);
    if (labelItem)
        return false;

    labelItem = qobject_cast<QQuickItem *>(labelComponent->create());
    labelItem->setParentItem(q);
    labelItem->setObjectName(QStringLiteral("labelItem"));
    labelItem->setProperty("wrap", wrapText);
    labelItem->setProperty("text", text);
    labelItem->setProperty("font", font);
    labelItem->setProperty("color", color);
    const int halign = alignment & Qt::AlignHorizontal_Mask & ~Qt::AlignAbsolute;
    labelItem->setProperty("horizontalAlignment", halign);
    const int valign = alignment & Qt::AlignVertical_Mask;
    labelItem->setProperty("verticalAlignment", valign);
    return true;
}

bool IconLabelLayoutPrivate::destroyLabelItem()
{
    if (!labelItem)
        return false;

    labelItem->deleteLater();
    labelItem = nullptr;
    return true;
}

bool IconLabelLayoutPrivate::updateLabelItem()
{
    Q_Q(IconLabelLayout);
    if (!q->hasLabel())
        return destroyLabelItem();
    return createLabelItem();
}

void IconLabelLayoutPrivate::syncLabelItem()
{
    if (!labelItem)
        return;

    labelItem->setProperty("text", text);
}

void IconLabelLayoutPrivate::updateOrSyncLabelItem()
{
    Q_Q(IconLabelLayout);
    if (!updateLabelItem()) {
        syncLabelItem();
    }
    q->relayout();
}

void IconLabelLayoutPrivate::updateImplicitSize()
{
    Q_Q(IconLabelLayout);
    bool showIcon = iconItem && q->hasIcon();
    bool showLabel = labelItem && q->hasLabel();

    const qreal iconImplicitWidth = showIcon ? iconItem->implicitWidth() : 0;
    const qreal iconImplicitHeight = showIcon ? iconItem->implicitHeight() : 0;
    // Always ceil text size to prevent pixel misalignment. If you use round or floor, you may cause text elision.
    const qreal labelImplicitWidth = showLabel ? std::ceil(labelItem->implicitWidth()) : 0;
    const qreal labelImplicitHeight = showLabel ? std::ceil(labelItem->implicitHeight()) : 0;
    labelHeight = showLabel ? labelItem->implicitHeight() : -1;
    const qreal effectiveSpacing = showLabel && showIcon && iconItem->implicitWidth() > 0 ? spacing : 0;
    contentWidth = (display == IconLabelLayout::TextBesideIcon //
                        ? iconImplicitWidth + labelImplicitWidth + effectiveSpacing
                        : qMax(iconImplicitWidth, labelImplicitWidth));
    contentHeight = (display == IconLabelLayout::TextUnderIcon //
                         ? iconImplicitHeight + labelImplicitHeight + effectiveSpacing
                         : qMax(iconImplicitHeight, labelImplicitHeight));
    q->setImplicitSize(contentWidth + leftPadding + rightPadding, contentHeight + topPadding + bottomPadding);
    q->setAvailableWidth();
    q->setAvailableHeight();
}

/**
 * Position of something that is centered. QStyle calculates these with integers, which means that they are rounded down in
 * left-to-right layouts, and up in right-to-left layouts since the result is mirrored
 */
qreal IconLabelLayoutPrivate::centeredPosition(qreal available, qreal length, bool mirrored) const
{
    const qreal position = (available - length) / 2;
    if (position < 0 && !overhang.isNull()) {
        // There is not enough space. Integers are always rounded towards zero, but this is only relevant if it is the same space
        return mirrored ? std::floor(position) : std::ceil(position);
    }
    return mirrored ? std::ceil(position) : std::floor(position);
}

//* Horizontal position of something with a width of \p length, relative to the available space
qreal IconLabelLayoutPrivate::alignedPosition(Qt::Alignment alignment, bool mirrored, qreal available, qreal length) const
{
    if (alignment & Qt::AlignHCenter)
        return centeredPosition(available, length, mirrored);
    const bool right = alignment & Qt::AlignRight;
    return right != mirrored ? available - length : 0;
}

//* Same as above, but for the vertical position
qreal IconLabelLayoutPrivate::alignedPosition(Qt::Alignment alignment, qreal available, qreal length) const
{
    if (alignment & Qt::AlignVCenter)
        return centeredPosition(available, length);
    return alignment & Qt::AlignBottom ? available - length : 0;
}

/* These are the same positions as in Style::drawPushButtonLabelControl and Style::drawToolButtonLabelControl of the widget style.
 * Icons should always be pixel aligned, and so should be labels since their edges are blurred otherwise.
 */
void IconLabelLayoutPrivate::layout()
{
    Q_Q(IconLabelLayout);
    if (!q->isComponentComplete())
        return;

    const QRectF contentsRect = QRectF(mirrored ? rightPadding : leftPadding, topPadding, q->availableWidth(), q->availableHeight())
                                    .adjusted(-overhang.width(), -overhang.height(), overhang.width(), overhang.height());
    const bool showIcon = iconItem && q->hasIcon();
    const bool showLabel = labelItem && q->hasLabel();

    QSizeF iconSize(0, 0);
    if (showIcon) {
        // icons always have the same size, even if there is not enough space for them
        iconSize = QSizeF(iconItem->implicitWidth(), iconItem->implicitHeight());
    }

    QSizeF labelSize(0, 0);
    if (showLabel) {
        labelSize = QSizeF(std::ceil(labelItem->implicitWidth()), std::ceil(labelItem->implicitHeight()));
    }

    QRectF iconGeometry;
    QRectF labelGeometry;
    if (showLabel && iconSize.isEmpty()) {
        // the height does not matter, because the text is centered
        labelSize.setWidth(qMin(labelSize.width(), contentsRect.width()));

        // Centering is up to the label if there is nothing else than text. The result can be between two pixels
        const qreal width = alignment & Qt::AlignHCenter ? contentsRect.width() : labelSize.width();
        labelGeometry = contentsRect;
        labelGeometry.setWidth(width);
        labelGeometry.moveLeft(contentsRect.x() + alignedPosition(alignment, mirrored, contentsRect.width(), width));

    } else if (showLabel && display == IconLabelLayout::TextUnderIcon) {
        labelSize = labelSize.boundedTo(QSizeF(contentsRect.width(), qMax(0.0, contentsRect.height() - iconSize.height() - spacing)));
        const qreal contentsHeight = iconSize.height() + spacing + labelSize.height();

        // this one is not mirrored
        iconGeometry.setLeft(contentsRect.x()
                             + (alignment & Qt::AlignHCenter ? centeredPosition(contentsRect.width(), iconSize.width())
                                                             : alignedPosition(alignment, mirrored, contentsRect.width(), iconSize.width())));
        iconGeometry.setTop(contentsRect.y() + alignedPosition(alignment, contentsRect.height(), contentsHeight));
        iconGeometry.setSize(iconSize);

        labelGeometry.setLeft(contentsRect.x() + alignedPosition(alignment, mirrored, contentsRect.width(), labelSize.width()));
        labelGeometry.setTop(iconGeometry.bottom() + spacing);
        labelGeometry.setSize(labelSize);

    } else if (showLabel && iconInset >= 0) {
        // see Style::tabLayout for the icon, and QCommonStylePrivate::tabLayout for the label
        iconGeometry.setLeft(mirrored ? contentsRect.right() - iconInset - iconSize.width() : contentsRect.x() + iconInset);
        iconGeometry.setTop(std::floor(contentsRect.y() + (contentsRect.height() - 1) / 2) - std::floor(iconSize.height() / 2));
        iconGeometry.setSize(iconSize);

        labelGeometry = contentsRect;
        labelGeometry.setWidth(qMax(0.0, contentsRect.width() - iconSize.width() - spacing));
        if (!mirrored) {
            labelGeometry.moveRight(contentsRect.right());
        }

    } else if (showLabel) {
        const QSizeF available(qMax(0.0, contentsRect.width() - iconSize.width() - spacing), contentsRect.height());
        if (labelSize.width() > available.width()) {
            labelSize.setWidth(available.width());
        } else if (alignment & labelAlignment & Qt::AlignHCenter) {
            // The size of a centered text that is returned by QFontMetrics always consists of even numbers
            labelSize.setWidth(2 * std::ceil(labelItem->implicitWidth() / 2));
            labelSize.setHeight(2 * std::ceil(labelItem->implicitHeight() / 2));
        }
        const qreal contentsWidth = iconSize.width() + spacing + labelSize.width();
        const qreal x = contentsRect.x() + alignedPosition(alignment, mirrored, contentsRect.width(), contentsWidth);

        iconGeometry.setLeft(mirrored ? x + contentsWidth - iconSize.width() : x);
        iconGeometry.setTop(contentsRect.y() + alignedPosition(alignment, contentsRect.height(), iconSize.height()));
        iconGeometry.setSize(iconSize);

        labelGeometry.setLeft(mirrored ? x : x + iconSize.width() + spacing);
        labelGeometry.setTop(contentsRect.y() + alignedPosition(alignment, contentsRect.height(), labelSize.height()));
        labelGeometry.setSize(labelSize);
        if ((alignment & Qt::AlignVCenter) && !(alignment & Qt::AlignHCenter)) {
            // Centering is up to the label in this case as well, see Style::drawCheckBoxLabelControl
            labelGeometry.setTop(contentsRect.y());
            labelGeometry.setHeight(contentsRect.height());
        }

    } else if (showIcon) {
        iconGeometry.setLeft(contentsRect.x() + alignedPosition(alignment, mirrored, contentsRect.width(), iconSize.width()));
        iconGeometry.setTop(contentsRect.y() + alignedPosition(alignment, contentsRect.height(), iconSize.height()));
        iconGeometry.setSize(iconSize);
    }

    if (showIcon) {
        q->setIconRect(iconGeometry);
        iconItem->setSize(iconRect.size());
        iconItem->setPosition(iconRect.topLeft()); // Not animating icon positions because it tends to look wrong
    }
    if (showLabel) {
        if (viewItem && display != IconLabelLayout::TextUnderIcon) {
            // see QCommonStylePrivate::viewItemDrawText. QStyle::alignedRect rounds both halves, instead of the difference
            const qreal top = contentsRect.top() + std::floor(contentsRect.height() / 2) - std::floor(labelSize.height() / 2);
            labelGeometry.setTop(top);
            labelGeometry.setHeight(labelSize.height());
        }
        labelItem->setSize(labelGeometry.size());
        labelItem->setPosition(labelGeometry.topLeft());

        // the size of the label is rounded up, so that this is relevant even if there is no space left
        const bool besideIcon = !iconSize.isEmpty() && display == IconLabelLayout::TextBesideIcon;
        const Qt::Alignment horizontal = besideIcon && (alignment & Qt::AlignHCenter) ? labelAlignment : alignment;
        const Qt::Alignment vertical = viewItem ? Qt::AlignTop : (iconSize.isEmpty() ? alignment : Qt::Alignment(Qt::AlignVCenter));
        const bool isRight = mirrored && (horizontal & Qt::AlignLeft) && !(horizontal & Qt::AlignAbsolute);
        labelItem->setProperty("horizontalAlignment", int(isRight ? Qt::AlignRight : horizontal & Qt::AlignHorizontal_Mask & ~Qt::AlignAbsolute));
        labelItem->setProperty("verticalAlignment", int(vertical & Qt::AlignVertical_Mask));

        // see QFontMetrics::boundingRect
        const QRectF textGeometry(QPointF(labelGeometry.x() + alignedPosition(horizontal, mirrored, labelGeometry.width(), labelSize.width()),
                                          labelGeometry.y()
                                              + (vertical & Qt::AlignVCenter ? (labelGeometry.height() - labelSize.height()) / 2
                                                                             : alignedPosition(vertical, labelGeometry.height(), labelSize.height()))),
                                  labelSize);
        q->setLabelRect(textGeometry.toAlignedRect());
    }

    q->setBaselineOffset(labelItem ? labelItem->y() + labelItem->baselineOffset() : 0);
    if (!firstLayoutCompleted) {
        firstLayoutCompleted = true;
        if (iconItem) {
            iconItem->setProperty("firstLayoutCompleted", true);
        }
        if (labelItem) {
            labelItem->setProperty("firstLayoutCompleted", true);
        }
    }
    // qDebug() << q << "d->layout()" << layoutCount;
    // layoutCount += 1;
}

IconLabelLayout::IconLabelLayout(QQuickItem *parent)
    : QQuickItem(parent)
    , d_ptr(new IconLabelLayoutPrivate(this))
{
}

IconLabelLayout::~IconLabelLayout()
{
}

QQmlComponent *IconLabelLayout::iconComponent() const
{
    Q_D(const IconLabelLayout);
    return d->iconComponent;
}

void IconLabelLayout::setIconComponent(QQmlComponent *iconComponent)
{
    Q_D(IconLabelLayout);
    if (iconComponent == d->iconComponent) {
        return;
    }

    d->iconComponent = iconComponent;
    d->updateOrSyncIconItem();
    Q_EMIT iconComponentChanged();
}

QQmlComponent *IconLabelLayout::labelComponent() const
{
    Q_D(const IconLabelLayout);
    return d->labelComponent;
}

void IconLabelLayout::setLabelComponent(QQmlComponent *labelComponent)
{
    Q_D(IconLabelLayout);
    if (labelComponent == d->labelComponent) {
        return;
    }

    d->labelComponent = labelComponent;
    d->updateOrSyncLabelItem();
    Q_EMIT labelComponentChanged();
}

bool IconLabelLayout::hasIcon() const
{
    Q_D(const IconLabelLayout);
    return d->hasIcon;
}

void IconLabelLayout::setHasIcon()
{
    Q_D(IconLabelLayout);
    const bool hasIcon = !textOnly() && (!d->icon.isEmpty() || (d->decoration.isValid() && !d->decoration.isNull()));
    if (d->hasIcon == hasIcon) {
        return;
    }

    d->hasIcon = hasIcon;
    Q_EMIT hasIconChanged();
}

bool IconLabelLayout::hasLabel() const
{
    Q_D(const IconLabelLayout);
    return d->hasLabel;
}

void IconLabelLayout::setHasLabel()
{
    Q_D(IconLabelLayout);
    if (d->hasLabel == !iconOnly() && !d->text.isEmpty()) {
        return;
    }

    d->hasLabel = !iconOnly() && !d->text.isEmpty();
    Q_EMIT hasLabelChanged();
}

Darkly::QQuickIcon IconLabelLayout::icon() const
{
    Q_D(const IconLabelLayout);
    return d->icon;
}

void IconLabelLayout::setIcon(const Darkly::QQuickIcon &icon)
{
    Q_D(IconLabelLayout);
    if (icon == d->icon) {
        return;
    }

    d->icon = icon;
    setHasIcon();
    d->updateOrSyncIconItem();

    Q_EMIT iconChanged();
}

QVariant IconLabelLayout::decoration() const
{
    Q_D(const IconLabelLayout);
    return d->decoration;
}

void IconLabelLayout::setDecoration(const QVariant &decoration)
{
    Q_D(IconLabelLayout);
    if (decoration == d->decoration) {
        return;
    }

    d->decoration = decoration;
    setHasIcon();
    d->updateOrSyncIconItem();

    Q_EMIT decorationChanged();
}

QString IconLabelLayout::text() const
{
    Q_D(const IconLabelLayout);
    return d->text;
}

void IconLabelLayout::setText(const QString &text)
{
    Q_D(IconLabelLayout);
    if (text == d->text) {
        return;
    }

    d->text = text;
    setHasLabel();
    d->updateOrSyncLabelItem();
    Q_EMIT textChanged(text);
}

QFont IconLabelLayout::font() const
{
    Q_D(const IconLabelLayout);
    return d->font;
}

void IconLabelLayout::setFont(const QFont &font)
{
    Q_D(IconLabelLayout);
    if (font == d->font) {
        return;
    }

    d->font = font;
    if (d->labelItem) {
        d->labelItem->setProperty("font", font);
    }
    d->updateOrSyncLabelItem();
    Q_EMIT fontChanged(font);
}

QColor IconLabelLayout::color() const
{
    Q_D(const IconLabelLayout);
    return d->color;
}

void IconLabelLayout::setColor(const QColor &color)
{
    Q_D(IconLabelLayout);
    if (color == d->color) {
        return;
    }

    d->color = color;
    if (d->labelItem) {
        d->labelItem->setProperty("color", color);
    }

    Q_EMIT colorChanged();
}

QRectF IconLabelLayout::iconRect() const
{
    Q_D(const IconLabelLayout);
    return d->iconRect;
}

void IconLabelLayout::setIconRect(const QRectF &rect)
{
    Q_D(IconLabelLayout);
    // Icons should always be pixel aligned
    QRectF alignedRect = rect.toAlignedRect();
    if (d->iconRect == alignedRect) {
        return;
    }

    d->iconRect = alignedRect;
    Q_EMIT iconRectChanged();
}

QRectF IconLabelLayout::labelRect() const
{
    Q_D(const IconLabelLayout);
    return d->labelRect;
}

void IconLabelLayout::setLabelRect(const QRectF &rect)
{
    Q_D(IconLabelLayout);
    if (d->labelRect == rect) {
        return;
    }

    d->labelRect = rect;
    Q_EMIT labelRectChanged();
}

qreal IconLabelLayout::availableWidth() const
{
    Q_D(const IconLabelLayout);
    return d->availableWidth;
}

void IconLabelLayout::setAvailableWidth()
{
    Q_D(IconLabelLayout);
    qreal newAvailableWidth = std::max(0.0, width() - leftPadding() - rightPadding());
    if (d->availableWidth == newAvailableWidth) {
        return;
    }

    d->availableWidth = newAvailableWidth;
    Q_EMIT availableWidthChanged();
}

qreal IconLabelLayout::availableHeight() const
{
    Q_D(const IconLabelLayout);
    return d->availableHeight;
}

void IconLabelLayout::setAvailableHeight()
{
    Q_D(IconLabelLayout);
    qreal newAvailableHeight = std::max(0.0, height() - topPadding() - bottomPadding());
    if (d->availableHeight == newAvailableHeight) {
        return;
    }

    d->availableHeight = newAvailableHeight;
    Q_EMIT availableHeightChanged();
}

qreal IconLabelLayout::spacing() const
{
    Q_D(const IconLabelLayout);
    return d->spacing;
}

void IconLabelLayout::setSpacing(qreal spacing)
{
    Q_D(IconLabelLayout);
    if (spacing == d->spacing) {
        return;
    }

    d->spacing = spacing;
    Q_EMIT spacingChanged();
    if (d->iconItem && d->labelItem) {
        relayout();
    }
}

int IconLabelLayout::iconMode() const
{
    Q_D(const IconLabelLayout);
    return d->iconMode;
}

void IconLabelLayout::setIconMode(int mode)
{
    Q_D(IconLabelLayout);
    if (mode == d->iconMode) {
        return;
    }

    d->iconMode = mode;
    if (d->iconItem) {
        d->iconItem->setProperty("mode", mode);
    }
    Q_EMIT iconModeChanged();
}

bool IconLabelLayout::isFlat() const
{
    Q_D(const IconLabelLayout);
    return d->flat;
}

void IconLabelLayout::setFlat(bool flat)
{
    Q_D(IconLabelLayout);
    if (flat == d->flat) {
        return;
    }

    d->flat = flat;
    if (d->iconItem) {
        d->iconItem->setProperty("flat", flat);
    }
    Q_EMIT flatChanged();
}

Qt::Alignment IconLabelLayout::labelAlignment() const
{
    Q_D(const IconLabelLayout);
    return d->labelAlignment;
}

void IconLabelLayout::setLabelAlignment(Qt::Alignment alignment)
{
    Q_D(IconLabelLayout);
    if (alignment == d->labelAlignment) {
        return;
    }

    d->labelAlignment = alignment;
    Q_EMIT labelAlignmentChanged();
    if (isComponentComplete()) {
        d->layout();
    }
}

bool IconLabelLayout::isViewItem() const
{
    Q_D(const IconLabelLayout);
    return d->viewItem;
}

bool IconLabelLayout::wrapText() const
{
    Q_D(const IconLabelLayout);
    return d->wrapText;
}

void IconLabelLayout::setWrapText(const bool wrap)
{
    Q_D(IconLabelLayout);
    if (d->wrapText == wrap) {
        return;
    }

    d->wrapText = wrap;
    if (d->labelItem) {
        d->labelItem->setProperty("wrap", wrap);
        relayout();
    }
    Q_EMIT wrapTextChanged();
}

void IconLabelLayout::setViewItem(bool viewItem)
{
    Q_D(IconLabelLayout);
    if (viewItem == d->viewItem) {
        return;
    }

    d->viewItem = viewItem;
    Q_EMIT viewItemChanged();
    if (isComponentComplete()) {
        d->layout();
    }
}

QSizeF IconLabelLayout::overhang() const
{
    Q_D(const IconLabelLayout);
    return d->overhang;
}

void IconLabelLayout::setOverhang(const QSizeF &overhang)
{
    Q_D(IconLabelLayout);
    if (overhang == d->overhang) {
        return;
    }

    d->overhang = overhang;
    Q_EMIT overhangChanged();
    if (isComponentComplete()) {
        d->layout();
    }
}

qreal IconLabelLayout::iconInset() const
{
    Q_D(const IconLabelLayout);
    return d->iconInset;
}

void IconLabelLayout::setIconInset(qreal iconInset)
{
    Q_D(IconLabelLayout);
    if (iconInset == d->iconInset) {
        return;
    }

    d->iconInset = iconInset;
    Q_EMIT iconInsetChanged();
    if (d->iconItem && d->labelItem) {
        relayout();
    }
}

qreal IconLabelLayout::leftPadding() const
{
    Q_D(const IconLabelLayout);
    return d->leftPadding;
}

void IconLabelLayout::setLeftPadding(qreal leftPadding)
{
    Q_D(IconLabelLayout);
    if (leftPadding == d->leftPadding) {
        return;
    }

    d->leftPadding = leftPadding;
    Q_EMIT leftPaddingChanged();
    relayout();
}

qreal IconLabelLayout::rightPadding() const
{
    Q_D(const IconLabelLayout);
    return d->rightPadding;
}

void IconLabelLayout::setRightPadding(qreal rightPadding)
{
    Q_D(IconLabelLayout);
    if (rightPadding == d->rightPadding) {
        return;
    }

    d->rightPadding = rightPadding;
    Q_EMIT rightPaddingChanged();
    relayout();
}

qreal IconLabelLayout::topPadding() const
{
    Q_D(const IconLabelLayout);
    return d->topPadding;
}

void IconLabelLayout::setTopPadding(qreal topPadding)
{
    Q_D(IconLabelLayout);
    if (topPadding == d->topPadding) {
        return;
    }

    d->topPadding = topPadding;
    Q_EMIT topPaddingChanged();
    relayout();
}

qreal IconLabelLayout::bottomPadding() const
{
    Q_D(const IconLabelLayout);
    return d->bottomPadding;
}

void IconLabelLayout::setBottomPadding(qreal bottomPadding)
{
    Q_D(IconLabelLayout);
    if (bottomPadding == d->bottomPadding) {
        return;
    }

    d->bottomPadding = bottomPadding;
    Q_EMIT bottomPaddingChanged();
    relayout();
}

bool IconLabelLayout::mirrored() const
{
    Q_D(const IconLabelLayout);
    return d->mirrored;
}

void IconLabelLayout::setMirrored(bool mirrored)
{
    Q_D(IconLabelLayout);
    if (mirrored == d->mirrored) {
        return;
    }

    d->mirrored = mirrored;
    Q_EMIT mirroredChanged();
    if (isComponentComplete()) {
        d->layout();
    }
}

Qt::Alignment IconLabelLayout::alignment() const
{
    Q_D(const IconLabelLayout);
    return d->alignment;
}

void IconLabelLayout::setAlignment(Qt::Alignment alignment)
{
    Q_D(IconLabelLayout);
    const int valign = alignment & Qt::AlignVertical_Mask;
    const int halign = alignment & Qt::AlignHorizontal_Mask;
    const uint align = (valign ? valign : Qt::AlignVCenter) | (halign ? halign : Qt::AlignHCenter);
    if (d->alignment == align) {
        return;
    }

    d->alignment = static_cast<Qt::Alignment>(align);
    if (d->labelItem) {
        d->labelItem->setProperty("horizontalAlignment", int(d->alignment & Qt::AlignHorizontal_Mask & ~Qt::AlignAbsolute));
        d->labelItem->setProperty("verticalAlignment", int(d->alignment & Qt::AlignVertical_Mask));
    }
    Q_EMIT alignmentChanged();
    if (isComponentComplete()) {
        d->layout();
    }
}

IconLabelLayout::Display IconLabelLayout::display() const
{
    Q_D(const IconLabelLayout);
    return d->display;
}

void IconLabelLayout::setDisplay(IconLabelLayout::Display display)
{
    Q_D(IconLabelLayout);
    Display oldDisplay = d->display;
    if (display == oldDisplay) {
        return;
    }

    d->display = display;
    Q_EMIT displayChanged();

    if (oldDisplay == Display::IconOnly || iconOnly()) {
        Q_EMIT iconOnlyChanged();
    } else if (oldDisplay == Display::TextOnly || textOnly()) {
        Q_EMIT textOnlyChanged();
    } else if (oldDisplay == Display::TextBesideIcon || textBesideIcon()) {
        Q_EMIT textBesideIconChanged();
    } else if (oldDisplay == Display::TextUnderIcon || textUnderIcon()) {
        Q_EMIT textUnderIconChanged();
    }

    setHasIcon();
    setHasLabel();

    d->updateIconItem();
    d->updateLabelItem();
    relayout();
}

bool IconLabelLayout::iconOnly() const
{
    Q_D(const IconLabelLayout);
    return d->display == Display::IconOnly;
}

bool IconLabelLayout::textOnly() const
{
    Q_D(const IconLabelLayout);
    return d->display == Display::TextOnly;
}

bool IconLabelLayout::textBesideIcon() const
{
    Q_D(const IconLabelLayout);
    return d->display == Display::TextBesideIcon;
}

bool IconLabelLayout::textUnderIcon() const
{
    Q_D(const IconLabelLayout);
    return d->display == Display::TextUnderIcon;
}

void IconLabelLayout::relayout()
{
    Q_D(IconLabelLayout);
    if (isComponentComplete()) {
        if (d->wrapText && d->labelItem) {
            qreal available = width() - d->leftPadding - d->rightPadding;
            if (d->display == TextBesideIcon && d->iconItem && d->hasIcon) {
                available -= d->iconItem->implicitWidth() + d->spacing;
            }
            d->labelItem->setWidth(qBound(0.0, available, std::ceil(d->labelItem->implicitWidth())));

            // The height of the text depends on its width. Controls set the width while they still calculate their height, so that it can not
            // be changed at the same time
            if (d->labelHeight >= 0 && d->labelItem->implicitHeight() != d->labelHeight) {
                d->layout();
                polish();
                return;
            }
        }
        d->updateImplicitSize();
        d->layout();
    }
}

void IconLabelLayout::updatePolish()
{
    Q_D(IconLabelLayout);
    d->updateImplicitSize();
    d->layout();
}

void IconLabelLayout::componentComplete()
{
    QQuickItem::componentComplete();
    relayout();
}

void IconLabelLayout::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    if (newGeometry != oldGeometry) {
        setAvailableWidth();
        setAvailableHeight();
        relayout();
    }
    QQuickItem::geometryChange(newGeometry, oldGeometry);
}

#include "moc_iconlabellayout.cpp"
