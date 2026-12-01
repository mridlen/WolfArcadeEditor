// Panels.h - dock panels: palettes per edit mode, properties, problems.
#pragma once

#include "MapView.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;
class QTimer;
class Document;
class GameData;

// ---- Palettes -------------------------------------------------------------

class TilePalettePanel : public QWidget {
    Q_OBJECT
public:
    TilePalettePanel(Document *doc, GameData *data, MapView *view, QWidget *parent = nullptr);
    void refresh(bool force = false);
    void select(int index);

private:
    void editCurrent();
    void addFromTexture();
    Document *m_doc;
    GameData *m_data;
    MapView *m_view;
    QListWidget *m_list;
    std::vector<uwmf::TileDef> m_shown;
};

class SectorPalettePanel : public QWidget {
    Q_OBJECT
public:
    SectorPalettePanel(Document *doc, GameData *data, MapView *view, QWidget *parent = nullptr);
    void refresh(bool force = false);
    void select(int index);

private:
    void editCurrent();
    Document *m_doc;
    GameData *m_data;
    MapView *m_view;
    QListWidget *m_list;
    std::vector<uwmf::SectorDef> m_shown;
};

class ZonePanel : public QWidget {
    Q_OBJECT
public:
    ZonePanel(Document *doc, MapView *view, QWidget *parent = nullptr);
    void refresh();
    void select(int index);

private:
    Document *m_doc;
    MapView *m_view;
    QListWidget *m_list;
    int m_shownCount = -1;
};

class TagPanel : public QWidget {
    Q_OBJECT
public:
    TagPanel(Document *doc, MapView *view, QWidget *parent = nullptr);
    void refresh();
    void select(int tag);

private:
    Document *m_doc;
    MapView *m_view;
    QSpinBox *m_tag;
    QLabel *m_info;
};

class ThingPalettePanel : public QWidget {
    Q_OBJECT
public:
    ThingPalettePanel(GameData *data, MapView *view, QWidget *parent = nullptr);
    void rebuild();

private:
    void filter();
    GameData *m_data;
    MapView *m_view;
    QLineEdit *m_search;
    QCheckBox *m_showAll;
    QTreeWidget *m_tree;
    QComboBox *m_angle;
    QCheckBox *m_skill[4];
    QCheckBox *m_ambush, *m_patrol;
};

class TriggerPresetPanel : public QWidget {
    Q_OBJECT
public:
    TriggerPresetPanel(MapView *view, QWidget *parent = nullptr);
};

// ---- Properties -------------------------------------------------------------

class ThingProperties : public QWidget {
    Q_OBJECT
public:
    ThingProperties(Document *doc, GameData *data, QWidget *parent = nullptr);
    void load();

private:
    template <typename F> void apply(const QString &what, F f);
    Document *m_doc;
    GameData *m_data;
    bool m_loading = false;
    QLabel *m_title;
    QComboBox *m_type;
    QDoubleSpinBox *m_x, *m_y, *m_z;
    QComboBox *m_angle;
    QSpinBox *m_angleNum;
    QCheckBox *m_ambush, *m_patrol, *m_skill[4];
};

class TriggerProperties : public QWidget {
    Q_OBJECT
public:
    TriggerProperties(Document *doc, QWidget *parent = nullptr);
    void load();

private:
    template <typename F> void apply(const QString &what, F f);
    void updateArgLabels();
    int current() const;
    Document *m_doc;
    bool m_loading = false;
    QComboBox *m_which;
    QComboBox *m_action;
    QLabel *m_help;
    QLabel *m_argLabel[5];
    QSpinBox *m_arg[5];
    QSpinBox *m_x, *m_y, *m_z;
    QCheckBox *m_actN, *m_actS, *m_actE, *m_actW;
    QCheckBox *m_use, *m_cross, *m_monster, *m_repeat, *m_secret;
    QList<int> m_indices;
};

class PropertiesPanel : public QWidget {
    Q_OBJECT
public:
    PropertiesPanel(Document *doc, GameData *data, QWidget *parent = nullptr);
    void refresh();

private:
    Document *m_doc;
    class QStackedWidget *m_stack;
    ThingProperties *m_thing;
    TriggerProperties *m_trigger;
};

// ---- Problems -------------------------------------------------------------

class ProblemsPanel : public QWidget {
    Q_OBJECT
public:
    ProblemsPanel(Document *doc, GameData *data, QWidget *parent = nullptr);
    void scheduleRefresh();
    void refreshNow();
    int errorCount() const { return m_errors; }

signals:
    void jumpTo(int x, int y);
    void countsChanged(int errors, int warnings);

private:
    Document *m_doc;
    GameData *m_data;
    QTreeWidget *m_tree;
    QTimer *m_timer;
    int m_errors = 0;
};
