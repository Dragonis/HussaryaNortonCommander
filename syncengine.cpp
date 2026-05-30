#include "syncengine.h"
#include <QCryptographicHash>
#include <QFile>
#include <QDebug>
#include <QDateTime>
#include <QEventLoop>
#include <QCoreApplication>
#include <QTextStream>
#include <QDirIterator>

SyncEngine::SyncEngine(QObject *parent) 
    : QObject(parent), m_policy(ConflictPolicy::KeepNewer), m_userDecision(-1), m_waitingForUser(false) {}

void SyncEngine::sync(const QString &sourceDir, const QString &destDir, SyncMode mode, ConflictPolicy policy) {
    QDir src(sourceDir);
    QDir dst(destDir);
    m_policy = policy;

    if (!src.exists() || !dst.exists()) {
        emit logMessage(tr("Error: Source or destination directory does not exist."));
        emit finished(tr("Operation failed."));
        return;
    }

    m_processedFiles = 0;
    m_totalFiles = countFiles(src);
    if (mode == SyncMode::TwoWay) m_totalFiles += countFiles(dst);

    if (mode == SyncMode::OneWay) {
        emit logMessage(tr("Starting One-Way Sync..."));
        syncOneWay(src, dst);
    } else if (mode == SyncMode::TwoWay) {
        emit logMessage(tr("Starting Two-Way Sync..."));
        syncTwoWay(src, dst);
    } else if (mode == SyncMode::CompareOnly) {
        emit logMessage(tr("Starting Comparison..."));
        syncTwoWay(src, dst, true);
    }

    emit progressUpdated(100, 100);
    emit finished(tr("Operation completed."));
}

void SyncEngine::resolveConflict(int decision) {
    m_userDecision = decision;
    m_waitingForUser = false;
}

void SyncEngine::syncOneWay(const QDir &src, const QDir &dst, bool dryRun) {
    QFileInfoList entries = src.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QFileInfo &info : entries) {
        QString relativePath = src.relativeFilePath(info.absoluteFilePath());
        QString destPath = dst.absoluteFilePath(relativePath);

        if (info.isDir()) {
            QDir subDst(destPath);
            if (!subDst.exists() && !dryRun) {
                dst.mkdir(relativePath);
            }
            syncOneWay(QDir(info.absoluteFilePath()), QDir(destPath), dryRun);
        } else {
            m_processedFiles++;
            emit progressUpdated(m_processedFiles, m_totalFiles);

            QFileInfo destInfo(destPath);
            if (!destInfo.exists()) {
                if (dryRun) emit logMessage(tr("[MISSING] %1").arg(destPath));
                else {
                    if (QFile::copy(info.absoluteFilePath(), destPath)) {
                        if (verifyIntegrity(info.absoluteFilePath(), destPath))
                            emit logMessage(tr("[COPIED & VERIFIED] %1").arg(relativePath));
                        else
                            emit logMessage(tr("[INTEGRITY ERROR] %1").arg(relativePath));
                    }
                }
            } else {
                // Check if files are already identical
                if (verifyIntegrity(info.absoluteFilePath(), destPath)) {
                    emit logMessage(tr("[IDENTICAL] %1").arg(relativePath));
                    continue;
                }

                if (dryRun) {
                    if (info.lastModified() > destInfo.lastModified())
                        emit logMessage(tr("[NEWER] %1").arg(destPath));
                    continue;
                }

                bool doOverwrite = false;
                if (m_policy == ConflictPolicy::OverwriteAll) {
                    doOverwrite = true;
                } else if (m_policy == ConflictPolicy::KeepNewer) {
                    doOverwrite = (info.lastModified() > destInfo.lastModified());
                } else if (m_policy == ConflictPolicy::SkipAll) {
                    doOverwrite = false;
                } else if (m_policy == ConflictPolicy::Prompt) {
                    m_waitingForUser = true;
                    m_userDecision = -1;
                    emit conflictDetected(info.absoluteFilePath(), destPath);
                    while(m_waitingForUser) {
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
                    }
                    if (m_userDecision == 1) doOverwrite = true;
                }

                if (doOverwrite) {
                    QFile::remove(destPath);
                    if (QFile::copy(info.absoluteFilePath(), destPath)) {
                        if (verifyIntegrity(info.absoluteFilePath(), destPath))
                            emit logMessage(tr("[UPDATED & VERIFIED] %1").arg(relativePath));
                        else
                            emit logMessage(tr("[INTEGRITY ERROR] %1").arg(relativePath));
                    }
                } else {
                    emit logMessage(tr("[SKIPPED] %1").arg(relativePath));
                }
            }
        }
    }
}

void SyncEngine::syncTwoWay(const QDir &src, const QDir &dst, bool dryRun) {
    syncOneWay(src, dst, dryRun);
    syncOneWay(dst, src, dryRun);
}

bool SyncEngine::verifyIntegrity(const QString &src, const QString &dst) {
    return calculateHash(src, QCryptographicHash::Sha256) == calculateHash(dst, QCryptographicHash::Sha256);
}

QMap<QString, QStringList> SyncEngine::findDuplicates(const QString &directory) {
    emit logMessage(tr("Scanning for duplicates in %1...").arg(directory));
    QMap<QString, QStringList> hashMap;
    scanForDuplicates(QDir(directory), hashMap);

    QMap<QString, QStringList> duplicates;
    for (auto it = hashMap.begin(); it != hashMap.end(); ++it) {
        if (it.value().size() > 1) {
            duplicates.insert(it.key(), it.value());
        }
    }
    emit finished(tr("Found %1 duplicate groups.").arg(duplicates.size()));
    return duplicates;
}

void SyncEngine::scanForDuplicates(const QDir &dir, QMap<QString, QStringList> &hashMap) {
    QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : entries) {
        if (info.isDir()) {
            scanForDuplicates(QDir(info.absoluteFilePath()), hashMap);
        } else {
            QString hash = calculateHash(info.absoluteFilePath());
            if (!hash.isEmpty()) {
                hashMap[hash].append(info.absoluteFilePath());
                emit logMessage(tr("Hashed: %1").arg(info.fileName()));
            }
        }
    }
}

QString SyncEngine::calculateHash(const QString &filePath, QCryptographicHash::Algorithm algorithm) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash hash(algorithm);
    if (hash.addData(&file)) return hash.result().toHex();
    return QString();
}

int SyncEngine::countFiles(const QDir &dir) {
    int count = 0;
    QDirIterator it(dir.path(), QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) { it.next(); count++; }
    return count;
}

qint64 SyncEngine::getDirectorySize(const QString &directory) {
    qint64 size = 0;
    QDirIterator it(directory, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        size += it.fileInfo().size();
    }
    emit dirSizeCalculated(directory, size);
    return size;
}

void SyncEngine::deepSearch(const QString &directory, const QString &fileNamePattern, const QString &contentPattern) {
    emit logMessage(tr("Deep searching in %1...").arg(directory));
    QDir dir(directory);
    QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QFileInfo &info : entries) {
        if (info.isDir()) {
            deepSearch(info.absoluteFilePath(), fileNamePattern, contentPattern);
        } else {
            bool nameMatch = fileNamePattern.isEmpty() || info.fileName().contains(fileNamePattern, Qt::CaseInsensitive);
            bool contentMatch = contentPattern.isEmpty();
            
            if (nameMatch && !contentPattern.isEmpty()) {
                QFile file(info.absoluteFilePath());
                if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    QTextStream in(&file);
                    if (in.readAll().contains(contentPattern, Qt::CaseInsensitive)) contentMatch = true;
                }
            }

            if (nameMatch && contentMatch) {
                emit searchResultFound(info.absoluteFilePath());
            }
        }
    }
}
