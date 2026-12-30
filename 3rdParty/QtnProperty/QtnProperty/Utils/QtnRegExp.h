/*******************************************************************************
Copyright (c) 2026 Florian Richter

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

	 http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*******************************************************************************/

#ifndef QTN_REGEXP_H
#define QTN_REGEXP_H

#include <QRegularExpression>
#include <QStringList>

// Minimal replacement for the QRegExp subset used by QtnProperty (QRegExp was removed in Qt 6).
// Unlike QRegularExpressionMatch::capturedTexts(), capturedTexts() always returns
// captureCount() + 1 entries, with empty strings for groups that did not participate,
// exactly like QRegExp did. The parsers check the number of captured texts.
class QtnRegExp
{
public:
	explicit QtnRegExp(
		const QString &pattern, Qt::CaseSensitivity cs = Qt::CaseSensitive)
		: m_regExp(QRegularExpression::anchoredPattern(pattern),
			  cs == Qt::CaseInsensitive
				  ? QRegularExpression::CaseInsensitiveOption
				  : QRegularExpression::NoPatternOption)
	{
	}

	bool exactMatch(const QString &str) const
	{
		m_captured.clear();
		const QRegularExpressionMatch match = m_regExp.match(str);
		if (!match.hasMatch())
			return false;

		const int count = m_regExp.captureCount() + 1;
		m_captured.reserve(count);
		for (int i = 0; i < count; ++i)
			m_captured.append(match.captured(i));
		return true;
	}

	const QStringList &capturedTexts() const
	{
		return m_captured;
	}

private:
	QRegularExpression m_regExp;
	mutable QStringList m_captured;
};

#endif // QTN_REGEXP_H
