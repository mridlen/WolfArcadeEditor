#include "MapView.h"

#include "Document.h"
#include "Specials.h"
#include "res/GameData.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using namespace uwmf;

MapView::MapView(Document *doc, GameData *data, QWidget *parent) : QWidget(parent), m_doc(doc), m_data(data)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(300, 200);
    connect(doc, &Document::changed, this, qOverload<>(&QWidget::update));
    connect(doc, &Document::selectionChanged, this, qOverload<>(&QWidget::update));
    connect(doc, &Document::resetDone, this, [this] {
        m_fitPending = true;
        m_drag = Drag::None;
        zoomToFit();
    });
}

void MapView::setMode(EditMode m)
{
    m_mode = m;
    m_drag = Drag::None;
    update();
}

// ---------------------------------------------------------------------------
// Coordinates
// ---------------------------------------------------------------------------
QPointF MapView::toWorld(QPointF s) const { return (s - m_origin) / m_scale; }
QPointF MapView::toScreen(QPointF w) const { return w * m_scale + m_origin; }
QPoint MapView::cellAt(QPointF s) const
{
    QPointF w = toWorld(s);
    return QPoint(int(std::floor(w.x())), int(std::floor(w.y())));
}
QRectF MapView::cellRect(int x, int y) const
{
    return QRectF(m_origin.x() + x * m_scale, m_origin.y() + y * m_scale, m_scale, m_scale);
}
QRect MapView::visibleCells() const
{
    const Map &m = m_doc->map();
    QPoint a = cellAt(QPointF(0, 0)), b = cellAt(QPointF(width(), height()));
    return QRect(QPoint(std::max(0, a.x()), std::max(0, a.y())),
                 QPoint(std::min(m.width - 1, b.x()), std::min(m.height - 1, b.y())));
}

void MapView::zoomBy(double factor, QPointF anchor)
{
    double ns = std::clamp(m_scale * factor, 2.0, 160.0);
    QPointF w = toWorld(anchor);
    m_scale = ns;
    m_origin = anchor - w * m_scale;
    update();
}

void MapView::zoomToFit()
{
    const Map &m = m_doc->map();
    if (m.width <= 0 || m.height <= 0) return;
    if (!isVisible() || width() < 100 || height() < 100) {
        m_fitPending = true; // fit once the widget has its real size
        return;
    }
    m_scale = std::clamp(std::min((width() - 20.0) / m.width, (height() - 20.0) / m.height), 2.0, 64.0);
    m_origin = QPointF((width() - m.width * m_scale) / 2, (height() - m.height * m_scale) / 2);
    m_fitPending = false;
    update();
}

void MapView::centerOn(int x, int y)
{
    if (m_scale < 12) m_scale = 24;
    m_origin = QPointF(width() / 2.0, height() / 2.0) - QPointF(x + 0.5, y + 0.5) * m_scale;
    m_hover = QPoint(x, y);
    update();
}

void MapView::resizeEvent(QResizeEvent *)
{
    if (m_fitPending) zoomToFit();
}

void MapView::showEvent(QShowEvent *)
{
    if (m_fitPending) zoomToFit();
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
QPixmap MapView::texturePixmap(const QString &name)
{
    auto it = m_pixCache.constFind(name);
    if (it != m_pixCache.cend()) return *it;
    QImage img = m_data->textureImage(name);
    QPixmap px = img.isNull() ? QPixmap() : QPixmap::fromImage(img);
    m_pixCache.insert(name, px);
    return px;
}

QColor MapView::zoneColor(int zone) const
{
    if (zone < 0) return QColor(90, 0, 0);
    // Golden-angle hues keep neighbouring zone numbers distinct.
    int hue = int(std::fmod(zone * 137.508, 360.0));
    return QColor::fromHsv(hue, 150, 200);
}

QColor MapView::floorColor(int sector) const
{
    const Map &m = m_doc->map();
    if (sector < 0 || sector >= (int)m.sectors.size()) return QColor(60, 0, 60);
    return m_data->textureColor(QString::fromStdString(m.sectors[sector].textureFloor));
}

void MapView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(24, 24, 28));
    const Map &m = m_doc->map();
    if (m.planes.empty()) return;
    QRect vis = visibleCells();
    // Map border
    p.fillRect(QRectF(m_origin, QSizeF(m.width * m_scale, m.height * m_scale)), QColor(10, 10, 12));
    if (vis.isValid()) drawCells(p, vis);

    // Grid
    if (showGrid && m_scale >= 6 && vis.isValid()) {
        p.setPen(QPen(QColor(255, 255, 255, m_scale >= 16 ? 28 : 16), 0));
        for (int x = vis.left(); x <= vis.right() + 1; ++x)
            p.drawLine(QPointF(m_origin.x() + x * m_scale, m_origin.y() + vis.top() * m_scale),
                       QPointF(m_origin.x() + x * m_scale, m_origin.y() + (vis.bottom() + 1) * m_scale));
        for (int y = vis.top(); y <= vis.bottom() + 1; ++y)
            p.drawLine(QPointF(m_origin.x() + vis.left() * m_scale, m_origin.y() + y * m_scale),
                       QPointF(m_origin.x() + (vis.right() + 1) * m_scale, m_origin.y() + y * m_scale));
        // Every 8 tiles, a stronger line helps counting.
        p.setPen(QPen(QColor(255, 255, 255, 45), 0));
        for (int x = (vis.left() + 7) / 8 * 8; x <= vis.right() + 1; x += 8)
            p.drawLine(QPointF(m_origin.x() + x * m_scale, m_origin.y() + vis.top() * m_scale),
                       QPointF(m_origin.x() + x * m_scale, m_origin.y() + (vis.bottom() + 1) * m_scale));
        for (int y = (vis.top() + 7) / 8 * 8; y <= vis.bottom() + 1; y += 8)
            p.drawLine(QPointF(m_origin.x() + vis.left() * m_scale, m_origin.y() + y * m_scale),
                       QPointF(m_origin.x() + (vis.right() + 1) * m_scale, m_origin.y() + y * m_scale));
    }

    if (showTriggers || m_mode == EditMode::Triggers) drawTriggers(p, vis);
    if (showThings || m_mode == EditMode::Things) drawThings(p);

    // Rect tool preview
    if (m_drag == Drag::Rect && m.inBounds(m_rectStart.x(), m_rectStart.y())) {
        QPoint a = m_rectStart, b = m_hover;
        QRectF r = cellRect(std::min(a.x(), b.x()), std::min(a.y(), b.y()))
                       .united(cellRect(std::max(a.x(), b.x()), std::max(a.y(), b.y())));
        p.setPen(QPen(m_eraseDrag ? QColor(255, 80, 80) : QColor(255, 255, 0), 2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);
    }
    // Rubber band
    if (m_drag == Drag::Rubber) {
        p.setPen(QPen(QColor(120, 200, 255), 1, Qt::DashLine));
        p.setBrush(QColor(120, 200, 255, 40));
        p.drawRect(QRectF(m_pressPos, m_lastMouse).normalized());
    }
    // Hover
    if (m.inBounds(m_hover.x(), m_hover.y()) && m_drag != Drag::Pan) {
        p.setPen(QPen(QColor(255, 255, 255, 180), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(cellRect(m_hover.x(), m_hover.y()).adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

void MapView::drawCells(QPainter &p, const QRect &vis)
{
    const Map &m = m_doc->map();
    const int plane = m_doc->currentPlane();
    const bool tex = showTextures && m_scale >= 10 && m_data->hasImages();
    QFont f = font();
    f.setPixelSize(std::max(7, int(m_scale * 0.38)));
    p.setFont(f);

    for (int y = vis.top(); y <= vis.bottom(); ++y)
        for (int x = vis.left(); x <= vis.right(); ++x) {
            const Cell &c = m.cell(plane, x, y);
            QRectF r = cellRect(x, y);
            const TileDef *td = (c.tile >= 0 && c.tile < (int)m.tiles.size()) ? &m.tiles[c.tile] : nullptr;
            const bool door = td && td->isDoor();

            // Floor
            if (!td || door) {
                QColor fc;
                switch (m_mode) {
                case EditMode::Zones: fc = door ? QColor(40, 40, 40) : zoneColor(c.zone); break;
                case EditMode::Sectors: fc = floorColor(c.sector); break;
                default: fc = floorColor(c.sector).darker(260); break;
                }
                p.fillRect(r, fc);
                if (m_mode == EditMode::Zones && c.zone < 0 && !door) {
                    p.fillRect(r, QBrush(QColor(255, 60, 60, 120), Qt::BDiagPattern));
                }
            }
            // Wall
            if (td) {
                QString north = QString::fromStdString(td->textureNorth);
                QString east = QString::fromStdString(td->textureEast);
                if (door) {
                    // Door slab across the passage.
                    QString face = QString::fromStdString(td->offsetVertical ? td->textureEast : td->textureNorth);
                    QRectF slab = td->offsetVertical ? QRectF(r.center().x() - r.width() * 0.17, r.top(), r.width() * 0.34, r.height())
                                                     : QRectF(r.left(), r.center().y() - r.height() * 0.17, r.width(), r.height() * 0.34);
                    QPixmap px = tex ? texturePixmap(face) : QPixmap();
                    if (!px.isNull()) p.drawPixmap(slab, px, px.rect());
                    else p.fillRect(slab, m_data->textureColor(face));
                    p.setPen(QPen(QColor(0, 0, 0, 160), 0));
                    p.drawRect(slab);
                } else {
                    QPixmap px = tex ? texturePixmap(north) : QPixmap();
                    if (!px.isNull()) p.drawPixmap(r, px, px.rect());
                    else p.fillRect(r, m_data->textureColor(north.isEmpty() ? east : north));
                }
                if (m_mode == EditMode::Sectors || m_mode == EditMode::Zones) p.fillRect(r, QColor(0, 0, 0, 150));
            }
            // Sector / zone numbers
            if (m_scale >= 20) {
                QString label;
                if (m_mode == EditMode::Zones && c.zone >= 0 && !td) label = QString::number(c.zone);
                else if (m_mode == EditMode::Sectors && c.sector >= 0) label = QString::number(c.sector);
                if (!label.isEmpty()) {
                    p.setPen(QColor(0, 0, 0, 200));
                    p.drawText(r.translated(1, 1), Qt::AlignCenter, label);
                    p.setPen(QColor(255, 255, 255, 220));
                    p.drawText(r, Qt::AlignCenter, label);
                }
            }
            // Tags
            if (c.tag && (m_mode == EditMode::Tags || m_mode == EditMode::Triggers || m_scale >= 24)) {
                p.setPen(QPen(QColor(255, 220, 0), m_mode == EditMode::Tags ? 2 : 1));
                p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(1.5, 1.5, -1.5, -1.5));
                if (m_scale >= 14) {
                    p.setPen(QColor(255, 230, 80));
                    p.drawText(r.adjusted(2, 1, -2, -1), Qt::AlignLeft | Qt::AlignTop, QString::number(c.tag));
                }
            }
        }
}

namespace {
QString triggerLetter(const std::string &action)
{
    std::string a = lower(action);
    if (a == "door_open") return "D";
    if (a == "door_elevator") return "ED";
    if (a.rfind("pushwall", 0) == 0) return "P";
    if (a == "exit_normal") return "X";
    if (a == "exit_secret") return "S";
    if (a == "exit_victory" || a == "exit_victoryspin") return "V";
    if (a.rfind("teleport", 0) == 0) return "T";
    if (a == "elevator_switchfloor") return "E";
    return "?";
}
QColor triggerColor(const std::string &action)
{
    std::string a = lower(action);
    if (a == "door_open" || a == "door_elevator") return QColor(80, 200, 255);
    if (a.rfind("pushwall", 0) == 0) return QColor(255, 120, 220);
    if (a.rfind("exit", 0) == 0) return QColor(100, 255, 100);
    return QColor(255, 200, 80);
}
} // namespace

void MapView::drawTriggers(QPainter &p, const QRect &vis)
{
    const Map &m = m_doc->map();
    const int plane = m_doc->currentPlane();
    const bool active = m_mode == EditMode::Triggers;
    QFont f = font();
    f.setBold(true);
    f.setPixelSize(std::max(7, int(m_scale * 0.42)));
    p.setFont(f);
    QHash<QPair<int, int>, int> stack;
    for (int i = 0; i < (int)m.triggers.size(); ++i) {
        const Trigger &t = m.triggers[i];
        if (t.z != plane || !m.inBounds(t.x, t.y)) continue;
        if (vis.isValid() && !vis.adjusted(-1, -1, 1, 1).contains(t.x, t.y) && !m_doc->selectedTriggers.contains(i))
            continue;
        const bool sel = m_doc->selectedTriggers.contains(i);
        int n = stack[{t.x, t.y}]++;
        QRectF r = cellRect(t.x, t.y);
        QColor col = triggerColor(t.action);
        if (!active) col.setAlpha(170);

        // Active sides
        double w = std::max(1.5, m_scale * 0.1);
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        if (t.activateNorth) p.drawRect(QRectF(r.left(), r.top(), r.width(), w));
        if (t.activateSouth) p.drawRect(QRectF(r.left(), r.bottom() - w, r.width(), w));
        if (t.activateWest) p.drawRect(QRectF(r.left(), r.top(), w, r.height()));
        if (t.activateEast) p.drawRect(QRectF(r.right() - w, r.top(), w, r.height()));

        // Badge
        double bs = std::max(8.0, m_scale * 0.55);
        QRectF badge(r.center().x() - bs / 2 + n * 3, r.center().y() - bs / 2 + n * 3, bs, bs);
        p.setPen(QPen(sel ? QColor(255, 255, 0) : QColor(0, 0, 0), sel ? 2 : 1));
        p.setBrush(QColor(20, 20, 20, active ? 220 : 160));
        p.drawRoundedRect(badge, 3, 3);
        if (m_scale >= 10) {
            p.setPen(t.secret ? QColor(255, 120, 220) : col);
            p.drawText(badge, Qt::AlignCenter, triggerLetter(t.action));
        }

        // Tag links
        if ((active || sel) && t.arg[0] != 0) {
            const SpecialInfo *si = findSpecial(t.action);
            if (si && QString(si->argNames[0]).contains("tag", Qt::CaseInsensitive)) {
                p.setPen(QPen(QColor(255, 220, 0, sel ? 230 : 110), sel ? 2 : 1, Qt::DashLine));
                for (int y = 0; y < m.height; ++y)
                    for (int x = 0; x < m.width; ++x)
                        if (m.cell(plane, x, y).tag == t.arg[0]) p.drawLine(r.center(), cellRect(x, y).center());
            }
        }
    }
}

void MapView::drawThings(QPainter &p)
{
    const Map &m = m_doc->map();
    const bool active = m_mode == EditMode::Things;
    QFont f = font();
    f.setPixelSize(std::max(7, int(m_scale * 0.35)));
    p.setFont(f);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < (int)m.things.size(); ++i) {
        const Thing &t = m.things[i];
        if (skillFilter > 0 && !t.skill[skillFilter - 1]) continue;
        QPointF c = toScreen(QPointF(t.x, t.y));
        if (c.x() < -m_scale || c.y() < -m_scale || c.x() > width() + m_scale || c.y() > height() + m_scale) continue;
        const bool sel = m_doc->selectedThings.contains(i);
        const QString type = QString::fromStdString(t.type);
        const ActorDef *def = m_data->actor(type);
        QColor col = m_data->actorColor(type);
        double size = m_scale * 0.8;
        QRectF box(c.x() - size / 2, c.y() - size / 2, size, size);

        QImage img = (showSprites && m_scale >= 12) ? m_data->actorImage(type) : QImage();
        if (!img.isNull()) {
            p.setOpacity(active ? 1.0 : 0.75);
            p.drawImage(box, img);
            p.setOpacity(1.0);
            p.setPen(QPen(sel ? QColor(255, 255, 0) : col, sel ? 2 : 1));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(box.adjusted(-1, -1, 1, 1));
        } else {
            QColor fill = col;
            fill.setAlpha(active ? 230 : 160);
            p.setPen(QPen(sel ? QColor(255, 255, 0) : QColor(0, 0, 0), sel ? 2 : 1));
            p.setBrush(fill);
            double s2 = size * 0.7;
            p.drawEllipse(QRectF(c.x() - s2 / 2, c.y() - s2 / 2, s2, s2));
        }
        // Facing arrow (0 = east, 90 = north; screen y grows down)
        if (!def || def->hasAngles) {
            double a = t.angle * M_PI / 180.0;
            QPointF dir(std::cos(a), -std::sin(a));
            QPointF tip = c + dir * (size * 0.62);
            QPointF base = c + dir * (size * 0.2);
            QPointF perp(-dir.y(), dir.x());
            QPainterPath arrow;
            arrow.moveTo(tip);
            arrow.lineTo(base + perp * size * 0.18);
            arrow.lineTo(base - perp * size * 0.18);
            arrow.closeSubpath();
            p.setPen(QPen(Qt::black, 1));
            p.setBrush(sel ? QColor(255, 255, 0) : QColor(255, 255, 255));
            p.drawPath(arrow);
        }
        // Flags
        if (m_scale >= 22 && (t.ambush || t.patrol)) {
            p.setPen(QColor(255, 255, 255));
            p.drawText(QRectF(c.x() - size / 2, c.y() + size * 0.1, size, size * 0.45), Qt::AlignCenter,
                       QString(t.ambush ? "A" : "") + (t.patrol ? "P" : ""));
        }
        if (!def && m_scale >= 10) {
            p.setPen(QColor(255, 0, 255));
            p.drawText(box, Qt::AlignCenter, "?");
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

// ---------------------------------------------------------------------------
// Editing
// ---------------------------------------------------------------------------
void MapView::applyPaint(QPoint cell, bool erase)
{
    const Map &m = m_doc->map();
    if (!m.inBounds(cell.x(), cell.y())) return;
    switch (m_mode) {
    case EditMode::Tiles: m_doc->paintTile(cell.x(), cell.y(), erase ? -1 : currentTile, currentSector); break;
    case EditMode::Sectors: m_doc->paintSector(cell.x(), cell.y(), erase ? -1 : currentSector); break;
    case EditMode::Zones: m_doc->paintZone(cell.x(), cell.y(), erase ? -1 : currentZone); break;
    case EditMode::Tags: m_doc->paintTag(cell.x(), cell.y(), erase ? 0 : currentTag); break;
    default: break;
    }
}

void MapView::paintLine(QPoint a, QPoint b, bool erase)
{
    // Bresenham so fast strokes don't leave gaps.
    int dx = std::abs(b.x() - a.x()), dy = -std::abs(b.y() - a.y());
    int sx = a.x() < b.x() ? 1 : -1, sy = a.y() < b.y() ? 1 : -1, err = dx + dy;
    int x = a.x(), y = a.y();
    while (true) {
        applyPaint(QPoint(x, y), erase);
        if (x == b.x() && y == b.y()) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
    }
}

void MapView::pickAt(QPoint cell)
{
    const Map &m = m_doc->map();
    if (!m.inBounds(cell.x(), cell.y())) return;
    const Cell &c = m.cell(m_doc->currentPlane(), cell.x(), cell.y());
    switch (m_mode) {
    case EditMode::Tiles: if (c.tile >= 0) emit picked(m_mode, c.tile); break;
    case EditMode::Sectors: if (c.sector >= 0) emit picked(m_mode, c.sector); break;
    case EditMode::Zones: if (c.zone >= 0) emit picked(m_mode, c.zone); break;
    case EditMode::Tags: if (c.tag) emit picked(m_mode, c.tag); break;
    default: break;
    }
}

QPointF MapView::snapThing(QPointF w, bool free) const
{
    if (free) return QPointF(std::round(w.x() * 8) / 8, std::round(w.y() * 8) / 8);
    return QPointF(std::floor(w.x()) + 0.5, std::floor(w.y()) + 0.5);
}

void MapView::placeThing(QPointF world)
{
    const Map &m = m_doc->map();
    QPointF s = snapThing(world, QGuiApplication::keyboardModifiers() & Qt::ShiftModifier);
    if (s.x() < 0 || s.y() < 0 || s.x() >= m.width || s.y() >= m.height) return;
    Thing t;
    t.x = s.x();
    t.y = s.y();
    t.type = thingTemplate.type.toStdString();
    t.angle = thingTemplate.angle;
    t.ambush = thingTemplate.ambush;
    t.patrol = thingTemplate.patrol;
    t.skill = thingTemplate.skill;
    m_doc->edit(tr("Add %1").arg(thingTemplate.type), [&](Map &mm) { mm.things.push_back(t); });
    m_doc->selectThings({int(m_doc->map().things.size()) - 1});
}

void MapView::placeTrigger(QPoint cell)
{
    const Map &m = m_doc->map();
    if (!m.inBounds(cell.x(), cell.y())) return;
    const int z = m_doc->currentPlane();
    const bool wall = m.isSolid(z, cell.x(), cell.y());
    Trigger t;
    switch (triggerPreset) {
    case TriggerPreset::Pushwall:
        if (!wall) {
            emit message(tr("A pushwall trigger goes on a wall tile."));
            return;
        }
        t = makePushwallTrigger(cell.x(), cell.y(), z);
        break;
    case TriggerPreset::Exit:
    case TriggerPreset::SecretExit:
        t = makeExitTrigger(triggerPreset == TriggerPreset::SecretExit, cell.x(), cell.y(), z);
        if (wall) faceTriggerToOpenSides(m, t);
        else {
            t.playerUse = false;
            t.playerCross = true;
        }
        break;
    case TriggerPreset::Victory:
    case TriggerPreset::VictorySpin:
        t.x = cell.x();
        t.y = cell.y();
        t.z = z;
        t.action = triggerPreset == TriggerPreset::Victory ? "Exit_Victory" : "Exit_VictorySpin";
        if (wall) { t.playerUse = true; faceTriggerToOpenSides(m, t); }
        else t.playerCross = true;
        break;
    case TriggerPreset::Custom:
        t.x = cell.x();
        t.y = cell.y();
        t.z = z;
        t.action = "Door_Open";
        t.playerUse = true;
        break;
    }
    m_doc->edit(tr("Add trigger"), [&](Map &mm) { mm.triggers.push_back(t); });
    m_doc->selectTriggers({int(m_doc->map().triggers.size()) - 1});
}

int MapView::thingAt(QPointF screen) const
{
    const Map &m = m_doc->map();
    QPointF w = toWorld(screen);
    int best = -1;
    double bestD = 0.45;
    for (int i = (int)m.things.size() - 1; i >= 0; --i) {
        const Thing &t = m.things[i];
        if (skillFilter > 0 && !t.skill[skillFilter - 1]) continue;
        double d = std::hypot(t.x - w.x(), t.y - w.y());
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void MapView::rotateSelection(int degrees)
{
    if (m_doc->selectedThings.isEmpty()) return;
    m_doc->edit(tr("Rotate"), [&](Map &m) {
        for (int i : m_doc->selectedThings) m.things[i].angle = ((m.things[i].angle + degrees) % 360 + 360) % 360;
    });
}

void MapView::updateStatus(QPoint cell)
{
    const Map &m = m_doc->map();
    if (!m.inBounds(cell.x(), cell.y())) {
        emit statusText(QString());
        return;
    }
    const Cell &c = m.cell(m_doc->currentPlane(), cell.x(), cell.y());
    QString s = QStringLiteral("(%1, %2)").arg(cell.x()).arg(cell.y());
    if (c.tile >= 0 && c.tile < (int)m.tiles.size()) {
        const TileDef &td = m.tiles[c.tile];
        s += tr("  tile %1 %2").arg(c.tile).arg(QString::fromStdString(td.editorName.empty() ? td.textureNorth : td.editorName));
    } else
        s += tr("  floor");
    s += tr("  sector %1  zone %2").arg(c.sector).arg(c.zone);
    if (c.tag) s += tr("  tag %1").arg(c.tag);
    QStringList trig;
    for (int i : m.triggersAt(cell.x(), cell.y(), m_doc->currentPlane()))
        trig << QString::fromStdString(m.triggers[i].action);
    if (!trig.isEmpty()) s += tr("  triggers: %1").arg(trig.join(", "));
    QStringList th;
    for (int i : m.thingsInTile(cell.x(), cell.y())) th << QString::fromStdString(m.things[i].type);
    if (!th.isEmpty()) s += tr("  things: %1").arg(th.join(", "));
    emit statusText(s);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
void MapView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    const QPointF pos = e->position();
    m_pressPos = m_lastMouse = pos;
    const QPoint cell = cellAt(pos);
    const Map &m = m_doc->map();
    m_dragMoved = false;

    if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && m_spaceHeld)) {
        m_drag = Drag::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    const bool paintMode = m_mode == EditMode::Tiles || m_mode == EditMode::Sectors || m_mode == EditMode::Zones ||
                           m_mode == EditMode::Tags;
    if (paintMode && (e->button() == Qt::LeftButton || e->button() == Qt::RightButton)) {
        if (e->modifiers() & Qt::AltModifier) {
            pickAt(cell);
            return;
        }
        m_eraseDrag = e->button() == Qt::RightButton;
        if (!m.inBounds(cell.x(), cell.y())) return;
        static const char *names[] = {"Paint walls", "Paint sectors", "Paint zones", "Paint tags"};
        QString what = tr(names[int(m_mode)]);
        if (m_tool == PaintTool::Fill) {
            int layer = int(m_mode);
            int value = m_eraseDrag ? (layer == 3 ? 0 : -1)
                                    : (layer == 0 ? currentTile : layer == 1 ? currentSector : layer == 2 ? currentZone : currentTag);
            m_doc->beginEdit(tr("Fill"));
            m_doc->floodFill(cell.x(), cell.y(), layer, value, currentSector);
            m_doc->endEdit();
            return;
        }
        if (m_tool == PaintTool::Rect) {
            m_drag = Drag::Rect;
            m_rectStart = cell;
            m_hover = cell;
            update();
            return;
        }
        m_drag = Drag::Paint;
        m_doc->beginEdit(m_eraseDrag ? tr("Erase") : what);
        applyPaint(cell, m_eraseDrag);
        m_lastCell = cell;
        m_doc->touch();
        return;
    }

    if (m_mode == EditMode::Things && e->button() == Qt::LeftButton) {
        int hit = thingAt(pos);
        if (hit >= 0) {
            QSet<int> sel = m_doc->selectedThings;
            if (e->modifiers() & Qt::ControlModifier) {
                if (sel.contains(hit)) sel.remove(hit);
                else sel.insert(hit);
                m_doc->selectThings(sel);
                return;
            }
            if (!sel.contains(hit)) m_doc->selectThings({hit});
            m_drag = Drag::MoveThings;
            m_doc->beginEdit(tr("Move thing(s)"));
            m_dragWorldStart = toWorld(pos);
            m_dragOrigPositions.clear();
            for (int i : m_doc->selectedThings)
                m_dragOrigPositions.push_back(QPointF(m.things[i].x, m.things[i].y));
            return;
        }
        m_drag = Drag::PendingPlace;
        return;
    }

    if (m_mode == EditMode::Triggers && e->button() == Qt::LeftButton) {
        if (!m.inBounds(cell.x(), cell.y())) return;
        std::vector<int> at = m.triggersAt(cell.x(), cell.y(), m_doc->currentPlane());
        if (!at.empty()) {
            QSet<int> sel = (e->modifiers() & Qt::ControlModifier) ? m_doc->selectedTriggers : QSet<int>();
            bool already = true;
            for (int i : at) already = already && m_doc->selectedTriggers.contains(i);
            for (int i : at) sel.insert(i);
            if (!already || (e->modifiers() & Qt::ControlModifier)) m_doc->selectTriggers(sel);
            m_drag = Drag::MoveTriggers;
            m_doc->beginEdit(tr("Move trigger(s)"));
            m_rectStart = cell;
            m_dragOrigCells.clear();
            for (int i : m_doc->selectedTriggers) m_dragOrigCells.push_back(QPoint(m.triggers[i].x, m.triggers[i].y));
            return;
        }
        m_drag = Drag::PendingPlace;
        return;
    }
}

void MapView::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    const QPointF delta = pos - m_lastMouse;
    m_lastMouse = pos;
    const QPoint cell = cellAt(pos);
    if (cell != m_hover) {
        m_hover = cell;
        updateStatus(cell);
        update();
    }
    if ((pos - m_pressPos).manhattanLength() > 4) m_dragMoved = true;

    switch (m_drag) {
    case Drag::Pan:
        m_origin += delta;
        update();
        break;
    case Drag::Paint:
        if (cell != m_lastCell) {
            paintLine(m_lastCell, cell, m_eraseDrag);
            m_lastCell = cell;
            m_doc->touch();
        }
        break;
    case Drag::Rect: update(); break;
    case Drag::MoveThings: {
        if (!m_dragMoved) break;
        Map &m = m_doc->map();
        QPointF d = toWorld(pos) - m_dragWorldStart;
        bool free = e->modifiers() & Qt::ShiftModifier;
        if (!free) d = QPointF(std::round(d.x()), std::round(d.y()));
        else d = QPointF(std::round(d.x() * 8) / 8, std::round(d.y() * 8) / 8);
        int k = 0;
        for (int i : m_doc->selectedThings) {
            QPointF o = m_dragOrigPositions[k++];
            m.things[i].x = std::clamp(o.x() + d.x(), 0.0, m.width - 0.01);
            m.things[i].y = std::clamp(o.y() + d.y(), 0.0, m.height - 0.01);
        }
        m_doc->touch();
        break;
    }
    case Drag::MoveTriggers: {
        if (cell == m_rectStart || !m_dragMoved) break;
        Map &m = m_doc->map();
        QPoint d = cell - m_rectStart;
        int k = 0;
        for (int i : m_doc->selectedTriggers) {
            QPoint o = m_dragOrigCells[k++];
            m.triggers[i].x = std::clamp(o.x() + d.x(), 0, m.width - 1);
            m.triggers[i].y = std::clamp(o.y() + d.y(), 0, m.height - 1);
        }
        m_doc->touch();
        break;
    }
    case Drag::PendingPlace:
        if (m_dragMoved) m_drag = Drag::Rubber;
        break;
    case Drag::Rubber: update(); break;
    default: break;
    }
}

void MapView::mouseReleaseEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    const Map &m = m_doc->map();
    switch (m_drag) {
    case Drag::Pan: unsetCursor(); break;
    case Drag::Paint:
    case Drag::MoveThings:
    case Drag::MoveTriggers: m_doc->endEdit(); break;
    case Drag::Rect: {
        QPoint a = m_rectStart, b = cellAt(pos);
        m_doc->beginEdit(m_eraseDrag ? tr("Erase rectangle") : tr("Rectangle"));
        // Tiles mode: hollow rectangle (room outline) unless Ctrl is held.
        bool hollow = m_mode == EditMode::Tiles && !m_eraseDrag && !(e->modifiers() & Qt::ControlModifier);
        int x0 = std::max(0, std::min(a.x(), b.x())), x1 = std::min(m.width - 1, std::max(a.x(), b.x()));
        int y0 = std::max(0, std::min(a.y(), b.y())), y1 = std::min(m.height - 1, std::max(a.y(), b.y()));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                bool edge = x == x0 || x == x1 || y == y0 || y == y1;
                if (hollow && !edge) {
                    m_doc->paintTile(x, y, -1, currentSector);
                    continue;
                }
                applyPaint(QPoint(x, y), m_eraseDrag);
            }
        m_doc->endEdit();
        break;
    }
    case Drag::PendingPlace:
        if (m_mode == EditMode::Things) {
            if (!(e->modifiers() & Qt::ControlModifier)) placeThing(toWorld(pos));
        } else if (m_mode == EditMode::Triggers) {
            if (!m_doc->selectedTriggers.isEmpty() && (e->modifiers() & Qt::ControlModifier)) break;
            if (!m_doc->selectedTriggers.isEmpty() && !(e->modifiers() & Qt::ShiftModifier)) {
                // First click on empty space just deselects; Shift places.
                m_doc->clearSelection();
                emit message(tr("Click again to place a trigger (or Shift+click to place directly)."));
            } else
                placeTrigger(cellAt(pos));
        }
        break;
    case Drag::Rubber: {
        QRectF r(toWorld(m_pressPos), toWorld(pos));
        r = r.normalized();
        if (m_mode == EditMode::Things) {
            QSet<int> sel = (e->modifiers() & Qt::ControlModifier) ? m_doc->selectedThings : QSet<int>();
            for (int i = 0; i < (int)m.things.size(); ++i)
                if (r.contains(m.things[i].x, m.things[i].y) && (skillFilter == 0 || m.things[i].skill[skillFilter - 1]))
                    sel.insert(i);
            m_doc->selectThings(sel);
        } else {
            QSet<int> sel = (e->modifiers() & Qt::ControlModifier) ? m_doc->selectedTriggers : QSet<int>();
            for (int i = 0; i < (int)m.triggers.size(); ++i)
                if (m.triggers[i].z == m_doc->currentPlane() && r.intersects(QRectF(m.triggers[i].x, m.triggers[i].y, 1, 1)))
                    sel.insert(i);
            m_doc->selectTriggers(sel);
        }
        break;
    }
    default: break;
    }
    m_drag = Drag::None;
    update();
}

void MapView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (m_mode == EditMode::Things && thingAt(e->position()) < 0 && e->button() == Qt::LeftButton) return;
    QWidget::mouseDoubleClickEvent(e);
}

void MapView::wheelEvent(QWheelEvent *e)
{
    double steps = e->angleDelta().y() / 120.0;
    if (steps == 0) return;
    zoomBy(std::pow(1.2, steps), e->position());
    m_fitPending = false;
}

void MapView::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Space:
        if (!e->isAutoRepeat()) {
            m_spaceHeld = true;
            setCursor(Qt::OpenHandCursor);
        }
        return;
    case Qt::Key_Delete:
    case Qt::Key_Backspace: m_doc->deleteSelection(); return;
    case Qt::Key_Escape: m_doc->clearSelection(); return;
    case Qt::Key_Q: rotateSelection(45); return;
    case Qt::Key_E: rotateSelection(-45); return;
    case Qt::Key_Left: m_origin += QPointF(m_scale * 4, 0); update(); return;
    case Qt::Key_Right: m_origin -= QPointF(m_scale * 4, 0); update(); return;
    case Qt::Key_Up: m_origin += QPointF(0, m_scale * 4); update(); return;
    case Qt::Key_Down: m_origin -= QPointF(0, m_scale * 4); update(); return;
    case Qt::Key_Plus:
    case Qt::Key_Equal: zoomBy(1.25, QPointF(width() / 2.0, height() / 2.0)); return;
    case Qt::Key_Minus: zoomBy(0.8, QPointF(width() / 2.0, height() / 2.0)); return;
    default: QWidget::keyPressEvent(e);
    }
}

void MapView::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) {
        m_spaceHeld = false;
        unsetCursor();
        return;
    }
    QWidget::keyReleaseEvent(e);
}

void MapView::leaveEvent(QEvent *)
{
    m_hover = QPoint(-1, -1);
    emit statusText(QString());
    update();
}

void MapView::contextMenuEvent(QContextMenuEvent *e)
{
    if (m_mode != EditMode::Things && m_mode != EditMode::Triggers) return;
    const Map &m = m_doc->map();
    QMenu menu(this);
    if (m_mode == EditMode::Things) {
        int hit = thingAt(e->pos());
        if (hit >= 0 && !m_doc->selectedThings.contains(hit)) m_doc->selectThings({hit});
        if (m_doc->selectedThings.isEmpty()) return;
        menu.addAction(tr("Rotate left 45°"), this, [this] { rotateSelection(45); });
        menu.addAction(tr("Rotate right 45°"), this, [this] { rotateSelection(-45); });
        menu.addAction(tr("Duplicate"), this, [this] {
            QSet<int> newSel;
            m_doc->edit(tr("Duplicate"), [&](Map &mm) {
                for (int i : m_doc->selectedThings) {
                    Thing t = mm.things[i];
                    t.x = std::min(mm.width - 0.5, t.x + 1);
                    mm.things.push_back(t);
                    newSel.insert(int(mm.things.size()) - 1);
                }
            });
            m_doc->selectThings(newSel);
        });
        menu.addSeparator();
        menu.addAction(tr("Delete"), this, [this] { m_doc->deleteSelection(); });
    } else {
        QPoint cell = cellAt(e->pos());
        std::vector<int> at = m.triggersAt(cell.x(), cell.y(), m_doc->currentPlane());
        if (!at.empty()) {
            QSet<int> s(at.begin(), at.end());
            m_doc->selectTriggers(s);
        }
        if (m.inBounds(cell.x(), cell.y())) {
            menu.addAction(tr("Add trigger here (current preset)"), this, [this, cell] { placeTrigger(cell); });
        }
        if (!m_doc->selectedTriggers.isEmpty()) {
            menu.addAction(tr("Face toward open sides"), this, [this] {
                m_doc->edit(tr("Face trigger"), [&](Map &mm) {
                    for (int i : m_doc->selectedTriggers) faceTriggerToOpenSides(mm, mm.triggers[i]);
                });
            });
            menu.addSeparator();
            menu.addAction(tr("Delete"), this, [this] { m_doc->deleteSelection(); });
        }
    }
    if (!menu.isEmpty()) menu.exec(e->globalPos());
}
