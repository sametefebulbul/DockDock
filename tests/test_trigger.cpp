#include <QtTest>

#include "DoubleSpace.h"

class TestTrigger : public QObject
{
    Q_OBJECT

private slots:
    void secondPressWithinWindowTriggers();
    void boundaryIsInclusive();
    void timeoutStartsNewSequence();
    void resetClearsPendingPress();
    void tripleDoesNotTrigger();
    void timeRegressionDoesNotTrigger();
};

void TestTrigger::secondPressWithinWindowTriggers()
{
    DoubleSpace trigger;

    QVERIFY(!trigger.press(1000));
    QVERIFY(trigger.press(1299));
}

void TestTrigger::boundaryIsInclusive()
{
    DoubleSpace inclusive;
    QVERIFY(!inclusive.press(1000));
    QVERIFY(inclusive.press(1300));

    DoubleSpace beyond;
    QVERIFY(!beyond.press(1000));
    QVERIFY(!beyond.press(1301));
}

void TestTrigger::timeoutStartsNewSequence()
{
    DoubleSpace trigger;

    QVERIFY(!trigger.press(1000));
    QVERIFY(!trigger.press(1301));
    QVERIFY(trigger.press(1601));
}

void TestTrigger::resetClearsPendingPress()
{
    DoubleSpace trigger;

    QVERIFY(!trigger.press(1000));
    trigger.reset();
    QVERIFY(!trigger.press(1000));
    QVERIFY(trigger.press(1300));
}

void TestTrigger::tripleDoesNotTrigger()
{
    DoubleSpace trigger;

    QVERIFY(!trigger.press(0));
    QVERIFY(trigger.press(100));
    QVERIFY(!trigger.press(200));
}

void TestTrigger::timeRegressionDoesNotTrigger()
{
    DoubleSpace trigger;

    QVERIFY(!trigger.press(1000));
    QVERIFY(!trigger.press(500));
    QVERIFY(trigger.press(800));
}

QTEST_GUILESS_MAIN(TestTrigger)
#include "test_trigger.moc"
