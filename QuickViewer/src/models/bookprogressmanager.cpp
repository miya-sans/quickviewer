
#include "bookprogressmanager.h"
#include "qvapplication.h"

// the progress is written this long after the last change, so a series of page turns is written once
#define SAVE_DELAY 2000

BookProgressManager::BookProgressManager(QObject *parent)
    : QObject(parent)
    , m_iniPath(qApp->getFilePathOfApplicationSetting(PROGRESS_INI))
    , m_loaded(false)
    , m_saveId(0)
{
    // the stamp before the reading: a change made meanwhile is read again later
    m_stamp = stampOf(m_iniPath);
    QString iniPath = m_iniPath;
    m_loading = QtConcurrent::run([iniPath]{ return read(iniPath); });

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(SAVE_DELAY);
    connect(&m_saveTimer, SIGNAL(timeout()), this, SLOT(onSaveTimer_timeout()));
    // writing the file takes about 30 ms with a few hundred volumes, not to be done between page turns
    m_savePool.setMaxThreadCount(1);
}

QString BookProgressManager::keyOf(const QString &path)
{
    QString key = QDir::fromNativeSeparators(path);
#ifdef Q_OS_WIN
    // the same file may be given in another case (Explorer, the history, a dropped file)
    key = key.toLower();
#endif
    return key;
}

BookProgressManager::FileStamp BookProgressManager::stampOf(const QString &iniPath)
{
    QFileInfo info(iniPath);
    if(!info.exists())
        return FileStamp(-1, -1);
    return FileStamp(info.size(), info.lastModified().toMSecsSinceEpoch());
}

BookProgressManager::BookProgressMap BookProgressManager::read(const QString& iniPath)
{
    QSettings settings(iniPath, QSettings::IniFormat);

    BookProgressMap result;
    foreach(const QString& g, settings.childGroups()) {
        settings.beginGroup(g);
        QString path = settings.value("Path", "").toString();
        if(!path.isEmpty()) {
            BookProgress book = {
                settings.value("Title", "").toString(),
                path,
                settings.value("CurrenPage", "").toString(),
                settings.value("Pages", 0).toInt(),
                settings.value("Current", 0).toInt(),
                settings.value("Completed", false).toBool(),
            };
            result[keyOf(path)] = book;
        }
        settings.endGroup();
    }
    return result;
}

BookProgressManager::SaveResult BookProgressManager::saveChanges(const QString &iniPath, const BookProgressMap &changes)
{
    // the file as other QuickViewers left it, with the volumes read here
    SaveResult result;
    result.books = read(iniPath);
    for(auto it = changes.constBegin(); it != changes.constEnd(); ++it)
        result.books[it.key()] = it.value();

    {
        QSettings settings(iniPath, QSettings::IniFormat);
        settings.clear();
        int n = 0;
        foreach(const BookProgress& book, result.books) {
            settings.beginGroup(QString("Volume_%1").arg(++n, 4, 10, QChar('0')));
            settings.setValue("Title", book.Title);
            settings.setValue("Path", book.Path);
            settings.setValue("CurrenPage", book.CurrenPage);
            settings.setValue("Pages", book.Pages);
            settings.setValue("Current", book.Current);
            settings.setValue("Completed", book.Completed);
            settings.endGroup();
        }
        settings.sync();
        result.ok = settings.status() == QSettings::NoError;
        if(!result.ok)
            qDebug() << "BookProgressManager: could not write" << iniPath << settings.status();
    }
    result.stamp = stampOf(iniPath);
    return result;
}

void BookProgressManager::waitLoaded()
{
    if(m_loaded)
        return;
    // waits for the reading, or reads here if it has not started yet
    m_books = m_loading.result();
    m_loaded = true;
}

bool BookProgressManager::find(QString path, BookProgress &book, bool reread)
{
    QMutexLocker locker(&m_mutex);
    waitLoaded();
    if(reread) {
        FileStamp stamp = stampOf(m_iniPath);
        if(stamp != m_stamp) {
            // another QuickViewer saved its progress. What was read here and is not saved yet stays
            BookProgressMap books = read(m_iniPath);
            foreach(const QString& key, m_changed + m_saving)
                books[key] = m_books[key];
            m_books = books;
            m_stamp = stamp;
        }
    }
    auto it = m_books.constFind(keyOf(path));
    if(it == m_books.constEnd())
        return false;
    book = it.value();
    return true;
}

void BookProgressManager::insert(QString path, const BookProgress &value)
{
    QMutexLocker locker(&m_mutex);
    waitLoaded();
    QString key = keyOf(path);
    auto it = m_books.constFind(key);
    if(it != m_books.constEnd()) {
        const BookProgress& old = it.value();
        if(old.Path == value.Path && old.CurrenPage == value.CurrenPage && old.Pages == value.Pages
                && old.Current == value.Current && old.Completed == value.Completed)
            return;
        // a finished volume opens at its first page, and stays finished until a page is turned
        if(old.Completed && old.Pages == value.Pages && value.Current == 0 && !value.Completed)
            return;
    }
    m_books.insert(key, value);
    m_changed.insert(key);
    m_saveTimer.start();
}

void BookProgressManager::onSaveTimer_timeout()
{
    if(!qApp->SaveReadProgress())
        return;
    BookProgressMap changes;
    int id;
    {
        QMutexLocker locker(&m_mutex);
        // one save at a time: the changes made meanwhile are saved after it
        if(!m_saving.isEmpty() || m_changed.isEmpty())
            return;
        foreach(const QString& key, m_changed)
            changes.insert(key, m_books[key]);
        m_saving = m_changed;
        m_changed.clear();
        id = ++m_saveId;
    }
    QString iniPath = m_iniPath;
    m_saveFuture = QtConcurrent::run(&m_savePool, [this, iniPath, changes, id]{
        SaveResult result = saveChanges(iniPath, changes);
        result.id = id;
        QMetaObject::invokeMethod(this, [this, result]{ onSaveDone(result); }, Qt::QueuedConnection);
        return result;
    });
}

void BookProgressManager::onSaveDone(const SaveResult &result)
{
    bool again;
    {
        QMutexLocker locker(&m_mutex);
        finishSave(result);
        again = !m_changed.isEmpty();
    }
    if(again)
        m_saveTimer.start();
}

void BookProgressManager::finishSave(const SaveResult &result)
{
    // finished already by save()
    if(result.id != m_saveId || m_saving.isEmpty())
        return;
    if(result.ok) {
        // the file now, with the changes made here meanwhile
        BookProgressMap books = result.books;
        foreach(const QString& key, m_changed)
            books[key] = m_books[key];
        m_books = books;
        m_stamp = result.stamp;
    } else {
        // tried again at the next change or at the end
        m_changed += m_saving;
    }
    m_saving.clear();
}

void BookProgressManager::save()
{
    m_saveTimer.stop();
    QMutexLocker locker(&m_mutex);
    // the save running on its thread first
    if(!m_saving.isEmpty())
        finishSave(m_saveFuture.result());
    waitLoaded();
    if(m_changed.isEmpty())
        return;

    BookProgressMap changes;
    foreach(const QString& key, m_changed)
        changes.insert(key, m_books[key]);
    m_saving = m_changed;
    m_changed.clear();
    SaveResult result = saveChanges(m_iniPath, changes);
    result.id = ++m_saveId;
    finishSave(result);
}
