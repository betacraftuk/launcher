#pragma once
#if defined(_WIN32) && !defined(LIBARCHIVE_STATIC)
#define LIBARCHIVE_STATIC
#endif

#include <QByteArray>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QList>
#include <QProcess>
#include <QString>
#include <QXmlStreamReader>
#include <archive.h>
#include <qprocess.h>
#include <qrunnable.h>

#include <archive_entry.h>
#include <atomic>

#include "GameRunner.hpp"

class GameProcessTask final : public QObject, public QRunnable {
    Q_OBJECT
    QString _instanceDir;
    QString _gameDir;
    QString _javaPath;
    QStringList _args;
    std::atomic<bool> _killRequested{false};

    void run() override {
        QProcess process;

        const auto logFileFs = fs::path(_instanceDir.toStdString()) / "logs" / "client.log";
        core::FileSystem::makePath(logFileFs.string(), true);

        auto logFile = QFile(QString::fromStdString(logFileFs.string()));
        QString pendingOutput;

        const auto printOutputLines = [this, &process, &logFile, &pendingOutput](const bool flush = false) {
            const QString text = formatLog4jOutput(pendingOutput, QString::fromUtf8(process.readAll()), flush);
            if (text.isEmpty()) {
                return;
            }
            QByteArray output = GameRunner::sanitizeSensitiveText(text).toUtf8();

            if (logFile.isOpen()) {
                logFile.write(output);
            }
            emit signal_gameOutput(QString::fromUtf8(output));
        };

        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(_gameDir);
        if (!logFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            qDebug() << "failed to open client.log";
            qDebug() << logFile.errorString();
        }
        process.start(_javaPath, _args);

        if (!process.waitForStarted()) {
            qDebug() << "wait for started failed";
            qDebug() << process.errorString();
            emit signal_gameStartFailed(process.errorString());
        } else {
            emit signal_gameStarted();

            while (process.state() != QProcess::NotRunning) {
                if (_killRequested.exchange(false)) {
                    process.kill();
                }

                if (process.waitForReadyRead(100)) {
                    printOutputLines();
                }
            }

            process.waitForFinished(-1);
            printOutputLines(true);

            logFile.close();
            compressLogFile(logFile);

            emit signal_gameFinished(process.exitCode());
        }

        emit signal_taskFinished();
    }

    static QString formatLog4jOutput(QString &pending, const QString &chunk, const bool flush) {
        static const QString eventStart = "<log4j:Event";
        static const QString eventEnd = "</log4j:Event>";

        const QString text = pending + chunk;
        pending.clear();

        QString result;
        qsizetype offset = 0;
        qsizetype start;
        while ((start = text.indexOf(eventStart, offset)) != -1) {
            qsizetype lineStart = start;
            while (lineStart > offset && (text[lineStart - 1] == ' ' || text[lineStart - 1] == '\t')) {
                --lineStart;
            }

            const qsizetype end = text.indexOf(eventEnd, start);
            if (end == -1 || (!flush && text.indexOf('\n', end) == -1)) {
                if (flush) {
                    break;
                }
                pending = text.mid(lineStart);
                return result + text.mid(offset, lineStart - offset);
            }

            result += text.mid(offset, lineStart - offset);
            offset = end + eventEnd.size();
            result += formatLog4jEvent(text.mid(start, offset - start));

            if (offset < text.size() && text[offset] == '\r') {
                ++offset;
            }
            if (offset < text.size() && text[offset] == '\n') {
                ++offset;
            }
        }

        if (!flush) {
            const qsizetype tailStart = std::max(text.lastIndexOf('\n') + 1, offset);
            if (eventStart.startsWith(text.mid(tailStart).trimmed())) {
                pending = text.mid(tailStart);
                return result + text.mid(offset, tailStart - offset);
            }
        }
        return result + text.mid(offset);
    }

    static QString formatLog4jEvent(const QString &xml) {
        QXmlStreamReader reader(xml);
        reader.setNamespaceProcessing(false);

        QString time, thread, level, message, throwable;
        while (!reader.atEnd()) {
            if (reader.readNext() != QXmlStreamReader::StartElement) {
                continue;
            }

            if (reader.qualifiedName() == QLatin1String("log4j:Event")) {
                const auto attributes = reader.attributes();
                time = QDateTime::fromMSecsSinceEpoch(attributes.value("timestamp").toLongLong()).toString("HH:mm:ss");
                thread = attributes.value("thread").toString();
                level = attributes.value("level").toString();
            } else if (reader.qualifiedName() == QLatin1String("log4j:Message")) {
                message = reader.readElementText();
            } else if (reader.qualifiedName() == QLatin1String("log4j:Throwable")) {
                throwable = reader.readElementText();
            }
        }

        if (reader.hasError() && reader.error() != QXmlStreamReader::PrematureEndOfDocumentError) {
            return xml + '\n';
        }

        QString line = QString("[%1] [%2/%3]: %4\n").arg(time, thread, level, message);
        if (!throwable.isEmpty()) {
            line += throwable.endsWith('\n') ? throwable : throwable + '\n';
        }
        return line;
    }

    static void compressLogFile(QFile &logFile) {
        constexpr qint64 logCompressionThreshold = 10 * 1024 * 1024;
        if (logFile.size() < logCompressionThreshold) {
            return;
        }

        const QString gzipPath = logFile.fileName() + ".gz";
        QFile::remove(gzipPath);

        QFile inputFile(logFile.fileName());
        if (!inputFile.open(QIODevice::ReadOnly)) {
            qDebug() << "failed to open client.log for compression";
            qDebug() << inputFile.errorString();
            return;
        }

        archive *gzipArchive = archive_write_new();
        if (gzipArchive == nullptr) {
            qDebug() << "failed to create gzip archive";
            return;
        }

        archive_write_add_filter_gzip(gzipArchive);
        archive_write_set_format_raw(gzipArchive);

        if (archive_write_open_filename(gzipArchive, gzipPath.toLocal8Bit().constData()) != ARCHIVE_OK) {
            qDebug() << "failed to open client.log.gz";
            qDebug() << archive_error_string(gzipArchive);
            archive_write_free(gzipArchive);
            return;
        }

        archive_entry *entry = archive_entry_new();
        if (entry == nullptr) {
            qDebug() << "failed to create client.log.gz entry";
            archive_write_close(gzipArchive);
            archive_write_free(gzipArchive);
            return;
        }

        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, inputFile.size());

        if (archive_write_header(gzipArchive, entry) == ARCHIVE_OK) {
            while (!inputFile.atEnd()) {
                const QByteArray data = inputFile.read(8192);
                if (data.isEmpty()) {
                    break;
                }

                if (archive_write_data(gzipArchive, data.constData(), data.size()) < 0) {
                    qDebug() << "failed to write client.log.gz";
                    qDebug() << archive_error_string(gzipArchive);
                    break;
                }
            }
        } else {
            qDebug() << "failed to write client.log.gz header";
            qDebug() << archive_error_string(gzipArchive);
        }

        archive_entry_free(entry);
        archive_write_close(gzipArchive);
        archive_write_free(gzipArchive);

        logFile.remove();
    }

public:
    GameProcessTask(QString instanceDir, QString gameDir, QString javaPath, QStringList args) :
        _instanceDir(std::move(instanceDir)), _gameDir(std::move(gameDir)), _javaPath(std::move(javaPath)), _args(std::move(args)) {
        this->setAutoDelete(false);
    }

public slots:
    void kill() { _killRequested = true; }
signals:
    void signal_gameStarted();
    void signal_gameStartFailed(QString error);
    void signal_gameOutput(QString output);
    void signal_gameFinished(int exitCode);
    void signal_taskFinished();
};
