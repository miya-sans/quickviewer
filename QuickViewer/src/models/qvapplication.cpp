#include <QtGui>
//#include <QtOpenGL>
#include "fileloader7zarchive.h"

#ifdef Q_OS_WIN
#include <shlobj.h>
#endif

#include "qvapplication.h"
#include "qv_init.h"
#include "ui_mainwindow.h"
#include <QSvgRenderer>

QVApplication::QVApplication(int &argc, char **argv)
    : QApplication(argc, argv)
    , m_mainThread(QThread::currentThread())
    , m_maxTextureSize(4096)
    , m_imageSortBy(qvEnums::SortByFileName)
    , m_innerFrameShowing(false)
    , m_effect(qvEnums::Bilinear)
    , m_translator(nullptr)
    , m_settings(nullptr)
    , m_bookshelfManager(nullptr)
    , m_languageSelector("quickviewer_", getTranslationPath())
    , m_qtbaseLanguageSelector("qt_", getTranslationPath())
#if defined(Q_OS_WIN)
    , m_portable(true)
#endif
{
    setApplicationVersion(APP_VERSION);
    setApplicationName(APP_NAME);
    //setOrganizationName(APP_ORGANIZATION);
//    qDebug() << "TranslationsPath" << QLibraryInfo::location(QLibraryInfo::TranslationsPath);

#if defined(Q_OS_WIN)
    // Since there is an evil implementation that forcibly installs QuickViewer in Windows "C:/Program Files", the specification is changed as follows.
    // Once assuming that it is a Portable environment, if there is QuickViewer in "C:/Program Files", it corresponds by denying it.
    QByteArray programFiles = qgetenv("ProgramFiles");
    QString appdir = applicationDirPath();
    if(QDir::toNativeSeparators(appdir).startsWith(programFiles))
        m_portable = false;

    if(!m_portable)
#endif
    {
        // In a non-portable environment, QuickViewer creates a directory for the application
        // in a fixed PATH inside the user directory, and stores data files in it.
#  if    defined(Q_OS_MAC) || defined(Q_OS_LINUX)
        QString datapath = QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)).filePath(QV_DATADIR);
#  elif  defined(Q_OS_WIN)
        QString datapath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
//        qDebug() << datapath;
#  endif
        QDir dir(datapath);
        QFile filedatabase(dir.filePath(QV_THUMBNAILS));
        if(!filedatabase.exists()) {
            if(!dir.exists())
                dir.mkpath(".");
            // write out thumbnail database from the resource into Application data directory
            QFile resdatabase(QStringLiteral(":/databases/thumbnail_database"));
            qDebug() << resdatabase.exists();
            if(resdatabase.open(QIODevice::ReadOnly)) {
                auto dat = resdatabase.readAll();
                if(filedatabase.open(QIODevice::WriteOnly)) {
                    filedatabase.write(dat);
                    filedatabase.close();
                }
            }

        }
    }
//#endif
    m_settings = new QSettings(getFilePathOfApplicationSetting(APP_INI), QSettings::IniFormat, this);

    m_languageSelector.initialize();
    m_qtbaseLanguageSelector.copyLanguages(m_languageSelector.Languages());
    //m_settings->setIniCodec(QTextCodec::codecForName("UTF-8"));
    connect(&m_languageSelector, SIGNAL(languageChanged(QString)), &m_qtbaseLanguageSelector, SLOT(resetTranslator(QString)));
    registDefaultKeyMap();
    registDefaultMouseMap();
    m_nativeStyleName = style()->name();
    loadSettings();

    FileLoader7zArchive::initializeLib();

    // Qt6 has a limit on loading large images, but this is inconvenient,
    // so we will relax this limit (and in the future make it a configurable value).
#ifdef Q_PROCESSOR_X86_64
    // Large images (e.g. 16 bits per channel) need more than 1GB while decoding
    QImageReader::setAllocationLimit(4096);
#else
    QImageReader::setAllocationLimit(1024);
#endif
}

QVApplication::~QVApplication()
{
    FileLoader7zArchive::uninitializeLib();
}

QString QVApplication::getApplicationFilePath(QString subFilePath)
{
    return QDir::toNativeSeparators(QString("%1/%2").arg(applicationDirPath()).arg(subFilePath));
}

QString QVApplication::getFilePathOfApplicationSetting(QString subFilePath)
{
#ifdef Q_OS_WIN
    if(m_portable) {
        return getApplicationFilePath(subFilePath);
    } else {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(subFilePath);
    }
#else
    return getUserHomeFilePath(subFilePath);
#endif
}

QString QVApplication::getUserHomeFilePath(QString subFilePath)
{
    return QDir::toNativeSeparators(QString("%1/%2").arg(QString(qgetenv("HOME"))).arg(subFilePath));
}

QString QVApplication::getTranslationPath()
{
    // ATTENTION:
    // default 'QLibraryInfo::location(TranslationsPath)' is "[QTDIR]/translations"
#ifdef _DEBUG
    return getApplicationFilePath("translations");
#else
    return QLibraryInfo::location(QLibraryInfo::TranslationsPath);
#endif
}

QString QVApplication::CatalogDatabasePath()
{
    return getFilePathOfApplicationSetting(m_catalogDatabasePath);
}

void QVApplication::myInstallTranslator()
{
    m_languageSelector.resetTranslator(UiLanguage());
    // It is "" when it is started for the first time,
    // but it is better to set the value in order to cause unnecessary processing
    if(m_uiLanguage.isEmpty())
        setUiLanguage(m_languageSelector.language());
}

void QVApplication::registDefaultKeyMap()
{
    // Default key configs
    // Esc leaves fullscreen, or closes the window when it is not fullscreen
    m_keyActions.addDefaultKey("actionExitApplicationOrFullscreen", QKeySequence("Esc"));
    m_keyActions.addDefaultKey("actionNextPage", QKeySequence("L, Right, Space, D"));
    m_keyActions.addDefaultKey("actionPrevPage", QKeySequence("H, Left, Backspace, A"));
    m_keyActions.addDefaultKey("actionFastForward", QKeySequence("Shift+L, Num+3"));
    m_keyActions.addDefaultKey("actionFastBackward", QKeySequence("Shift+H, Num+1"));
    m_keyActions.addDefaultKey("actionLastPage", QKeySequence("Ctrl+L, End"));
    m_keyActions.addDefaultKey("actionFirstPage", QKeySequence("Ctrl+H, Home"));
    m_keyActions.addDefaultKey("actionNextVolume", QKeySequence("Ctrl+J, PgDown, X"));
    m_keyActions.addDefaultKey("actionPrevVolume", QKeySequence("Ctrl+K, PgUp, Z"));
    m_keyActions.addDefaultKey("actionZoomIn", QKeySequence("K, Num++, Up, W"));
    m_keyActions.addDefaultKey("actionZoomOut", QKeySequence("J, Num+-, Down, S"));
    m_keyActions.addDefaultKey("actionRenameImageFile", QKeySequence("F2"));
    m_keyActions.addDefaultKey("actionShowFolder", QKeySequence("F4"));
    m_keyActions.addDefaultKey("actionShowCatalog", QKeySequence("Ctrl+/, F6"));
    m_keyActions.addDefaultKey("actionSlideShow", QKeySequence("F7"));
    m_keyActions.addDefaultKey("actionStayOnTop", QKeySequence("F8"));
    m_keyActions.addDefaultKey("actionShowMenuBar", QKeySequence("F9"));
    m_keyActions.addDefaultKey("actionDualView", QKeySequence("Y, F10"));
    m_keyActions.addDefaultKey("actionFullscreen", QKeySequence("F11"));
    // F zooms to fit (Fit to window), M toggles fitting
    m_keyActions.addDefaultKey("actionFitting", QKeySequence("M, F12, Num+*"));
    m_keyActions.addDefaultKey("actionFitToWindow", QKeySequence("F"));
    m_keyActions.addDefaultKey("actionRotate", QKeySequence("R"));
    m_keyActions.addDefaultKey("actionRecyclePage", QKeySequence("Del, Q"));
    m_keyActions.addDefaultKey("actionDeletePage", QKeySequence("Shift+Del"));
    // Ctrl+C copies the file (paste it in Explorer), Ctrl+Shift+C its path; copying the image has no key
    m_keyActions.addDefaultKey("actionCopyFile", QKeySequence("Ctrl+C"));
    m_keyActions.addDefaultKey("actionCopyPath", QKeySequence("Ctrl+Shift+C"));
    m_keyActions.addDefaultKey("actionCopyToFolder", QKeySequence("E"));
    m_keyActions.addDefaultKey("actionSetCopyFolder", QKeySequence("Shift+E"));
    m_keyActions.addDefaultKey("actionMaximizeOrNormal", QKeySequence("Return, Num+Enter"));
    m_keyActions.addDefaultKey("actionShowPrompt", QKeySequence("P"));
    m_keyActions.addDefaultKey("actionShowCaption", QKeySequence("O"));
}

void QVApplication::registDefaultMouseMap()
{
    // Default mouse configs
    m_mouseActions.addDefaultKey("actionNextPage", QMouseSequence("+::ForwardButton"));
    m_mouseActions.addDefaultKey("actionPrevPage", QMouseSequence("+::BackButton"));
    m_mouseActions.addDefaultKey("actionContextMenu", QMouseSequence("+::RightButton"));
    m_mouseActions.addDefaultKey("actionFitting", QMouseSequence("+::RightButton+MiddleButton, Ctrl+::MiddleButton"));
    // the wheel zooms finely (ImageView::wheelEvent), the pages are turned with the keys and the back/forward buttons
    m_mouseActions.addDefaultKey("actionZoomIn", QMouseSequence("+::WheelUp, +::RightButton+WheelUp, Ctrl+::WheelUp"));
    m_mouseActions.addDefaultKey("actionZoomOut", QMouseSequence("+::WheelDown, +::RightButton+WheelDown, Ctrl+::WheelDown"));
    m_mouseActions.addDefaultKey("actionFullscreen", QMouseSequence("+::MiddleButton"));
}

void QVApplication::registActions(Ui::MainWindow *ui)
{
    // File
    QString groupName = tr("File", "File Action Group");
    m_keyActions.registAction("actionOpenFolder", ui->actionOpenFolder, groupName);
    m_keyActions.registAction("actionClearHistory", ui->actionClearHistory, groupName);
    m_keyActions.registAction("actionAutoLoaded", ui->actionAutoLoaded, groupName);
    m_keyActions.registAction("actionExit", ui->actionExit, groupName);


    // Bookmark
    groupName = tr("Bookmark", "Bookmark Action Group");
    m_keyActions.registAction("actionClearBookmarks", ui->actionClearBookmarks, groupName);
    m_keyActions.registAction("actionLoadBookmark", ui->actionLoadBookmark, groupName);
    m_keyActions.registAction("actionSaveBookmark", ui->actionSaveBookmark, groupName);

    // Navigation
    groupName = tr("Navigation", "Navigation Action Group");
    m_keyActions.registAction("actionNextPage", ui->actionNextPage, groupName);
    m_keyActions.registAction("actionPrevPage", ui->actionPrevPage, groupName);
    m_keyActions.registAction("actionNextPageOrVolume", ui->actionNextPageOrVolume, groupName);
    m_keyActions.registAction("actionPrevPageOrVolume", ui->actionPrevPageOrVolume, groupName);
    m_keyActions.registAction("actionTurnPageOnLeft", ui->actionTurnPageOnLeft, groupName);
    m_keyActions.registAction("actionTurnPageOnRight", ui->actionTurnPageOnRight, groupName);
    m_keyActions.registAction("actionFastForward", ui->actionFastForward, groupName);
    m_keyActions.registAction("actionFastBackward", ui->actionFastBackward, groupName);
    m_keyActions.registAction("actionLastPage", ui->actionLastPage, groupName);
    m_keyActions.registAction("actionFirstPage", ui->actionFirstPage, groupName);
    m_keyActions.registAction("actionNextVolume", ui->actionNextVolume, groupName);
    m_keyActions.registAction("actionPrevVolume", ui->actionPrevVolume, groupName);
    m_keyActions.registAction("actionNextOnePage", ui->actionNextOnePage, groupName);
    m_keyActions.registAction("actionPrevOnePage", ui->actionPrevOnePage, groupName);
    m_keyActions.registAction("actionSlideShow", ui->actionSlideShow, groupName);

    // Folder
    groupName = tr("Folder", "Folder Action Group");
    m_keyActions.registAction("actionShowFolder", ui->actionShowFolder, groupName);
    m_keyActions.registAction("actionShowSubfolders", ui->actionShowSubfolders, groupName);

    // Catalog
    groupName = tr("Catalog", "Catalog Action Group");
    m_keyActions.registAction("actionShowCatalog", ui->actionShowCatalog, groupName);
    m_keyActions.registAction("actionSearchTitleWithOptions", ui->actionSearchTitleWithOptions, groupName);
    m_keyActions.registAction("actionCatalogTitleWithoutOptions", ui->actionCatalogTitleWithoutOptions, groupName);
    m_keyActions.registAction("actionCatalogIconLongText", ui->actionCatalogIconLongText, groupName);

    // Image
    groupName = tr("Image", "Image Action Group");
    m_keyActions.registAction("actionRotate", ui->actionRotate, groupName);
    m_keyActions.registAction("actionFitting", ui->actionFitting, groupName);
    m_keyActions.registAction("actionFitToWindow", ui->actionFitToWindow, groupName);
    m_keyActions.registAction("actionFitToWidth", ui->actionFitToWidth, groupName);
    m_keyActions.registAction("actionZoomIn", ui->actionZoomIn, groupName);
    m_keyActions.registAction("actionZoomOut", ui->actionZoomOut, groupName);
    m_keyActions.registAction("actionDontEnlargeSmallImagesOnFitting", ui->actionDontEnlargeSmallImagesOnFitting, groupName);
    m_keyActions.registAction("actionScrollWithCursorWhenZooming", ui->actionScrollWithCursorWhenZooming, groupName);
    m_keyActions.registAction("actionLoupeTool", ui->actionLoupeTool, groupName);

    groupName = tr("Dual View", "Dual View Action Group");
    m_keyActions.registAction("actionDualView", ui->actionDualView, groupName);
    m_keyActions.registAction("actionRightSideBook", ui->actionRightSideBook, groupName);
    m_keyActions.registAction("actionWideImageAsOneView", ui->actionWideImageAsOneView, groupName);
    m_keyActions.registAction("actionFirstImageAsOneView", ui->actionFirstImageAsOneView, groupName);
    m_keyActions.registAction("actionSeparatePagesWhenWideImage", ui->actionSeparatePagesWhenWideImage, groupName);

    // View
    groupName = tr("View", "View Action Group");
    m_keyActions.registAction("actionLargeToolbarIcons", ui->actionLargeToolbarIcons, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);
    m_keyActions.registAction("actionShowStatusBar", ui->actionShowStatusBar, groupName);
    m_keyActions.registAction("actionShowPrompt", ui->actionShowPrompt, groupName);
    m_keyActions.registAction("actionShowCaption", ui->actionShowCaption, groupName);
    m_keyActions.registAction("actionShowPageBar", ui->actionShowPageBar, groupName);
    m_keyActions.registAction("actionShowMenuBar", ui->actionShowMenuBar, groupName);
    m_keyActions.registAction("actionShowFullscreenSignage", ui->actionShowFullscreenSignage, groupName);
    m_keyActions.registAction("actionRestoreWindowState", ui->actionRestoreWindowState, groupName);
    m_keyActions.registAction("actionFullscreen", ui->actionFullscreen, groupName);
    m_keyActions.registAction("actionExitApplicationOrFullscreen", ui->actionExitApplicationOrFullscreen, groupName);
    m_keyActions.registAction("actionExitFullscreen", ui->actionExitFullscreen, groupName);
    m_keyActions.registAction("actionMaximizeOrNormal", ui->actionMaximizeOrNormal, groupName);
    m_keyActions.registAction("actionShowPanelSeparateWindow", ui->actionShowPanelSeparateWindow, groupName);
    m_keyActions.registAction("actionStayOnTop", ui->actionStayOnTop, groupName);
    m_keyActions.registAction("actionHideMouseCursorInFullscreen", ui->actionHideMouseCursorInFullscreen, groupName);
    m_keyActions.registAction("actionSortByFileName", ui->actionSortByFileName, groupName);
    m_keyActions.registAction("actionSortByFileNameDescending", ui->actionSortByFileNameDescending, groupName);
    m_keyActions.registAction("actionSortByFileSize", ui->actionSortByFileSize, groupName);
    m_keyActions.registAction("actionSortByFileSizeDescending", ui->actionSortByFileSizeDescending, groupName);
    m_keyActions.registAction("actionSortByModifiedTime", ui->actionSortByModifiedTime, groupName);
    m_keyActions.registAction("actionSortByModifiedTimeDescending", ui->actionSortByModifiedTimeDescending, groupName);

    // ContextMenu
    groupName = tr("ContextMenu", "ContextMenu Action Group");
    m_keyActions.registAction("actionContextMenu", ui->actionContextMenu, groupName);
    m_keyActions.registAction("actionOpenFiler", ui->actionOpenFiler, groupName);
    m_keyActions.registAction("actionOpenExif", ui->actionOpenExif, groupName);
    m_keyActions.registAction("actionCopyPage", ui->actionCopyPage, groupName);
    m_keyActions.registAction("actionCopyFile", ui->actionCopyFile, groupName);
    m_keyActions.registAction("actionCopyPath", ui->actionCopyPath, groupName);
    m_keyActions.registAction("actionCopyToFolder", ui->actionCopyToFolder, groupName);
    m_keyActions.registAction("actionSetCopyFolder", ui->actionSetCopyFolder, groupName);
    m_keyActions.registAction("actionRecyclePage", ui->actionRecyclePage, groupName);
    m_keyActions.registAction("actionDeletePage", ui->actionDeletePage, groupName);
    m_keyActions.registAction("actionMailAttachment", ui->actionMailAttachment, groupName);
    m_keyActions.registAction("actionRenameImageFile", ui->actionRenameImageFile, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);

    // Shader
    groupName = tr("Shader", "Shader Action Group");
    m_keyActions.registAction("actionShaderBilinear", ui->actionShaderBilinear, groupName);
#ifndef QV_WITHOUT_OPENGL
    m_keyActions.registAction("actionShaderBicubic", ui->actionShaderBicubic, groupName);
    m_keyActions.registAction("actionShaderLanczos", ui->actionShaderLanczos, groupName);
#endif
//    m_keyActions.registAction("actionShaderBilinearBeforeCpuBicubic", ui->actionShaderBilinearBeforeCpuBicubic, groupName);
    m_keyActions.registAction("actionShaderCpuBicubic", ui->actionShaderCpuBicubic, groupName);
    m_keyActions.registAction("actionShaderCpuSpline16", ui->actionShaderCpuSpline16, groupName);
    m_keyActions.registAction("actionShaderCpuSpline36", ui->actionShaderCpuSpline36, groupName);
    m_keyActions.registAction("actionShaderCpuLanczos3", ui->actionShaderCpuLanczos3, groupName);
    m_keyActions.registAction("actionShaderCpuLanczos4", ui->actionShaderCpuLanczos4, groupName);
    m_keyActions.registAction("actionShaderNearestNeighbor", ui->actionShaderNearestNeighbor, groupName);

    // Help
    groupName = tr("Help", "Help Action Group");
    m_keyActions.registAction("actionOpenKeyConfig", ui->actionOpenKeyConfig, groupName);
    m_keyActions.registAction("actionOpenMouseConfig", ui->actionOpenMouseConfig, groupName);
    m_keyActions.registAction("actionOpenOptionsDialog", ui->actionOpenOptionsDialog, groupName);
    m_keyActions.registAction("actionProjectWeb", ui->actionProjectWeb, groupName);
    m_keyActions.registAction("actionCheckVersion", ui->actionCheckVersion, groupName);
    m_keyActions.registAction("actionAppVersion", ui->actionAppVersion, groupName);

    m_mouseActions.actions() = m_keyActions.actions();
    m_mouseActions.nameByGroups() = m_keyActions.nameByGroups();
}

void QVApplication::addHistory(QString path)
{
    const QString unixpath = QDir::fromNativeSeparators(path);
    if(m_history.contains(unixpath)) {
        m_history.removeOne(unixpath);
    }
    m_history.push_front(unixpath);
    while(m_history.size() > m_maxHistoryCount)
        m_history.pop_back();
}

void QVApplication::addBookMark(QString path, bool canDumplication)
{
    const QString unixpath = QDir::fromNativeSeparators(path);
    if(canDumplication) {
        m_bookmarks.push_front(unixpath);
        return;
    }
    if(m_bookmarks.contains(unixpath)) {
        m_bookmarks.removeOne(unixpath);
    }
    m_bookmarks.push_front(unixpath);
    while(m_bookmarks.size() > m_maxBookmarkCount)
        m_bookmarks.pop_back();
}


QString QVApplication::getDefaultPictureFolderPath()
{
    QString path = "./";
#ifdef Q_OS_WIN
    int nFolder = CSIDL_MYPICTURES;
    HRESULT result;
    LPITEMIDLIST pidl;
    std::string str;
    IMalloc *pMalloc;
    WCHAR szPath[MAX_PATH+1];

    SHGetMalloc(&pMalloc);
    result = ::SHGetSpecialFolderLocation(NULL, nFolder, &pidl);

    if (SUCCEEDED(result))
    {
        ::SHGetPathFromIDList(pidl, szPath);
        path = QString::fromWCharArray(szPath);
        pMalloc->Free(pidl);
    }
    pMalloc->Release();
#else
    path = "~/";
#endif
    return path;
}

// Revision of the settings file. Files without it were saved with the original defaults of QuickViewer
#define QV_SETTINGS_REVISION 8

void QVApplication::migrateSettings()
{
    int revision = m_settings->value("Others/SettingsRevision", 0).toInt();
    if(revision >= QV_SETTINGS_REVISION)
        return;
    // Only values that are still the former defaults are changed, so customized values are kept
    auto migrateValue = [&](const QString& key, const QStringList& formers, const QString& current) {
        if(m_settings->contains(key) && formers.contains(m_settings->value(key).toString(), Qt::CaseInsensitive))
            m_settings->setValue(key, current);
    };
    auto migrateKey = [&](const QString& action, const QString& former, const QString& current) {
        QString key = "KeyConfig/" + action;
        if(m_settings->contains(key) && QKeySequence(m_settings->value(key).toString()) == QKeySequence(former))
            m_settings->setValue(key, current);
    };
    // mouse sequences are compared in any order
    auto mouseSet = [](const QString& seq) {
        QStringList list;
        foreach(const QString& s, seq.split(','))
            if(!s.trimmed().isEmpty())
                list << s.trimmed();
        list.sort();
        return list;
    };
    auto migrateMouse = [&](const QString& action, const QString& former, const QString& current) {
        QString key = "MouseConfig/" + action;
        if(m_settings->contains(key) && mouseSet(m_settings->value(key).toString()) == mouseSet(former))
            m_settings->setValue(key, current);
    };

    if(revision < 1) {
        migrateValue("View/BackgroundColor", {"797979", "ff797979", "0x797979"}, "ff000000");
        migrateValue("View/UseCheckeredPattern", {"true"}, "false");
        migrateValue("View/ShowOptionViewOnStartup", {"FolderStartup"}, "NoViewStartup");
        migrateValue("Others/ConfirmDeletePage", {"true"}, "false");
        migrateValue("Appearance/UiTheme", {"Default"}, "Flat");

        migrateKey("actionNextPage", "L, Right, Space", "L, Right, Space, D");
        migrateKey("actionPrevPage", "H, Left, Backspace", "H, Left, Backspace, A");
        migrateKey("actionZoomIn", "K, Num++", "K, Num++, Up, W");
        migrateKey("actionZoomOut", "J, Num+-", "J, Num+-, Down, S");
        // Q and W are used for deleting and zooming
        migrateKey("actionLoadBookmark", "Q", "");
        migrateKey("actionSaveBookmark", "W", "");
        migrateKey("actionRecyclePage", "Del", "Del, Q");
        // F toggles fitting like M (it was given to 'Fit to window' by some settings)
        migrateKey("actionFitToWindow", "F", "");
        migrateKey("actionFitting", "M, F12, Num+*", "F, M, F12, Num+*");
    }
    if(revision < 3) {
        // Esc closes the window again (revision 2 had moved it to 'Exit Fullscreen')
        QString exitKey = "KeyConfig/actionExitApplicationOrFullscreen";
        QString exitFullscreenKey = "KeyConfig/actionExitFullscreen";
        if(m_settings->contains(exitKey) && m_settings->value(exitKey).toString().isEmpty()
           && m_settings->value(exitFullscreenKey, "Esc").toString() == "Esc") {
            m_settings->setValue(exitKey, "Esc");
            m_settings->setValue(exitFullscreenKey, "");
        }
        // fitting enlarges images smaller than the window, and the window is restored like web browsers
        migrateValue("View/DontEnlargeSmallImagesOnFitting", {"true"}, "false");
        migrateValue("WindowState/RestoreWindowState", {"false"}, "true");
    }
    if(revision < 5) {
        // revision 4 had removed the page number from the status bar, it is back with the former bottom bars
        migrateValue("View/StatusTextFormat", {"%p [%s(%m)] %f %2| %p [%s(%m)] %f"}, QV_STATUSBAR_FORMAT);
        // the wheel zooms finely instead of turning pages
        migrateMouse("actionNextPage", "+::WheelDown, +::ForwardButton", "+::ForwardButton");
        migrateMouse("actionPrevPage", "+::WheelUp, +::BackButton", "+::BackButton");
        migrateMouse("actionZoomIn", "+::RightButton+WheelUp, Ctrl+::WheelUp", "+::WheelUp, +::RightButton+WheelUp, Ctrl+::WheelUp");
        migrateMouse("actionZoomOut", "+::RightButton+WheelDown, Ctrl+::WheelDown", "+::WheelDown, +::RightButton+WheelDown, Ctrl+::WheelDown");
    }
    if(revision < 6) {
        // F zooms to fit instead of toggling fitting (revision 1 had moved it from 'Fit to window'), M toggles fitting.
        // 'Fit to window' gets F only when the customized 'Fitting' keys do not use it
        migrateKey("actionFitting", "F, M, F12, Num+*", "M, F12, Num+*");
        QString fitting = QKeySequence(m_settings->value("KeyConfig/actionFitting").toString()).toString(QKeySequence::PortableText);
        if(!fitting.split(", ").contains("F"))
            migrateKey("actionFitToWindow", "", "F");
    }
    if(revision < 7) {
        // the file name and page number are shown in fullscreen again, as in the user's original settings
        migrateValue("View/ShowFullscreenSignage", {"false"}, "true");
    }
    if(revision < 8) {
        // Ctrl+C copies the file instead of the image, Ctrl+Shift+C the path (Copy Path is new: its key is the default)
        migrateKey("actionCopyPage", "Ctrl+C", "");
        migrateKey("actionCopyFile", "Ctrl+Shift+C", "Ctrl+C");
    }

    m_settings->setValue("Others/SettingsRevision", QV_SETTINGS_REVISION);
    m_settings->sync();
}

#define MAX_RECENT_COPY_DESTINATION_FOLDERS 10

void QVApplication::setCopyDestinationFolder(QString copyDestinationFolder)
{
    m_copyDestinationFolder = copyDestinationFolder;
    m_recentCopyDestinationFolders.removeAll(copyDestinationFolder);
    m_recentCopyDestinationFolders.push_front(copyDestinationFolder);
    while(m_recentCopyDestinationFolders.size() > MAX_RECENT_COPY_DESTINATION_FOLDERS)
        m_recentCopyDestinationFolders.pop_back();
    // saved immediately so that it is kept even if the application does not exit normally
    m_settings->setValue("File/CopyDestinationFolder", m_copyDestinationFolder);
    m_settings->setValue("File/RecentCopyDestinationFolders", m_recentCopyDestinationFolders);
    m_settings->sync();
}

void QVApplication::setShowPromptOverlay(bool show)
{
    m_showPromptOverlay = show;
    m_settings->setValue("PromptOverlay/Visible", show);
}

void QVApplication::setPromptOverlayAllSettings(bool show)
{
    m_promptOverlayAllSettings = show;
    m_settings->setValue("PromptOverlay/AllSettings", show);
}

void QVApplication::setPromptOverlayGeometry(QSize size, int corner, QPoint offset)
{
    m_promptOverlaySize = size;
    m_promptOverlayCorner = corner;
    m_promptOverlayOffset = offset;
    m_settings->setValue("PromptOverlay/Size", size);
    m_settings->setValue("PromptOverlay/Corner", corner);
    m_settings->setValue("PromptOverlay/Offset", offset);
}

void QVApplication::setShowCaptionOverlay(bool show)
{
    m_showCaptionOverlay = show;
    m_settings->setValue("CaptionOverlay/Visible", show);
}

void QVApplication::setCaptionOverlayGeometry(QSize size, int alignment, QPoint offset)
{
    m_captionOverlaySize = size;
    m_captionOverlayAlignment = alignment;
    m_captionOverlayOffset = offset;
    m_settings->setValue("CaptionOverlay/Size", size);
    m_settings->setValue("CaptionOverlay/Alignment", alignment);
    m_settings->setValue("CaptionOverlay/Offset", offset);
}

void QVApplication::setCaptionOverlayMossFields(bool fields)
{
    m_captionOverlayMossFields = fields;
    m_settings->setValue("CaptionOverlay/MossFields", fields);
}

void QVApplication::setCaptionOverlayFolded(const QStringList &suffixes)
{
    m_captionOverlayFolded = suffixes;
    // (an empty list would be written as "@Invalid()")
    if(suffixes.isEmpty())
        m_settings->remove("CaptionOverlay/Folded");
    else
        m_settings->setValue("CaptionOverlay/Folded", suffixes);
}

void QVApplication::setUiTheme(QString uiTheme)
{
    QFile file(":/themes/"+uiTheme+".qss"); // Resource files
    if(!file.open(QFile::ReadOnly)) {
        uiTheme = "Flat";
        file.setFileName(":/themes/"+uiTheme+".qss");
        file.open(QFile::ReadOnly);
    }
    m_uiTheme = uiTheme;
    QString styleSheet = QString::fromUtf8(file.readAll());
    // The themes are designed on Fusion, so that they look the same (and as compact) on every OS.
    // Native styles (e.g. windows11) have larger margins in toolbars and menus
    QString styleName = uiTheme == "Default" ? m_nativeStyleName : QString("Fusion");
    if(style()->name().compare(styleName, Qt::CaseInsensitive) != 0)
        QApplication::setStyle(styleName);
    QApplication::setStyleSheet(styleSheet);

    // A theme can specify the color of the toolbar icons with a comment like "/* icon-color: #dddddd */"
    static const QRegularExpression iconColorExp("icon-color:\\s*(#[0-9a-fA-F]{3,8})");
    QRegularExpressionMatch match = iconColorExp.match(styleSheet);
    m_iconColor = match.hasMatch() ? QColor(match.captured(1)) : QApplication::palette().color(QPalette::ButtonText);
}

QIcon QVApplication::flatIcon(const QString &name, const QColor &color)
{
    QSvgRenderer renderer(QString(":/icons/flat/%1.svg").arg(name));
    QIcon icon;
    if(!renderer.isValid())
        return icon;
    // several sizes for the normal/large toolbar and high DPI screens
    for(int size : {16, 20, 24, 32, 40, 48, 64, 80, 96}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter, QRectF(0, 0, size, size));
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), color.isValid() ? color : m_iconColor);
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

void QVApplication::loadSettings()
{
    migrateSettings();

    bool bRightSideBookDefault = QLocale::system().language() == QLocale::Japanese;

    // View
    m_settings->beginGroup("View");
    {
        QString sortByString = m_settings->value("ImageSortBy", "SortByFileName").toString();
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("ImageSortBy");
        m_imageSortBy = (qvEnums::ImageSortBy)qvEnums::staticMetaObject.enumerator(enumIdx)
                .keysToValue(sortByString.toLatin1().data());
    }
    m_fitting = m_settings->value("Fitting", true).toBool();
    m_zoomScale = qBound(0.02, m_settings->value("ZoomScale", 1.0).toDouble(), 16.0);
    {
        QString fitModestring = m_settings->value("ImageFitMode", "FitToRect").toString();
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("FitMode");
        m_fitMode = (qvEnums::FitMode)qvEnums::staticMetaObject.enumerator(enumIdx).keysToValue(fitModestring.toLatin1().data());
    }
    m_dualView = m_settings->value("DualView", false).toBool();
    m_stayOnTop = m_settings->value("StayOnTop", false).toBool();

    m_rightSideBook = m_settings->value("RightSideBook", bRightSideBookDefault).toBool();
    m_wideImageAsOnePageInDualView = m_settings->value("WideImageAsOnePageInDualView", true).toBool();
    m_firstImageAsOnePageInDualView = m_settings->value("FirstImageAsOnePageInDualView", false).toBool();
    m_separatePagesWhenWideImage = m_settings->value("SeparatePagesWhenWideImage", false).toBool();

    m_showToolBar = m_settings->value("ShowToolBar", true).toBool();
    m_showSliderBar = m_settings->value("ShowSliderBar", true).toBool();
    m_showStatusBar = m_settings->value("ShowStatusBar", true).toBool();
    m_showMenuBar = m_settings->value("ShowMenuBar", true).toBool();
    m_showSubfolders = m_settings->value("ShowSubfolders", false).toBool();
    m_slideShowWait = m_settings->value("SlideShowWait", 5000).toInt();
    QRect rec = QGuiApplication::primaryScreen()->geometry();
    uint32_t desktop_width = rec.width();
    uint32_t maxTextureSize = desktop_width < 2048 ? 4096 : (uint32_t)(desktop_width*2.1);
    qDebug() << "desktop width:" << rec.width();
    m_maxTextureSize = m_settings->value("MaxTextureSize", maxTextureSize).toInt();
#ifdef Q_PROCESSOR_X86_64
    m_maxVolumesCache = m_settings->value("MaxVolumesCache", 5).toInt();
    m_maxImagesCache = m_settings->value("MaxImagesCache", 22).toInt();
#else
    m_maxVolumesCache = m_settings->value("MaxVolumesCache", 1).toInt();
    m_maxImagesCache = m_settings->value("MaxImagesCache", 6).toInt();
#endif
    m_backgroundColor = QColor(m_settings->value("BackgroundColor", "0xff000000").toString().toUInt(nullptr, 16));
    m_backgroundColor2 = QColor(m_settings->value("BackgroundColor2", "0x5e5e5e").toString().toUInt(nullptr, 16));
    m_useCheckeredPattern  = m_settings->value("UseCheckeredPattern", false).toBool();
    m_dontEnlargeSmallImagesOnFitting  = m_settings->value("DontEnlargeSmallImagesOnFitting", false).toBool();
    m_showFullscreenSignage  = m_settings->value("ShowFullscreenSignage", true).toBool();
    m_dontShrinkForLargeImage  = m_settings->value("DontShrinkForLargeImage", false).toBool();
//    m_showFullscreenTitleBar = m_settings->value("ShowFullscreenTitleBar", true).toBool();
    m_useDirect2D = m_settings->value("UseDirect2D", false).toBool();
    m_useFastDCTForJPEG = m_settings->value("UseFastDCTForJPEG", true).toBool();
    m_howToLoadSVG = m_settings->value("HowToLoadSVG", "imageformat").toString();
    m_showPanelSeparateWindow  = m_settings->value("ShowPanelSeparateWindow", false).toBool();
    m_largeToolbarIcons  = m_settings->value("LargeToolbarIcons", false).toBool();

    m_hideMenuBarParmanently   = m_settings->value("HideMenuBarParmanently",   false).toBool();
    m_hideToolBarParmanently   = m_settings->value("HideToolBarParmanently",   false).toBool();
    m_hidePageBarParmanently   = m_settings->value("HidePageBarParmanently",   false).toBool();

    m_hideMenuBarInFullscreen   = m_settings->value("HideMenuBarInFullscreen", false).toBool();
    m_hideToolBarInFullscreen   = m_settings->value("HideToolBarInFullscreen", false).toBool();
    m_hidePageBarInFullscreen   = m_settings->value("HidePageBarInFullscreen", false).toBool();
    m_hideScrollBarInFullscreen = m_settings->value("HideScrollBarInFullscreen", true).toBool();
    m_hideMouseCursorInFullscreen = m_settings->value("HideMouseCursorInFullscreen", false).toBool();

    m_titleTextFormat = m_settings->value("TitleTextFormat", QV_WINDOWTITLE_FORMAT).toString();
    m_statusTextFormat = m_settings->value("StatusTextFormat", QV_STATUSBAR_FORMAT).toString();
    m_topWindowWhenRunWithAssoc = m_settings->value("TopWindowWhenRunWithAssoc", true).toBool();
    m_topWindowWhenDropped = m_settings->value("TopWindowWhenDropped", true).toBool();
    m_loupeTool = m_settings->value("LoupeTool", false).toBool();
    m_scrollWithCursorWhenZooming = m_settings->value("ScrollWithCursorWhenZooming", true).toBool();
    {
        QString showOptionstring = m_settings->value("ShowOptionViewOnStartup", "NoViewStartup").toString();
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("OptionViewOnStartup");
        m_showOptionViewOnStartup = (qvEnums::OptionViewOnStartup)qvEnums::staticMetaObject.enumerator(enumIdx)
                .keysToValue(showOptionstring.toLatin1().data());
    }
    m_slideShowOnNormalWindow = m_settings->value("SlideShowOnNormalWindow", true).toBool();
    m_slideShowRandomly = m_settings->value("SlideshowRandomly", false).toBool();
    m_settings->endGroup();

    // WindowState
    m_settings->beginGroup("WindowState");
    m_restoreWindowState  = m_settings->value("RestoreWindowState", true).toBool();
    m_windowGeometry  = m_settings->value("WindowGeometry", "").toByteArray();
    m_windowState  = m_settings->value("WindowState", "").toByteArray();
    m_beginAsFullscreen  = m_settings->value("BeginAsFullscreen", false).toBool();
    m_settings->endGroup();

    // File
    m_settings->beginGroup("File");
    m_autoLoaded  = m_settings->value("AutoLoaded", false).toBool();
    m_history = m_settings->value("History", QStringList()).value<QStringList>();
    m_maxHistoryCount = m_settings->value("MaxHistoryCount", 36).toInt();
    m_bookmarks = m_settings->value("Bookmarks", QStringList()).value<QStringList>();
    m_maxBookmarkCount = m_settings->value("MaxBookmarkCount", 20).toInt();
    m_prohibitMultipleRunning  = m_settings->value("ProhibitMultipleRunning", false).toBool();
    m_lastViewPath = m_settings->value("LastViewPath", "").toString();
    m_dontSavingHistory  = m_settings->value("DontSavingHistory", false).toBool();
    m_extractSolidArchiveToTemporaryDir = m_settings->value("ExtractSolidArchiveToTemporaryDir", true).toBool();
    m_lastOpenedFolderPath = m_settings->value("LastOpenedFolderPath", "").toString();
    m_copyDestinationFolder = m_settings->value("CopyDestinationFolder", "").toString();
    m_recentCopyDestinationFolders = m_settings->value("RecentCopyDestinationFolders", QStringList()).value<QStringList>();
    m_settings->endGroup();

    // PromptOverlay: shown at the bottom right, in the size of the text
    m_settings->beginGroup("PromptOverlay");
    m_showPromptOverlay = m_settings->value("Visible", true).toBool();
    m_promptOverlayAllSettings = m_settings->value("AllSettings", false).toBool();
    m_promptOverlaySize = m_settings->value("Size", QSize()).toSize();
    m_promptOverlayCorner = m_settings->value("Corner", int(Qt::BottomRightCorner)).toInt();
    m_promptOverlayOffset = m_settings->value("Offset", QPoint(12, 12)).toPoint();
    m_settings->endGroup();

    // CaptionOverlay: off until O is pressed, at the bottom left, in the size of the text
    m_settings->beginGroup("CaptionOverlay");
    m_showCaptionOverlay = m_settings->value("Visible", false).toBool();
    m_captionOverlaySize = m_settings->value("Size", QSize()).toSize();
    m_captionOverlayAlignment = m_settings->value("Alignment", int(Qt::AlignLeft | Qt::AlignBottom)).toInt();
    m_captionOverlayOffset = m_settings->value("Offset", QPoint(12, 12)).toPoint();
    m_captionOverlayMossFields = m_settings->value("MossFields", true).toBool();
    m_captionOverlayFolded = m_settings->value("Folded", QStringList()).toStringList();
    m_settings->endGroup();

    // Folder
    m_settings->beginGroup("Folder");
    QString defaultPath = getDefaultPictureFolderPath();
    m_homeFolderPath = m_settings->value("HomeFolderPath", defaultPath).toString();
    {
        QString folderSortModestring = m_settings->value("FolderSortMode", "OrderByName").toString();
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("FolderViewSort");
        m_folderSortMode = (qvEnums::FolderViewSort)qvEnums::staticMetaObject.enumerator(enumIdx).keysToValue(folderSortModestring.toLatin1().data());
    }
    m_openVolumeWithProgress = m_settings->value("OpenVolumeWithProgress", true).toBool();
    m_showReadProgress = m_settings->value("ShowReadProgress", true).toBool();
    m_saveReadProgress = m_settings->value("SaveReadProgress", true).toBool();
    m_saveFolderViewWidth = m_settings->value("SaveFolderViewWidth", false).toBool();
    m_folderViewWidth = m_settings->value("FolderViewWidth", 200).toInt();
    m_settings->endGroup();

    // Catalog
    m_settings->beginGroup("Catalog");
    {
        QString viewModestring = m_settings->value("CatalogViewModeSetting", "Icon").toString();
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("CatalogViewMode");
        m_catalogViewModeSetting = (qvEnums::CatalogViewMode)qvEnums::staticMetaObject.enumerator(enumIdx).keysToValue(viewModestring.toLatin1().data());
    }
#ifdef Q_OS_WIN
    if(m_portable) {
        m_catalogDatabasePath = m_settings->value("CatalogDatabasePath", "database/thumbnail.sqlite3.db").toString();
    } else {
        m_catalogDatabasePath = m_settings->value("CatalogDatabasePath", "thumbnail.sqlite3.db").toString();
    }
#else
    m_catalogDatabasePath = m_settings->value("CatalogDatabasePath", ".quickviewer/thumbnail.sqlite3.db").toString();
#endif
    m_maxSearchByCharChanged = m_settings->value("MaxSearchByCharChanged", 10000).toInt();
    m_maxShowFrontpage = m_settings->value("MaxShowFrontpage", 1000).toInt();
    m_titleWithoutOptions = m_settings->value("TitleWithoutOptions", false).toBool();
    m_searchTitleWithOptions = m_settings->value("SearchTitleWithOptions", false).toBool();
    m_showTagBar = m_settings->value("ShowTagBar", true).toBool();
    m_iconLongText = m_settings->value("IconLongText", false).toBool();
    m_saveCatalogViewWidth = m_settings->value("SaveCatalogViewWidth", false).toBool();
    m_catalogViewWidth = m_settings->value("CatalogViewWidth", 200).toInt();
    m_settings->endGroup();

    // KeyConfig
    m_settings->beginGroup("KeyConfig");
    foreach(const QString& action, m_settings->childKeys()) {
        QString str = m_settings->value(action, "").toString();
        m_keyActions.updateKey(action,  QKeySequence(str), true);
    }
    m_settings->endGroup();

    // MouseConfig
    m_settings->beginGroup("MouseConfig");
    foreach(const QString& action, m_settings->childKeys()) {
        QString str = m_settings->value(action, "").toString();
        m_mouseActions.updateKey(action, QMouseSequence(str), true);
    }
    m_settings->endGroup();

    // Shader
    m_settings->beginGroup("Shader");
    QString effectstring = m_settings->value("Effect", "Bilinear").toString();
    m_effect = ShaderManager::stringToShaderEffect(effectstring);
    m_bicubicShaderPath = m_settings->value("BicubicShaderPath", "shaders/bicubic.frag").toString();
    m_lanczosShaderPath = m_settings->value("LanczosShaderPath", "shaders/lanczos.frag").toString();
    m_settings->endGroup();

    // Others
    m_settings->beginGroup("Others");
    m_uiLanguage = m_settings->value("UiLanguage", "").toString();
    m_confirmDeletePage = m_settings->value("ConfirmDeletePage", false).toBool();
    m_settings->endGroup();

    m_settings->beginGroup("Appearance");
    setUiTheme(m_settings->value("UiTheme", "Flat").toString());
    m_settings->endGroup();

    m_bookshelfManager = new BookProgressManager(this);
}

void QVApplication::saveSettings()
{
    m_settings->beginGroup("View");
    {
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("ImageSortBy");
        QString sortByString = QString(qvEnums::staticMetaObject.enumerator(enumIdx).valueToKey(m_imageSortBy));
        m_settings->setValue("ImageSortBy", sortByString);
    }
    m_settings->setValue("Fitting", m_fitting);
    m_settings->setValue("ZoomScale", m_zoomScale);
    {
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("FitMode");
        QString fitModestring = QString(qvEnums::staticMetaObject.enumerator(enumIdx).valueToKey(m_fitMode));
        m_settings->setValue("ImageFitMode", fitModestring);
    }
    m_settings->setValue("DualView", m_dualView);
    m_settings->setValue("StayOnTop", m_stayOnTop);

    m_settings->setValue("RightSideBook", m_rightSideBook);
    m_settings->setValue("WideImageAsOnePageInDualView", m_wideImageAsOnePageInDualView);
    m_settings->setValue("FirstImageAsOnePageInDualView", m_firstImageAsOnePageInDualView);
    m_settings->setValue("SeparatePagesWhenWideImage", m_separatePagesWhenWideImage);

    m_settings->setValue("ShowToolBar", m_showToolBar);
    m_settings->setValue("ShowSliderBar", m_showSliderBar);
    m_settings->setValue("ShowStatusBar", m_showStatusBar);
    m_settings->setValue("ShowMenuBar", m_showMenuBar);
    m_settings->setValue("ShowSubfolders", m_showSubfolders);
    m_settings->setValue("SlideShowWait", m_slideShowWait);
    m_settings->setValue("MaxTextureSize", m_maxTextureSize);
    m_settings->setValue("MaxVolumesCache", m_maxVolumesCache);
    m_settings->setValue("MaxImagesCache", m_maxImagesCache);
    QString rgbstring;
    rgbstring.setNum(m_backgroundColor.rgb(), 16);
    m_settings->setValue("BackgroundColor", rgbstring);
    rgbstring.setNum(m_backgroundColor2.rgb(), 16);
    m_settings->setValue("BackgroundColor2", rgbstring);
    m_settings->setValue("UseCheckeredPattern", m_useCheckeredPattern);
    m_settings->setValue("DontEnlargeSmallImagesOnFitting", m_dontEnlargeSmallImagesOnFitting);
    m_settings->setValue("ShowFullscreenSignage", m_showFullscreenSignage);
    m_settings->setValue("DontShrinkForLargeImage", m_dontShrinkForLargeImage);
//    m_settings->setValue("ShowFullscreenTitleBar", m_showFullscreenTitleBar);
    m_settings->setValue("UseDirect2D", m_useDirect2D);
    m_settings->setValue("UseFastDCTForJPEG", m_useFastDCTForJPEG);
    m_settings->setValue("HowToLoadSVG", m_howToLoadSVG);
    m_settings->setValue("ShowPanelSeparateWindow", m_showPanelSeparateWindow);
    m_settings->setValue("LargeToolbarIcons", m_largeToolbarIcons);

    m_settings->setValue("HideMenuBarParmanently", m_hideMenuBarParmanently);
    m_settings->setValue("HideToolBarParmanently", m_hideToolBarParmanently);
    m_settings->setValue("HidePageBarParmanently", m_hidePageBarParmanently);

    m_settings->setValue("HideMenuBarInFullscreen", m_hideMenuBarInFullscreen);
    m_settings->setValue("HideToolBarInFullscreen", m_hideToolBarInFullscreen);
    m_settings->setValue("HidePageBarInFullscreen", m_hidePageBarInFullscreen);
    m_settings->setValue("HideScrollBarInFullscreen", m_hideScrollBarInFullscreen);
    m_settings->setValue("HideMouseCursorInFullscreen", m_hideMouseCursorInFullscreen);

    m_settings->setValue("TitleTextFormat", m_titleTextFormat);
    m_settings->setValue("StatusTextFormat", m_statusTextFormat);
    m_settings->setValue("TopWindowWhenRunWithAssoc", m_topWindowWhenRunWithAssoc);
    m_settings->setValue("TopWindowWhenDropped", m_topWindowWhenDropped);
    m_settings->setValue("LoupeTool", m_loupeTool);
    m_settings->setValue("ScrollWithCursorWhenZooming", m_scrollWithCursorWhenZooming);
    {
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("OptionViewOnStartup");
        QString optionViewstring = QString(qvEnums::staticMetaObject.enumerator(enumIdx)
                                           .valueToKey(m_showOptionViewOnStartup));
        m_settings->setValue("ShowOptionViewOnStartup", optionViewstring);
    }
    m_settings->setValue("SlideShowOnNormalWindow", m_slideShowOnNormalWindow);
    m_settings->setValue("SlideshowRandomly", m_slideShowRandomly);
    m_settings->endGroup();

    m_settings->beginGroup("WindowState");
    m_settings->setValue("RestoreWindowState", m_restoreWindowState);
    m_settings->setValue("WindowGeometry", m_windowGeometry);
    m_settings->setValue("WindowState", m_windowState);
    m_settings->setValue("BeginAsFullscreen", m_beginAsFullscreen);
    m_settings->endGroup();

    m_settings->beginGroup("File");
    m_settings->setValue("AutoLoaded", m_autoLoaded);
    m_settings->setValue("MaxHistoryCount", m_maxHistoryCount);
    m_settings->setValue("History", QVariant::fromValue(m_history));
    m_settings->setValue("MaxBookmarkCount", m_maxBookmarkCount);
    m_settings->setValue("Bookmarks", QVariant::fromValue(m_bookmarks));
    m_settings->setValue("ProhibitMultipleRunning", m_prohibitMultipleRunning);
    m_settings->setValue("LastViewPath", m_lastViewPath);
    m_settings->setValue("DontSavingHistory", m_dontSavingHistory);
    m_settings->setValue("ExtractSolidArchiveToTemporaryDir", m_extractSolidArchiveToTemporaryDir);
    m_settings->setValue("LastOpenedFolderPath", m_lastOpenedFolderPath);
    m_settings->setValue("CopyDestinationFolder", m_copyDestinationFolder);
    m_settings->setValue("RecentCopyDestinationFolders", m_recentCopyDestinationFolders);
    m_settings->endGroup();

    m_settings->beginGroup("Folder");
    m_settings->setValue("HomeFolderPath", m_homeFolderPath);
    {
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("FolderViewSort");
        QString folderSortModestring = QString(qvEnums::staticMetaObject.enumerator(enumIdx).valueToKey(m_folderSortMode));
        m_settings->setValue("FolderSortMode", folderSortModestring);
    }
    m_settings->setValue("OpenVolumeWithProgress", m_openVolumeWithProgress);
    m_settings->setValue("ShowReadProgress", m_showReadProgress);
    m_settings->setValue("SaveReadProgress", m_saveReadProgress);
    m_settings->setValue("SaveFolderViewWidth", m_saveFolderViewWidth);
    m_settings->setValue("FolderViewWidth", m_folderViewWidth);
    m_settings->endGroup();

    m_settings->beginGroup("Catalog");
    {
        int enumIdx = qvEnums::staticMetaObject.indexOfEnumerator("CatalogViewMode");
        QString viewModestring = QString(qvEnums::staticMetaObject.enumerator(enumIdx).valueToKey(m_catalogViewModeSetting));
        m_settings->setValue("CatalogViewModeSetting", viewModestring);
    }
    m_settings->setValue("MaxSearchByCharChanged", m_maxSearchByCharChanged);
    m_settings->setValue("MaxShowFrontpage", m_maxShowFrontpage);
    m_settings->setValue("TitleWithoutOptions", m_titleWithoutOptions);
    m_settings->setValue("SearchTitleWithOptions", m_searchTitleWithOptions);
    m_settings->setValue("ShowTagBar", m_showTagBar);
    m_settings->setValue("IconLongText", m_iconLongText);
    m_settings->setValue("SaveCatalogViewWidth", m_saveCatalogViewWidth);
    m_settings->setValue("CatalogViewWidth", m_catalogViewWidth);
    m_settings->endGroup();

    m_settings->beginGroup("KeyConfig");
    foreach(const QString& action, m_keyActions.keyMaps().keys()) {
        QKeySequence seqs = m_keyActions.keyMaps()[action];
        m_settings->setValue(action, seqs.toString());
    }
    m_settings->endGroup();

    m_settings->beginGroup("MouseConfig");
    foreach(const QString& action, m_mouseActions.keyMaps().keys()) {
        QMouseSequence seqs = m_mouseActions.keyMaps()[action];
        m_settings->setValue(action, seqs.toString());
    }
    m_settings->endGroup();

    m_settings->beginGroup("Shader");
    m_settings->setValue("Effect", ShaderManager::shaderEffectToString(m_effect));
    m_settings->setValue("BicubicShaderPath", m_bicubicShaderPath);
    m_settings->setValue("LanczosShaderPath", m_lanczosShaderPath);
    m_settings->endGroup();

    m_settings->beginGroup("Others");
    m_settings->setValue("UiLanguage", m_uiLanguage);
    m_settings->setValue("ConfirmDeletePage", m_confirmDeletePage);
    m_settings->endGroup();

    m_settings->beginGroup("Appearance");
    m_settings->setValue("UiTheme", m_uiTheme);
    m_settings->endGroup();

    m_settings->sync();
    if(qApp->SaveReadProgress())
        m_bookshelfManager->save();
}
