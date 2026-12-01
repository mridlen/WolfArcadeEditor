#include "MainWindow.h"

#include "Document.h"
#include "Panels.h"
#include "Uwmf.h"
#include "Wad.h"
#include "res/GameData.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QScreen>
#include <QStatusBar>
#include <QTextBrowser>
#include <QToolBar>
#include <QVBoxLayout>

using namespace uwmf;

namespace {
const char *kModeNames[] = {"Walls", "Sectors", "Zones", "Tags", "Things", "Triggers"};
const char *kModeTips[] = {"Paint wall tiles and doors", "Paint floor/ceiling sectors", "Paint sound zones",
                           "Paint spot tags for remote triggers", "Place and edit things",
                           "Place and edit triggers"};
} // namespace

MainWindow::MainWindow(GameData *data, QWidget *parent) : QMainWindow(parent), m_data(data)
{
    m_settings = EditorSettings::load();
    m_doc = new Document(this);
    m_view = new MapView(m_doc, m_data, this);
    setCentralWidget(m_view);
    reloadGameData();
    buildDocks();
    buildActions();

    m_hoverLabel = new QLabel(this);
    m_problemLabel = new QLabel(this);
    m_dataLabel = new QLabel(this);
    statusBar()->addWidget(m_hoverLabel, 1);
    statusBar()->addPermanentWidget(m_problemLabel);
    statusBar()->addPermanentWidget(m_dataLabel);
    m_dataLabel->setText(m_data->status());
    connect(m_view, &MapView::statusText, m_hoverLabel, &QLabel::setText);
    connect(m_view, &MapView::message, this, [this](const QString &s) { statusBar()->showMessage(s, 5000); });
    connect(m_view, &MapView::picked, this, [this](EditMode mode, int v) {
        switch (mode) {
        case EditMode::Tiles: m_tiles->select(v); break;
        case EditMode::Sectors: m_sectors->select(v); break;
        case EditMode::Zones: m_zones->select(v); break;
        case EditMode::Tags: m_tags->select(v); break;
        default: break;
        }
    });
    connect(m_problems, &ProblemsPanel::countsChanged, this, [this](int e, int w) {
        m_problemLabel->setText(tr("%1 error(s), %2 warning(s)").arg(e).arg(w));
        m_problemLabel->setStyleSheet(e ? "color: #e05050; font-weight: bold;" : "");
    });
    connect(m_problems, &ProblemsPanel::jumpTo, this, [this](int x, int y) { m_view->centerOn(x, y); });
    connect(m_doc->undoStack(), &QUndoStack::cleanChanged, this, [this] { updateTitle(); });

    // Start with a fresh map.
    Map m = makeNewMap(64, 64, m_data->classicTilePalette(), 0, SectorDef{});
    m.name = "New Map";
    m_doc->reset(m);
    m_problems->refreshNow();
    updateTitle();
    setMode(EditMode::Tiles);

    resize(1400, 900);
    QSettings s;
    restoreGeometry(s.value("geometry").toByteArray());
    restoreState(s.value("windowState").toByteArray());

    if (!m_data->hasImages())
        QMetaObject::invokeMethod(this, [this] {
            statusBar()->showMessage(tr("No VSWAP loaded: textures show as colors. Set it in Edit > Settings."), 15000);
        }, Qt::QueuedConnection);
}

void MainWindow::reloadGameData()
{
    m_data->load(m_settings.definitionsDir, m_settings.vswapPath);
    m_view->invalidateTextures();
    if (m_dataLabel) m_dataLabel->setText(m_data->status());
}

// ---------------------------------------------------------------------------
void MainWindow::buildDocks()
{
    m_paletteStack = new QStackedWidget(this);
    m_tiles = new TilePalettePanel(m_doc, m_data, m_view, this);
    m_sectors = new SectorPalettePanel(m_doc, m_data, m_view, this);
    m_zones = new ZonePanel(m_doc, m_view, this);
    m_tags = new TagPanel(m_doc, m_view, this);
    m_things = new ThingPalettePanel(m_data, m_view, this);
    auto *triggers = new TriggerPresetPanel(m_view, this);
    for (QWidget *w : {(QWidget *)m_tiles, (QWidget *)m_sectors, (QWidget *)m_zones, (QWidget *)m_tags,
                       (QWidget *)m_things, (QWidget *)triggers})
        m_paletteStack->addWidget(w);
    m_paletteDock = new QDockWidget(tr("Palette"), this);
    m_paletteDock->setObjectName("paletteDock");
    m_paletteDock->setWidget(m_paletteStack);
    addDockWidget(Qt::LeftDockWidgetArea, m_paletteDock);

    m_props = new PropertiesPanel(m_doc, m_data, this);
    auto *propDock = new QDockWidget(tr("Properties"), this);
    propDock->setObjectName("propertiesDock");
    propDock->setWidget(m_props);
    addDockWidget(Qt::RightDockWidgetArea, propDock);

    m_problems = new ProblemsPanel(m_doc, m_data, this);
    auto *probDock = new QDockWidget(tr("Problems"), this);
    probDock->setObjectName("problemsDock");
    probDock->setWidget(m_problems);
    addDockWidget(Qt::BottomDockWidgetArea, probDock);
    resizeDocks({m_paletteDock, propDock}, {300, 320}, Qt::Horizontal);
    resizeDocks({probDock}, {140}, Qt::Vertical);
}

void MainWindow::buildActions()
{
    // File
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New Map..."), QKeySequence::New, this, &MainWindow::newMap);
    file->addAction(tr("&Open..."), QKeySequence::Open, this, &MainWindow::open);
    m_recentMenu = file->addMenu(tr("Open &Recent"));
    rebuildRecentMenu();
    file->addSeparator();
    file->addAction(tr("&Save"), QKeySequence::Save, this, &MainWindow::save);
    file->addAction(tr("Save &As..."), QKeySequence::SaveAs, this, &MainWindow::saveAs);
    file->addAction(tr("&Export TEXTMAP..."), this, &MainWindow::exportText);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    // Edit
    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    QAction *undo = m_doc->undoStack()->createUndoAction(this, tr("&Undo"));
    undo->setShortcut(QKeySequence::Undo);
    QAction *redo = m_doc->undoStack()->createRedoAction(this, tr("&Redo"));
    redo->setShortcuts({QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::Key_Y)});
    edit->addAction(undo);
    edit->addAction(redo);
    edit->addSeparator();
    edit->addAction(tr("Select &All Things"), QKeySequence::SelectAll, this, [this] {
        if (m_view->mode() == EditMode::Triggers) {
            QSet<int> s;
            for (int i = 0; i < (int)m_doc->map().triggers.size(); ++i) s.insert(i);
            m_doc->selectTriggers(s);
        } else {
            setMode(EditMode::Things);
            QSet<int> s;
            for (int i = 0; i < (int)m_doc->map().things.size(); ++i) s.insert(i);
            m_doc->selectThings(s);
        }
    });
    edit->addAction(tr("&Delete Selection"), this, [this] { m_doc->deleteSelection(); });
    edit->addSeparator();
    edit->addAction(tr("Se&ttings..."), QKeySequence::Preferences, this, &MainWindow::settings);

    // View
    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->addAction(tr("Zoom &In"), QKeySequence::ZoomIn, this,
                    [this] { m_view->zoomBy(1.25, QPointF(m_view->width() / 2.0, m_view->height() / 2.0)); });
    view->addAction(tr("Zoom &Out"), QKeySequence::ZoomOut, this,
                    [this] { m_view->zoomBy(0.8, QPointF(m_view->width() / 2.0, m_view->height() / 2.0)); });
    view->addAction(tr("Zoom to &Fit"), QKeySequence(Qt::CTRL | Qt::Key_0), m_view, &MapView::zoomToFit);
    view->addSeparator();
    auto toggle = [&](const QString &name, bool MapView::*field, QKeySequence key = {}) {
        QAction *a = view->addAction(name);
        a->setCheckable(true);
        a->setChecked(m_view->*field);
        if (!key.isEmpty()) a->setShortcut(key);
        connect(a, &QAction::toggled, this, [this, field](bool on) {
            m_view->*field = on;
            m_view->update();
        });
    };
    toggle(tr("&Grid"), &MapView::showGrid, QKeySequence(Qt::Key_G));
    toggle(tr("&Textures"), &MapView::showTextures, QKeySequence(Qt::Key_T));
    toggle(tr("&Sprites"), &MapView::showSprites);
    toggle(tr("T&hings in every mode"), &MapView::showThings);
    toggle(tr("Tr&iggers in every mode"), &MapView::showTriggers);
    QMenu *skill = view->addMenu(tr("Show Things for S&kill"));
    auto *skillGroup = new QActionGroup(this);
    const QString skillNames[] = {tr("All"), tr("1 (Can I play, Daddy?)"), tr("2 (Don't hurt me)"),
                                  tr("3 (Bring 'em on!)"), tr("4 (I am Death incarnate!)")};
    for (int i = 0; i < 5; ++i) {
        QAction *a = skill->addAction(skillNames[i]);
        a->setCheckable(true);
        a->setChecked(i == 0);
        skillGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] {
            m_view->skillFilter = i;
            m_view->update();
        });
    }
    view->addSeparator();

    // Map
    QMenu *map = menuBar()->addMenu(tr("&Map"));
    map->addAction(tr("Map &Properties..."), QKeySequence(Qt::CTRL | Qt::Key_P), this, &MainWindow::mapProperties);
    map->addSeparator();
    map->addAction(tr("Auto-assign &Zones"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), this, [this] {
        int n = 0;
        m_doc->edit(tr("Auto-assign zones"), [&](Map &m) { n = autoZones(m, m_doc->currentPlane()); });
        statusBar()->showMessage(tr("%1 zone(s) assigned.").arg(n), 5000);
    });
    map->addAction(tr("Give Unassigned Cells the Current &Sector"), this, [this] {
        int s = m_view->currentSector;
        if (s < 0 || s >= (int)m_doc->map().sectors.size()) return;
        m_doc->edit(tr("Assign sector"), [&](Map &m) {
            for (Plane &p : m.planes)
                for (Cell &c : p.cells)
                    if (c.sector < 0) c.sector = s;
        });
    });
    map->addAction(tr("Remove &Unused Palette Entries"), this, [this] {
        int t = 0, s = 0, z = 0;
        m_doc->edit(tr("Remove unused palette entries"), [&](Map &m) {
            t = m.removeUnusedTiles();
            s = m.removeUnusedSectors();
            z = m.removeUnusedZones();
            if (m.zones.empty()) m.zones.push_back({});
        });
        statusBar()->showMessage(tr("Removed %1 tile(s), %2 sector(s), %3 zone(s).").arg(t).arg(s).arg(z), 5000);
    });
    map->addSeparator();
    map->addAction(tr("&Check for Problems"), QKeySequence(Qt::Key_F7), this, [this] { m_problems->refreshNow(); });
    QAction *test = map->addAction(tr("&Test Map in WolfArcade"), QKeySequence(Qt::Key_F5), this, &MainWindow::testMap);

    // Help
    QMenu *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&Controls"), QKeySequence::HelpContents, this, &MainWindow::showControls);
    help->addAction(tr("&About"), this, [this] {
        QMessageBox::about(this, tr("About WolfArcade Editor"),
                           tr("<b>WolfArcade Editor %1</b><br>A map editor for UWMF maps (WolfArcade / ECWolf).<br>"
                              "Built with Qt %2.")
                               .arg(QApplication::applicationVersion(), qVersion()));
    });

    // Toolbars
    QToolBar *modes = addToolBar(tr("Modes"));
    modes->setObjectName("modesToolbar");
    modes->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_modeGroup = new QActionGroup(this);
    for (int i = 0; i < 6; ++i) {
        QAction *a = modes->addAction(tr(kModeNames[i]));
        a->setCheckable(true);
        a->setShortcut(QKeySequence(Qt::Key_1 + i));
        a->setToolTip(tr("%1 (%2)").arg(tr(kModeTips[i])).arg(i + 1));
        m_modeGroup->addAction(a);
        m_modeActions << a;
        connect(a, &QAction::triggered, this, [this, i] { setMode(EditMode(i)); });
    }
    QToolBar *tools = addToolBar(tr("Tools"));
    tools->setObjectName("toolsToolbar");
    tools->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_toolGroup = new QActionGroup(this);
    struct T { const char *name; Qt::Key key; const char *tip; };
    const T toolDefs[] = {{"Pencil", Qt::Key_B, "Paint cell by cell (B)"},
                          {"Rectangle", Qt::Key_R, "Drag a rectangle (R). In Walls mode it draws a room outline; hold Ctrl for a solid block"},
                          {"Fill", Qt::Key_F, "Flood fill (F)"}};
    for (int i = 0; i < 3; ++i) {
        QAction *a = tools->addAction(tr(toolDefs[i].name));
        a->setCheckable(true);
        a->setShortcut(QKeySequence(toolDefs[i].key));
        a->setToolTip(tr(toolDefs[i].tip));
        a->setChecked(i == 0);
        m_toolGroup->addAction(a);
        m_toolActions << a;
        connect(a, &QAction::triggered, this, [this, i] { m_view->setTool(PaintTool(i)); });
    }
    QToolBar *run = addToolBar(tr("Run"));
    run->setObjectName("runToolbar");
    run->setToolButtonStyle(Qt::ToolButtonTextOnly);
    run->addAction(undo);
    run->addAction(redo);
    run->addSeparator();
    run->addAction(test);
}

void MainWindow::setMode(EditMode m)
{
    m_view->setMode(m);
    m_paletteStack->setCurrentIndex(int(m));
    m_paletteDock->setWindowTitle(tr("Palette: %1").arg(tr(kModeNames[int(m)])));
    if (int(m) < m_modeActions.size()) m_modeActions[int(m)]->setChecked(true);
    bool paint = m == EditMode::Tiles || m == EditMode::Sectors || m == EditMode::Zones || m == EditMode::Tags;
    for (QAction *a : m_toolActions) a->setEnabled(paint);
    if (m != EditMode::Things && m != EditMode::Triggers) m_doc->clearSelection();
    else if (m == EditMode::Things) m_doc->selectTriggers({}), m_doc->clearSelection();
}

void MainWindow::updateTitle()
{
    QString file = m_doc->filePath.isEmpty() ? tr("unsaved") : QFileInfo(m_doc->filePath).fileName();
    setWindowTitle(QStringLiteral("%1 [%2] - %3[*] - WolfArcade Editor")
                       .arg(QString::fromStdString(m_doc->map().name), m_doc->lumpName, file));
    setWindowModified(m_doc->isModified());
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
bool MainWindow::maybeSave()
{
    if (!m_doc->isModified()) return true;
    auto r = QMessageBox::warning(this, tr("Unsaved changes"), tr("The map has unsaved changes. Save them?"),
                                  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Save) return save();
    return r == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!maybeSave()) {
        e->ignore();
        return;
    }
    QSettings s;
    s.setValue("geometry", saveGeometry());
    s.setValue("windowState", saveState());
    e->accept();
}

void MainWindow::newMap()
{
    if (!maybeSave()) return;
    NewMapDialog d(this);
    if (d.exec() != QDialog::Accepted) return;
    NewMapOptions o = d.options();
    Map m = makeNewMap(o.width, o.height, o.classicPalette ? m_data->classicTilePalette() : std::vector<TileDef>{}, 0,
                       SectorDef{});
    m.name = o.name.toStdString();
    m_doc->filePath.clear();
    m_doc->lumpName = o.lump;
    m_doc->reset(m);
    updateTitle();
}

void MainWindow::open()
{
    if (!maybeSave()) return;
    QSettings s;
    QString path = QFileDialog::getOpenFileName(this, tr("Open Map"), s.value("lastDir").toString(),
                                                tr("Maps (*.wad *.WAD *.txt *.uwmf *.textmap);;All files (*)"));
    if (path.isEmpty()) return;
    openFile(path);
}

bool MainWindow::openFile(const QString &path, const QString &lumpIn)
{
    std::string text;
    QString lump = lumpIn;
    try {
        if (QFileInfo(path).suffix().compare("wad", Qt::CaseInsensitive) == 0) {
            Wad w = Wad::load(path.toStdString());
            auto names = w.mapNames();
            if (names.empty()) {
                QMessageBox::warning(this, tr("Open"), tr("%1 contains no UWMF maps (no TEXTMAP lump).").arg(path));
                return false;
            }
            if (lump.isEmpty()) {
                if (names.size() == 1) lump = QString::fromStdString(names[0]);
                else {
                    QStringList items;
                    for (auto &n : names) items << QString::fromStdString(n);
                    bool ok = false;
                    lump = QInputDialog::getItem(this, tr("Open"), tr("Map:"), items, 0, false, &ok);
                    if (!ok) return false;
                }
            }
            text = w.textmap(lump.toStdString());
        } else {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error(f.errorString().toStdString());
            text = f.readAll().toStdString();
            if (lump.isEmpty()) lump = "MAP01";
        }
        ParseResult r = parse(text);
        m_doc->filePath = path;
        m_doc->lumpName = lump.toUpper();
        m_doc->reset(r.map);
        addRecent(path);
        updateTitle();
        m_problems->refreshNow();
        if (!r.warnings.empty()) {
            QMessageBox box(QMessageBox::Information, tr("Opened with notes"),
                            tr("The map loaded, with %1 note(s) about things WolfArcade may not accept. "
                               "Saving writes them in the correct form.")
                                .arg(r.warnings.size()),
                            QMessageBox::Ok, this);
            QStringList lines;
            for (auto &w : r.warnings) lines << QString::fromStdString(w);
            box.setDetailedText(lines.join("\n"));
            box.exec();
        }
        statusBar()->showMessage(tr("Opened %1 (%2)").arg(QFileInfo(path).fileName(), m_doc->lumpName), 5000);
        return true;
    } catch (const std::exception &e) {
        QMessageBox::critical(this, tr("Open failed"), tr("Couldn't open %1:\n%2").arg(path, QString::fromUtf8(e.what())));
        return false;
    }
}

bool MainWindow::save()
{
    if (m_doc->filePath.isEmpty()) return saveAs();
    return writeTo(m_doc->filePath, m_doc->lumpName);
}

bool MainWindow::saveAs()
{
    QSettings s;
    QString start = m_doc->filePath.isEmpty()
                        ? QDir(s.value("lastDir", QDir::homePath()).toString()).filePath(m_doc->lumpName.toLower() + ".wad")
                        : m_doc->filePath;
    QString path = QFileDialog::getSaveFileName(this, tr("Save Map"), start,
                                                tr("WAD file (*.wad);;TEXTMAP text (*.txt *.uwmf)"), nullptr,
                                                QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += ".wad";
    if (QFileInfo::exists(path) && QFileInfo(path).suffix().compare("wad", Qt::CaseInsensitive) == 0) {
        // Saving into an existing WAD keeps its other lumps; say so.
        try {
            Wad w = Wad::load(path.toStdString());
            auto names = w.mapNames();
            bool replaces = std::find(names.begin(), names.end(), normalizeLumpName(m_doc->lumpName.toStdString())) != names.end();
            QString msg = replaces ? tr("%1 already has map %2. Replace it? (Other lumps in the WAD are kept.)")
                                   : tr("Add map %2 to the existing WAD %1? (Its other lumps are kept.)");
            if (QMessageBox::question(this, tr("Save"), msg.arg(QFileInfo(path).fileName(), m_doc->lumpName)) !=
                QMessageBox::Yes)
                return false;
        } catch (const std::exception &e) {
            if (QMessageBox::question(this, tr("Save"),
                                      tr("%1 exists but isn't a readable WAD (%2). Overwrite it?")
                                          .arg(path, QString::fromUtf8(e.what()))) != QMessageBox::Yes)
                return false;
            QFile::remove(path);
        }
    } else if (QFileInfo::exists(path)) {
        if (QMessageBox::question(this, tr("Save"), tr("Overwrite %1?").arg(path)) != QMessageBox::Yes) return false;
    }
    if (!writeTo(path, m_doc->lumpName)) return false;
    m_doc->filePath = path;
    addRecent(path);
    updateTitle();
    return true;
}

bool MainWindow::writeTo(const QString &path, const QString &lump)
{
    try {
        std::string text = write(m_doc->map());
        // Self-check: what we write must read back identically.
        ParseResult check = parse(text);
        if (!(check.map == m_doc->map()))
            throw std::runtime_error("internal check failed: the written map does not read back the same");
        if (QFileInfo(path).suffix().compare("wad", Qt::CaseInsensitive) == 0) {
            Wad w;
            if (QFileInfo::exists(path)) w = Wad::load(path.toStdString());
            w.putMap(lump.toStdString(), text);
            w.save(path.toStdString());
        } else {
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) throw std::runtime_error(f.errorString().toStdString());
            f.write(text.data(), qint64(text.size()));
        }
        m_doc->setClean();
        QSettings().setValue("lastDir", QFileInfo(path).absolutePath());
        m_problems->refreshNow();
        statusBar()->showMessage(tr("Saved %1 to %2").arg(lump, QFileInfo(path).fileName()), 5000);
        updateTitle();
        return true;
    } catch (const std::exception &e) {
        QMessageBox::critical(this, tr("Save failed"), tr("Couldn't save %1:\n%2").arg(path, QString::fromUtf8(e.what())));
        return false;
    }
}

void MainWindow::exportText()
{
    QString path = QFileDialog::getSaveFileName(this, tr("Export TEXTMAP"), m_doc->lumpName.toLower() + ".txt",
                                                tr("Text (*.txt)"));
    if (path.isEmpty()) return;
    QFile f(path);
    std::string text = write(m_doc->map());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(text.data(), qint64(text.size())) < 0)
        QMessageBox::critical(this, tr("Export failed"), f.errorString());
}

void MainWindow::addRecent(const QString &path)
{
    QSettings s;
    QStringList r = s.value("recent").toStringList();
    r.removeAll(path);
    r.prepend(path);
    while (r.size() > 10) r.removeLast();
    s.setValue("recent", r);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    const QStringList r = QSettings().value("recent").toStringList();
    for (const QString &p : r)
        m_recentMenu->addAction(p, this, [this, p] {
            if (maybeSave()) openFile(p);
        });
    m_recentMenu->setEnabled(!r.isEmpty());
}

// ---------------------------------------------------------------------------
void MainWindow::mapProperties()
{
    MapPropertiesDialog d(m_data, m_doc->map(), m_doc->lumpName, this);
    if (d.exec() != QDialog::Accepted) return;
    QString lump = m_doc->lumpName;
    m_doc->beginEdit(tr("Map properties"));
    bool changed = d.apply(m_doc->map(), lump);
    m_doc->endEdit();
    if (lump != m_doc->lumpName) {
        m_doc->lumpName = lump;
        statusBar()->showMessage(tr("The map will be saved as %1.").arg(lump), 5000);
    }
    if (changed) m_view->update();
    updateTitle();
}

void MainWindow::testMap()
{
    QString exe = m_settings.gameExecutable;
    if (exe.isEmpty() || !QFileInfo(exe).isExecutable()) {
        QMessageBox::information(this, tr("Test Map"), tr("Set the WolfArcade executable in Edit > Settings first."));
        settings();
        exe = m_settings.gameExecutable;
        if (exe.isEmpty() || !QFileInfo(exe).isExecutable()) return;
    }
    m_problems->refreshNow();
    if (m_problems->errorCount() > 0 &&
        QMessageBox::warning(this, tr("Test Map"), tr("The map has errors (see Problems). Test it anyway?"),
                             QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    // Always test a temporary copy so testing never touches the user's file.
    QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QString wadPath = QDir(dir).filePath("wolfarcade-editor-test.wad");
    try {
        Wad w;
        w.putMap(m_doc->lumpName.toStdString(), write(m_doc->map()));
        QFile::remove(wadPath);
        w.save(wadPath.toStdString());
    } catch (const std::exception &e) {
        QMessageBox::critical(this, tr("Test Map"), QString::fromUtf8(e.what()));
        return;
    }
    QStringList args{"--file", wadPath, "--tedlevel", m_doc->lumpName, "--nowait"};
    args += QProcess::splitCommand(m_settings.gameArgs);
    auto *proc = new QProcess(this);
    proc->setProgram(exe);
    proc->setArguments(args);
    proc->setWorkingDirectory(QFileInfo(exe).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus st) {
        QString out = QString::fromLocal8Bit(proc->readAll());
        proc->deleteLater();
        if (st != QProcess::NormalExit || code != 0) {
            QMessageBox box(QMessageBox::Warning, tr("Test Map"), tr("WolfArcade exited with code %1.").arg(code),
                            QMessageBox::Ok, this);
            box.setDetailedText(out.right(20000));
            box.exec();
        }
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        QMessageBox::critical(this, tr("Test Map"), tr("Couldn't start %1: %2").arg(proc->program(), proc->errorString()));
    });
    proc->start();
    statusBar()->showMessage(tr("Launched WolfArcade on %1").arg(m_doc->lumpName), 5000);
}

void MainWindow::settings()
{
    SettingsDialog d(m_settings, this);
    if (d.exec() != QDialog::Accepted) return;
    EditorSettings n = d.result();
    bool reload = n.vswapPath != m_settings.vswapPath || n.definitionsDir != m_settings.definitionsDir;
    m_settings = n;
    m_settings.save();
    if (reload) {
        reloadGameData();
        m_tiles->refresh(true);
        m_sectors->refresh(true);
        m_things->rebuild();
        m_problems->refreshNow();
        if (!m_data->warnings().isEmpty())
            QMessageBox::warning(this, tr("Game data"), m_data->warnings().join("\n"));
    }
}

void MainWindow::showControls()
{
    // A modeless, resizable window with scrolling text: the list is taller
    // than small screens, and it is handy to keep open while editing.
    if (auto *open = findChild<QDialog *>("controlsDialog")) {
        open->show();
        open->raise();
        open->activateWindow();
        return;
    }
    auto *dlg = new QDialog(this);
    dlg->setObjectName("controlsDialog");
    dlg->setWindowTitle(tr("Controls"));
    auto *lay = new QVBoxLayout(dlg);
    auto *text = new QTextBrowser(dlg);
    text->setOpenLinks(false);
    text->setHtml(
        tr("<h3>Navigation</h3>"
           "Mouse wheel: zoom · Middle-drag or Space+drag: pan · Arrow keys: pan · Ctrl+0: fit<br>"
           "<h3>Modes</h3>"
           "1 Walls · 2 Sectors · 3 Zones · 4 Tags · 5 Things · 6 Triggers<br>"
           "<h3>Painting (modes 1-4)</h3>"
           "Left: paint · Right: erase · Alt+click: pick from map<br>"
           "B pencil · R rectangle (walls: room outline, Ctrl: solid) · F flood fill<br>"
           "Door tiles turn to fit the corridor and get a Door_Open trigger automatically.<br>"
           "<h3>Things</h3>"
           "Click empty space: place · Click: select · Ctrl+click: add to selection · Drag: move (Shift: off-grid)<br>"
           "Drag on empty space: box select · Q/E: rotate · Del: delete · Right-click: menu<br>"
           "<h3>Triggers</h3>"
           "Click a cell: select its triggers · Click an empty cell: add from preset · Drag: move · Del: delete<br>"
           "<h3>Map</h3>"
           "Ctrl+Shift+Z: auto-assign zones · F7: check problems · F5: test in WolfArcade"));
    lay->addWidget(text);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    lay->addWidget(buttons);

    // Start at a comfortable size, but never larger than the screen allows.
    QSize size(620, 560);
    if (QScreen *s = screen()) size = size.boundedTo(s->availableGeometry().size() * 0.8);
    dlg->resize(size);
    dlg->show();
}
