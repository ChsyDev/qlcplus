/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#include "movementsource.h"
#include "movementmath.h"
#include "doc.h"
#include "fixture.h"
#include "qlcchannel.h"
#include "universe.h"
#include "genericfader.h"
#include "fadechannel.h"
#include <QSet>

MovementSource::MovementSource(Doc *doc) : m_doc(doc)
{
    m_doc->masterTimer()->registerDMXSource(this);
}
MovementSource::~MovementSource()
{
    m_doc->masterTimer()->unregisterDMXSource(this);
    for (auto fader : m_faders)
        fader->requestDelete();
    for (auto fader : m_returningFaders)
        fader->requestDelete();
}
void MovementSource::acquire(const QVector<Axis> &axes)
{
    QMutexLocker locker(&m_mutex);
    m_axes = axes;
    m_acquire = true;
    m_active = true;
    m_release = true;
    m_x = m_y = 0;
}
void MovementSource::input(int x, int y, bool fine, double speed)
{
    QMutexLocker locker(&m_mutex);
    m_x = qBound(-1, x, 1);
    m_y = qBound(-1, y, 1);
    m_fine = fine;
    m_speed = MovementMath::clamp(speed, 0.001, 1.0);
}
void MovementSource::hold()
{
    QMutexLocker locker(&m_mutex);
    m_x = m_y = 0;
}
void MovementSource::release(bool smooth)
{
    QMutexLocker locker(&m_mutex);
    m_x = m_y = 0;
    m_active = false;
    m_acquire = false;
    m_release = true;
    m_smoothRelease = smooth;
}
QList<SceneValue> MovementSource::values() const
{
    QMutexLocker locker(&m_mutex);
    QList<SceneValue> result;
    if (!m_active || m_acquire)
        return result;
    for (const Axis &axis : m_axes)
    {
        const bool fine = axis.fine != QLCChannel::invalid();
        const quint16 value = quint16(std::round(axis.value * (fine ? 65535.0 : 255.0)));
        result.append(SceneValue(axis.fixture, axis.coarse, fine ? value >> 8 : value));
        if (fine)
            result.append(SceneValue(axis.fixture, axis.fine, value & 255));
    }
    return result;
}
void MovementSource::writeDMX(MasterTimer *timer, QList<Universe *> universes)
{
    Q_UNUSED(timer)
    QMutexLocker locker(&m_mutex);
    if (m_doc->mode() != Doc::Operate)
    {
        m_active = false;
        m_release = true;
    }
    if (m_release)
    {
        for (auto fader : m_returningFaders) fader->requestDelete();
        m_returningFaders.clear();
        QMap<quint32, QVector<GenericFader::MovementReturn>> returns;
        QSet<quint32> splitUniverses;
        if (!m_active && m_smoothRelease && m_doc->mode() == Doc::Operate)
        {
            for (const Axis &axis : m_axes)
            {
                Fixture *fixture = m_doc->fixture(axis.fixture);
                if (!fixture) continue;
                const quint32 coarse = fixture->channelAddress(axis.coarse);
                const quint32 fine = axis.fine == QLCChannel::invalid() ? QLCChannel::invalid() : fixture->channelAddress(axis.fine);
                if (coarse == QLCChannel::invalid()) continue;
                if (fine != QLCChannel::invalid() && (coarse >> 9) != (fine >> 9))
                {
                    splitUniverses.insert(coarse >> 9);
                    splitUniverses.insert(fine >> 9);
                    continue;
                }
                returns[coarse >> 9].append({int(coarse & 511), fine == QLCChannel::invalid() ? -1 : int(fine & 511), axis.value, axis.low, axis.high});
            }
        }
        for (auto it = m_faders.cbegin(); it != m_faders.cend(); ++it)
        {
            if (returns.contains(it.key()) && !splitUniverses.contains(it.key()))
            {
                it.value()->returnMovementToPlayback(returns.value(it.key()), 300);
                m_returningFaders.append(it.value());
            }
            else it.value()->requestDelete();
        }
        m_faders.clear();
        m_release = false;
    }
    if (!m_active)
        return;
    const double dt = m_clock.isValid() ? m_clock.nsecsElapsed() / 1e9 : 0.0;
    m_clock.restart();
    auto readByte = [&](Fixture *fixture, quint32 channel) -> int
    {
        const quint32 address = fixture->channelAddress(channel);
        const quint32 universe = address >> 9;
        if (address == QLCChannel::invalid() || universe >= quint32(universes.size()) || !universes[universe])
            return -1;
        return universes[universe]->preGMValue(address & 511);
    };
    QSet<quint64> written;
    for (Axis &axis : m_axes)
    {
        Fixture *fixture = m_doc->fixture(axis.fixture);
        if (!fixture || axis.coarse >= fixture->channels() || axis.low > axis.high)
            continue;
        const QLCChannel *channel = fixture->channel(axis.coarse);
        if (!channel || channel->group() != (axis.pan ? QLCChannel::Pan : QLCChannel::Tilt))
            continue; // stale mode mapping must never control another attribute
        const bool fine = axis.fine != QLCChannel::invalid();
        if (fine && (axis.fine >= fixture->channels() ||
                     fixture->channel(axis.fine)->group() != channel->group() ||
                     fixture->channel(axis.fine)->controlByte() != QLCChannel::LSB))
            continue;
        const quint64 identity = (quint64(axis.fixture) << 32) | axis.coarse;
        if (written.contains(identity))
            continue;
        written.insert(identity);
        if (m_acquire)
        {
            const int coarse = readByte(fixture, axis.coarse);
            const int lsb = fine ? readByte(fixture, axis.fine) : 0;
            if (coarse < 0 || lsb < 0)
                continue;
            axis.value = fine ? (coarse * 256.0 + lsb) / 65535.0 : coarse / 255.0;
        }
        double direction = axis.pan ? m_x : m_y;
        if (m_x && m_y)
            direction /= std::sqrt(2.0);
        if (axis.reverse)
            direction = -direction;
        axis.value = MovementMath::advance(axis.value, direction,
                                           m_speed * (m_fine ? 0.1 : 1.0),
                                           m_acquire ? 0.0 : dt, axis.low, axis.high);
        const quint16 value = quint16(std::round(axis.value * (fine ? 65535.0 : 255.0)));
        auto writeByte = [&](quint32 ch, uchar byte)
        {
            const quint32 address = fixture->channelAddress(ch);
            const quint32 universe = address >> 9;
            if (address == QLCChannel::invalid() || universe >= quint32(universes.size()) || !universes[universe])
                return;
            auto fader = m_faders.value(universe);
            if (!fader)
            {
                fader = universes[universe]->requestFader(Universe::Override);
                m_faders.insert(universe, fader);
            }
            fader->updateChannel(m_doc, universes[universe], axis.fixture, ch, [byte, ch](FadeChannel &fc)
            {
                const int index = fc.channelIndex(ch);
                fc.setStart(byte, index);
                fc.setCurrent(byte, index);
                fc.setTarget(byte, index);
                fc.setReady(false);
            });
        };
        writeByte(axis.coarse, fine ? value >> 8 : value);
        if (fine)
            writeByte(axis.fine, value & 255);
    }
    m_acquire = false;
}
