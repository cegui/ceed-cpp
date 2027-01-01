#include "src/cegui/CEGUIProject.h"
#include "src/cegui/CEGUIProjectItem.h"
#include "src/ui/GuideLine.h"
#include "src/ui/NumericValueItem.h"
#include "src/ui/ResizableRectItem.h"
#include "src/ui/ResizingHandle.h"
#include "src/ui/StartPage.h"
#include "src/util/Settings.h"
#include "src/util/SettingsCategory.h"
#include "src/util/SettingsSection.h"
#include "src/util/SettingsEntry.h"
#include "QtnProperty/Utils/QtnRegExp.h"

#include <QAction>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

namespace
{

class TrackingGuideLine : public GuideLine
{
public:

    using GuideLine::GuideLine;

    int moveCount = 0;
    QPointF lastMovePos;

protected:

    virtual void onMoving(QPointF& newPos) override
    {
        ++moveCount;
        lastMovePos = newPos;
    }
};

class TrackingResizableRect : public ResizableRectItem
{
public:

    using ResizableRectItem::ResizableRectItem;

    QSizeF minSize{ 10.0, 20.0 };
    QSizeF maxSize{ 200.0, 150.0 };
    int moveStarts = 0;
    int moveFinishes = 0;
    int resizeStarts = 0;
    int resizeFinishes = 0;
    QPointF lastFinishedPos;
    QSizeF lastFinishedSize;

    virtual QSizeF getMinSize() const override { return minSize; }
    virtual QSizeF getMaxSize() const override { return maxSize; }
    ResizingHandle* getRightHandle() const { return rightEdgeHandle; }

    virtual void notifyMoveStarted() override { ++moveStarts; }
    virtual void notifyMoveFinished(QPointF newPos) override
    {
        ++moveFinishes;
        lastFinishedPos = newPos;
    }
    virtual void notifyResizeStarted() override { ++resizeStarts; }
    virtual void notifyResizeFinished(QPointF newPos, QSizeF newSize) override
    {
        ++resizeFinishes;
        lastFinishedPos = newPos;
        lastFinishedSize = newSize;
    }
};

} // namespace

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
        QVERIFY(!loaded.isModified());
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
        QCOMPARE(loadedFolder->text(), QString("HUD"));
        QCOMPARE(loadedFolder->rowCount(), 1);
        auto loadedNested = static_cast<CEGUIProjectItem*>(loadedFolder->child(0));
        QCOMPARE(loadedNested->getPath(), QString("layouts/Hud.layout"));

        QVERIFY(loaded.referencesFilePath(loaded.getAbsolutePathOf("layouts/Hud.layout")));
        QVERIFY(!loaded.referencesFilePath(loaded.getAbsolutePathOf("layouts/Missing.layout")));
        QVERIFY(!loaded.checkAllDirectories());
        for (const char* sub : { "imagesets", "fonts", "schemes", "looknfeel", "layouts", "xml_schemas" })
            QDir().mkpath(dir.filePath(QString("data/") + sub));
        QVERIFY(loaded.checkAllDirectories());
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

    void projectPathsAndResourceGroups()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        CEGUIProject project;
        project.filePath = dir.filePath("game.ceed");
        project.baseDirectory = "./assets";
        project.imagesetsPath = "./imagesets";
        project.fontsPath = "./fonts";
        project.schemesPath = "./schemes";
        project.looknfeelsPath = "./looknfeel";
        project.layoutsPath = "./layouts";
        project.xmlSchemasPath = "./xml_schemas";

        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("Menu.layout", "layouts")),
                 QDir::cleanPath(dir.filePath("assets/layouts/Menu.layout")));
        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("UI.imageset", "imagesets")),
                 QDir::cleanPath(dir.filePath("assets/imagesets/UI.imageset")));
        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("Main.font", "fonts")),
                 QDir::cleanPath(dir.filePath("assets/fonts/Main.font")));
        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("Theme.scheme", "schemes")),
                 QDir::cleanPath(dir.filePath("assets/schemes/Theme.scheme")));
        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("Theme.looknfeel", "looknfeels")),
                 QDir::cleanPath(dir.filePath("assets/looknfeel/Theme.looknfeel")));
        QCOMPARE(QDir::cleanPath(project.getResourceFilePath("Layout.xsd", "xml_schemas")),
                 QDir::cleanPath(dir.filePath("assets/xml_schemas/Layout.xsd")));
        QCOMPARE(project.getRelativePathOf(dir.filePath("assets/layouts/Menu.layout")), QString("layouts/Menu.layout"));
        QCOMPARE(project.getResourceFilePath("foo.txt", "unknown_group"), QString());

        // Existing files match through relative paths; missing files should not match each other
        QDir().mkpath(dir.filePath("assets/layouts"));
        const QString existingPath = dir.filePath("assets/layouts/Existing.layout");
        QFile existing(existingPath);
        QVERIFY(existing.open(QIODevice::WriteOnly));
        existing.close();

        auto existingItem = new CEGUIProjectItem(&project);
        existingItem->setType(CEGUIProjectItem::Type::File);
        existingItem->setPath("layouts/Existing.layout");
        project.appendRow(existingItem);

        auto missingItem = new CEGUIProjectItem(&project);
        missingItem->setType(CEGUIProjectItem::Type::File);
        missingItem->setPath("layouts/MissingA.layout");
        project.appendRow(missingItem);

        QVERIFY(project.referencesFilePath(dir.filePath("assets/layouts/../layouts/Existing.layout")));
        QVERIFY(project.referencesFilePath(dir.filePath("assets/layouts/MissingA.layout")));
        QVERIFY(!project.referencesFilePath(dir.filePath("assets/layouts/MissingB.layout")));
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

    void qtnRegExpCaptures()
    {
        // Trailing optional groups must keep their slot in capturedTexts() so QtnProperty parsers see captureCount() + 1 items
        QtnRegExp rx("^\\s*([a-z]+)(?:\\s*,\\s*(\\d+))?(?:\\s*,\\s*(\\d+))?\\s*$");

        QVERIFY(rx.exactMatch("alpha"));
        QCOMPARE(rx.capturedTexts().size(), 4);
        QCOMPARE(rx.capturedTexts().at(1), QString("alpha"));
        QCOMPARE(rx.capturedTexts().at(2), QString());
        QCOMPARE(rx.capturedTexts().at(3), QString());

        QVERIFY(rx.exactMatch("beta, 42"));
        QCOMPARE(rx.capturedTexts().size(), 4);
        QCOMPARE(rx.capturedTexts().at(1), QString("beta"));
        QCOMPARE(rx.capturedTexts().at(2), QString("42"));
        QCOMPARE(rx.capturedTexts().at(3), QString());

        // Anchored matching rejects trailing garbage
        QVERIFY(!rx.exactMatch("alpha, 1, 2 extra"));
        QVERIFY(rx.capturedTexts().isEmpty());

        QtnRegExp insensitive("color\\((\\w+)\\)", Qt::CaseInsensitive);
        QVERIFY(insensitive.exactMatch("COLOR(Red)"));
        QCOMPARE(insensitive.capturedTexts().at(1), QString("Red"));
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

        // Return accepts the edited value and restores template formatting
        scene.setFocusItem(item);
        QCOMPARE(item->toPlainText(), QString("25"));
        item->setPlainText("100");
        QKeyEvent returnPress(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(&scene, &returnPress);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toDouble(), 100.0);
        QCOMPARE(item->toPlainText(), QString("100.00%"));

        // Keypad Enter also accepts the edited value
        scene.setFocusItem(item);
        item->setPlainText("80");
        QKeyEvent enterPress(QEvent::KeyPress, Qt::Key_Enter, Qt::KeypadModifier);
        QApplication::sendEvent(&scene, &enterPress);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toDouble(), 80.0);

        // Non-numeric text is rejected and reverts to the previous value
        scene.setFocusItem(item);
        item->setPlainText("not-a-number");
        QKeyEvent badReturn(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(&scene, &badReturn);
        QCOMPARE(spy.count(), 0);
        QCOMPARE(item->toPlainText(), QString("80.00%"));

        // Escape discards the edited value
        scene.setFocusItem(item);
        item->setPlainText("99");
        QKeyEvent escPress(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&scene, &escPress);
        QCOMPARE(spy.count(), 0);
        QCOMPARE(item->toPlainText(), QString("80.00%"));
    }

    void guideLineConstraintsAndSilentMove()
    {
        QGraphicsScene scene(0.0, 0.0, 800.0, 600.0);

        auto horizontal = new TrackingGuideLine(true, nullptr, 1);
        scene.addItem(horizontal);
        QCOMPARE(horizontal->line(), QLineF(0.0, 0.0, 800.0, 0.0));

        horizontal->setPos(123.0, 250.0);
        QCOMPARE(horizontal->pos(), QPointF(0.0, 250.0));
        QCOMPARE(horizontal->moveCount, 1);

        horizontal->setPosSilent(0.0, 300.0);
        QCOMPARE(horizontal->pos(), QPointF(0.0, 300.0));
        QCOMPARE(horizontal->moveCount, 1);

        auto vertical = new TrackingGuideLine(false, nullptr, 1);
        scene.addItem(vertical);
        QCOMPARE(vertical->line(), QLineF(0.0, 0.0, 0.0, 600.0));

        vertical->setPos(410.0, 99.0);
        QCOMPARE(vertical->pos(), QPointF(410.0, 0.0));
        QCOMPARE(vertical->moveCount, 1);
    }

    void resizableRectItemConstraintsAndLifecycle()
    {
        QGraphicsScene scene(0.0, 0.0, 800.0, 600.0);
        auto item = new TrackingResizableRect();
        item->setPos(50.0, 60.0);
        item->setRect(0.0, 0.0, 100.0, 80.0);
        scene.addItem(item);

        // Enforces minimum and maximum dimensions when resizing
        const QRectF tooSmall = item->constrainResizeRect(QRectF(0.0, 0.0, 2.0, 5.0), QRectF(0.0, 0.0, 100.0, 80.0));
        QCOMPARE(tooSmall.width(), 10.0);
        QCOMPARE(tooSmall.height(), 20.0);

        const QRectF tooLarge = item->constrainResizeRect(QRectF(0.0, 0.0, 500.0, 400.0), QRectF(0.0, 0.0, 100.0, 80.0));
        QCOMPARE(tooLarge.width(), 200.0);
        QCOMPARE(tooLarge.height(), 150.0);

        // Move lifecycle notifies start and finish
        item->endMoving();
        item->moveStarts = 0;
        item->moveFinishes = 0;
        item->beginMoving();
        QVERIFY(item->moveInProgress());
        QPointF moveDelta(15.0, -10.0);
        item->performMoving(moveDelta, true);
        item->endMoving();
        QVERIFY(!item->moveInProgress());
        QCOMPARE(item->moveStarts, 1);
        QCOMPARE(item->moveFinishes, 1);
        QCOMPARE(item->pos(), QPointF(65.0, 50.0));
        QCOMPARE(item->rect().topLeft(), QPointF(0.0, 0.0));
        QCOMPARE(item->lastFinishedPos, QPointF(65.0, 50.0));

        // Resize lifecycle updates rect and notifies start and finish
        item->beginResizing(*item->getRightHandle());
        QVERIFY(item->resizeInProgress());
        item->performResizing(0.0, 0.0, 25.0, 10.0);
        item->endResizing();
        QVERIFY(!item->resizeInProgress());
        QCOMPARE(item->resizeStarts, 1);
        QCOMPARE(item->resizeFinishes, 1);
        QCOMPARE(item->rect().size(), QSizeF(125.0, 90.0));
        QCOMPARE(item->lastFinishedSize, QSizeF(125.0, 90.0));

        // Scale change counter-scales handles so handle thickness stays constant on screen
        item->onScaleChanged(2.0, 4.0);
        QCOMPARE(item->getRightHandle()->transform().m11(), 0.5);
        QCOMPARE(item->getRightHandle()->transform().m22(), 1.0);
    }

    void resizableRectItemDragThresholdOnSelect()
    {
        QGraphicsScene scene(0.0, 0.0, 800.0, 600.0);
        QGraphicsView view(&scene);
        view.resize(800, 600);
        view.show();

        auto item = new TrackingResizableRect();
        item->setFlags(item->flags() | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
        item->setPos(100.0, 100.0);
        item->setRect(0.0, 0.0, 100.0, 80.0);
        scene.addItem(item);
        item->endMoving();
        item->moveStarts = 0;

        // Small jitter during selection click should select without moving the item
        const QPoint startView = view.mapFromScene(150.0, 140.0);
        QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, startView);
        QVERIFY(item->isSelected());
        QTest::mouseMove(view.viewport(), startView + QPoint(2, 1));
        QCOMPARE(item->pos(), QPointF(100.0, 100.0));
        QCOMPARE(item->moveStarts, 0);

        // Exceeding startDragDistance() begins moving the item
        const int drag = QApplication::startDragDistance() + 10;
        QTest::mouseMove(view.viewport(), startView + QPoint(drag, 0));
        QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier, startView + QPoint(drag, 0));
        QVERIFY(item->pos().x() > 100.0);
        QVERIFY(item->moveStarts >= 1);
    }

    void startPageLoadedProjectAndRecentLists()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString existingProject = dir.filePath("My & <Game>.ceed");
        QFile file(existingProject);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();

        const QString deletedProject = dir.filePath("Deleted.ceed");

        QAction openAction("Open");
        StartPage page({ &openAction });

        auto loadedLabel = page.findChild<QLabel*>("loadedProject");
        QVERIFY(loadedLabel != nullptr);
        QCOMPARE(loadedLabel->text(), QString("No project loaded"));

        // Missing recent project should not be marked as loaded when no project is open
        page.setRecent({ deletedProject, existingProject }, {});
        const auto lists = page.findChildren<QListWidget*>();
        QCOMPARE(lists.size(), 2);
        QListWidget* projectsList = lists.at(0);
        QListWidget* filesList = lists.at(1);
        QCOMPARE(projectsList->count(), 2);
        QVERIFY(!projectsList->item(0)->text().contains("(loaded)"));
        QVERIFY(!projectsList->item(1)->text().contains("(loaded)"));
        QCOMPARE(filesList->count(), 1);
        QCOMPARE(filesList->item(0)->text(), QString("Nothing opened yet"));

        // Loading a project escapes HTML in the header and highlights only that entry
        page.setLoadedProject(existingProject);
        QVERIFY(loadedLabel->text().contains("My &amp; &lt;Game&gt;"));
        page.setRecent({ deletedProject, existingProject }, { dir.filePath("Main.layout") });
        QVERIFY(!projectsList->item(0)->text().contains("(loaded)"));
        QVERIFY(projectsList->item(1)->text().contains("(loaded)"));
        QVERIFY(projectsList->item(1)->font().bold());

        QSignalSpy projectSpy(&page, &StartPage::projectRequested);
        emit projectsList->itemClicked(projectsList->item(1));
        QTRY_COMPARE(projectSpy.count(), 1);
        QCOMPARE(projectSpy.takeFirst().at(0).toString(), existingProject);
    }

    void settingsApplyDiscardDefaultsAndPersist()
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
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "snap", true, "Snap", "", "checkbox"));
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "accent", QColor(10, 20, 30), "Accent", "", "colour"));
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "shortcut", QKeySequence("Ctrl+G"), "Shortcut", "", "keysequence"));

            auto gridEntry = settings.getEntry("layout/visual/grid_x");
            auto snapEntry = settings.getEntry("layout/visual/snap");
            auto accentEntry = settings.getEntry("layout/visual/accent");
            auto shortcutEntry = settings.getEntry("layout/visual/shortcut");
            QVERIFY(gridEntry && snapEntry && accentEntry && shortcutEntry);

            // Discard drops staged edits without emitting valueChanged
            QSignalSpy spy(gridEntry, &SettingsEntry::valueChanged);
            gridEntry->setEditedValue(64);
            QVERIFY(gridEntry->isModified());
            settings.discardChanges();
            QVERIFY(!gridEntry->isModified());
            QCOMPARE(gridEntry->value().toInt(), 16);
            QCOMPARE(spy.count(), 0);

            // Apply commits edited values across multiple types
            gridEntry->setEditedValue(32);
            snapEntry->setEditedValue(false);
            accentEntry->setEditedValue(QColor(200, 100, 50));
            shortcutEntry->setEditedValue(QKeySequence("Ctrl+Shift+G"));
            settings.applyChanges();
            QVERIFY(!gridEntry->isModified());
            QCOMPARE(gridEntry->value().toInt(), 32);
            QCOMPARE(spy.count(), 1);
            QCOMPARE(settings.getEntryValue("layout/visual/grid_x").toInt(), 32);
            QCOMPARE(settings.getEntryValue("layout/visual/snap").toBool(), false);
            QCOMPARE(settings.getEntryValue("layout/visual/accent").value<QColor>(), QColor(200, 100, 50));
            QCOMPARE(settings.getEntryValue("layout/visual/shortcut").value<QKeySequence>(), QKeySequence("Ctrl+Shift+G"));
            qsettings.sync();

            // Resetting back to defaultValue() marks modified until discarded or applied
            gridEntry->setEditedValue(gridEntry->defaultValue());
            QVERIFY(gridEntry->isModified());
            QCOMPARE(gridEntry->getLabel(), QString("* Grid X"));
            QCOMPARE(gridEntry->editedValue().toInt(), 16);
            settings.discardChanges();
            QCOMPARE(gridEntry->getLabel(), QString("Grid X"));

            // Numeric ranges clamp out-of-bounds edits and loaded values
            gridEntry->setRange(1, 64);
            gridEntry->setEditedValue(0);
            QCOMPARE(gridEntry->editedValue().toInt(), 1);
            gridEntry->setEditedValue(500);
            QCOMPARE(gridEntry->editedValue().toInt(), 64);
            settings.discardChanges();
        }

        // Verify persisted values load into a fresh Settings instance
        {
            QSettings qsettings(iniPath, QSettings::IniFormat);
            Settings settings(&qsettings);
            auto cat = settings.createCategory("layout", "Layout");
            auto sec = cat->createSection("visual", "Visual");
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "grid_x", 16, "Grid X", "", "int"));
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "snap", true, "Snap", "", "checkbox"));
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "accent", QColor(10, 20, 30), "Accent", "", "colour"));
            sec->addEntry(std::make_unique<SettingsEntry>(*sec, "shortcut", QKeySequence("Ctrl+G"), "Shortcut", "", "keysequence"));
            settings.load();

            QCOMPARE(settings.getEntryValue("layout/visual/grid_x").toInt(), 32);
            QCOMPARE(settings.getEntryValue("layout/visual/snap").toBool(), false);
            QCOMPARE(settings.getEntryValue("layout/visual/accent").value<QColor>(), QColor(200, 100, 50));
            QCOMPARE(settings.getEntryValue("layout/visual/shortcut").value<QKeySequence>(), QKeySequence("Ctrl+Shift+G"));
        }
    }
};

QTEST_MAIN(TestCEED)
#include "test_ceed.moc"
