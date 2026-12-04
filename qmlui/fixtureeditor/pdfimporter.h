/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#ifndef PDFIMPORTER_H
#define PDFIMPORTER_H
#include <QObject>
#include <QThread>
#include <QTemporaryDir>
#include <QVariant>
#include <atomic>

class PdfImporter final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(QVariantList pages READ pages NOTIFY changed)
public:
    explicit PdfImporter(QObject *parent = nullptr);
    ~PdfImporter() override;
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QVariantList rows() const { return m_rows; }
    QVariantList pages() const { return m_pages; }
    Q_INVOKABLE void scan(QString path, int firstPage, int lastPage);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void setRows(QVariantList rows);
    static QVariantList parseText(const QString &text, int page, const QString &method, QString &mode);
signals:
    void changed();
private:
    bool m_busy = false;
    QString m_status;
    QVariantList m_rows;
    QVariantList m_pages;
    QThread *m_worker = nullptr;
    QTemporaryDir m_directory;
    std::atomic<bool> m_cancelled{false};
};
#endif
