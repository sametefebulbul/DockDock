#include <QtTest>

#include <QClipboard>
#include <QGuiApplication>
#include <QVariantMap>

#include "Calculator.h"

namespace
{
QVariantMap evaluate(const Calculator &calculator, const QString &query)
{
    return calculator.evaluate(query);
}

void requireMapShape(const QVariantMap &result)
{
    QVERIFY(result.contains(QStringLiteral("active")));
    QVERIFY(result.contains(QStringLiteral("result")));
    QVERIFY(result.contains(QStringLiteral("error")));
    QVERIFY(result.value(QStringLiteral("active")).canConvert<bool>());
    QVERIFY(result.value(QStringLiteral("result")).canConvert<QString>());
    QVERIFY(result.value(QStringLiteral("error")).canConvert<QString>());
}
} // namespace

class TestCalculator : public QObject
{
    Q_OBJECT

private slots:
    void activeMath_data();
    void activeMath();
    void inactiveQuery_data();
    void inactiveQuery();
    void invalidMath_data();
    void invalidMath();
    void copyWritesClipboard();
};

void TestCalculator::activeMath_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("expected");

    QTest::newRow("addition") << QStringLiteral("1+1") << QStringLiteral("2");
    QTest::newRow("operator precedence") << QStringLiteral("2+3*4") << QStringLiteral("14");
    QTest::newRow("parentheses") << QStringLiteral("(2+3)*4") << QStringLiteral("20");
    QTest::newRow("subtraction") << QStringLiteral("7-10") << QStringLiteral("-3");
    QTest::newRow("division comma result") << QStringLiteral("10/4") << QStringLiteral("2,5");
    QTest::newRow("fourteen significant digits") << QStringLiteral("1/3") << QStringLiteral("0,33333333333333");
    QTest::newRow("rounded significant digits") << QStringLiteral("2/3") << QStringLiteral("0,66666666666667");
    QTest::newRow("no grouping") << QStringLiteral("1000000+1") << QStringLiteral("1000001");
    QTest::newRow("no grouping decimal comma") << QStringLiteral("123456789/100") << QStringLiteral("1234567,89");
    QTest::newRow("decimal dot and comma") << QStringLiteral("1.25+2,75") << QStringLiteral("4");
    QTest::newRow("multiplication symbol") << QStringLiteral("6 × 7") << QStringLiteral("42");
    QTest::newRow("division symbol") << QStringLiteral("9 ÷ 3") << QStringLiteral("3");
    QTest::newRow("minus symbol") << QStringLiteral("5 − 2") << QStringLiteral("3");
    QTest::newRow("postfix percent") << QStringLiteral("50%") << QStringLiteral("0,5");
    QTest::newRow("percent in expression") << QStringLiteral("200*10%") << QStringLiteral("20");
    QTest::newRow("sqrt function") << QStringLiteral("sqrt(9)") << QStringLiteral("3");
    QTest::newRow("square root symbol") << QStringLiteral("√16") << QStringLiteral("4");
    QTest::newRow("pi constant") << QStringLiteral("pi-pi") << QStringLiteral("0");
    QTest::newRow("optional leading equals") << QStringLiteral("=2+2") << QStringLiteral("4");
    QTest::newRow("power") << QStringLiteral("2^10") << QStringLiteral("1024");
    QTest::newRow("power right associative") << QStringLiteral("2^3^2") << QStringLiteral("512");
    QTest::newRow("power tighter than unary minus") << QStringLiteral("-2^2") << QStringLiteral("-4");
    QTest::newRow("negative exponent") << QStringLiteral("2^-2") << QStringLiteral("0,25");
    QTest::newRow("fractional exponent") << QStringLiteral("4^0.5") << QStringLiteral("2");
    QTest::newRow("unary minus on parentheses") << QStringLiteral("-(2+3)") << QStringLiteral("-5");
    QTest::newRow("unary sign in expression") << QStringLiteral("2*-3") << QStringLiteral("-6");
}

void TestCalculator::activeMath()
{
    QFETCH(QString, query);
    QFETCH(QString, expected);

    Calculator calculator;
    const QVariantMap result = evaluate(calculator, query);
    requireMapShape(result);

    QCOMPARE(result.value(QStringLiteral("active")).toBool(), true);
    QCOMPARE(result.value(QStringLiteral("result")).toString(), expected);
    QCOMPARE(result.value(QStringLiteral("error")).toString(), QString());
}

void TestCalculator::inactiveQuery_data()
{
    QTest::addColumn<QString>("query");

    QTest::newRow("bare unsigned integer") << QStringLiteral("42");
    QTest::newRow("bare unsigned decimal") << QStringLiteral("3.14");
    QTest::newRow("empty query") << QStringLiteral("");
    QTest::newRow("whitespace only") << QStringLiteral("   ");
    QTest::newRow("ordinary word") << QStringLiteral("hello");
    QTest::newRow("ordinary sentence") << QStringLiteral("hello world");
    QTest::newRow("app name") << QStringLiteral("Firefox");
    QTest::newRow("desktop id") << QStringLiteral("org.kde.dolphin");
    QTest::newRow("app name with spaces") << QStringLiteral("Visual Studio Code");
}

void TestCalculator::inactiveQuery()
{
    QFETCH(QString, query);

    Calculator calculator;
    const QVariantMap result = evaluate(calculator, query);
    requireMapShape(result);

    QCOMPARE(result.value(QStringLiteral("active")).toBool(), false);
    QVERIFY(result.value(QStringLiteral("result")).toString().isEmpty());
    QVERIFY(result.value(QStringLiteral("error")).toString().isEmpty());
}

void TestCalculator::invalidMath_data()
{
    QTest::addColumn<QString>("query");

    QTest::newRow("dangling operator") << QStringLiteral("1+");
    QTest::newRow("unclosed parenthesis") << QStringLiteral("(2+3");
    QTest::newRow("missing operand") << QStringLiteral("2**3");
    QTest::newRow("division by zero") << QStringLiteral("1/0");
}

void TestCalculator::invalidMath()
{
    QFETCH(QString, query);

    Calculator calculator;
    const QVariantMap result = evaluate(calculator, query);
    requireMapShape(result);

    QCOMPARE(result.value(QStringLiteral("active")).toBool(), true);
    QVERIFY(result.value(QStringLiteral("result")).toString().isEmpty());
    const QString error = result.value(QStringLiteral("error")).toString();
    QVERIFY(!error.isEmpty());
}

void TestCalculator::copyWritesClipboard()
{
    Calculator calculator;
    calculator.copy(QStringLiteral("42,5"));
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("42,5"));

    calculator.copy(QStringLiteral("  =2+2  "));
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("  =2+2  "));
}

int main(int argc, char **argv)
{
    // Keep clipboard tests isolated from the desktop session.
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    TestCalculator test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_calculator.moc"
