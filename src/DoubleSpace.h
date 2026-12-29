#pragma once

#include <QtGlobal>

class DoubleSpace
{
public:
    bool press(qint64 nowMs)
    {
        if (m_hasFirst && nowMs >= m_firstMs && nowMs - m_firstMs <= kWindowMs) {
            m_hasFirst = false;
            return true;
        }

        m_hasFirst = true;
        m_firstMs = nowMs;
        return false;
    }

    void reset()
    {
        m_hasFirst = false;
        m_firstMs = 0;
    }

private:
    static constexpr qint64 kWindowMs = 300;

    bool m_hasFirst = false;
    qint64 m_firstMs = 0;
};
