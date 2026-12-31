#include "src/ui/CommandPalette.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include <qboxlayout.h>
#include <qevent.h>
#include <qlineedit.h>
#include <qlistwidget.h>
#include <qpainter.h>
#include <qsettings.h>
#include <qstyleditemdelegate.h>
#include <algorithm>

static const QString recentCommandsKey = "commandPalette/recent";
constexpr int maxResults = 100;
constexpr int maxRecentCommands = 8;
constexpr int detailRole = Qt::UserRole + 1;

class CommandDelegate : public QStyledItemDelegate
{
public:

    using QStyledItemDelegate::QStyledItemDelegate;

    virtual void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const QString detail = index.data(detailRole).toString();
        QStyleOptionViewItem background(option);
        initStyleOption(&background, index);
        const int detailWidth = std::min(option.rect.width() / 2, option.fontMetrics.horizontalAdvance(detail) + 16);
        background.text = option.fontMetrics.elidedText(background.text, Qt::ElideMiddle, option.rect.width() - detailWidth - 40);
        const QWidget* widget = option.widget;
        (widget ? widget->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &background, painter, widget);

        const bool isSelected = option.state & QStyle::State_Selected;
        painter->setPen(option.palette.color(isSelected ? QPalette::Active : QPalette::Disabled, isSelected ? QPalette::HighlightedText : QPalette::Text));
        const QRect detailRect(option.rect.right() - detailWidth, option.rect.top(), detailWidth - 8, option.rect.height());
        painter->drawText(detailRect, Qt::AlignRight | Qt::AlignVCenter, option.fontMetrics.elidedText(detail, Qt::ElideMiddle, detailRect.width()));
    }

    virtual QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        return QSize(QStyledItemDelegate::sizeHint(option, index).width(), option.fontMetrics.height() + 12);
    }
};

CommandPalette::CommandPalette(std::vector<Command>&& commands, QWidget* parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint)
    , _commands(std::move(commands))
    , _recent(qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->value(recentCommandsKey).toStringList())
{
    setObjectName("CommandPalette");

    _edit = new QLineEdit(this);
    _edit->setPlaceholderText("Search for a command, file or widget");
    _edit->addAction(QIcon(":/icons/actions/search.png"), QLineEdit::LeadingPosition);
    _edit->installEventFilter(this);

    _list = new QListWidget(this);
    _list->setItemDelegate(new CommandDelegate(_list));
    _list->setIconSize(QSize(18, 18));
    _list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    _list->setFocusPolicy(Qt::NoFocus);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->addWidget(_edit);
    layout->addWidget(_list);

    connect(_edit, &QLineEdit::textChanged, this, &CommandPalette::updateList);
    connect(_edit, &QLineEdit::returnPressed, this, [this]() { if (_list->currentItem()) accept(); });
    connect(_list, &QListWidget::itemClicked, this, &QDialog::accept);

    updateList();
}

const CommandPalette::Command* CommandPalette::choose()
{
    const QWidget* window = parentWidget();
    resize(std::min(640, window->width() - 40), std::min(420, window->height() - 80));
    move(window->mapToGlobal(QPoint((window->width() - width()) / 2, 60)));
    _edit->setFocus();

    if (exec() != QDialog::Accepted || !_list->currentItem()) return nullptr;

    const Command& command = _commands[_list->currentItem()->data(Qt::UserRole).toUInt()];
    _recent.removeAll(command.text);
    _recent.prepend(command.text);
    qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->setValue(recentCommandsKey, _recent.mid(0, maxRecentCommands));
    return &command;
}

void CommandPalette::updateList()
{
    const QStringList words = _edit->text().split(' ', Qt::SkipEmptyParts);

    // Lower is better: position of the first word, recently used commands first
    std::vector<std::pair<int, size_t>> results;
    for (size_t i = 0; i < _commands.size(); ++i)
    {
        const QString& text = _commands[i].text;
        if (!std::all_of(words.cbegin(), words.cend(), [&text](const QString& word) { return text.contains(word, Qt::CaseInsensitive); }))
            continue;

        const auto recentIndex = _recent.indexOf(text);
        int score = (recentIndex >= 0) ? static_cast<int>(recentIndex) - 1000 : 0;
        if (!words.empty())
        {
            const auto pos = text.indexOf(words.front(), 0, Qt::CaseInsensitive);
            const bool startsWord = (pos == 0 || !text[pos - 1].isLetterOrNumber());
            score += (startsWord ? 0 : 5000) + static_cast<int>(std::min<qsizetype>(text.length(), 900)); // short names are closer matches
        }
        results.emplace_back(score, i);
    }
    std::stable_sort(results.begin(), results.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (results.size() > maxResults) results.resize(maxResults);

    _list->clear();
    for (const auto& result : results)
    {
        const Command& command = _commands[result.second];
        auto item = new QListWidgetItem(command.icon, command.text, _list);
        item->setData(Qt::UserRole, static_cast<uint>(result.second));
        item->setData(detailRole, command.detail);
    }
    _list->setCurrentRow(0);
}

// The arrow keys move the selection while the text field keeps the focus
bool CommandPalette::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == _edit && event->type() == QEvent::KeyPress)
    {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown)
        {
            QApplication::sendEvent(_list, event);
            return true;
        }
    }
    return QDialog::eventFilter(obj, event);
}
