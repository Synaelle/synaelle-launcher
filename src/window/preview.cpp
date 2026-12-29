// SPDX-License-Identifier: MIT
// A drawn MangoHud, see preview.h.

#include "window/preview.h"

#include "window/look.h"

#include <QPainter>

namespace {

struct Line {
    QString name;
    QColor color;
    QStringList values;
};

/** The lines in MangoHud's own order and colours. */
QList<Line> linesOf(const Profile &profile) {
    const HudItems &hud = profile.hud;
    QList<Line> lines;
    const auto shown = [](std::initializer_list<QPair<bool, const char *>> all) {
        QStringList values;
        for (const auto &[on, text] : all) {
            if (on)
                values << QString::fromUtf8(text);
        }
        return values;
    };
    if (hud.gpuLoad || hud.gpuTemperature || hud.gpuPower)
        lines << Line{"GPU", QColor(0x2E9762),
                      shown({{true, "71%"}, {hud.gpuTemperature, "64°C"}, {hud.gpuPower, "142W"}})};
    if (hud.cpuLoad || hud.cpuTemperature)
        lines << Line{"CPU", QColor(0x2E97CB),
                      shown({{true, "38%"}, {hud.cpuTemperature, "58°C"}})};
    if (hud.vram)
        lines << Line{"VRAM", QColor(0xAD64C1), {"6.2GiB"}};
    if (hud.ram)
        lines << Line{"RAM", QColor(0xC26693), {"11.4GiB"}};
    const int fps = profile.fpsLimit > 0 ? profile.fpsLimit : 144;
    QStringList speed;
    if (hud.fps)
        speed << QString::number(fps) + "FPS";
    if (hud.frameTime)
        speed << QString::number(1000.0 / fps, 'f', 1) + "ms";
    if (!speed.isEmpty())
        lines << Line{"VULKAN", QColor(0xEB5B5B), speed};
    if (hud.onePercentLow)
        lines << Line{"1%", QColor(0xEB5B5B), {QString::number(fps * 9 / 10) + "FPS"}};
    return lines;
}

} // namespace

HudPreview::HudPreview(QWidget *parent) : QWidget(parent) {
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setAccessibleName(tr("MangoHud preview"));
}

void HudPreview::show(const Profile &next) {
    profile = next;
    update();
}

void HudPreview::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x202523));
    painter.drawRoundedRect(rect(), 6, 6);

    const QList<Line> lines = linesOf(profile);
    if (lines.isEmpty())
        return;
    // about as large as it is on a small screen, to stay readable here
    QFont font(QStringLiteral("Ubuntu Mono"));
    font.setPixelSize(qMax(7, profile.hudTextSize * width() / 1000));
    font.setBold(true);
    painter.setFont(font);
    const QFontMetrics metrics(font);
    const int letter = metrics.horizontalAdvance('0');
    int columns = 0;
    for (const Line &line : lines)
        columns = qMax(columns, int(line.values.size()));
    const int pad = letter;
    const QSize size(pad * 2 + letter * (7 + columns * 8),
                     pad + int(lines.size()) * metrics.height());

    const bool right = profile.hudPosition == HudPosition::TopRight ||
                       profile.hudPosition == HudPosition::BottomRight;
    const bool bottom = profile.hudPosition == HudPosition::BottomLeft ||
                        profile.hudPosition == HudPosition::BottomRight;
    constexpr int EDGE = 10;
    const QPoint corner(right ? width() - size.width() - EDGE : EDGE,
                        bottom ? height() - size.height() - EDGE : EDGE);

    painter.setClipRect(rect());
    // faded rather than gone, so the choices below still show what they do
    painter.setOpacity(profile.overlay ? 1 : 0.3);
    painter.setBrush(QColor(0, 0, 0, 255 * profile.hudBackground / 100));
    painter.drawRect(QRect(corner, size));
    int y = corner.y() + pad / 2 + metrics.ascent();
    for (const Line &line : lines) {
        painter.setPen(line.color);
        painter.drawText(corner.x() + pad, y, line.name);
        painter.setPen(Qt::white);
        for (int i = 0; i < line.values.size(); ++i) {
            const int end = corner.x() + pad + letter * (7 + (i + 1) * 8);
            painter.drawText(end - metrics.horizontalAdvance(line.values[i]), y, line.values[i]);
        }
        y += metrics.height();
    }
}
