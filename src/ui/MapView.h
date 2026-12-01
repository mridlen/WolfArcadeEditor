// MapView.h - the 2D grid editor.
#pragma once

#include "Map.h"

#include <QHash>
#include <QPixmap>
#include <QPoint>
#include <QPointF>
#include <QWidget>

#include <array>
#include <optional>

class Document;
class GameData;

enum class EditMode { Tiles, Sectors, Zones, Tags, Things, Triggers };
enum class PaintTool { Pencil, Rect, Fill };
enum class TriggerPreset { Pushwall, Exit, SecretExit, Victory, VictorySpin, Custom };

struct ThingTemplate {
    QString type = "$Player1Start";
    int angle = 90;
    bool ambush = false;
    bool patrol = false;
    std::array<bool, 4> skill{true, true, true, true};
};

class MapView : public QWidget {
    Q_OBJECT
public:
    MapView(Document *doc, GameData *data, QWidget *parent = nullptr);

    EditMode mode() const { return m_mode; }
    void setMode(EditMode m);
    PaintTool tool() const { return m_tool; }
    void setTool(PaintTool t) { m_tool = t; update(); }

    // Current brush values
    int currentTile = 0;
    int currentSector = 0;
    int currentZone = 0;
    int currentTag = 1;
    ThingTemplate thingTemplate;
    TriggerPreset triggerPreset = TriggerPreset::Pushwall;

    // View options
    bool showGrid = true;
    bool showThings = true;
    bool showTriggers = true;
    bool showTextures = true;
    bool showSprites = true;
    int skillFilter = 0; // 0 = all, 1..4 = only things on that skill

    void zoomBy(double factor, QPointF anchor);
    void zoomToFit();
    void centerOn(int x, int y);
    void invalidateTextures() { m_pixCache.clear(); update(); }
    // Screen position of a tile's center (used by tests).
    QPoint cellCenter(int x, int y) const { return toScreen(QPointF(x + 0.5, y + 0.5)).toPoint(); }

signals:
    void statusText(const QString &s);
    void picked(EditMode mode, int value); // eyedropper
    void message(const QString &s);        // transient hint for the status bar

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void showEvent(QShowEvent *) override;

private:
    QPointF toWorld(QPointF screen) const; // tile units
    QPointF toScreen(QPointF world) const;
    QPoint cellAt(QPointF screen) const;
    QRectF cellRect(int x, int y) const;
    int thingAt(QPointF screen) const;
    QPixmap texturePixmap(const QString &name);
    QColor zoneColor(int zone) const;
    QColor floorColor(int sector) const;

    void drawCells(QPainter &p, const QRect &vis);
    void drawTriggers(QPainter &p, const QRect &vis);
    void drawThings(QPainter &p);
    QRect visibleCells() const;

    void applyPaint(QPoint cell, bool erase);
    void paintLine(QPoint a, QPoint b, bool erase);
    void pickAt(QPoint cell);
    void placeThing(QPointF world);
    void placeTrigger(QPoint cell);
    void updateStatus(QPoint cell);
    QPointF snapThing(QPointF world, bool free) const;
    void rotateSelection(int degrees);

    Document *m_doc;
    GameData *m_data;
    EditMode m_mode = EditMode::Tiles;
    PaintTool m_tool = PaintTool::Pencil;

    double m_scale = 16.0; // pixels per tile
    QPointF m_origin{20, 20}; // screen position of tile (0,0)
    bool m_fitPending = true;

    // Interaction state
    enum class Drag { None, Pan, Paint, Rect, MoveThings, MoveTriggers, Rubber, PendingPlace };
    Drag m_drag = Drag::None;
    bool m_eraseDrag = false;
    bool m_spaceHeld = false;
    QPointF m_pressPos, m_lastMouse;
    QPoint m_lastCell{-1, -1}, m_rectStart{-1, -1}, m_hover{-1, -1};
    QPointF m_dragWorldStart;
    std::vector<QPointF> m_dragOrigPositions;
    std::vector<QPoint> m_dragOrigCells;
    bool m_dragMoved = false;

    QHash<QString, QPixmap> m_pixCache;
};
