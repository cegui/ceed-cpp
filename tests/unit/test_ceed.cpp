#include "src/cegui/CEGUIProject.h"
#include "src/cegui/CEGUIProjectItem.h"
#include "src/ui/NumericValueItem.h"
#include "src/util/Settings.h"
#include "src/util/SettingsCategory.h"
#include "src/util/SettingsSection.h"
#include "src/util/SettingsEntry.h"

#include <QDir>
#include <QFile>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

class TestCEED : public QObject
{
    Q_OBJECT

private slots:

    void projectSaveLoadRoundtrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString projectPath = dir.filePath("demo.ceed");

        CEGUIProject saved;
        saved.filePath = projectPath;
        saved.baseDirectory = "./data";
        saved.layoutsPath = "./layouts";
        saved.setDefaultResolution("1920x1080");

        auto rootFile = new CEGUIProjectItem(&saved);
        rootFile->setType(CEGUIProjectItem::Type::File);
        rootFile->setPath("layouts/Main.layout");
        saved.appendRow(rootFile);

        auto folder = new CEGUIProjectItem(&saved);
        folder->setType(CEGUIProjectItem::Type::Folder);
        folder->setPath("HUD");
        auto nestedFile = new CEGUIProjectItem(&saved);
        nestedFile->setType(CEGUIProjectItem::Type::File);
        nestedFile->setPath("layouts/Hud.layout");
        folder->appendRow(nestedFile);
        saved.appendRow(folder);

        QVERIFY(saved.save());
        QVERIFY(!saved.isModified());
        QVERIFY(!saved.uuid.isNull());

        CEGUIProject loaded;
        QVERIFY(loaded.loadFromFile(projectPath));
        QCOMPARE(loaded.uuid, saved.uuid);
        QCOMPARE(loaded.getDefaultResolution(), QSize(1920, 1080));
        QCOMPARE(loaded.getDefaultResolutionString(), QString("1920x1080"));
        QCOMPARE(loaded.baseDirectory, QString("data"));
        QCOMPARE(loaded.layoutsPath, QString("layouts"));
        QCOMPARE(loaded.rowCount(), 2);

        auto loadedFile = static_cast<CEGUIProjectItem*>(loaded.item(0));
        QCOMPARE(loadedFile->getType(), CEGUIProjectItem::Type::File);
        QCOMPARE(loadedFile->getPath(), QString("layouts/Main.layout"));

        auto loadedFolder = static_cast<CEGUIProjectItem*>(loaded.item(1));
        QCOMPARE(loadedFolder->getType(), CEGUIProjectItem::Type::Folder);
        QCOMPARE(loadedFolder->getPath(), QString("HUD"));
        QCOMPARE(loadedFolder->rowCount(), 1);
        auto loadedNested = static_cast<CEGUIProjectItem*>(loadedFolder->child(0));
        QCOMPARE(loadedNested->getPath(), QString("layouts/Hud.layout"));

        QVERIFY(loaded.referencesFilePath(loaded.getAbsolutePathOf("layouts/Hud.layout")));
        QVERIFY(!loaded.referencesFilePath(loaded.getAbsolutePathOf("layouts/Missing.layout")));
    }

    void projectMissingUuidMarksModified()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString projectPath = dir.filePath("legacy.ceed");
        QFile file(projectPath);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("<Project version=\"1\" CEGUIVersion=\"0.8\" baseDirectory=\"./\"/>");
        file.close();

        CEGUIProject project;
        QVERIFY(project.loadFromFile(projectPath));
        QVERIFY(!project.uuid.isNull());
        QVERIFY(project.isModified());

        const QUuid generatedUuid = project.uuid;
        QVERIFY(project.save());
        QVERIFY(!project.isModified());

        CEGUIProject reloaded;
        QVERIFY(reloaded.loadFromFile(projectPath));
        QCOMPARE(reloaded.uuid, generatedUuid);
        QVERIFY(!reloaded.isModified());
    }

    void projectPaths()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        CEGUIProject project;
        project.filePath = dir.filePath("game.ceed");
        project.baseDirectory = "./assets";
        project.layoutsPath = "./layouts";
        project.imagesetsPath = "./imagesets";

        const QString expectedLayout = QDir::cleanPath(dir.filePath("assets/layouts/Menu.layout"));
        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("Menu.layout", "layouts")), expectedLayout);
        QCOMPARE(project.getRelativePathOf(expectedLayout), QString("layouts/Menu.layout"));
        QCOMPARE(project.getResourceFilePath("foo.txt", "unknown_group"), QString());
    }

    void projectResolution_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QSize>("expected");

        QTest::newRow("hd") << "1280x720" << QSize(1280, 720);
        QTest::newRow("4k") << "3840x2160" << QSize(3840, 2160);
        QTest::newRow("missing-separator") << "invalid" << QSize(1280, 720);
    }

    void projectResolution()
    {
        QFETCH(QString, input);
        QFETCH(QSize, expected);

        CEGUIProject project;
        project.setDefaultResolution("1280x720");
        project.setDefaultResolution(input);
        QCOMPARE(project.getDefaultResolution(), expected);
    }

    void numericValueItemKeys()
    {
        QGraphicsScene scene;
        QGraphicsView view(&scene);
        auto item = new NumericValueItem();
        item->setPrecision(2);
        item->setTextTemplate("%1%");
        item->setValue(25.0);
        scene.addItem(item);
        QEvent activate(QEvent::WindowActivate);
        QApplication::sendEvent(&scene, &activate);

        QSignalSpy spy(item, &NumericValueItem::valueChanged);

        // Return accepts the edited value
        scene.setFocusItem(item);
        item->setPlainText("42.5");
        QKeyEvent returnPress(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(&scene, &returnPress);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toDouble(), 42.5);

        // Keypad Enter also accepts the edited value
        scene.setFocusItem(item);
        item->setPlainText("80");
        QKeyEvent enterPress(QEvent::KeyPress, Qt::Key_Enter, Qt::KeypadModifier);
        QApplication::sendEvent(&scene, &enterPress);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toDouble(), 80.0);

        // Escape discards the edited value
        scene.setFocusItem(item);
        item->setPlainText("99");
        QKeyEvent escPress(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&scene, &escPress);
        QCOMPARE(spy.count(), 0);
        QCOMPARE(item->toPlainText(), QString("80.00%"));
    }

    void settingsApplyAndPersist()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString iniPath = dir.filePath("ceed.ini");

        {
            QSettings qsettings(iniPath, QSettings::IniFormat);
            Settings settings(&qsettings);
            auto cat = settings.createCategory("layout", "Layout");
            auto sec = cat->createSection("visual", "Visual");
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "grid_x", 16, "Grid X", "", "int"));

            auto entry = settings.getEntry("layout/visual/grid_x");
            QVERIFY(entry != nullptr);
            QCOMPARE(entry->value().toInt(), 16);

            QSignalSpy spy(entry, &SettingsEntry::valueChanged);
            entry->setEditedValue(32);
            QVERIFY(entry->isModified());
            QCOMPARE(entry->value().toInt(), 16);

            settings.applyChanges();
            QVERIFY(!entry->isModified());
            QCOMPARE(entry->value().toInt(), 32);
            QCOMPARE(spy.count(), 1);
            QCOMPARE(settings.getEntryValue("layout/visual/grid_x").toInt(), 32);
            qsettings.sync();
        }

        // Verify persisted value loads into a fresh Settings instance
        {
            QSettings qsettings(iniPath, QSettings::IniFormat);
            Settings settings(&qsettings);
            auto cat = settings.createCategory("layout", "Layout");
            auto sec = cat->createSection("visual", "Visual");
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "grid_x", 16, "Grid X", "", "int"));
            settings.load();

            QCOMPARE(settings.getEntryValue("layout/visual/grid_x").toInt(), 32);
        }
    }
};

QTEST_MAIN(TestCEED)
#include "test_ceed.moc"
