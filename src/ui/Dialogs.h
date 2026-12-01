// Dialogs.h
#pragma once

#include "Map.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QListWidget;
class QSpinBox;
class GameData;

// Pick a wall texture from the loaded VSWAP.
class TextureBrowser : public QDialog {
    Q_OBJECT
public:
    TextureBrowser(GameData *data, const QString &current, QWidget *parent = nullptr);
    QString selected() const;
    static QString pick(GameData *data, const QString &current, QWidget *parent);

private:
    QListWidget *m_list;
    QLineEdit *m_filter;
};

// A texture field: line edit + browse button + preview.
class TextureField : public QWidget {
    Q_OBJECT
public:
    TextureField(GameData *data, bool flat, QWidget *parent = nullptr);
    QString text() const;
    void setText(const QString &s);
signals:
    void changed();

private:
    void updatePreview();
    GameData *m_data;
    bool m_flat;
    QLineEdit *m_edit;
    class QLabel *m_preview;
};

class TileDefDialog : public QDialog {
    Q_OBJECT
public:
    TileDefDialog(GameData *data, const uwmf::TileDef &t, QWidget *parent = nullptr);
    uwmf::TileDef result() const;

private:
    uwmf::TileDef m_orig;
    QLineEdit *m_name;
    TextureField *m_n, *m_s, *m_e, *m_w, *m_overhead;
    QCheckBox *m_bn, *m_bs, *m_be, *m_bw, *m_offV, *m_offH, *m_dontOverlay;
    QSpinBox *m_mapped;
    QLineEdit *m_sndseq;
};

class SectorDefDialog : public QDialog {
    Q_OBJECT
public:
    SectorDefDialog(GameData *data, const uwmf::SectorDef &s, QWidget *parent = nullptr);
    uwmf::SectorDef result() const;

private:
    QLineEdit *m_name;
    TextureField *m_floor, *m_ceiling;
};

struct NewMapOptions {
    QString name = "New Map";
    QString lump = "MAP01";
    int width = 64, height = 64;
    bool classicPalette = true;
};

class NewMapDialog : public QDialog {
    Q_OBJECT
public:
    explicit NewMapDialog(QWidget *parent = nullptr);
    NewMapOptions options() const;

private:
    QLineEdit *m_name, *m_lump;
    QSpinBox *m_w, *m_h;
    QCheckBox *m_classic;
};

class MapPropertiesDialog : public QDialog {
    Q_OBJECT
public:
    MapPropertiesDialog(GameData *data, const uwmf::Map &m, const QString &lump, QWidget *parent = nullptr);
    // Applies header changes; returns false if nothing changed.
    bool apply(uwmf::Map &m, QString &lump) const;

private:
    QLineEdit *m_name, *m_lump;
    QSpinBox *m_w, *m_h, *m_tileSize, *m_depth;
    QComboBox *m_anchor;
    QCheckBox *m_useLight, *m_useVis, *m_useSky;
    QSpinBox *m_light, *m_skyOfs;
    QDoubleSpinBox *m_vis;
    TextureField *m_sky;
    const uwmf::Map &m_map;
    QString m_origLump;
};

struct EditorSettings {
    QString vswapPath;
    QString definitionsDir;
    QString gameExecutable;
    QString gameArgs; // extra arguments, e.g. "--data wl6"
    static EditorSettings load();
    void save() const;
};

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const EditorSettings &s, QWidget *parent = nullptr);
    EditorSettings result() const;

private:
    QLineEdit *m_vswap, *m_defs, *m_exe, *m_args;
};

// Best guesses for a fresh install.
QString findDefaultVswap();
QString findDefaultDefinitionsDir();
QString findDefaultGameExecutable();
