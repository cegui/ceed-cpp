#ifndef COMMANDPALETTE_H
#define COMMANDPALETTE_H

#include <qdialog.h>
#include <qicon.h>
#include <functional>
#include <vector>

class QLineEdit;
class QListWidget;

// Finds actions, files and widgets by typing a part of their name
class CommandPalette : public QDialog
{
    Q_OBJECT

public:

    struct Command
    {
        QString text;
        QString detail; // shown on the right, e.g. the shortcut
        QIcon icon;
        std::function<void()> run;
    };

    CommandPalette(std::vector<Command>&& commands, QWidget* parent);

    // Returns the chosen command or nullptr
    const Command* choose();

protected:

    virtual bool eventFilter(QObject* obj, QEvent* event) override;

    void updateList();

    std::vector<Command> _commands;
    QStringList _recent;
    QLineEdit* _edit = nullptr;
    QListWidget* _list = nullptr;
};

#endif // COMMANDPALETTE_H
