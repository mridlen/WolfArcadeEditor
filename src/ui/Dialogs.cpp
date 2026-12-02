#include "Dialogs.h"

#include "res/GameData.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QCoreApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace {
QString qs(const std::string &s) { return QString::fromStdString(s); }
std::string ss(const QString &s) { return s.trimmed().toStdString(); }

QDialogButtonBox *okCancel(QDialog *d)
{
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, d);
    QObject::connect(b, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    return b;
}
} // namespace

// ---------------------------------------------------------------------------
TextureBrowser::TextureBrowser(GameData *data, const QString &current, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Choose Wall Texture"));
    resize(720, 560);
    auto *lay = new QVBoxLayout(this);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Filter by name or description..."));
    m_filter->setClearButtonEnabled(true);
    lay->addWidget(m_filter);
    m_list = new QListWidget(this);
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(QSize(64, 64));
    m_list->setGridSize(QSize(96, 100));
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setUniformItemSizes(true);
    lay->addWidget(m_list);
    for (const TextureInfo &t : data->wallTextures()) {
        QImage img = data->wallImage(t.name);
        auto *it = new QListWidgetItem(img.isNull() ? QIcon() : QIcon(QPixmap::fromImage(img)), t.name, m_list);
        it->setToolTip(t.comment.isEmpty() ? t.name : t.name + "\n" + t.comment);
        it->setData(Qt::UserRole, t.comment);
        if (t.name.compare(current, Qt::CaseInsensitive) == 0) m_list->setCurrentItem(it);
    }
    if (m_list->count() == 0)
        lay->addWidget(new QLabel(tr("No textures loaded. Set the VSWAP file in Edit > Settings."), this));
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &f) {
        for (int i = 0; i < m_list->count(); ++i) {
            QListWidgetItem *it = m_list->item(i);
            it->setHidden(!f.isEmpty() && !it->text().contains(f, Qt::CaseInsensitive) &&
                          !it->data(Qt::UserRole).toString().contains(f, Qt::CaseInsensitive));
        }
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    lay->addWidget(okCancel(this));
    if (m_list->currentItem()) m_list->scrollToItem(m_list->currentItem());
}

QString TextureBrowser::selected() const { return m_list->currentItem() ? m_list->currentItem()->text() : QString(); }

QString TextureBrowser::pick(GameData *data, const QString &current, QWidget *parent)
{
    TextureBrowser b(data, current, parent);
    if (b.exec() != QDialog::Accepted) return {};
    return b.selected();
}

// ---------------------------------------------------------------------------
TextureField::TextureField(GameData *data, bool flat, QWidget *parent) : QWidget(parent), m_data(data), m_flat(flat)
{
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_preview = new QLabel(this);
    m_preview->setFixedSize(32, 32);
    m_preview->setFrameShape(QFrame::Box);
    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText(flat ? tr("#RRGGBB or flat name") : tr("texture name or #RRGGBB"));
    auto *browse = new QPushButton(flat ? tr("Color...") : tr("Browse..."), this);
    lay->addWidget(m_preview);
    lay->addWidget(m_edit, 1);
    lay->addWidget(browse);
    if (!flat) {
        auto *color = new QPushButton(tr("Color..."), this);
        lay->addWidget(color);
        connect(color, &QPushButton::clicked, this, [this] {
            QColor c = QColorDialog::getColor(QColor(m_edit->text().startsWith('#') ? m_edit->text() : "#808080"), this);
            if (c.isValid()) setText(c.name().toUpper());
        });
    }
    connect(browse, &QPushButton::clicked, this, [this] {
        if (m_flat) {
            QColor c = QColorDialog::getColor(QColor(m_edit->text().startsWith('#') ? m_edit->text() : "#707070"), this);
            if (c.isValid()) setText(c.name().toUpper());
        } else {
            QString t = TextureBrowser::pick(m_data, m_edit->text(), this);
            if (!t.isEmpty()) setText(t);
        }
    });
    connect(m_edit, &QLineEdit::textChanged, this, [this] {
        updatePreview();
        emit changed();
    });
}

QString TextureField::text() const { return m_edit->text().trimmed(); }
void TextureField::setText(const QString &s)
{
    m_edit->setText(s);
    updatePreview();
}
void TextureField::updatePreview()
{
    QImage img = m_data->textureImage(text());
    if (img.isNull()) {
        QPixmap px(32, 32);
        px.fill(text().isEmpty() ? Qt::transparent : m_data->textureColor(text()));
        m_preview->setPixmap(px);
        m_preview->setToolTip(text().isEmpty() ? QString() : tr("Not in the loaded game data"));
    } else {
        m_preview->setPixmap(QPixmap::fromImage(img).scaled(32, 32));
        m_preview->setToolTip(m_data->textureComment(text()));
    }
}

// ---------------------------------------------------------------------------
TileDefDialog::TileDefDialog(GameData *data, const uwmf::TileDef &t, QWidget *parent) : QDialog(parent), m_orig(t)
{
    setWindowTitle(tr("Wall Tile"));
    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_name = new QLineEdit(qs(t.editorName), this);
    m_name->setPlaceholderText(tr("label shown in the palette (saved as editorname)"));
    form->addRow(tr("Name:"), m_name);
    m_n = new TextureField(data, false, this);
    m_s = new TextureField(data, false, this);
    m_e = new TextureField(data, false, this);
    m_w = new TextureField(data, false, this);
    m_overhead = new TextureField(data, false, this);
    m_n->setText(qs(t.textureNorth));
    m_s->setText(qs(t.textureSouth));
    m_e->setText(qs(t.textureEast));
    m_w->setText(qs(t.textureWest));
    m_overhead->setText(qs(t.textureOverhead));
    form->addRow(tr("North face:"), m_n);
    form->addRow(tr("South face:"), m_s);
    form->addRow(tr("East face:"), m_e);
    form->addRow(tr("West face:"), m_w);
    auto *pairBtn = new QPushButton(tr("Set all faces from North (light N/S, dark E/W)"), this);
    form->addRow(QString(), pairBtn);
    connect(pairBtn, &QPushButton::clicked, this, [this] {
        QString n = m_n->text();
        m_s->setText(n);
        QString dark = n;
        if (dark.endsWith('1')) dark[dark.size() - 1] = '2';
        m_e->setText(dark);
        m_w->setText(dark);
    });
    form->addRow(tr("Automap texture:"), m_overhead);
    lay->addLayout(form);

    auto *flags = new QGroupBox(tr("Behaviour"), this);
    auto *fl = new QFormLayout(flags);
    auto *blk = new QHBoxLayout;
    m_bn = new QCheckBox(tr("North"), this);
    m_bs = new QCheckBox(tr("South"), this);
    m_be = new QCheckBox(tr("East"), this);
    m_bw = new QCheckBox(tr("West"), this);
    m_bn->setChecked(t.blockingNorth);
    m_bs->setChecked(t.blockingSouth);
    m_be->setChecked(t.blockingEast);
    m_bw->setChecked(t.blockingWest);
    for (auto *c : {m_bn, m_bs, m_be, m_bw}) blk->addWidget(c);
    fl->addRow(tr("Solid sides:"), blk);
    m_offV = new QCheckBox(tr("Offset vertical (door in an east-west passage)"), this);
    m_offH = new QCheckBox(tr("Offset horizontal (door in a north-south passage)"), this);
    m_offV->setChecked(t.offsetVertical);
    m_offH->setChecked(t.offsetHorizontal);
    fl->addRow(m_offV);
    fl->addRow(m_offH);
    m_dontOverlay = new QCheckBox(tr("Hide from automap overlay"), this);
    m_dontOverlay->setChecked(t.dontOverlay);
    fl->addRow(m_dontOverlay);
    m_mapped = new QSpinBox(this);
    m_mapped->setRange(0, 255);
    m_mapped->setValue(t.mapped);
    fl->addRow(tr("Mapped level:"), m_mapped);
    m_sndseq = new QLineEdit(qs(t.soundSequence), this);
    m_sndseq->setPlaceholderText(tr("default door sounds"));
    fl->addRow(tr("Sound sequence:"), m_sndseq);
    lay->addWidget(flags);
    lay->addWidget(okCancel(this));
    resize(620, sizeHint().height());
}

uwmf::TileDef TileDefDialog::result() const
{
    uwmf::TileDef t = m_orig;
    t.editorName = ss(m_name->text());
    t.textureNorth = ss(m_n->text());
    t.textureSouth = ss(m_s->text());
    t.textureEast = ss(m_e->text());
    t.textureWest = ss(m_w->text());
    t.textureOverhead = ss(m_overhead->text());
    t.blockingNorth = m_bn->isChecked();
    t.blockingSouth = m_bs->isChecked();
    t.blockingEast = m_be->isChecked();
    t.blockingWest = m_bw->isChecked();
    t.offsetVertical = m_offV->isChecked();
    t.offsetHorizontal = m_offH->isChecked();
    t.dontOverlay = m_dontOverlay->isChecked();
    t.mapped = m_mapped->value();
    t.soundSequence = ss(m_sndseq->text());
    return t;
}

// ---------------------------------------------------------------------------
SectorDefDialog::SectorDefDialog(GameData *data, const uwmf::SectorDef &s, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Sector (floor and ceiling)"));
    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_name = new QLineEdit(qs(s.editorName), this);
    form->addRow(tr("Name:"), m_name);
    m_floor = new TextureField(data, true, this);
    m_ceiling = new TextureField(data, true, this);
    m_floor->setText(qs(s.textureFloor));
    m_ceiling->setText(qs(s.textureCeiling));
    form->addRow(tr("Floor:"), m_floor);
    form->addRow(tr("Ceiling:"), m_ceiling);
    lay->addLayout(form);
    lay->addWidget(new QLabel(tr("Classic Wolf3D floors are a flat color: #707070 floor; ceilings vary per level."), this));
    lay->addWidget(okCancel(this));
    resize(480, sizeHint().height());
}

uwmf::SectorDef SectorDefDialog::result() const
{
    uwmf::SectorDef s;
    s.editorName = ss(m_name->text());
    s.textureFloor = ss(m_floor->text());
    s.textureCeiling = ss(m_ceiling->text());
    return s;
}

// ---------------------------------------------------------------------------
NewMapDialog::NewMapDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("New Map"));
    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_name = new QLineEdit(tr("New Map"), this);
    m_lump = new QLineEdit("MAP01", this);
    m_lump->setMaxLength(8);
    m_w = new QSpinBox(this);
    m_h = new QSpinBox(this);
    for (QSpinBox *s : {m_w, m_h}) {
        s->setRange(3, 512);
        s->setValue(64);
    }
    m_classic = new QCheckBox(tr("Start with the classic wall palette"), this);
    m_classic->setChecked(true);
    form->addRow(tr("Title:"), m_name);
    form->addRow(tr("Map lump:"), m_lump);
    form->addRow(tr("Width:"), m_w);
    form->addRow(tr("Height:"), m_h);
    form->addRow(m_classic);
    lay->addLayout(form);
    lay->addWidget(okCancel(this));
}

NewMapOptions NewMapDialog::options() const
{
    NewMapOptions o;
    o.name = m_name->text();
    o.lump = m_lump->text().trimmed().toUpper();
    if (o.lump.isEmpty()) o.lump = "MAP01";
    o.width = m_w->value();
    o.height = m_h->value();
    o.classicPalette = m_classic->isChecked();
    return o;
}

// ---------------------------------------------------------------------------
MapPropertiesDialog::MapPropertiesDialog(GameData *data, const uwmf::Map &m, const QString &lump, QWidget *parent)
    : QDialog(parent), m_map(m), m_origLump(lump)
{
    setWindowTitle(tr("Map Properties"));
    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_name = new QLineEdit(qs(m.name), this);
    m_lump = new QLineEdit(lump, this);
    m_lump->setMaxLength(8);
    form->addRow(tr("Title:"), m_name);
    form->addRow(tr("Map lump:"), m_lump);
    m_w = new QSpinBox(this);
    m_h = new QSpinBox(this);
    m_w->setRange(1, 512);
    m_h->setRange(1, 512);
    m_w->setValue(m.width);
    m_h->setValue(m.height);
    auto *size = new QHBoxLayout;
    size->addWidget(m_w);
    size->addWidget(new QLabel("x", this));
    size->addWidget(m_h);
    m_anchor = new QComboBox(this);
    m_anchor->addItems({tr("keep top-left"), tr("keep center")});
    size->addWidget(m_anchor);
    form->addRow(tr("Size (tiles):"), size);
    m_tileSize = new QSpinBox(this);
    m_tileSize->setRange(1, 1024);
    m_tileSize->setValue(m.tileSize);
    form->addRow(tr("Tile size:"), m_tileSize);
    m_depth = new QSpinBox(this);
    m_depth->setRange(1, 4096);
    m_depth->setValue(m.planes.empty() ? 64 : m.planes[0].depth);
    form->addRow(tr("Plane depth:"), m_depth);
    lay->addLayout(form);

    auto *ext = new QGroupBox(tr("ECWolf extensions (switch the namespace automatically)"), this);
    auto *ef = new QFormLayout(ext);
    m_useLight = new QCheckBox(tr("Default light level:"), this);
    m_light = new QSpinBox(this);
    m_light->setRange(0, 255);
    m_useLight->setChecked(m.defaultLightLevel.has_value());
    m_light->setValue(m.defaultLightLevel.value_or(0));
    ef->addRow(m_useLight, m_light);
    m_useVis = new QCheckBox(tr("Default visibility:"), this);
    m_vis = new QDoubleSpinBox(this);
    m_vis->setRange(0, 1000);
    m_vis->setDecimals(3);
    m_useVis->setChecked(m.defaultVisibility.has_value());
    m_vis->setValue(m.defaultVisibility.value_or(8.0));
    ef->addRow(m_useVis, m_vis);
    m_useSky = new QCheckBox(tr("Sky texture:"), this);
    m_sky = new TextureField(data, false, this);
    m_useSky->setChecked(m.sky.has_value());
    m_sky->setText(qs(m.sky.value_or("")));
    ef->addRow(m_useSky, m_sky);
    m_skyOfs = new QSpinBox(this);
    m_skyOfs->setRange(-1000, 1000);
    m_skyOfs->setValue(m.skyHorizonOffset.value_or(0));
    ef->addRow(tr("Sky horizon offset:"), m_skyOfs);
    lay->addWidget(ext);
    lay->addWidget(new QLabel(tr("Namespace written on save: %1").arg(qs(m.requiredNamespace())), this));
    lay->addWidget(okCancel(this));
}

bool MapPropertiesDialog::apply(uwmf::Map &m, QString &lump) const
{
    uwmf::Map before = m;
    m.name = ss(m_name->text());
    m.tileSize = m_tileSize->value();
    if (!m.planes.empty()) m.planes[0].depth = m_depth->value();
    if (m_w->value() != m.width || m_h->value() != m.height) {
        int nw = m_w->value(), nh = m_h->value();
        uwmf::Cell fill{-1, m.sectors.empty() ? -1 : 0, -1, 0};
        if (m_anchor->currentIndex() == 1) {
            int dx = (nw - m.width) / 2, dy = (nh - m.height) / 2;
            if (dx > 0 || dy > 0) {
                m.resize(std::max(nw, m.width), std::max(nh, m.height), fill);
                m.shift(std::max(0, dx), std::max(0, dy), fill);
            }
            if (dx < 0 || dy < 0) m.shift(std::min(0, dx), std::min(0, dy), fill);
        }
        m.resize(nw, nh, fill);
    }
    m.defaultLightLevel = m_useLight->isChecked() ? std::optional<int>(m_light->value()) : std::nullopt;
    m.defaultVisibility = m_useVis->isChecked() ? std::optional<double>(m_vis->value()) : std::nullopt;
    m.sky = m_useSky->isChecked() && !m_sky->text().isEmpty() ? std::optional<std::string>(ss(m_sky->text())) : std::nullopt;
    m.skyHorizonOffset = m_useSky->isChecked() && m_skyOfs->value() ? std::optional<int>(m_skyOfs->value()) : std::nullopt;
    m.ns = m.requiredNamespace();
    if (!m.sky && !m.skyHorizonOffset && !m.defaultLightLevel && !m.defaultVisibility) m.ns = "Wolf3D";
    QString newLump = m_lump->text().trimmed().toUpper();
    bool lumpChanged = !newLump.isEmpty() && newLump != lump;
    if (lumpChanged) lump = newLump;
    return lumpChanged || !(before == m);
}

// ---------------------------------------------------------------------------
EditorSettings EditorSettings::load()
{
    QSettings s;
    EditorSettings e;
    e.vswapPath = s.value("vswapPath").toString();
    e.definitionsDir = s.value("definitionsDir").toString();
    e.gameExecutable = s.value("gameExecutable").toString();
    e.gameArgs = s.value("gameArgs").toString();
    if (!s.contains("vswapPath")) e.vswapPath = findDefaultVswap();
    if (!s.contains("definitionsDir")) e.definitionsDir = findDefaultDefinitionsDir();
    if (!s.contains("gameExecutable")) e.gameExecutable = findDefaultGameExecutable();
    return e;
}

void EditorSettings::save() const
{
    QSettings s;
    s.setValue("vswapPath", vswapPath);
    s.setValue("definitionsDir", definitionsDir);
    s.setValue("gameExecutable", gameExecutable);
    s.setValue("gameArgs", gameArgs);
}

namespace {
QStringList candidateDataDirs()
{
    QStringList dirs;
    const QString home = QDir::homePath();
    dirs << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/wolfarcade/wolf3d_files"
         << home + "/.local/share/wolfarcade/wolf3d_files" << home + "/.local/share/ecwolf"
         << home + "/.config/ecwolf" << home + "/Library/Application Support/wolfarcade/wolf3d_files"
         << "C:/GOG Games/Wolfenstein 3D" << "C:/Program Files (x86)/GOG Galaxy/Games/Wolfenstein 3D"
         << "C:/Program Files (x86)/Steam/steamapps/common/Wolfenstein 3D/base"
         << home + "/.wine/drive_c/GOG Games/Wolfenstein 3D";
    return dirs;
}
} // namespace

QString findDefaultVswap()
{
    for (const QString &d : candidateDataDirs()) {
        QDir dir(d);
        for (const char *n : {"VSWAP.WL6", "vswap.wl6", "VSWAP.SOD", "vswap.sod", "VSWAP.WL1", "vswap.wl1"})
            if (dir.exists(n)) return dir.filePath(n);
    }
    return {};
}

QString findDefaultDefinitionsDir()
{
    // Running from a checkout next to WolfArcade?
    QDir d(QCoreApplication::applicationDirPath());
    for (int up = 0; up < 6; ++up) {
        QString cand = d.filePath("WolfArcade/wadsrc/static");
        if (QFileInfo::exists(cand + "/wl6map.txt")) return QDir(cand).absolutePath();
        cand = d.filePath("../WolfArcade/wadsrc/static");
        if (QFileInfo::exists(cand + "/wl6map.txt")) return QDir(cand).absolutePath();
        if (!d.cdUp()) break;
    }
    return {};
}

QString findDefaultGameExecutable()
{
    QDir d(QCoreApplication::applicationDirPath());
    for (int up = 0; up < 6; ++up) {
        // WolfArcade's build scripts put the game in build/<os>-release.
        for (const char *rel : {"WolfArcade/build/linux-release/wolfarcade", "WolfArcade/build/windows-release/wolfarcade.exe",
                                "WolfArcade/build/macos-release/wolfarcade", "WolfArcade/build/freebsd-release/wolfarcade",
                                "WolfArcade/build/wolfarcade", "wolfarcade", "wolfarcade.exe"}) {
            QFileInfo fi(d.filePath(rel));
            if (fi.exists() && fi.isExecutable() && fi.isFile()) return fi.absoluteFilePath();
        }
        if (!d.cdUp()) break;
    }
    QString inPath = QStandardPaths::findExecutable("wolfarcade");
    return inPath;
}

SettingsDialog::SettingsDialog(const EditorSettings &s, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Settings"));
    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    auto row = [&](QLineEdit *&edit, const QString &value, const QString &label, bool dir, const QString &filter) {
        edit = new QLineEdit(value, this);
        auto *h = new QHBoxLayout;
        h->addWidget(edit, 1);
        auto *b = new QPushButton(tr("Browse..."), this);
        h->addWidget(b);
        QLineEdit *e = edit;
        connect(b, &QPushButton::clicked, this, [this, e, dir, filter] {
            QString start = e->text().isEmpty() ? QDir::homePath() : e->text();
            QString r = dir ? QFileDialog::getExistingDirectory(this, QString(), start)
                            : QFileDialog::getOpenFileName(this, QString(), start, filter);
            if (!r.isEmpty()) e->setText(r);
        });
        form->addRow(label, h);
    };
    row(m_vswap, s.vswapPath, tr("VSWAP file:"), false, tr("VSWAP files (vswap.* VSWAP.*);;All files (*)"));
    row(m_defs, s.definitionsDir, tr("Definitions folder:"), true, {});
    row(m_exe, s.gameExecutable, tr("Game executable:"), false, {});
    m_args = new QLineEdit(s.gameArgs, this);
    m_args->setPlaceholderText(tr("e.g. --data wl6 --normal"));
    form->addRow(tr("Extra game arguments:"), m_args);
    lay->addLayout(form);
    auto *help = new QLabel(tr("<b>VSWAP file</b>: your Wolfenstein 3D or Spear data (VSWAP.WL6, VSWAP.SOD...), used "
                               "for wall and sprite images.<br><b>Definitions folder</b>: WolfArcade's "
                               "<tt>wadsrc/static</tt> folder, for texture names and actors. Leave empty to use "
                               "the copy built into the editor.<br><b>Game executable</b>: used by Map &gt; Test Map."),
                            this);
    help->setWordWrap(true);
    lay->addWidget(help);
    lay->addWidget(okCancel(this));
    resize(680, sizeHint().height());
}

EditorSettings SettingsDialog::result() const
{
    EditorSettings e;
    e.vswapPath = m_vswap->text().trimmed();
    e.definitionsDir = m_defs->text().trimmed();
    e.gameExecutable = m_exe->text().trimmed();
    e.gameArgs = m_args->text().trimmed();
    return e;
}
