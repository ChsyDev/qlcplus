/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#ifndef MOVEMENTSOURCE_H
#define MOVEMENTSOURCE_H
#include <QElapsedTimer>
#include <QMutex>
#include <QMap>
#include <QSharedPointer>
#include <QVector>
#include "dmxsource.h"
#include "scenevalue.h"
class Doc;
class GenericFader;

// Input state is protected; faders and integration state belong to MasterTimer.
class MovementSource final : public DMXSource
{
public:
    struct Axis
    {
        quint32 fixture;
        quint32 coarse;
        quint32 fine;
        bool pan;
        double low;
        double high;
        bool reverse;
        double value = 0;
    };
    explicit MovementSource(Doc *doc);
    ~MovementSource() override;
    void acquire(const QVector<Axis> &axes);
    void input(int x, int y, bool fine, double speed);
    void hold();
    void release(bool smooth = true);
    QList<SceneValue> values() const;
    void writeDMX(MasterTimer *timer, QList<Universe *> universes) override;
private:
    Doc *m_doc;
    mutable QMutex m_mutex;
    QVector<Axis> m_axes;
    QMap<quint32, QSharedPointer<GenericFader>> m_faders;
    QList<QSharedPointer<GenericFader>> m_returningFaders;
    QElapsedTimer m_clock;
    bool m_acquire = false;
    bool m_active = false;
    bool m_release = false;
    bool m_smoothRelease = true;
    int m_x = 0;
    int m_y = 0;
    bool m_fine = false;
    double m_speed = 0.2;
};
#endif
