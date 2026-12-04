/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#ifndef LIVESHOWGENERATOR_H
#define LIVESHOWGENERATOR_H
#include <QObject>
#include <QVariant>
#include <QVector>
class Doc;
class Function;
class FunctionManager;
class VirtualConsole;
class VCFrame;

class LiveShowGenerator final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList groups READ groups NOTIFY changed)
    Q_PROPERTY(QVariantList draft READ draft NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    LiveShowGenerator(Doc *doc, FunctionManager *functions, VirtualConsole *console, QObject *parent = nullptr);
    ~LiveShowGenerator() override;
    QVariantList groups() const;
    QVariantList draft() const { return m_draft; }
    QString status() const { return m_status; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool preview(QVariantMap recipe);
    Q_INVOKABLE bool apply(bool createConsole);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void setLocked(quint32 id, bool locked);
    Q_INVOKABLE QVariantMap savedRecipe(QString recipeId) const;
signals:
    void changed();
private:
    struct Entry
    {
        Function *function;
        QString key;
        QString family;
        QString before;
        bool skip;
        bool existing;
    };
    void clearDraft();
    QString fingerprint(Function *function) const;
    QByteArray xml(Function *function) const;
    QByteArray rigFingerprint() const;
    void buildConsole(const QList<Function *> &functions);
    Doc *m_doc;
    FunctionManager *m_functions;
    VirtualConsole *m_console;
    QVector<Entry> m_entries;
    QVariantList m_draft;
    QString m_status;
    QVariantMap m_recipe;
    QByteArray m_rig;
};
#endif
