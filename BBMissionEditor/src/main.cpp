#include "editor_window.h"
#include "local_server.h"
#include "stdio_server.h"
#include <iostream>

int main(int argc, char **argv)
{
    bool bridge = false;
    for (int i = 1; i < argc; ++i)
        bridge |= QByteArray(argv[i]) == "--mcp-stdio";
    std::unique_ptr<QCoreApplication> application;
    if (bridge)
        application = std::make_unique<QCoreApplication>(argc, argv);
    else
        application = std::make_unique<QApplication>(argc, argv);
    auto &app = *application;
    QCoreApplication::setOrganizationName("BBTools");
    QCoreApplication::setApplicationName("BBMissionEditor");
    QCoreApplication::setApplicationVersion("0.1");
    QCommandLineParser parser;
    parser.setApplicationDescription("Native Beasts & Bumpkins mission editor");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(
        {"game-dir", "Folder containing beasts.exe, video.box and missions.box", "folder"});
    parser.addOption(
        {"screenshot", "Write a screenshot and exit (for visual verification)", "filename"});
    parser.addOption({"mcp-stdio", "Connect stdin/stdout MCP to an editor enabled through Tools"});
    parser.addOption({"mcp-listen", "Explicitly enable the local MCP server in this editor"});
    parser.addOption({"checks", "Open the mission checks panel"});
    parser.addOption({"scripts", "Open the mission scripts panel"});
    parser.addOption({"smoke", "Load the mission, print a JSON report and exit"});
    parser.addPositionalArgument("mission", "MIS file or campaign name such as M1.MIS",
                                 "[mission]");
    parser.process(app);
    if (bridge)
    {
        if (parser.isSet("smoke") || parser.isSet("screenshot") || parser.isSet("mcp-listen"))
        {
            std::cerr << "--mcp-stdio cannot be combined with host or verification modes\n";
            return 1;
        }
        return bbmission::runLocalMcpBridge();
    }
    QApplication::setWindowIcon(QIcon(":/icons/bbmissioneditor.png"));
    // Automated runs must not touch the user's window or game-folder preferences.
    std::unique_ptr<QTemporaryDir> temporarySettings;
    if (parser.isSet("smoke") || parser.isSet("screenshot"))
    {
        temporarySettings = std::make_unique<QTemporaryDir>();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporarySettings->path());
    }
    QApplication::setStyle("Fusion");
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#2b3038"));
    palette.setColor(QPalette::WindowText, QColor("#e2e7ed"));
    palette.setColor(QPalette::Base, QColor("#20252c"));
    palette.setColor(QPalette::AlternateBase, QColor("#272d35"));
    palette.setColor(QPalette::Text, QColor("#e2e7ed"));
    palette.setColor(QPalette::PlaceholderText, QColor("#8a929c"));
    palette.setColor(QPalette::Button, QColor("#343b45"));
    palette.setColor(QPalette::ButtonText, QColor("#e2e7ed"));
    palette.setColor(QPalette::Highlight, QColor("#42688c"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::ToolTipBase, QColor("#343b45"));
    palette.setColor(QPalette::ToolTipText, QColor("#e2e7ed"));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#8a929c"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#8a929c"));
    QApplication::setPalette(palette);
    bbmission::EditorWindow window;
    try
    {
        if (parser.isSet("game-dir"))
            window.setGameDirectory(parser.value("game-dir"));
        if (!parser.positionalArguments().isEmpty())
            window.openMission(parser.positionalArguments().first());
        if ((parser.isSet("smoke") || parser.isSet("screenshot")) && !window.hasMission())
            throw std::runtime_error("A mission is required for verification");
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    window.show();
    if (parser.isSet("mcp-listen") && !window.setMcpEnabled(true))
        return 1;
    if (!parser.isSet("smoke") && !parser.isSet("screenshot") && !parser.isSet("mcp-stdio"))
        window.enableRecovery(
            QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                .filePath("recovery"));
    if (parser.isSet("scripts"))
        window.findChild<QAction *>("missionScriptsAction")->trigger();
    if (parser.isSet("checks"))
        window.findChild<QAction *>("missionChecksAction")->trigger();
    if (parser.isSet("smoke") || parser.isSet("screenshot"))
    {
        QTimer::singleShot(
            400, &window,
            [&]
            {
                bool ok = true;
                if (parser.isSet("screenshot"))
                {
                    window.mapView()->setZoom(0.7);
                    window.mapView()->selectObject(9);
                    ok = window.grab().save(parser.value("screenshot"));
                }
                std::cout
                    << QJsonDocument(window.report()).toJson(QJsonDocument::Compact).constData()
                    << '\n';
                app.exit(ok ? 0 : 2);
            });
    }
    return app.exec();
}
