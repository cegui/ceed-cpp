#ifndef STARTPAGE_H
#define STARTPAGE_H

#include <qwidget.h>

class QListWidget;
class QLabel;

// Shown instead of the editor tabs when no file is open
class StartPage : public QWidget
{
    Q_OBJECT

public:

    StartPage(const QList<QAction*>& actions, QWidget* parent = nullptr);

    void setLoadedProject(const QString& path);
    void setRecent(const QStringList& projects, const QStringList& files);

signals:

    void projectRequested(const QString& path);
    void fileRequested(const QString& path);

protected:

    QLabel* _loadedProject = nullptr;
    QString _loadedProjectPath;
    QListWidget* _projects = nullptr;
    QListWidget* _files = nullptr;
};

#endif // STARTPAGE_H
