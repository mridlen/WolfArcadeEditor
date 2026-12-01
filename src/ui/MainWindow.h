// MainWindow.h
#pragma once

#include "Dialogs.h"
#include "MapView.h"

#include <QMainWindow>

class Document;
class GameData;
class QActionGroup;
class QLabel;
class QStackedWidget;
class TilePalettePanel;
class SectorPalettePanel;
class ZonePanel;
class TagPanel;
class ThingPalettePanel;
class PropertiesPanel;
class ProblemsPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(GameData *data, QWidget *parent = nullptr);
    bool openFile(const QString &path, const QString &lump = QString());
    void setModeIndex(int i) { if (i >= 0 && i < 6) setMode(EditMode(i)); }

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void buildActions();
    void buildDocks();
    void setMode(EditMode m);
    void updateTitle();
    bool maybeSave();
    bool save();
    bool saveAs();
    bool writeTo(const QString &path, const QString &lump);
    void newMap();
    void open();
    void exportText();
    void mapProperties();
    void testMap();
    void settings();
    void reloadGameData();
    void showControls();
    void addRecent(const QString &path);
    void rebuildRecentMenu();

    GameData *m_data;
    Document *m_doc;
    MapView *m_view;
    EditorSettings m_settings;

    QStackedWidget *m_paletteStack;
    TilePalettePanel *m_tiles;
    SectorPalettePanel *m_sectors;
    ZonePanel *m_zones;
    TagPanel *m_tags;
    ThingPalettePanel *m_things;
    PropertiesPanel *m_props;
    ProblemsPanel *m_problems;
    class QDockWidget *m_paletteDock;

    QActionGroup *m_modeGroup, *m_toolGroup;
    QList<QAction *> m_modeActions;
    QList<QAction *> m_toolActions;
    class QMenu *m_recentMenu;
    QLabel *m_hoverLabel = nullptr, *m_problemLabel = nullptr, *m_dataLabel = nullptr;
};
