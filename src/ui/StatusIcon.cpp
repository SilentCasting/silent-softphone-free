// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/StatusIcon.h"

#include <QPainter>
#include <QPixmap>

namespace {

QColor statusColor(const QString &status)
{
    if (status == QLatin1String("registered"))
        return QColor::fromRgb(0x22C55E);
    if (status == QLatin1String("registering"))
        return QColor::fromRgb(0xF59E0B);
    if (status == QLatin1String("failed"))
        return QColor::fromRgb(0xEF4444);
    return QColor::fromRgb(0x8D97A6);
}

} // namespace

QIcon StatusIcon::icon(const QString &status, int missedCalls)
{
    QIcon icon;
    for (const int size : { 16, 20, 24, 32, 40, 48, 64 })
        icon.addPixmap(QPixmap::fromImage(render(status, missedCalls, size)));
    return icon;
}

QImage StatusIcon::render(const QString &status, int missedCalls, int size)
{
    static const QImage appIcon(QStringLiteral(":/assets/icon/app.png"));

    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(0, 0, size, size), appIcon);

    // Status dot, bottom-right, with a white ring so it reads on any taskbar color.
    const qreal ring = qMax(1.0, size / 16.0);
    const qreal dot = size * 0.42;
    painter.setPen(QPen(Qt::white, ring));
    painter.setBrush(statusColor(status));
    painter.drawEllipse(QRectF(size - dot, size - dot, dot, dot).adjusted(ring / 2, ring / 2, -ring / 2, -ring / 2));

    // Missed calls: red badge, top-right; the count only where it is legible.
    if (missedCalls > 0) {
        const qreal badge = size * 0.5;
        const QRectF badgeRect = QRectF(size - badge, 0, badge, badge).adjusted(ring / 2, ring / 2, -ring / 2, -ring / 2);
        painter.setBrush(QColor::fromRgb(0xEF4444));
        painter.drawEllipse(badgeRect);
        if (size >= 24) {
            QFont font = painter.font();
            font.setBold(true);
            font.setPixelSize(int(badge * 0.62));
            painter.setFont(font);
            painter.setPen(Qt::white);
            painter.drawText(badgeRect, Qt::AlignCenter,
                             missedCalls > 9 ? QStringLiteral("9+") : QString::number(missedCalls));
        }
    }
    return image;
}
