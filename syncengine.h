#ifndef SYNCENGINE_H
#define SYNCENGINE_H

#include <QObject>
#include <QMap>
#include <QStringList>
#include <QDir>
#include <QFileInfoList>
#include <QCryptographicHash>

class SyncEngine : public QObject {
    Q_OBJECT
public:
    enum class SyncMode {
        OneWay,
        TwoWay,
        CompareOnly
    };

    enum class ConflictPolicy {
        Prompt,
        KeepNewer,
        OverwriteAll,
        SkipAll
    };

    SyncEngine(QObject *parent = nullptr);

    void sync(const QString &sourceDir, const QString &destDir, SyncMode mode, ConflictPolicy policy = ConflictPolicy::KeepNewer);
    QMap<QString, QStringList> findDuplicates(const QString &directory);
    void deepSearch(const QString &directory, const QString &fileNamePattern, const QString &contentPattern = "");
    qint64 getDirectorySize(const QString &directory);

signals:
    void progressUpdated(int current, int total);
    void logMessage(const QString &message);
    void finished(const QString &summary);
    void conflictDetected(const QString &srcPath, const QString &dstPath);
    void searchResultFound(const QString &filePath);
    void dirSizeCalculated(const QString &path, qint64 size);

public slots:
    void resolveConflict(int decision); // 0: Skip, 1: Overwrite, 2: Keep Both

private:
    void syncOneWay(const QDir &src, const QDir &dst, bool dryRun = false);
    void syncTwoWay(const QDir &src, const QDir &dst, bool dryRun = false);
    
    ConflictPolicy m_policy;
    int m_userDecision; // -1: Wait, 0: Skip, 1: Overwrite
    bool m_waitingForUser;
    void scanForDuplicates(const QDir &dir, QMap<QString, QStringList> &hashMap);

    QString calculateHash(const QString &filePath, QCryptographicHash::Algorithm algorithm = QCryptographicHash::Md5);
    int countFiles(const QDir &dir);
    bool verifyIntegrity(const QString &src, const QString &dst);
    int m_processedFiles = 0;
    int m_totalFiles = 0;
};


#endif // SYNCENGINE_H
