#include "Panels.h"

#include "Dialogs.h"
#include "Document.h"
#include "Specials.h"
#include "res/GameData.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace uwmf;

namespace {
QString qs(const std::string &s) { return QString::fromStdString(s); }

QToolButton *smallButton(const QString &text, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setAutoRaise(false);
    return b;
}

QIcon tileIcon(GameData *data, const TileDef &t)
{
    QPixmap px(48, 48);
    px.fill(QColor(30, 30, 30));
    QPainter p(&px);
    QImage n = data->textureImage(qs(t.textureNorth));
    QImage e = data->textureImage(qs(t.textureEast));
    if (t.isDoor()) {
        QImage face = t.offsetVertical ? e : n;
        QRect slab = t.offsetVertical ? QRect(16, 0, 16, 48) : QRect(0, 16, 48, 16);
        if (!face.isNull()) p.drawImage(QRect(0, 0, 48, 48), face);
        else p.fillRect(slab, data->textureColor(qs(t.offsetVertical ? t.textureEast : t.textureNorth)));
        p.setPen(QPen(Qt::yellow, 2));
        if (t.offsetVertical) p.drawLine(24, 2, 24, 46);
        else p.drawLine(2, 24, 46, 24);
    } else if (!n.isNull()) {
        p.drawImage(QRect(0, 0, 48, 48), n);
        if (!e.isNull() && e != n) p.drawImage(QRect(30, 30, 18, 18), e);
    } else {
        p.fillRect(QRect(0, 0, 48, 48), data->textureColor(qs(t.textureNorth)));
        p.fillRect(QRect(30, 30, 18, 18), data->textureColor(qs(t.textureEast)));
    }
    p.end();
    return QIcon(px);
}

QString tileLabel(const TileDef &t, int index)
{
    QString n = qs(t.editorName.empty() ? t.textureNorth : t.editorName);
    if (n.isEmpty()) n = QObject::tr("(no texture)");
    return QStringLiteral("%1: %2").arg(index).arg(n);
}

const char *kAngleNames[8] = {"East (0)", "North-east (45)", "North (90)", "North-west (135)",
                              "West (180)", "South-west (225)", "South (270)", "South-east (315)"};
} // namespace

// ===========================================================================
TilePalettePanel::TilePalettePanel(Document *doc, GameData *data, MapView *view, QWidget *parent)
    : QWidget(parent), m_doc(doc), m_data(data), m_view(view)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    auto *hint = new QLabel(tr("Left: paint  Right: erase  Alt+click: pick.  Door tiles add their trigger and turn "
                               "to fit the corridor."),
                            this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(40, 40));
    m_list->setSpacing(1);
    lay->addWidget(m_list, 1);

    auto *row = new QHBoxLayout;
    auto *add = smallButton(tr("New"), tr("New tile from a texture"), this);
    auto *edit = smallButton(tr("Edit"), tr("Edit the selected tile"), this);
    auto *dup = smallButton(tr("Copy"), tr("Duplicate the selected tile"), this);
    auto *del = smallButton(tr("Delete"), tr("Delete the selected tile; cells using it become open floor"), this);
    auto *up = smallButton(tr("▲"), tr("Move up"), this);
    auto *down = smallButton(tr("▼"), tr("Move down"), this);
    for (auto *b : {add, edit, dup, del, up, down}) row->addWidget(b);
    row->addStretch();
    lay->addLayout(row);
    auto *clean = new QPushButton(tr("Remove unused tiles"), this);
    lay->addWidget(clean);

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r >= 0) m_view->currentTile = r;
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] { editCurrent(); });
    connect(add, &QToolButton::clicked, this, [this] { addFromTexture(); });
    connect(edit, &QToolButton::clicked, this, [this] { editCurrent(); });
    connect(dup, &QToolButton::clicked, this, [this] {
        int r = m_list->currentRow();
        if (r < 0) return;
        m_doc->edit(tr("Duplicate tile"), [&](Map &m) { m.tiles.push_back(m.tiles[r]); });
        select(int(m_doc->map().tiles.size()) - 1);
    });
    connect(del, &QToolButton::clicked, this, [this] {
        int r = m_list->currentRow();
        if (r < 0) return;
        int uses = 0;
        for (const Plane &p : m_doc->map().planes)
            for (const Cell &c : p.cells) uses += c.tile == r;
        if (uses && QMessageBox::question(this, tr("Delete tile"),
                                          tr("%1 cell(s) use this tile and will become open floor. Delete it?").arg(uses)) !=
                        QMessageBox::Yes)
            return;
        m_doc->edit(tr("Delete tile"), [&](Map &m) { m.removeTile(r); });
    });
    connect(up, &QToolButton::clicked, this, [this] {
        int r = m_list->currentRow();
        if (r <= 0) return;
        m_doc->edit(tr("Reorder tiles"), [&](Map &m) { m.moveTile(r, r - 1); });
        select(r - 1);
    });
    connect(down, &QToolButton::clicked, this, [this] {
        int r = m_list->currentRow();
        if (r < 0 || r + 1 >= (int)m_doc->map().tiles.size()) return;
        m_doc->edit(tr("Reorder tiles"), [&](Map &m) { m.moveTile(r, r + 1); });
        select(r + 1);
    });
    connect(clean, &QPushButton::clicked, this, [this] {
        int n = 0;
        m_doc->edit(tr("Remove unused tiles"), [&](Map &m) { n = m.removeUnusedTiles(); });
        QMessageBox::information(this, tr("Remove unused tiles"), tr("Removed %1 tile(s).").arg(n));
    });
    connect(doc, &Document::changed, this, [this] { refresh(); });
    refresh(true);
}

void TilePalettePanel::refresh(bool force)
{
    const auto &tiles = m_doc->map().tiles;
    if (!force && tiles == m_shown) return;
    m_shown = tiles;
    int cur = m_view->currentTile;
    m_list->blockSignals(true);
    m_list->clear();
    for (int i = 0; i < (int)tiles.size(); ++i) {
        auto *it = new QListWidgetItem(tileIcon(m_data, tiles[i]), tileLabel(tiles[i], i), m_list);
        it->setToolTip(QStringLiteral("N/S: %1\nE/W: %2").arg(qs(tiles[i].textureNorth), qs(tiles[i].textureEast)));
    }
    m_list->blockSignals(false);
    select(std::clamp(cur, 0, std::max(0, int(tiles.size()) - 1)));
}

void TilePalettePanel::select(int index)
{
    if (index < 0 || index >= m_list->count()) return;
    m_list->setCurrentRow(index);
    m_list->scrollToItem(m_list->item(index));
    m_view->currentTile = index;
}

void TilePalettePanel::editCurrent()
{
    int r = m_list->currentRow();
    if (r < 0) return;
    TileDefDialog d(m_data, m_doc->map().tiles[r], this);
    if (d.exec() != QDialog::Accepted) return;
    TileDef t = d.result();
    m_doc->edit(tr("Edit tile"), [&](Map &m) { m.tiles[r] = t; });
}

void TilePalettePanel::addFromTexture()
{
    QString tex = TextureBrowser::pick(m_data, QString(), this);
    TileDef t;
    if (tex.isEmpty()) {
        if (!m_data->wallTextures().isEmpty()) return; // cancelled
        t.textureNorth = t.textureSouth = "#808080";
        t.textureEast = t.textureWest = "#606060";
    } else {
        // Wolf3D convention: N/S use the light texture (…1), E/W the dark (…2).
        QString light = tex, dark = tex;
        if (tex.endsWith('2')) light[light.size() - 1] = '1';
        if (light.endsWith('1')) dark[dark.size() - 1] = '2';
        if (m_data->wallImage(dark).isNull()) dark = light;
        if (m_data->wallImage(light).isNull()) light = tex;
        t.textureNorth = t.textureSouth = light.toStdString();
        t.textureEast = t.textureWest = dark.toStdString();
        QString c = m_data->textureComment(light);
        c.remove(QRegularExpression(QStringLiteral("\\s*(N/S|E/W)\\s*$")));
        t.editorName = (c.isEmpty() ? light : c).toStdString();
    }
    TileDefDialog d(m_data, t, this);
    if (d.exec() != QDialog::Accepted) return;
    t = d.result();
    m_doc->edit(tr("New tile"), [&](Map &m) { m.tiles.push_back(t); });
    select(int(m_doc->map().tiles.size()) - 1);
}

// ===========================================================================
SectorPalettePanel::SectorPalettePanel(Document *doc, GameData *data, MapView *view, QWidget *parent)
    : QWidget(parent), m_doc(doc), m_data(data), m_view(view)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    auto *hint = new QLabel(tr("Sectors set floor and ceiling. Fill (F) stays inside the room."), this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(32, 32));
    lay->addWidget(m_list, 1);
    auto *row = new QHBoxLayout;
    auto *add = smallButton(tr("New"), tr("New sector"), this);
    auto *edit = smallButton(tr("Edit"), tr("Edit sector"), this);
    auto *del = smallButton(tr("Delete"), tr("Delete sector"), this);
    for (auto *b : {add, edit, del}) row->addWidget(b);
    row->addStretch();
    lay->addLayout(row);
    auto *fillAll = new QPushButton(tr("Give unassigned cells this sector"), this);
    auto *clean = new QPushButton(tr("Remove unused sectors"), this);
    lay->addWidget(fillAll);
    lay->addWidget(clean);

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r >= 0) m_view->currentSector = r;
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] { editCurrent(); });
    connect(add, &QToolButton::clicked, this, [this] {
        SectorDef s;
        if (!m_doc->map().sectors.empty()) s = m_doc->map().sectors[std::max(0, m_list->currentRow())];
        s.editorName.clear();
        SectorDefDialog d(m_data, s, this);
        if (d.exec() != QDialog::Accepted) return;
        s = d.result();
        m_doc->edit(tr("New sector"), [&](Map &m) { m.sectors.push_back(s); });
        select(int(m_doc->map().sectors.size()) - 1);
    });
    connect(edit, &QToolButton::clicked, this, [this] { editCurrent(); });
    connect(del, &QToolButton::clicked, this, [this] {
        int r = m_list->currentRow();
        if (r < 0) return;
        m_doc->edit(tr("Delete sector"), [&](Map &m) { m.removeSector(r); });
    });
    connect(fillAll, &QPushButton::clicked, this, [this] {
        int r = m_list->currentRow();
        if (r < 0) return;
        m_doc->edit(tr("Assign sector"), [&](Map &m) {
            for (Plane &p : m.planes)
                for (Cell &c : p.cells)
                    if (c.sector < 0) c.sector = r;
        });
    });
    connect(clean, &QPushButton::clicked, this, [this] {
        m_doc->edit(tr("Remove unused sectors"), [&](Map &m) { m.removeUnusedSectors(); });
    });
    connect(doc, &Document::changed, this, [this] { refresh(); });
    refresh(true);
}

void SectorPalettePanel::refresh(bool force)
{
    const auto &secs = m_doc->map().sectors;
    if (!force && secs == m_shown) return;
    m_shown = secs;
    int cur = m_view->currentSector;
    m_list->blockSignals(true);
    m_list->clear();
    for (int i = 0; i < (int)secs.size(); ++i) {
        QPixmap px(32, 32);
        QPainter p(&px);
        p.fillRect(0, 0, 32, 16, m_data->textureColor(qs(secs[i].textureCeiling)));
        p.fillRect(0, 16, 32, 16, m_data->textureColor(qs(secs[i].textureFloor)));
        p.end();
        QString label = QStringLiteral("%1: %2").arg(i).arg(
            secs[i].editorName.empty() ? tr("floor %1 / ceiling %2").arg(qs(secs[i].textureFloor), qs(secs[i].textureCeiling))
                                       : qs(secs[i].editorName));
        new QListWidgetItem(QIcon(px), label, m_list);
    }
    m_list->blockSignals(false);
    select(std::clamp(cur, 0, std::max(0, int(secs.size()) - 1)));
}

void SectorPalettePanel::select(int index)
{
    if (index < 0 || index >= m_list->count()) return;
    m_list->setCurrentRow(index);
    m_view->currentSector = index;
}

void SectorPalettePanel::editCurrent()
{
    int r = m_list->currentRow();
    if (r < 0) return;
    SectorDefDialog d(m_data, m_doc->map().sectors[r], this);
    if (d.exec() != QDialog::Accepted) return;
    SectorDef s = d.result();
    m_doc->edit(tr("Edit sector"), [&](Map &m) { m.sectors[r] = s; });
}

// ===========================================================================
ZonePanel::ZonePanel(Document *doc, MapView *view, QWidget *parent) : QWidget(parent), m_doc(doc), m_view(view)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    auto *hint = new QLabel(tr("Zones carry sound: gunfire alerts enemies in the same zone, and in zones joined by "
                               "open doors. Each room should be its own zone, split at doors. "
                               "<b>Auto-assign</b> does this for you."),
                            this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    auto *autoBtn = new QPushButton(tr("Auto-assign zones"), this);
    autoBtn->setToolTip(tr("Recompute all zones from walls and doors (Ctrl+Shift+Z)"));
    lay->addWidget(autoBtn);
    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(16, 16));
    lay->addWidget(m_list, 1);
    auto *row = new QHBoxLayout;
    auto *add = smallButton(tr("New zone"), tr("Add a zone"), this);
    auto *clean = smallButton(tr("Remove unused"), tr("Remove zones no cell uses"), this);
    row->addWidget(add);
    row->addWidget(clean);
    row->addStretch();
    lay->addLayout(row);

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r >= 0) m_view->currentZone = r;
    });
    connect(autoBtn, &QPushButton::clicked, this, [this] {
        int n = 0;
        m_doc->edit(tr("Auto-assign zones"), [&](Map &m) { n = autoZones(m, m_doc->currentPlane()); });
        m_view->setMode(EditMode::Zones);
        emit m_view->message(tr("%1 zone(s) assigned.").arg(n));
    });
    connect(add, &QToolButton::clicked, this, [this] {
        m_doc->edit(tr("New zone"), [&](Map &m) { m.zones.push_back({}); });
        select(int(m_doc->map().zones.size()) - 1);
    });
    connect(clean, &QToolButton::clicked, this, [this] {
        m_doc->edit(tr("Remove unused zones"), [&](Map &m) { m.removeUnusedZones(); });
    });
    connect(doc, &Document::changed, this, [this] { refresh(); });
    refresh();
}

void ZonePanel::refresh()
{
    const Map &m = m_doc->map();
    if ((int)m.zones.size() == m_shownCount) return;
    m_shownCount = int(m.zones.size());
    int cur = m_view->currentZone;
    m_list->blockSignals(true);
    m_list->clear();
    for (int i = 0; i < m_shownCount; ++i) {
        QPixmap px(16, 16);
        px.fill(QColor::fromHsv(int(std::fmod(i * 137.508, 360.0)), 150, 200));
        new QListWidgetItem(QIcon(px), tr("Zone %1").arg(i), m_list);
    }
    m_list->blockSignals(false);
    select(std::clamp(cur, 0, std::max(0, m_shownCount - 1)));
}

void ZonePanel::select(int index)
{
    if (index < 0 || index >= m_list->count()) return;
    m_list->setCurrentRow(index);
    m_view->currentZone = index;
}

// ===========================================================================
TagPanel::TagPanel(Document *doc, MapView *view, QWidget *parent) : QWidget(parent), m_doc(doc), m_view(view)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    auto *hint = new QLabel(tr("A tag marks cells that a trigger elsewhere acts on: set a trigger's first argument "
                               "to the tag. Example: a switch that opens a distant door."),
                            this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    auto *form = new QFormLayout;
    m_tag = new QSpinBox(this);
    m_tag->setRange(1, 65535);
    m_tag->setValue(1);
    form->addRow(tr("Tag to paint:"), m_tag);
    lay->addLayout(form);
    auto *next = new QPushButton(tr("Next unused tag"), this);
    lay->addWidget(next);
    m_info = new QLabel(this);
    m_info->setWordWrap(true);
    m_info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    lay->addWidget(m_info, 1);
    connect(m_tag, &QSpinBox::valueChanged, this, [this](int v) { m_view->currentTag = v; });
    connect(next, &QPushButton::clicked, this, [this] { m_tag->setValue(m_doc->nextFreeTag()); });
    connect(doc, &Document::changed, this, [this] { refresh(); });
    refresh();
}

void TagPanel::refresh()
{
    QMap<int, int> counts;
    for (const Plane &p : m_doc->map().planes)
        for (const Cell &c : p.cells)
            if (c.tag) counts[c.tag]++;
    QStringList lines;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        int refs = 0;
        for (const Trigger &t : m_doc->map().triggers) refs += t.arg[0] == it.key();
        lines << tr("Tag %1: %2 cell(s), %3 trigger(s)").arg(it.key()).arg(it.value()).arg(refs);
    }
    m_info->setText(lines.isEmpty() ? tr("No tags in use.") : lines.join("\n"));
}

void TagPanel::select(int tag) { m_tag->setValue(tag); }

// ===========================================================================
ThingPalettePanel::ThingPalettePanel(GameData *data, MapView *view, QWidget *parent)
    : QWidget(parent), m_data(data), m_view(view)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    auto *hint = new QLabel(tr("Click empty space to place. Drag to move (Shift: off-grid). Q/E rotate, Del deletes, "
                               "drag on empty space to box-select."),
                            this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search actors..."));
    m_search->setClearButtonEnabled(true);
    lay->addWidget(m_search);
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setIconSize(QSize(32, 32));
    m_tree->setUniformRowHeights(true);
    lay->addWidget(m_tree, 1);
    m_showAll = new QCheckBox(tr("Show actors without a sprite in this game"), this);
    lay->addWidget(m_showAll);

    auto *box = new QGroupBox(tr("New things get"), this);
    auto *form = new QFormLayout(box);
    m_angle = new QComboBox(this);
    for (const char *n : kAngleNames) m_angle->addItem(tr(n));
    m_angle->setCurrentIndex(2);
    form->addRow(tr("Facing:"), m_angle);
    auto *skills = new QHBoxLayout;
    const char *skillNames[4] = {"1", "2", "3", "4"};
    for (int i = 0; i < 4; ++i) {
        m_skill[i] = new QCheckBox(skillNames[i], this);
        m_skill[i]->setChecked(true);
        m_skill[i]->setToolTip(tr("Appears on skill %1").arg(i + 1));
        skills->addWidget(m_skill[i]);
        connect(m_skill[i], &QCheckBox::toggled, this, [this, i](bool on) { m_view->thingTemplate.skill[i] = on; });
    }
    form->addRow(tr("Skills:"), skills);
    m_ambush = new QCheckBox(tr("Ambush (deaf)"), this);
    m_patrol = new QCheckBox(tr("Patrol"), this);
    auto *fl = new QHBoxLayout;
    fl->addWidget(m_ambush);
    fl->addWidget(m_patrol);
    form->addRow(fl);
    lay->addWidget(box);

    connect(m_angle, &QComboBox::currentIndexChanged, this, [this](int i) { m_view->thingTemplate.angle = i * 45; });
    connect(m_ambush, &QCheckBox::toggled, this, [this](bool on) { m_view->thingTemplate.ambush = on; });
    connect(m_patrol, &QCheckBox::toggled, this, [this](bool on) { m_view->thingTemplate.patrol = on; });
    connect(m_search, &QLineEdit::textChanged, this, [this] { filter(); });
    connect(m_showAll, &QCheckBox::toggled, this, [this] { rebuild(); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
        if (!it) return;
        QString type = it->data(0, Qt::UserRole).toString();
        if (!type.isEmpty()) m_view->thingTemplate.type = type;
    });
    rebuild();
}

void ThingPalettePanel::rebuild()
{
    QString cur = m_view->thingTemplate.type;
    m_tree->clear();
    QMap<QString, QTreeWidgetItem *> cats;
    static const QStringList order = {"Player Starts", "Enemies", "Bosses", "Ghosts", "Weapons", "Ammo", "Health",
                                      "Keys", "Treasure", "Items", "Decorations", "Markers", "Macintosh", "Player",
                                      "Projectiles"};
    for (const QString &c : order) {
        auto *it = new QTreeWidgetItem(m_tree, {c});
        it->setFlags(Qt::ItemIsEnabled);
        QFont f = it->font(0);
        f.setBold(true);
        it->setFont(0, f);
        cats.insert(c, it);
    }
    QTreeWidgetItem *select = nullptr;
    for (const ActorDef &a : m_data->actors()) {
        QImage img = m_data->actorImage(a.name);
        if (!a.special && img.isNull() && m_data->hasImages() && !m_showAll->isChecked() && a.name != "PatrolPoint")
            continue;
        QTreeWidgetItem *parent = cats.value(a.category);
        if (!parent) {
            parent = new QTreeWidgetItem(m_tree, {a.category});
            cats.insert(a.category, parent);
        }
        QIcon icon;
        if (!img.isNull()) icon = QIcon(QPixmap::fromImage(img).scaled(32, 32, Qt::KeepAspectRatio, Qt::FastTransformation));
        else {
            QPixmap px(32, 32);
            px.fill(Qt::transparent);
            QPainter p(&px);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(m_data->actorColor(a.name));
            p.setPen(Qt::black);
            p.drawEllipse(6, 6, 20, 20);
            p.end();
            icon = QIcon(px);
        }
        auto *it = new QTreeWidgetItem(parent, {a.name});
        it->setIcon(0, icon);
        it->setData(0, Qt::UserRole, a.name);
        it->setToolTip(0, a.ednum >= 0 ? tr("%1 (editor #%2)").arg(a.name).arg(a.ednum) : a.name);
        if (a.name.compare(cur, Qt::CaseInsensitive) == 0) select = it;
    }
    for (QTreeWidgetItem *c : cats)
        if (c->childCount() == 0) delete c;
    m_tree->expandAll();
    for (const char *collapsed : {"Macintosh", "Player", "Projectiles"})
        if (QTreeWidgetItem *c = cats.value(collapsed); c && m_tree->indexOfTopLevelItem(c) >= 0) c->setExpanded(false);
    if (select) m_tree->setCurrentItem(select);
    filter();
}

void ThingPalettePanel::filter()
{
    QString f = m_search->text();
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *cat = m_tree->topLevelItem(i);
        int visible = 0;
        for (int j = 0; j < cat->childCount(); ++j) {
            bool show = f.isEmpty() || cat->child(j)->text(0).contains(f, Qt::CaseInsensitive);
            cat->child(j)->setHidden(!show);
            visible += show;
        }
        cat->setHidden(visible == 0);
        if (!f.isEmpty() && visible) cat->setExpanded(true);
    }
}

// ===========================================================================
TriggerPresetPanel::TriggerPresetPanel(MapView *view, QWidget *parent) : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    auto *hint = new QLabel(tr("Click a cell to select its triggers; drag to move them. Click an empty cell to add a "
                               "trigger from the preset below.<br><b>Doors:</b> paint a door tile in Walls mode; the "
                               "Door_Open trigger is added for you."),
                            this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    auto *group = new QButtonGroup(this);
    struct P { TriggerPreset p; const char *label; const char *tip; };
    const P presets[] = {
        {TriggerPreset::Pushwall, "Secret pushwall", "Pushwall_Move on a wall: speed 8, 2 tiles, counts as a secret"},
        {TriggerPreset::Exit, "Elevator switch / exit", "Exit_Normal: use on a wall, or walk over on floor"},
        {TriggerPreset::SecretExit, "Secret elevator", "Exit_Secret"},
        {TriggerPreset::Victory, "Victory exit", "Exit_Victory: ends the episode"},
        {TriggerPreset::VictorySpin, "Victory (BJ spin)", "Exit_VictorySpin, walked over"},
        {TriggerPreset::Custom, "Custom (edit in Properties)", "A blank trigger you configure yourself"},
    };
    for (const P &p : presets) {
        auto *rb = new QRadioButton(tr(p.label), this);
        rb->setToolTip(tr(p.tip));
        group->addButton(rb, int(p.p));
        lay->addWidget(rb);
        if (p.p == view->triggerPreset) rb->setChecked(true);
    }
    connect(group, &QButtonGroup::idClicked, this, [view](int id) { view->triggerPreset = TriggerPreset(id); });
    auto *legend = new QLabel(tr("<br><b>Legend</b>: D door · P pushwall · X exit · S secret exit · V victory · "
                                 "T teleport. Colored edges are the sides that activate the trigger."),
                              this);
    legend->setWordWrap(true);
    lay->addWidget(legend);
    lay->addStretch();
}

// ===========================================================================
ThingProperties::ThingProperties(Document *doc, GameData *data, QWidget *parent)
    : QWidget(parent), m_doc(doc), m_data(data)
{
    auto *form = new QFormLayout(this);
    m_title = new QLabel(this);
    form->addRow(m_title);
    m_type = new QComboBox(this);
    m_type->setEditable(true);
    m_type->setInsertPolicy(QComboBox::NoInsert);
    QStringList names;
    for (const ActorDef &a : data->actors()) names << a.name;
    m_type->addItems(names);
    m_type->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    m_type->completer()->setFilterMode(Qt::MatchContains);
    form->addRow(tr("Type:"), m_type);
    m_x = new QDoubleSpinBox(this);
    m_y = new QDoubleSpinBox(this);
    m_z = new QDoubleSpinBox(this);
    for (QDoubleSpinBox *s : {m_x, m_y, m_z}) {
        s->setDecimals(3);
        s->setRange(0, 4096);
        s->setSingleStep(0.5);
    }
    auto *xy = new QHBoxLayout;
    xy->addWidget(m_x);
    xy->addWidget(m_y);
    form->addRow(tr("X, Y (tiles):"), xy);
    form->addRow(tr("Z:"), m_z);
    m_angle = new QComboBox(this);
    for (const char *n : kAngleNames) m_angle->addItem(tr(n));
    m_angleNum = new QSpinBox(this);
    m_angleNum->setRange(0, 359);
    m_angleNum->setWrapping(true);
    m_angleNum->setSuffix("°");
    auto *ang = new QHBoxLayout;
    ang->addWidget(m_angle, 1);
    ang->addWidget(m_angleNum);
    form->addRow(tr("Facing:"), ang);
    m_ambush = new QCheckBox(tr("Ambush (deaf until it sees you)"), this);
    m_patrol = new QCheckBox(tr("Patrol (follows patrol points)"), this);
    form->addRow(m_ambush);
    form->addRow(m_patrol);
    auto *skills = new QHBoxLayout;
    for (int i = 0; i < 4; ++i) {
        m_skill[i] = new QCheckBox(QString::number(i + 1), this);
        skills->addWidget(m_skill[i]);
    }
    form->addRow(tr("Skills:"), skills);

    auto typeChanged = [this] {
        QString t = m_type->currentText().trimmed();
        if (t.isEmpty()) return;
        apply(tr("Change type"), [&](Thing &th) { th.type = t.toStdString(); });
    };
    connect(m_type, &QComboBox::activated, this, typeChanged);
    connect(m_type->lineEdit(), &QLineEdit::editingFinished, this, typeChanged);
    auto coord = [this](QDoubleSpinBox *s, double Thing::*field) {
        connect(s, &QDoubleSpinBox::valueChanged, this, [this, field](double v) {
            apply(tr("Move thing"), [&](Thing &th) { th.*field = v; });
        });
    };
    coord(m_x, &Thing::x);
    coord(m_y, &Thing::y);
    coord(m_z, &Thing::z);
    connect(m_angle, &QComboBox::activated, this, [this](int i) {
        apply(tr("Rotate"), [&](Thing &th) { th.angle = i * 45; });
    });
    connect(m_angleNum, &QSpinBox::valueChanged, this, [this](int v) {
        apply(tr("Rotate"), [&](Thing &th) { th.angle = v; });
    });
    connect(m_ambush, &QCheckBox::toggled, this, [this](bool on) { apply(tr("Ambush"), [&](Thing &th) { th.ambush = on; }); });
    connect(m_patrol, &QCheckBox::toggled, this, [this](bool on) { apply(tr("Patrol"), [&](Thing &th) { th.patrol = on; }); });
    for (int i = 0; i < 4; ++i)
        connect(m_skill[i], &QCheckBox::toggled, this,
                [this, i](bool on) { apply(tr("Skill"), [&](Thing &th) { th.skill[i] = on; }); });
}

template <typename F> void ThingProperties::apply(const QString &what, F f)
{
    if (m_loading) return;
    m_doc->beginEdit(what);
    for (int i : m_doc->selectedThings)
        if (i < (int)m_doc->map().things.size()) f(m_doc->map().things[i]);
    m_doc->endEdit();
}

void ThingProperties::load()
{
    m_loading = true;
    const Map &m = m_doc->map();
    QList<int> sel = m_doc->selectedThings.values();
    std::sort(sel.begin(), sel.end());
    if (!sel.isEmpty()) {
        const Thing &t = m.things[sel.first()];
        m_title->setText(sel.size() == 1 ? tr("<b>Thing #%1</b>").arg(sel.first())
                                         : tr("<b>%1 things</b> (edits apply to all)").arg(sel.size()));
        m_type->setCurrentText(qs(t.type));
        m_x->setValue(t.x);
        m_y->setValue(t.y);
        m_z->setValue(t.z);
        m_x->setEnabled(sel.size() == 1);
        m_y->setEnabled(sel.size() == 1);
        m_angleNum->setValue(t.angle);
        m_angle->setCurrentIndex(t.angle % 45 == 0 ? (t.angle / 45) % 8 : -1);
        m_ambush->setChecked(t.ambush);
        m_patrol->setChecked(t.patrol);
        for (int i = 0; i < 4; ++i) m_skill[i]->setChecked(t.skill[i]);
        const ActorDef *def = m_data->actor(qs(t.type));
        m_type->setToolTip(def ? def->category : tr("Unknown actor"));
    }
    m_loading = false;
}

// ===========================================================================
TriggerProperties::TriggerProperties(Document *doc, QWidget *parent) : QWidget(parent), m_doc(doc)
{
    auto *form = new QFormLayout(this);
    m_which = new QComboBox(this);
    form->addRow(tr("Trigger:"), m_which);
    m_action = new QComboBox(this);
    m_action->setEditable(true);
    m_action->setInsertPolicy(QComboBox::NoInsert);
    for (const SpecialInfo &s : specials()) m_action->addItem(s.name);
    form->addRow(tr("Action:"), m_action);
    m_help = new QLabel(this);
    m_help->setWordWrap(true);
    form->addRow(m_help);
    for (int i = 0; i < 5; ++i) {
        m_argLabel[i] = new QLabel(this);
        m_arg[i] = new QSpinBox(this);
        m_arg[i]->setRange(-2147483647, 2147483647);
        form->addRow(m_argLabel[i], m_arg[i]);
    }
    m_x = new QSpinBox(this);
    m_y = new QSpinBox(this);
    m_z = new QSpinBox(this);
    for (QSpinBox *s : {m_x, m_y, m_z}) s->setRange(0, 4095);
    auto *pos = new QHBoxLayout;
    pos->addWidget(m_x);
    pos->addWidget(m_y);
    pos->addWidget(m_z);
    form->addRow(tr("X, Y, plane:"), pos);
    auto *act = new QGridLayout;
    m_actN = new QCheckBox(tr("North"), this);
    m_actS = new QCheckBox(tr("South"), this);
    m_actE = new QCheckBox(tr("East"), this);
    m_actW = new QCheckBox(tr("West"), this);
    act->addWidget(m_actN, 0, 1);
    act->addWidget(m_actW, 1, 0);
    act->addWidget(m_actE, 1, 2);
    act->addWidget(m_actS, 2, 1);
    form->addRow(tr("Activated from:"), act);
    m_use = new QCheckBox(tr("Player uses it"), this);
    m_cross = new QCheckBox(tr("Player walks into it"), this);
    m_monster = new QCheckBox(tr("Monsters can use it"), this);
    m_repeat = new QCheckBox(tr("Repeatable"), this);
    m_secret = new QCheckBox(tr("Counts as a secret"), this);
    for (QCheckBox *c : {m_use, m_cross, m_monster, m_repeat, m_secret}) form->addRow(c);

    connect(m_which, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_loading) load();
    });
    auto actionChanged = [this] {
        QString a = m_action->currentText().trimmed();
        apply(tr("Change action"), [&](Trigger &t) { t.action = a.toStdString(); });
        updateArgLabels();
    };
    connect(m_action, &QComboBox::activated, this, actionChanged);
    connect(m_action->lineEdit(), &QLineEdit::editingFinished, this, actionChanged);
    for (int i = 0; i < 5; ++i)
        connect(m_arg[i], &QSpinBox::valueChanged, this, [this, i](int v) {
            apply(tr("Change argument"), [&](Trigger &t) { t.arg[i] = v; });
        });
    auto intField = [this](QSpinBox *s, int Trigger::*field) {
        connect(s, &QSpinBox::valueChanged, this, [this, field](int v) {
            apply(tr("Move trigger"), [&](Trigger &t) { t.*field = v; });
        });
    };
    intField(m_x, &Trigger::x);
    intField(m_y, &Trigger::y);
    intField(m_z, &Trigger::z);
    auto boolField = [this](QCheckBox *c, bool Trigger::*field) {
        connect(c, &QCheckBox::toggled, this, [this, field](bool on) {
            apply(tr("Change trigger"), [&](Trigger &t) { t.*field = on; });
        });
    };
    boolField(m_actN, &Trigger::activateNorth);
    boolField(m_actS, &Trigger::activateSouth);
    boolField(m_actE, &Trigger::activateEast);
    boolField(m_actW, &Trigger::activateWest);
    boolField(m_use, &Trigger::playerUse);
    boolField(m_cross, &Trigger::playerCross);
    boolField(m_monster, &Trigger::monsterUse);
    boolField(m_repeat, &Trigger::repeatable);
    boolField(m_secret, &Trigger::secret);
}

int TriggerProperties::current() const
{
    int w = m_which->currentIndex();
    return (w >= 0 && w < m_indices.size()) ? m_indices[w] : -1;
}

template <typename F> void TriggerProperties::apply(const QString &what, F f)
{
    if (m_loading) return;
    int i = current();
    if (i < 0 || i >= (int)m_doc->map().triggers.size()) return;
    m_doc->beginEdit(what);
    f(m_doc->map().triggers[i]);
    m_doc->endEdit();
}

void TriggerProperties::updateArgLabels()
{
    const SpecialInfo *si = findSpecial(m_action->currentText().trimmed().toStdString());
    for (int i = 0; i < 5; ++i) {
        QString label = (si && si->argNames[i]) ? QString(si->argNames[i]) : QStringLiteral("arg%1").arg(i);
        m_argLabel[i]->setText(label + ":");
        bool used = !si || i < si->argc || si->argNames[i];
        m_argLabel[i]->setEnabled(used);
        m_arg[i]->setEnabled(used);
    }
    m_help->setText(si ? QString(si->help) : tr("<i>Not a WolfArcade action.</i>"));
}

void TriggerProperties::load()
{
    m_loading = true;
    const Map &m = m_doc->map();
    QList<int> sel = m_doc->selectedTriggers.values();
    std::sort(sel.begin(), sel.end());
    int keep = current();
    if (sel != m_indices) {
        m_indices = sel;
        m_which->clear();
        for (int i : sel)
            m_which->addItem(tr("#%1 %2 at (%3, %4)").arg(i).arg(qs(m.triggers[i].action)).arg(m.triggers[i].x).arg(m.triggers[i].y));
        int k = m_indices.indexOf(keep);
        m_which->setCurrentIndex(k >= 0 ? k : 0);
    } else {
        for (int k = 0; k < sel.size(); ++k)
            m_which->setItemText(k, tr("#%1 %2 at (%3, %4)").arg(sel[k]).arg(qs(m.triggers[sel[k]].action))
                                        .arg(m.triggers[sel[k]].x).arg(m.triggers[sel[k]].y));
    }
    int i = current();
    if (i >= 0 && i < (int)m.triggers.size()) {
        const Trigger &t = m.triggers[i];
        m_action->setCurrentText(qs(t.action));
        for (int k = 0; k < 5; ++k) m_arg[k]->setValue(t.arg[k]);
        m_x->setValue(t.x);
        m_y->setValue(t.y);
        m_z->setValue(t.z);
        m_actN->setChecked(t.activateNorth);
        m_actS->setChecked(t.activateSouth);
        m_actE->setChecked(t.activateEast);
        m_actW->setChecked(t.activateWest);
        m_use->setChecked(t.playerUse);
        m_cross->setChecked(t.playerCross);
        m_monster->setChecked(t.monsterUse);
        m_repeat->setChecked(t.repeatable);
        m_secret->setChecked(t.secret);
        updateArgLabels();
    }
    m_loading = false;
}

// ===========================================================================
PropertiesPanel::PropertiesPanel(Document *doc, GameData *data, QWidget *parent) : QWidget(parent), m_doc(doc)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    m_stack = new QStackedWidget(this);
    auto *none = new QLabel(tr("Select a thing or trigger to edit it here."), this);
    none->setWordWrap(true);
    none->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_thing = new ThingProperties(doc, data, this);
    m_trigger = new TriggerProperties(doc, this);
    m_stack->addWidget(none);
    m_stack->addWidget(m_thing);
    m_stack->addWidget(m_trigger);
    lay->addWidget(m_stack);
    lay->addStretch();
    connect(doc, &Document::selectionChanged, this, [this] { refresh(); });
    connect(doc, &Document::changed, this, [this] { refresh(); });
}

void PropertiesPanel::refresh()
{
    if (!m_doc->selectedThings.isEmpty()) {
        m_stack->setCurrentWidget(m_thing);
        m_thing->load();
    } else if (!m_doc->selectedTriggers.isEmpty()) {
        m_stack->setCurrentWidget(m_trigger);
        m_trigger->load();
    } else
        m_stack->setCurrentIndex(0);
}

// ===========================================================================
ProblemsPanel::ProblemsPanel(Document *doc, GameData *data, QWidget *parent) : QWidget(parent), m_doc(doc), m_data(data)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels({tr("Problem"), tr("Where")});
    m_tree->setRootIsDecorated(false);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    lay->addWidget(m_tree);
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(400);
    connect(m_timer, &QTimer::timeout, this, &ProblemsPanel::refreshNow);
    connect(doc, &Document::changed, this, &ProblemsPanel::scheduleRefresh);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        int x = it->data(0, Qt::UserRole).toInt(), y = it->data(0, Qt::UserRole + 1).toInt();
        if (x >= 0) emit jumpTo(x, y);
    });
}

void ProblemsPanel::scheduleRefresh() { m_timer->start(); }

void ProblemsPanel::refreshNow()
{
    ValidationContext ctx;
    ctx.knownThingTypes = m_data->knownThingTypes();
    ctx.knownTextures = m_data->knownTextures();
    std::vector<Problem> probs = validate(m_doc->map(), ctx);
    m_tree->clear();
    int errors = 0, warnings = 0;
    for (const Problem &p : probs) {
        auto *it = new QTreeWidgetItem(m_tree);
        QString msg = qs(p.message);
        it->setText(0, msg);
        it->setToolTip(0, msg);
        if (p.x >= 0) it->setText(1, QStringLiteral("%1, %2").arg(p.x).arg(p.y));
        it->setData(0, Qt::UserRole, p.x);
        it->setData(0, Qt::UserRole + 1, p.y);
        QStyle::StandardPixmap icon = p.severity == Problem::Error     ? QStyle::SP_MessageBoxCritical
                                      : p.severity == Problem::Warning ? QStyle::SP_MessageBoxWarning
                                                                       : QStyle::SP_MessageBoxInformation;
        it->setIcon(0, style()->standardIcon(icon));
        errors += p.severity == Problem::Error;
        warnings += p.severity == Problem::Warning;
    }
    if (probs.empty()) new QTreeWidgetItem(m_tree, {tr("No problems found.")});
    m_errors = errors;
    emit countsChanged(errors, warnings);
}
