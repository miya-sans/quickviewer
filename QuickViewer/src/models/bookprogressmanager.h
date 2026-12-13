#ifndef BOOKSHELFMANAGER_H
#define BOOKSHELFMANAGER_H

#include <QtGui>
#include <QtCore>
#include <QtConcurrent>

#include "qv_init.h"

/**
 * @brief The BookProgress class
 * the page progress of volume
 */
class BookProgress
{
public:
    QString Title;
    QString Path;
    QString CurrenPage;
    int Pages;
    int Current;
    bool Completed;
};

/**
 * @brief The BookProgressManager class
 * the page progress of volumes (archives and folders), saved into progress.ini.
 *
 * The file is read on a worker thread at the start, and every call waits for it:
 * a volume opened at the start (an archive given on the command line) finds its progress too.
 * Changes are written on a thread of their own a moment after the last page turn, not only when the app closes,
 * and are merged with what other running QuickViewers wrote into the file.
 * find() may be called from any thread; insert() and save() only from the GUI thread.
 */
class BookProgressManager : public QObject
{
    Q_OBJECT
public:
    typedef QMap<QString, BookProgress> BookProgressMap;

    BookProgressManager(QObject* parent);
    /**
     * @brief save writes the changed progress into progress.ini now (at the end)
     */
    void save();

    /**
     * @brief find the progress of a volume
     * @param reread read progress.ini again if another QuickViewer changed it (for a volume being opened)
     */
    bool find(QString path, BookProgress& book, bool reread=false);
    /**
     * @brief insert sets the progress of a volume. It is saved a moment later (if SaveReadProgress)
     */
    void insert(QString path, const BookProgress& value);

private slots:
    void onSaveTimer_timeout();

private:
    typedef QPair<qint64, qint64> FileStamp;
    struct SaveResult {
        int id = 0;
        bool ok = false;
        // the whole file as written
        BookProgressMap books;
        FileStamp stamp;
    };
    static QString keyOf(const QString& path);
    static FileStamp stampOf(const QString& iniPath);
    static BookProgressMap read(const QString& iniPath);
    /**
     * @brief saveChanges writes the changes into the file as other QuickViewers left it
     */
    static SaveResult saveChanges(const QString& iniPath, const BookProgressMap& changes);
    void onSaveDone(const SaveResult& result);
    // with m_mutex locked
    void waitLoaded();
    void finishSave(const SaveResult& result);

    QMutex m_mutex;
    QString m_iniPath;
    QFuture<BookProgressMap> m_loading;
    bool m_loaded;
    // keyed by keyOf(path)
    BookProgressMap m_books;
    // the volumes whose progress changed here and is not saved yet
    QSet<QString> m_changed;
    // the volumes being saved
    QSet<QString> m_saving;
    int m_saveId;
    // size and time of progress.ini when it was last read or written here
    FileStamp m_stamp;
    QTimer m_saveTimer;
    QThreadPool m_savePool;
    QFuture<SaveResult> m_saveFuture;
};

#endif // BOOKSHELFMANAGER_H
