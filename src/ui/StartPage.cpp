#include "src/ui/StartPage.h"
#include <qaction.h>
#include <qboxlayout.h>
#include <qfileinfo.h>
#include <qdir.h>
#include <qlabel.h>
#include <qlistwidget.h>
#include <qtoolbutton.h>

static QListWidget* addRecentList(QBoxLayout* layout, const QString& title)
{
    auto column = new QVBoxLayout();
    column->addWidget(new QLabel("<b>" + title + "</b>"));
    auto list = new QListWidget();
    list->setFrameShape(QFrame::NoFrame);
    list->setIconSize(QSize(20, 20));
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideMiddle);
    column->addWidget(list);
    layout->addLayout(column, 1);
    return list;
}

static void fillRecentList(QListWidget* list, const QStringList& paths, const QIcon& icon)
{
    list->clear();
    for (const QString& path : paths)
    {
        const QFileInfo info(path);
        auto item = new QListWidgetItem(icon, info.fileName() + "\n" + QDir::toNativeSeparators(info.path()), list);
        item->setData(Qt::UserRole, path);
        item->setToolTip(QDir::toNativeSeparators(path));
    }
    if (paths.empty())
        (new QListWidgetItem("Nothing opened yet", list))->setFlags(Qt::NoItemFlags);
}

StartPage::StartPage(const QList<QAction*>& actions, QWidget* parent)
    : QWidget(parent)
{
    auto content = new QWidget(this);
    content->setMaximumWidth(860);

    auto outerLayout = new QHBoxLayout(this);
    outerLayout->addStretch(1);
    outerLayout->addWidget(content, 20);
    outerLayout->addStretch(1);

    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 32, 16, 16);
    layout->setSpacing(16);

    auto title = new QLabel("CEGUI Unified Editor");
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 8);
    title->setFont(titleFont);
    layout->addWidget(title);

    _loadedProject = new QLabel();
    _loadedProject->setObjectName("loadedProject");
    _loadedProject->setWordWrap(true);
    layout->addWidget(_loadedProject);
    setLoadedProject(QString());

    auto buttons = new QHBoxLayout();
    for (QAction* action : actions)
    {
        auto button = new QToolButton();
        button->setDefaultAction(action);
        button->setIconSize(QSize(28, 28));
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setAutoRaise(true);
        button->setMinimumSize(96, 72);
        buttons->addWidget(button);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);

    auto lists = new QHBoxLayout();
    lists->setSpacing(16);
    _projects = addRecentList(lists, "Recent projects");
    _files = addRecentList(lists, "Recent files");
    layout->addLayout(lists, 1);

    // Opening can hide this page and refill the lists so wait until the click is handled
    connect(_projects, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) { emit projectRequested(item->data(Qt::UserRole).toString()); }, Qt::QueuedConnection);
    connect(_files, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) { emit fileRequested(item->data(Qt::UserRole).toString()); }, Qt::QueuedConnection);
}

// Shows the project in the header or indicates no project is loaded if path is empty
void StartPage::setLoadedProject(const QString& path)
{
    _loadedProjectPath = path;
    if (path.isEmpty())
        _loadedProject->setText("No project loaded");
    else
        _loadedProject->setText(QString("Loaded project: <b>%1</b><br>%2").arg(
            QFileInfo(path).completeBaseName().toHtmlEscaped(), QDir::toNativeSeparators(path).toHtmlEscaped()));
}

static bool sameFilePath(const QString& a, const QString& b)
{
    if (a.isEmpty() || b.isEmpty()) return false;
    if (QDir::cleanPath(a) == QDir::cleanPath(b)) return true;
    const QFileInfo infoA(a), infoB(b);
    return infoA.exists() && infoB.exists() && infoA == infoB;
}

void StartPage::setRecent(const QStringList& projects, const QStringList& files)
{
    fillRecentList(_projects, projects, QIcon(":/icons/project_items/folder.png"));
    for (int i = 0; i < _projects->count(); ++i)
    {
        auto item = _projects->item(i);
        const QString path = item->data(Qt::UserRole).toString();
        if (!sameFilePath(path, _loadedProjectPath)) continue;

        QFont font = item->font();
        font.setBold(true);
        item->setFont(font);
        item->setText(QFileInfo(path).fileName() + " (loaded)\n" + QDir::toNativeSeparators(QFileInfo(path).path()));
    }
    fillRecentList(_files, files, QIcon(":/icons/project_items/layout.png"));
}
