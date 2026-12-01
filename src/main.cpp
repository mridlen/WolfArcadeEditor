// WolfArcade Editor - a map editor for UWMF maps.
#include "Uwmf.h"
#include "Wad.h"
#include "Tools.h"
#include "res/GameData.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
#include <QStyleFactory>
#include <QTimer>

#include <cstdio>

// --check FILE[:LUMP]: parse a map, validate it, and verify a write/read round
// trip without opening a window.  Exit code 0 = OK.
static int runCheck(const QString &arg, const EditorSettings &settings)
{
    QString path = arg, lump;
    int colon = arg.lastIndexOf(':');
    if (colon > 1) {
        path = arg.left(colon);
        lump = arg.mid(colon + 1);
    }
    try {
        std::string text;
        if (QFileInfo(path).suffix().compare("wad", Qt::CaseInsensitive) == 0) {
            uwmf::Wad w = uwmf::Wad::load(path.toStdString());
            auto names = w.mapNames();
            if (names.empty()) throw std::runtime_error("no maps in WAD");
            text = w.textmap(lump.isEmpty() ? names[0] : lump.toStdString());
        } else {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error("cannot open file");
            text = f.readAll().toStdString();
        }
        uwmf::ParseResult r = uwmf::parse(text);
        for (auto &w : r.warnings) std::printf("note: %s\n", w.c_str());
        GameData data;
        data.load(settings.definitionsDir, settings.vswapPath);
        uwmf::ValidationContext ctx;
        ctx.knownThingTypes = data.knownThingTypes();
        ctx.knownTextures = data.knownTextures();
        int errors = 0;
        for (auto &p : uwmf::validate(r.map, ctx)) {
            const char *sev = p.severity == uwmf::Problem::Error ? "error" : p.severity == uwmf::Problem::Warning ? "warning" : "info";
            std::printf("%s: %s\n", sev, p.message.c_str());
            errors += p.severity == uwmf::Problem::Error;
        }
        uwmf::ParseResult again = uwmf::parse(uwmf::write(r.map));
        if (!(again.map == r.map)) {
            std::printf("error: write/read round trip changed the map\n");
            return 2;
        }
        std::printf("%s: %dx%d, %zu tiles, %zu sectors, %zu zones, %zu things, %zu triggers\n",
                    r.map.name.c_str(), r.map.width, r.map.height, r.map.tiles.size(), r.map.sectors.size(),
                    r.map.zones.size(), r.map.things.size(), r.map.triggers.size());
        return errors ? 1 : 0;
    } catch (const std::exception &e) {
        std::printf("error: %s\n", e.what());
        return 2;
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("WolfArcadeEditor");
    QApplication::setOrganizationName("WolfArcade");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setApplicationDisplayName("WolfArcade Editor");

    QCommandLineParser cli;
    cli.setApplicationDescription("Map editor for WolfArcade UWMF maps");
    cli.addHelpOption();
    cli.addVersionOption();
    QCommandLineOption check("check", "Validate a map file (FILE or FILE.wad:MAP01) and exit.", "file");
    QCommandLineOption lumpOpt("map", "Map lump to open from a WAD.", "lump");
    cli.addOption(check);
    QCommandLineOption shot("screenshot", "Save a screenshot of the window to FILE and exit (for testing).", "file");
    QCommandLineOption modeOpt("mode", "Start in edit mode 1-6 (for testing).", "n");
    cli.addOption(lumpOpt);
    cli.addOption(shot);
    cli.addOption(modeOpt);
    cli.addPositionalArgument("file", "Map to open (.wad or TEXTMAP text).");
    cli.process(app);

    EditorSettings settings = EditorSettings::load();
    if (cli.isSet(check)) return runCheck(cli.value(check), settings);

    if (QStyleFactory::keys().contains("Fusion")) app.setStyle(QStyleFactory::create("Fusion"));

    GameData data;
    MainWindow w(&data);
    w.show();
    if (!cli.positionalArguments().isEmpty()) w.openFile(cli.positionalArguments().first(), cli.value(lumpOpt));
    if (cli.isSet(modeOpt)) w.setModeIndex(cli.value(modeOpt).toInt() - 1);
    if (cli.isSet(shot)) {
        QString out = cli.value(shot);
        QTimer::singleShot(800, &w, [&w, out] {
            w.grab().save(out);
            QApplication::quit();
        });
    }
    return app.exec();
}
