#pragma once

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include <cmath>
#include <numbers>

class Calculator final : public QObject
{
    Q_OBJECT
public:
    explicit Calculator(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    Q_INVOKABLE QVariantMap evaluate(const QString &query) const
    {
        QVariantMap response;
        response.insert(QStringLiteral("active"), false);
        response.insert(QStringLiteral("result"), QString());
        response.insert(QStringLiteral("error"), QString());

        const QString trimmed = query.trimmed();
        if (trimmed.isEmpty())
            return response;

        QString expression = trimmed;
        bool explicitMath = false;
        if (!expression.isEmpty() && expression.at(0).unicode() == '=') {
            explicitMath = true;
            expression = expression.mid(1).trimmed();
        }

        if (!explicitMath && !looksLikeMath(expression))
            return response;
        if (!explicitMath && isBareUnsignedNumber(expression))
            return response;

        response.insert(QStringLiteral("active"), true);

        if (expression.isEmpty()) {
            response.insert(QStringLiteral("error"), QStringLiteral("Geçersiz ifade"));
            return response;
        }
        if (expression.size() > MaxInputLength) {
            response.insert(QStringLiteral("error"), QStringLiteral("İfade çok uzun"));
            return response;
        }

        Parser parser(expression);
        const EvalResult parsed = parser.parse();
        if (!parsed.ok) {
            response.insert(QStringLiteral("error"), parsed.error);
            return response;
        }
        if (!std::isfinite(parsed.value)) {
            response.insert(QStringLiteral("error"), QStringLiteral("Sonuç sonlu değil"));
            return response;
        }

        response.insert(QStringLiteral("result"), formatNumber(parsed.value));
        return response;
    }

    Q_INVOKABLE void copy(const QString &text)
    {
        if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
            return;
        if (QClipboard *clipboard = QGuiApplication::clipboard())
            clipboard->setText(text);
    }

private:
    static constexpr qsizetype MaxInputLength = 1024;
    static constexpr int MaxDepth = 256;

    struct EvalResult
    {
        bool ok = false;
        double value = 0.0;
        QString error;
    };

    static bool isAsciiAlpha(QChar ch)
    {
        const ushort u = ch.unicode();
        return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z');
    }

    static QString formatNumber(double value)
    {
        if (value == 0.0)
            value = 0.0;
        QString text = QString::number(value, 'g', 14);
        text.replace(QChar(u'.'), QChar(u','));
        return text;
    }

    static bool looksLikeMath(const QString &text)
    {
        bool hasDigit = false;
        bool hasMathToken = false;
        bool hasRadical = false;

        const qsizetype size = text.size();
        qsizetype i = 0;
        while (i < size) {
            const QChar ch = text.at(i);
            const ushort u = ch.unicode();
            if (u >= '0' && u <= '9') {
                hasDigit = true;
                ++i;
                continue;
            }
            if (ch.isSpace()) {
                ++i;
                continue;
            }
            if (u == '+' || u == '-' || u == '*' || u == '/' || u == '^' || u == '%'
                || u == '(' || u == ')' || u == '.' || u == ','
                || u == 0x00D7 /* × */ || u == 0x00F7 /* ÷ */
                || u == 0x2212 /* − */ || u == 0x221A /* √ */) {
                if (u == 0x221A)
                    hasRadical = true;
                ++i;
                continue;
            }
            if (u == 0x03C0 || u == 0x03A0 /* π Π */) {
                hasMathToken = true;
                ++i;
                continue;
            }
            if (isAsciiAlpha(ch)) {
                const qsizetype start = i;
                while (i < size && isAsciiAlpha(text.at(i)))
                    ++i;
                const QString word = text.mid(start, i - start).toLower();
                if (word == QStringLiteral("pi") || word == QStringLiteral("sqrt")) {
                    hasMathToken = true;
                    continue;
                }
                return false;
            }
            return false;
        }

        return hasDigit || hasMathToken || hasRadical;
    }

    static bool isBareUnsignedNumber(const QString &text)
    {
        if (text.isEmpty())
            return false;
        bool sawDigit = false;
        bool sawSeparator = false;
        for (const QChar ch : text) {
            const ushort u = ch.unicode();
            if (u >= '0' && u <= '9') {
                sawDigit = true;
            } else if (u == '.' || u == ',') {
                if (sawSeparator)
                    return false;
                sawSeparator = true;
            } else {
                return false;
            }
        }
        return sawDigit;
    }

    class Parser
    {
    public:
        explicit Parser(const QString &source)
            : m_source(source)
        {
        }

        EvalResult parse()
        {
            skipSpaces();
            const double value = parseExpression();
            if (!m_error.isEmpty())
                return {false, 0.0, m_error};
            skipSpaces();
            if (m_pos != m_source.size())
                return {false, 0.0, QStringLiteral("Fazladan giriş")};
            if (!std::isfinite(value))
                return {false, 0.0, QStringLiteral("Sonuç sonlu değil")};
            return {true, value, QString()};
        }

    private:
        static constexpr int DepthLimit = Calculator::MaxDepth;

        struct DepthGuard
        {
            explicit DepthGuard(Parser *owner)
                : parser(owner)
            {
                ++parser->m_depth;
            }
            ~DepthGuard()
            {
                --parser->m_depth;
            }
            Parser *parser;
        };

        double setError(const QString &message)
        {
            if (m_error.isEmpty())
                m_error = message;
            return 0.0;
        }

        void skipSpaces()
        {
            while (m_pos < m_source.size() && m_source.at(m_pos).isSpace())
                ++m_pos;
        }

        bool atEnd()
        {
            skipSpaces();
            return m_pos >= m_source.size();
        }

        double parseExpression()
        {
            DepthGuard guard(this);
            if (!m_error.isEmpty())
                return 0.0;
            if (m_depth > DepthLimit)
                return setError(QStringLiteral("Çok fazla iç içe geçme"));

            double value = parseTerm();
            if (!m_error.isEmpty())
                return 0.0;

            while (true) {
                skipSpaces();
                if (m_pos >= m_source.size())
                    break;
                const ushort u = m_source.at(m_pos).unicode();
                const bool isPlus = (u == '+');
                const bool isMinus = (u == '-' || u == 0x2212);
                if (!isPlus && !isMinus)
                    break;
                ++m_pos;
                const double rhs = parseTerm();
                if (!m_error.isEmpty())
                    return 0.0;
                value = isPlus ? (value + rhs) : (value - rhs);
                if (!std::isfinite(value))
                    return setError(QStringLiteral("Sonuç sonlu değil"));
            }
            return value;
        }

        double parseTerm()
        {
            DepthGuard guard(this);
            if (!m_error.isEmpty())
                return 0.0;
            if (m_depth > DepthLimit)
                return setError(QStringLiteral("Çok fazla iç içe geçme"));

            double value = parseUnary();
            if (!m_error.isEmpty())
                return 0.0;

            while (true) {
                skipSpaces();
                if (m_pos >= m_source.size())
                    break;
                const ushort u = m_source.at(m_pos).unicode();
                const bool isMultiply = (u == '*' || u == 0x00D7);
                const bool isDivide = (u == '/' || u == 0x00F7);
                if (!isMultiply && !isDivide)
                    break;
                ++m_pos;
                const double rhs = parseUnary();
                if (!m_error.isEmpty())
                    return 0.0;
                if (isMultiply) {
                    value *= rhs;
                } else {
                    if (rhs == 0.0)
                        return setError(QStringLiteral("Sıfıra bölme hatası"));
                    value /= rhs;
                }
                if (!std::isfinite(value))
                    return setError(QStringLiteral("Sonuç sonlu değil"));
            }
            return value;
        }

        double parseUnary()
        {
            DepthGuard guard(this);
            if (!m_error.isEmpty())
                return 0.0;
            if (m_depth > DepthLimit)
                return setError(QStringLiteral("Çok fazla iç içe geçme"));

            skipSpaces();
            if (m_pos >= m_source.size())
                return setError(QStringLiteral("Eksik ifade"));

            const ushort u = m_source.at(m_pos).unicode();
            if (u == '+' || u == '-' || u == 0x2212) {
                ++m_pos;
                double value = parseUnary();
                if (!m_error.isEmpty())
                    return 0.0;
                if (u == '-' || u == 0x2212)
                    value = -value;
                return value;
            }
            if (u == 0x221A /* √ */) {
                ++m_pos;
                const double operand = parseUnary();
                if (!m_error.isEmpty())
                    return 0.0;
                return applySqrt(operand);
            }
            return parsePower();
        }

        double parsePower()
        {
            DepthGuard guard(this);
            if (!m_error.isEmpty())
                return 0.0;
            if (m_depth > DepthLimit)
                return setError(QStringLiteral("Çok fazla iç içe geçme"));

            const double base = parsePostfix();
            if (!m_error.isEmpty())
                return 0.0;

            skipSpaces();
            if (m_pos < m_source.size() && m_source.at(m_pos).unicode() == '^') {
                ++m_pos;
                const double exponent = parseUnary();
                if (!m_error.isEmpty())
                    return 0.0;
                const double result = std::pow(base, exponent);
                if (!std::isfinite(result))
                    return setError(QStringLiteral("Geçersiz sonuç"));
                return result;
            }
            return base;
        }

        double parsePostfix()
        {
            DepthGuard guard(this);
            if (!m_error.isEmpty())
                return 0.0;
            if (m_depth > DepthLimit)
                return setError(QStringLiteral("Çok fazla iç içe geçme"));

            double value = parsePrimary();
            if (!m_error.isEmpty())
                return 0.0;

            while (true) {
                skipSpaces();
                if (m_pos >= m_source.size() || m_source.at(m_pos).unicode() != '%')
                    break;
                ++m_pos;
                value /= 100.0;
                if (!std::isfinite(value))
                    return setError(QStringLiteral("Sonuç sonlu değil"));
            }
            return value;
        }

        double parsePrimary()
        {
            DepthGuard guard(this);
            if (!m_error.isEmpty())
                return 0.0;
            if (m_depth > DepthLimit)
                return setError(QStringLiteral("Çok fazla iç içe geçme"));

            skipSpaces();
            if (m_pos >= m_source.size())
                return setError(QStringLiteral("Eksik ifade"));

            const ushort u = m_source.at(m_pos).unicode();
            if (u == '(') {
                ++m_pos;
                const double value = parseExpression();
                if (!m_error.isEmpty())
                    return 0.0;
                skipSpaces();
                if (m_pos >= m_source.size() || m_source.at(m_pos).unicode() != ')')
                    return setError(QStringLiteral("Kapanmayan parantez"));
                ++m_pos;
                return value;
            }
            if ((u >= '0' && u <= '9') || u == '.' || u == ',')
                return parseNumber();
            if (u == 0x03C0 || u == 0x03A0 /* π Π */) {
                ++m_pos;
                return std::numbers::pi_v<double>;
            }
            if (u == 0x221A /* √ */) {
                ++m_pos;
                const double operand = parseUnary();
                if (!m_error.isEmpty())
                    return 0.0;
                return applySqrt(operand);
            }
            if (isAsciiAlpha(m_source.at(m_pos))) {
                const qsizetype start = m_pos;
                while (m_pos < m_source.size() && isAsciiAlpha(m_source.at(m_pos)))
                    ++m_pos;
                const QString identifier =
                    m_source.mid(start, m_pos - start).toLower();
                if (identifier == QStringLiteral("pi"))
                    return std::numbers::pi_v<double>;
                if (identifier == QStringLiteral("sqrt")) {
                    skipSpaces();
                    if (m_pos >= m_source.size()
                        || m_source.at(m_pos).unicode() != '(') {
                        return setError(QStringLiteral("Karekök için parantez gerekli"));
                    }
                    ++m_pos;
                    const double operand = parseExpression();
                    if (!m_error.isEmpty())
                        return 0.0;
                    skipSpaces();
                    if (m_pos >= m_source.size()
                        || m_source.at(m_pos).unicode() != ')') {
                        return setError(QStringLiteral("Kapanmayan parantez"));
                    }
                    ++m_pos;
                    return applySqrt(operand);
                }
                return setError(QStringLiteral("Bilinmeyen sembol"));
            }
            return setError(QStringLiteral("Geçersiz ifade"));
        }

        double applySqrt(double operand)
        {
            if (operand < 0.0)
                return setError(QStringLiteral("Negatif sayının karekökü alınamaz"));
            const double result = std::sqrt(operand);
            if (!std::isfinite(result))
                return setError(QStringLiteral("Geçersiz sonuç"));
            return result;
        }

        double parseNumber()
        {
            skipSpaces();
            bool sawDigit = false;
            bool sawSeparator = false;
            QString token;

            while (m_pos < m_source.size()) {
                const ushort u = m_source.at(m_pos).unicode();
                if (u >= '0' && u <= '9') {
                    sawDigit = true;
                    token.append(QChar(u));
                    ++m_pos;
                } else if (u == '.' || u == ',') {
                    if (sawSeparator)
                        return setError(QStringLiteral("Geçersiz sayı"));
                    sawSeparator = true;
                    token.append(QChar(u'.'));
                    ++m_pos;
                } else {
                    break;
                }
            }

            if (!sawDigit)
                return setError(QStringLiteral("Geçersiz sayı"));
            if (token.at(0).unicode() == '.')
                token.prepend(QChar(u'0'));
            if (token.at(token.size() - 1).unicode() == '.')
                token.append(QChar(u'0'));

            bool ok = false;
            const double value = token.toDouble(&ok);
            if (!ok || !std::isfinite(value))
                return setError(QStringLiteral("Geçersiz sayı"));
            return value;
        }

        const QString m_source;
        qsizetype m_pos = 0;
        int m_depth = 0;
        QString m_error;
    };
};
