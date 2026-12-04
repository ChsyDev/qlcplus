/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#include "pdfimporter.h"
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#ifdef HAVE_QTPDF
#include <QPdfDocument>
#include <QPdfSelection>
#include <QImage>
#endif

PdfImporter::PdfImporter(QObject *parent) : QObject(parent) {}
PdfImporter::~PdfImporter()
{
    m_cancelled = true;
    if (m_worker) { m_worker->wait(); delete m_worker; }
}
void PdfImporter::cancel() { m_cancelled = true; }
void PdfImporter::setRows(QVariantList rows)
{
    if (m_busy) return;
    m_rows = rows;
    emit changed();
}
QVariantList PdfImporter::parseText(const QString &text, int page, const QString &method, QString &mode)
{
    QVariantList rows;
    const QRegularExpression modePattern("(?:DMX\\s*)?(\\d{1,3})\\s*[- ]?(?:channel|ch)\\s*(?:mode)?", QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression rowPattern("^\\s*(\\d{1,3})\\s+(.+?)\\s+(\\d{1,3})\\s*[-–—~]\\s*(\\d{1,3})\\s*(.*)$");
    const QRegularExpression continuation("^\\s*(\\d{1,3})\\s*[-–—~]\\s*(\\d{1,3})\\s+(.+)$");
    const QRegularExpression rangeFirst("^\\s*(\\d{1,3})\\s+(\\d{1,3})\\s*[-–—~]\\s*(\\d{1,3})\\s+(.+)$");
    const QRegularExpression channelHeading("^\\s*(\\d{1,3})\\s+([A-Za-z][A-Za-z /()-]{1,60})\\s*$");
    QString lastName;
    int lastChannel = -1;
    for (const QString &line : text.split('\n'))
    {
        const auto heading = modePattern.match(line);
        if (heading.hasMatch() && line.size() < 100)
        {
            mode = heading.captured(1) + " channel";
            lastChannel = -1;
            continue;
        }
        auto row = rowPattern.match(line);
        int channel = -1, low = -1, high = -1;
        QString name, description;
        if (row.hasMatch())
        {
            channel = row.captured(1).toInt();
            name = row.captured(2).trimmed();
            low = row.captured(3).toInt(); high = row.captured(4).toInt();
            description = row.captured(5).trimmed();
            lastName = name; lastChannel = channel;
        }
        else
        {
            const auto alternate = rangeFirst.match(line);
            if (alternate.hasMatch())
            {
                channel = alternate.captured(1).toInt();
                low = alternate.captured(2).toInt(); high = alternate.captured(3).toInt();
                name = alternate.captured(4).trimmed(); description = name;
                lastChannel = channel; lastName = name;
            }
            else
            {
            row = continuation.match(line);
            if (!row.hasMatch() || lastChannel < 0)
            {
                const auto header = channelHeading.match(line);
                if (header.hasMatch()) { lastChannel = header.captured(1).toInt(); lastName = header.captured(2).trimmed(); }
                continue;
            }
            channel = lastChannel; name = lastName;
            low = row.captured(1).toInt(); high = row.captured(2).toInt();
            description = row.captured(3).trimmed();
            }
        }
        QString type = "Effect";
        const QString lower = name.toLower();
        if (lower.contains("pan") && !lower.contains("speed")) type = "Pan";
        else if (lower.contains("tilt") && !lower.contains("speed")) type = "Tilt";
        else if (lower.contains("dimmer") || lower.contains("intensity")) type = "Intensity";
        else if (lower == "red") type = "Red";
        else if (lower == "green") type = "Green";
        else if (lower == "blue") type = "Blue";
        else if (lower.contains("shutter") || lower.contains("strobe")) type = "Shutter";
        else if (lower.contains("gobo")) type = "Gobo";
        else if (lower.contains("colour") || lower.contains("color")) type = "Colour";
        else if (lower.contains("reset") || lower.contains("lamp")) type = "Maintenance";
        const bool fine = lower.contains("fine") || lower.contains("lsb") || lower.contains("16 bit");
        rows.append(QVariantMap{{"mode", mode.isEmpty() ? "Unidentified mode" : mode}, {"channel", channel},
                                {"name", name}, {"low", low}, {"high", high}, {"description", description},
                                {"type", type}, {"fine", fine}, {"page", page}, {"source", line},
                                {"method", method}, {"reviewed", false}});
    }
    return rows;
}
void PdfImporter::scan(QString path, int firstPage, int lastPage)
{
    if (m_busy) return;
    if (m_worker) { m_worker->wait(); delete m_worker; m_worker = nullptr; }
    if (path.startsWith("file:")) path = QUrl(path).toLocalFile();
    if (!QFileInfo(path).isFile() || QFileInfo(path).size() > 50 * 1024 * 1024 ||
        firstPage < 1 || lastPage < firstPage || lastPage - firstPage >= 40)
    {
        m_status = tr("Select a PDF under 50 MB and a range of at most 40 pages."); emit changed(); return;
    }
    m_cancelled = false;
    m_busy = true;
    m_rows.clear(); m_pages.clear();
    m_status = tr("Reading selected PDF pages locally…"); emit changed();
    const QString directory = m_directory.path();
    m_worker = QThread::create([this, path, firstPage, lastPage, directory]()
    {
        QVariantList rows, pages;
        QString status;
#ifdef HAVE_QTPDF
        QPdfDocument document;
        const auto error = document.load(path);
        if (error != QPdfDocument::Error::None)
            status = tr("Cannot read PDF. Check whether it is encrypted or damaged.");
        else if (lastPage > document.pageCount())
            status = tr("Selected pages exceed the PDF page count (%1).").arg(document.pageCount());
        else
        {
            QString mode;
            for (int page = firstPage; page <= lastPage && !m_cancelled; ++page)
            {
                QString text = document.getAllText(page - 1).text();
                // Reconstruct text rows geometrically: PDF cells are often
                // stored in column order rather than in reading order.
                struct Word { QString text; QRectF bounds; };
                QVector<Word> words;
                auto matches = QRegularExpression("\\S+").globalMatch(text);
                while (matches.hasNext() && words.size() < 10000 && !m_cancelled)
                {
                    const auto match = matches.next();
                    const auto selection = document.getSelectionAtIndex(page - 1, match.capturedStart(), match.capturedLength());
                    if (selection.isValid()) words.append({match.captured(), selection.boundingRectangle()});
                }
                if (!words.isEmpty())
                {
                    std::sort(words.begin(), words.end(), [](const Word &a, const Word &b) { return a.bounds.center().y() < b.bounds.center().y(); });
                    QStringList lines;
                    QVector<Word> line;
                    double y = words.first().bounds.center().y();
                    auto flush = [&]()
                    {
                        std::sort(line.begin(), line.end(), [](const Word &a, const Word &b) { return a.bounds.left() < b.bounds.left(); });
                        QStringList cells;
                        for (const Word &word : line) cells.append(word.text);
                        lines.append(cells.join(' '));
                        line.clear();
                    };
                    for (const Word &word : words)
                    {
                        if (!line.isEmpty() && qAbs(word.bounds.center().y() - y) > qMax(2.0, word.bounds.height() * 0.45))
                        { flush(); y = word.bounds.center().y(); }
                        line.append(word);
                    }
                    if (!line.isEmpty()) flush();
                    text = lines.join('\n');
                }
                QString method = "PDF text — review required";
                const QSizeF size = document.pagePointSize(page - 1);
                const QSize pixels = size.scaled(QSizeF(1500, 1800), Qt::KeepAspectRatio).toSize();
                const QString imagePath = directory + "/page-" + QString::number(page) + ".png";
                document.render(page - 1, pixels).save(imagePath);
                if (text.trimmed().size() < 20)
                {
                    const QString tesseract = QStandardPaths::findExecutable("tesseract");
                    if (!tesseract.isEmpty())
                    {
                        QProcess ocr;
                        ocr.start(tesseract, {imagePath, "stdout", "--psm", "6"});
                        int elapsed = 0;
                        while (!ocr.waitForFinished(100) && elapsed < 20000 && !m_cancelled) elapsed += 100;
                        if (ocr.state() != QProcess::NotRunning) { ocr.kill(); ocr.waitForFinished(1000); }
                        else if (ocr.exitStatus() == QProcess::NormalExit && ocr.exitCode() == 0)
                            text = QString::fromUtf8(ocr.readAllStandardOutput());
                        method = "OCR — verify every value";
                    }
                    else method = "Scanned page — install Tesseract OCR or enter rows manually";
                }
                pages.append(QVariantMap{{"number", page}, {"image", QUrl::fromLocalFile(imagePath).toString()}, {"text", text}, {"method", method}});
                rows.append(parseText(text, page, method, mode));
            }
        }
#else
        Q_UNUSED(path) Q_UNUSED(firstPage) Q_UNUSED(lastPage) Q_UNUSED(directory)
        status = tr("This build has no Qt PDF support. Rebuild with the Qt PDF module enabled.");
#endif
        if (m_cancelled) { rows.clear(); pages.clear(); status = tr("Import cancelled. No definition created."); }
        if (status.isEmpty()) status = rows.isEmpty() ? tr("No channel rows recognized. Review the page and enter the chart manually.") : tr("Draft extracted. Review every row against its source before creating a definition.");
        QMetaObject::invokeMethod(this, [this, rows, pages, status]() { m_rows = rows; m_pages = pages; m_status = status; m_busy = false; emit changed(); }, Qt::QueuedConnection);
    });
    m_worker->start();
}
