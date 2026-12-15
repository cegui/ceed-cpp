#include "src/ui/XMLSyntaxHighlighter.h"
#include "src/Application.h"

XMLSyntaxHighlighter::XMLSyntaxHighlighter(QObject* parent)
    : QSyntaxHighlighter(parent)
{
    init();
}

XMLSyntaxHighlighter::XMLSyntaxHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
    init();
}

void XMLSyntaxHighlighter::init()
{
    rebuildRules();
    if (auto app = qobject_cast<Application*>(qApp))
    {
        connect(app, &Application::themeChanged, this, [this]()
        {
            rebuildRules();
            rehighlight();
        });
    }
}

void XMLSyntaxHighlighter::rebuildRules()
{
    highlightingRules.clear();

    const auto* app = qobject_cast<Application*>(qApp);
    const bool isDark = app && app->isDarkTheme();

    QTextCharFormat keywordFormat;
    keywordFormat.setFontWeight(QFont::Bold);
    keywordFormat.setForeground(isDark ? QColor(86, 182, 194) : QColor(Qt::darkCyan));

    highlightingRules.emplace_back(QRegularExpression("\\b?xml\\b"), keywordFormat);
    highlightingRules.emplace_back(QRegularExpression("/>"), keywordFormat);
    highlightingRules.emplace_back(QRegularExpression(">"), keywordFormat);
    highlightingRules.emplace_back(QRegularExpression("</"), keywordFormat);
    highlightingRules.emplace_back(QRegularExpression("<"), keywordFormat);

    QTextCharFormat elementNameFormat;
    elementNameFormat.setFontWeight(QFont::Bold);
    elementNameFormat.setForeground(isDark ? QColor(86, 182, 194) : QColor(Qt::darkCyan));
    highlightingRules.emplace_back(QRegularExpression("\\b[A-Za-z0-9_]+(?=[\\s/>])"), elementNameFormat);

    QTextCharFormat attributeKeyFormat;
    attributeKeyFormat.setFontItalic(true);
    attributeKeyFormat.setForeground(isDark ? QColor(97, 175, 239) : QColor(Qt::blue));
    highlightingRules.emplace_back(QRegularExpression("\\b[A-Za-z0-9_]+(?=\\=)"), attributeKeyFormat);

    QTextCharFormat attributeValueFormat;
    attributeValueFormat.setForeground(isDark ? QColor(206, 145, 120) : QColor(Qt::darkRed));
    highlightingRules.emplace_back(QRegularExpression("\"[^\"]*\""), attributeValueFormat);
}

void XMLSyntaxHighlighter::highlightBlock(const QString& text)
{
    for (auto&& pair : highlightingRules)
    {
        auto it = pair.first.globalMatch(text);
        while (it.hasNext())
        {
            QRegularExpressionMatch match = it.next();
            if (match.hasMatch())
                setFormat(match.capturedStart(), match.capturedLength(), pair.second);
        }
    }
}
