#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMenu>
#include <QMessageBox>
#include <QStyle>
#include <QSettings>
#include <QFileDialog>
#include <QInputDialog>
#include <QDir>
#include <QFileInfo>
#include <QtConcurrent/QtConcurrent>
#include <QDesktopServices>
#include <QUrl>
#include <QFileIconProvider>
#include <QDateTime>
#include <QKeyEvent>
#include <QDialog>
#include <QPushButton>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setupUiManual();
    createToolBar();
    loadSettings();

    connect(&syncEngine, &SyncEngine::progressUpdated, this, &MainWindow::updateProgress);
    connect(&syncEngine, &SyncEngine::logMessage, this, &MainWindow::appendToLog);
    connect(&syncEngine, &SyncEngine::finished, this, &MainWindow::onOperationFinished);
    connect(&syncEngine, &SyncEngine::dirSizeCalculated, this, [this](const QString &path, qint64 size) {
        appendToLog(tr("Size of %1: %2 bytes").arg(path).arg(size));
    });
    
    connect(&syncEngine, &SyncEngine::conflictDetected, this, [this](const QString &src, const QString &dst) {
        int decision = showVisualDiff(src, dst);
        syncEngine.resolveConflict(decision);
    }, Qt::BlockingQueuedConnection);

    leftView->setFocus();
}

MainWindow::~MainWindow() { delete ui; }

void MainWindow::closeEvent(QCloseEvent *event) { saveSettings(); event->accept(); }

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    switch(event->key()) {
        case Qt::Key_F5: copySelected(); break;
        case Qt::Key_F6: moveSelected(); break;
        case Qt::Key_F8: if (leftView->hasFocus()) onDeleteLeft(); else if (rightView->hasFocus()) onDeleteRight(); break;
        case Qt::Key_Tab: togglePanelFocus(); break;
        case Qt::Key_Space: {
            QTreeView *view = leftView->hasFocus() ? leftView : rightView;
            QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
            QString path = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(view->currentIndex()));
            if (QFileInfo(path).isDir()) {
                (void)QtConcurrent::run([this, path]() { syncEngine.getDirectorySize(path); });
            }
            break;
        }
        default: QMainWindow::keyPressEvent(event);
    }
}

void MainWindow::setupUiManual()
{
    verticalSplitter = new QSplitter(Qt::Vertical, this);
    mainSplitter = new QSplitter(Qt::Horizontal, verticalSplitter);
    rightSplitter = new QSplitter(Qt::Horizontal, mainSplitter);

    leftContainer = new QWidget(this);
    QVBoxLayout *leftLayout = new QVBoxLayout(leftContainer);
    QHBoxLayout *leftTopLayout = new QHBoxLayout();
    leftUpBtn = new QPushButton(style()->standardIcon(QStyle::SP_ArrowUp), "", this);
    leftPathEdit = new QLineEdit(QDir::rootPath(), this);
    leftBrowseBtn = new QPushButton(style()->standardIcon(QStyle::SP_DirOpenIcon), "", this);
    leftBookmarkBtn = new QPushButton(style()->standardIcon(QStyle::SP_DialogYesButton), "", this);
    leftTopLayout->addWidget(leftUpBtn);
    leftTopLayout->addWidget(leftPathEdit);
    leftTopLayout->addWidget(leftBrowseBtn);
    leftTopLayout->addWidget(leftBookmarkBtn);
    leftFilterEdit = new QLineEdit(this);
    leftFilterEdit->setPlaceholderText(tr("Filter..."));
    leftModel = new QFileSystemModel(this);
    leftModel->setRootPath(QDir::rootPath());
    leftProxyModel = new QSortFilterProxyModel(this);
    leftProxyModel->setSourceModel(leftModel);
    leftProxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    leftView = new QTreeView(this);
    leftView->setModel(leftProxyModel);
    leftView->setRootIndex(leftProxyModel->mapFromSource(leftModel->index(QDir::rootPath())));
    leftView->setColumnWidth(0, 250);
    leftView->hideColumn(2);
    leftView->setContextMenuPolicy(Qt::CustomContextMenu);
    leftView->setIconSize(QSize(20, 20));
    leftView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    leftLayout->addLayout(leftTopLayout);
    leftLayout->addWidget(leftFilterEdit);
    leftLayout->addWidget(leftView);

    rightContainer = new QWidget(this);
    QVBoxLayout *rightLayout = new QVBoxLayout(rightContainer);
    QHBoxLayout *rightTopLayout = new QHBoxLayout();
    rightUpBtn = new QPushButton(style()->standardIcon(QStyle::SP_ArrowUp), "", this);
    rightPathEdit = new QLineEdit(QDir::rootPath(), this);
    rightBrowseBtn = new QPushButton(style()->standardIcon(QStyle::SP_DirOpenIcon), "", this);
    rightBookmarkBtn = new QPushButton(style()->standardIcon(QStyle::SP_DialogYesButton), "", this);
    rightTopLayout->addWidget(rightUpBtn);
    rightTopLayout->addWidget(rightPathEdit);
    rightTopLayout->addWidget(rightBrowseBtn);
    rightTopLayout->addWidget(rightBookmarkBtn);
    rightFilterEdit = new QLineEdit(this);
    rightFilterEdit->setPlaceholderText(tr("Filter..."));
    rightModel = new QFileSystemModel(this);
    rightModel->setRootPath(QDir::rootPath());
    rightProxyModel = new QSortFilterProxyModel(this);
    rightProxyModel->setSourceModel(rightModel);
    rightProxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    rightView = new QTreeView(this);
    rightView->setModel(rightProxyModel);
    rightView->setRootIndex(rightProxyModel->mapFromSource(rightModel->index(QDir::rootPath())));
    rightView->setColumnWidth(0, 250);
    rightView->hideColumn(2);
    rightView->setContextMenuPolicy(Qt::CustomContextMenu);
    rightView->setIconSize(QSize(20, 20));
    rightView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    rightLayout->addLayout(rightTopLayout);
    rightLayout->addWidget(rightFilterEdit);
    rightLayout->addWidget(rightView);

    previewContainer = new QWidget(this);
    QVBoxLayout *previewLayout = new QVBoxLayout(previewContainer);
    previewMeta = new QLabel(tr("No selection"), this);
    previewMeta->setWordWrap(true);
    previewText = new QTextEdit(this);
    previewText->setReadOnly(true);
    previewImage = new QLabel(this);
    previewImage->setAlignment(Qt::AlignCenter);
    previewLayout->addWidget(previewMeta);
    previewLayout->addWidget(previewImage);
    previewLayout->addWidget(previewText);
    previewContainer->setMinimumWidth(200);

    mainSplitter->addWidget(leftContainer);
    rightSplitter->addWidget(rightContainer);
    rightSplitter->addWidget(previewContainer);
    mainSplitter->addWidget(rightSplitter);

    QWidget *bottomWidget = new QWidget(this);
    QVBoxLayout *bottomLayout = new QVBoxLayout(bottomWidget);
    logList = new QListWidget(this);
    progressBar = new QProgressBar(this);
    progressBar->setVisible(false);
    bottomLayout->addWidget(logList);
    bottomLayout->addWidget(progressBar);

    verticalSplitter->addWidget(mainSplitter);
    verticalSplitter->addWidget(bottomWidget);
    verticalSplitter->setStretchFactor(0, 3);
    verticalSplitter->setStretchFactor(1, 1);

    setCentralWidget(verticalSplitter);
    setWindowTitle("Hussarya Norton Commander");

    connect(leftBrowseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseLeft);
    connect(rightBrowseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseRight);
    connect(leftUpBtn, &QPushButton::clicked, this, &MainWindow::onUpLeft);
    connect(rightUpBtn, &QPushButton::clicked, this, &MainWindow::onUpRight);
    connect(leftBookmarkBtn, &QPushButton::clicked, this, &MainWindow::onAddBookmarkLeft);
    connect(rightBookmarkBtn, &QPushButton::clicked, this, &MainWindow::onAddBookmarkRight);
    connect(leftPathEdit, &QLineEdit::returnPressed, this, &MainWindow::onLeftPathChanged);
    connect(rightPathEdit, &QLineEdit::returnPressed, this, &MainWindow::onRightPathChanged);
    connect(leftView, &QTreeView::doubleClicked, this, &MainWindow::onLeftDoubleClicked);
    connect(rightView, &QTreeView::doubleClicked, this, &MainWindow::onRightDoubleClicked);
    connect(leftView, &QTreeView::customContextMenuRequested, this, &MainWindow::onLeftContextMenu);
    connect(rightView, &QTreeView::customContextMenuRequested, this, &MainWindow::onRightContextMenu);
    connect(leftFilterEdit, &QLineEdit::textChanged, this, &MainWindow::onLeftFilterChanged);
    connect(rightFilterEdit, &QLineEdit::textChanged, this, &MainWindow::onRightFilterChanged);
    connect(leftView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::onLeftSelectionChanged);
    connect(rightView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::onRightSelectionChanged);
}

void MainWindow::onBrowseLeft() { QString dir = QFileDialog::getExistingDirectory(this, tr("Select Left Directory"), leftPathEdit->text()); if (!dir.isEmpty()) updateLeftRoot(dir); }
void MainWindow::onBrowseRight() { QString dir = QFileDialog::getExistingDirectory(this, tr("Select Right Directory"), rightPathEdit->text()); if (!dir.isEmpty()) updateRightRoot(dir); }
void MainWindow::onLeftPathChanged() { updateLeftRoot(leftPathEdit->text()); }
void MainWindow::onRightPathChanged() { updateRightRoot(rightPathEdit->text()); }
void MainWindow::updateLeftRoot(const QString &path) {
    QDir dir(path); if (dir.exists()) { leftModel->setRootPath(path); leftView->setRootIndex(leftProxyModel->mapFromSource(leftModel->index(path))); leftPathEdit->setText(path); }
}
void MainWindow::updateRightRoot(const QString &path) {
    QDir dir(path); if (dir.exists()) { rightModel->setRootPath(path); rightView->setRootIndex(rightProxyModel->mapFromSource(rightModel->index(path))); rightPathEdit->setText(path); }
}
void MainWindow::onUpLeft() { QDir dir(leftPathEdit->text()); if (dir.cdUp()) updateLeftRoot(dir.absolutePath()); }
void MainWindow::onUpRight() { QDir dir(rightPathEdit->text()); if (dir.cdUp()) updateRightRoot(dir.absolutePath()); }

void MainWindow::onLeftDoubleClicked(const QModelIndex &index) {
    QString path = leftModel->filePath(leftProxyModel->mapToSource(index));
    if (QFileInfo(path).isDir()) updateLeftRoot(path); else QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
void MainWindow::onRightDoubleClicked(const QModelIndex &index) {
    QString path = rightModel->filePath(rightProxyModel->mapToSource(index));
    if (QFileInfo(path).isDir()) updateRightRoot(path); else QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void MainWindow::onLeftFilterChanged(const QString &text) { leftProxyModel->setFilterWildcard(text.isEmpty() ? "" : "*" + text + "*"); }
void MainWindow::onRightFilterChanged(const QString &text) { rightProxyModel->setFilterWildcard(text.isEmpty() ? "" : "*" + text + "*"); }

void MainWindow::onLeftSelectionChanged(const QItemSelection &selected, const QItemSelection &deselected) {
    Q_UNUSED(deselected); if (!selected.isEmpty()) updatePreview(leftModel->filePath(leftProxyModel->mapToSource(selected.indexes().first())));
}
void MainWindow::onRightSelectionChanged(const QItemSelection &selected, const QItemSelection &deselected) {
    Q_UNUSED(deselected); if (!selected.isEmpty()) updatePreview(rightModel->filePath(rightProxyModel->mapToSource(selected.indexes().first())));
}

void MainWindow::updatePreview(const QString &path) {
    QFileInfo info(path); if (!info.exists()) return;
    previewMeta->setText(tr("Name: %1\nSize: %2 bytes\nModified: %3").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toString()));
    previewText->clear(); previewImage->clear(); previewText->hide(); previewImage->hide();
    if (info.isDir()) return;
    QString ext = info.suffix().toLower();
    if (ext == "txt" || ext == "cpp" || ext == "h" || ext == "py" || ext == "ts" || ext == "js") {
        QFile file(path); if (file.open(QIODevice::ReadOnly | QIODevice::Text)) { previewText->setPlainText(file.read(1024)); previewText->show(); }
    } else if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "gif") {
        QPixmap pix(path); if (!pix.isNull()) { previewImage->setPixmap(pix.scaled(previewContainer->width() - 20, 200, Qt::KeepAspectRatio, Qt::SmoothTransformation)); previewImage->show(); }
    }
}

void MainWindow::onAddBookmarkLeft() { if (!bookmarks.contains(leftPathEdit->text())) { bookmarks.append(leftPathEdit->text()); updateBookmarksMenu(); } }
void MainWindow::onAddBookmarkRight() { if (!bookmarks.contains(rightPathEdit->text())) { bookmarks.append(rightPathEdit->text()); updateBookmarksMenu(); } }
void MainWindow::updateBookmarksMenu() { bookmarksMenu->clear(); for (const QString &path : bookmarks) { QAction *act = bookmarksMenu->addAction(path); connect(act, &QAction::triggered, this, &MainWindow::onBookmarkTriggered); } }
void MainWindow::onBookmarkTriggered() { QAction *act = qobject_cast<QAction*>(sender()); if (act) { if (leftView->hasFocus()) updateLeftRoot(act->text()); else updateRightRoot(act->text()); } }

int MainWindow::showVisualDiff(const QString &fileA, const QString &fileB) {
    QDialog diffDialog(this); diffDialog.setWindowTitle(tr("Visual Diff & Decision")); diffDialog.resize(900, 600);
    QVBoxLayout *mainLay = new QVBoxLayout(&diffDialog);
    QHBoxLayout *textLay = new QHBoxLayout();
    QTextEdit *txtA = new QTextEdit(&diffDialog); QTextEdit *txtB = new QTextEdit(&diffDialog);
    txtA->setReadOnly(true); txtB->setReadOnly(true);
    QFile fA(fileA), fB(fileB);
    if (fA.open(QIODevice::ReadOnly)) txtA->setPlainText(fA.readAll());
    if (fB.open(QIODevice::ReadOnly)) txtB->setPlainText(fB.readAll());
    textLay->addWidget(new QLabel(tr("SOURCE (Newer/Missing in DST):")));
    textLay->addWidget(new QLabel(tr("DESTINATION (Existing version):")));
    mainLay->addLayout(textLay);
    QHBoxLayout *contentLay = new QHBoxLayout();
    contentLay->addWidget(txtA); contentLay->addWidget(txtB);
    mainLay->addLayout(contentLay);
    
    QHBoxLayout *btnLay = new QHBoxLayout();
    QPushButton *btnUseSrc = new QPushButton(tr("Keep SOURCE (Overwrite)"), &diffDialog);
    QPushButton *btnUseDst = new QPushButton(tr("Keep DESTINATION (Skip)"), &diffDialog);
    btnLay->addWidget(btnUseSrc); btnLay->addWidget(btnUseDst);
    mainLay->addLayout(btnLay);

    int result = 0; // Skip by default
    connect(btnUseSrc, &QPushButton::clicked, [&]() { result = 1; diffDialog.accept(); });
    connect(btnUseDst, &QPushButton::clicked, [&]() { result = 0; diffDialog.accept(); });
    
    diffDialog.exec();
    return result;
}

void MainWindow::createToolBar() {
    toolBar = addToolBar(tr("Main Toolbar")); toolBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    QAction *compareAction = new QAction(style()->standardIcon(QStyle::SP_FileDialogContentsView), tr("Compare"), this); connect(compareAction, &QAction::triggered, this, &MainWindow::onCompare); toolBar->addAction(compareAction);
    bookmarksMenu = new QMenu(tr("Bookmarks"), this); QAction *bmAct = new QAction(style()->standardIcon(QStyle::SP_DialogYesButton), tr("Bookmarks"), this); bmAct->setMenu(bookmarksMenu); toolBar->addAction(bmAct);
    toolBar->addSeparator();
    QAction *syncOneWayAction = new QAction(style()->standardIcon(QStyle::SP_ArrowRight), tr("Sync L -> R"), this); connect(syncOneWayAction, &QAction::triggered, this, &MainWindow::onSyncOneWay); toolBar->addAction(syncOneWayAction);
    QAction *syncTwoWayAction = new QAction(style()->standardIcon(QStyle::SP_DriveHDIcon), tr("Sync Two-Way"), this); connect(syncTwoWayAction, &QAction::triggered, this, &MainWindow::onSyncTwoWay); toolBar->addAction(syncTwoWayAction);
    toolBar->addSeparator();
    QAction *deepSearchAction = new QAction(style()->standardIcon(QStyle::SP_FileDialogContentsView), tr("Deep Search"), this); connect(deepSearchAction, &QAction::triggered, this, &MainWindow::onDeepSearch); toolBar->addAction(deepSearchAction);
    QAction *multiRenameAction = new QAction(style()->standardIcon(QStyle::SP_DialogResetButton), tr("Multi-Rename"), this); connect(multiRenameAction, &QAction::triggered, this, &MainWindow::onMultiRename); toolBar->addAction(multiRenameAction);
}

void MainWindow::appendToLog(const QString &message) { logList->addItem(QString("[%1] %2").arg(QDateTime::currentDateTime().toString("hh:mm:ss"), message)); logList->scrollToBottom(); }
void MainWindow::updateProgress(int value, int total) { progressBar->setVisible(true); progressBar->setMaximum(total); progressBar->setValue(value); }
void MainWindow::onOperationFinished(const QString &summary) { progressBar->setVisible(false); appendToLog(summary); }

void MainWindow::onCompare() { logList->clear(); (void)QtConcurrent::run([this]() { syncEngine.sync(leftPathEdit->text(), rightPathEdit->text(), SyncEngine::SyncMode::CompareOnly, SyncEngine::ConflictPolicy::KeepNewer); }); }
void MainWindow::onSyncOneWay() { logList->clear(); (void)QtConcurrent::run([this]() { syncEngine.sync(leftPathEdit->text(), rightPathEdit->text(), SyncEngine::SyncMode::OneWay, SyncEngine::ConflictPolicy::Prompt); }); }
void MainWindow::onSyncTwoWay() { logList->clear(); (void)QtConcurrent::run([this]() { syncEngine.sync(leftPathEdit->text(), rightPathEdit->text(), SyncEngine::SyncMode::TwoWay, SyncEngine::ConflictPolicy::Prompt); }); }
void MainWindow::onFindDuplicates() { findDuplicates(leftView); }
void MainWindow::onFindDuplicatesLeft() { findDuplicates(leftView); }
void MainWindow::onFindDuplicatesRight() { findDuplicates(rightView); }
void MainWindow::onOpenLeft() { openItem(leftView); }
void MainWindow::onOpenRight() { openItem(rightView); }

void MainWindow::onDeepSearch() {
    QDialog diag(this); diag.setWindowTitle(tr("Deep Search")); QVBoxLayout *lay = new QVBoxLayout(&diag);
    QLineEdit *nameInput = new QLineEdit(&diag); nameInput->setPlaceholderText(tr("File name pattern..."));
    QLineEdit *contentInput = new QLineEdit(&diag); contentInput->setPlaceholderText(tr("Text content..."));
    QListWidget *results = new QListWidget(&diag);
    QPushButton *btn = new QPushButton(tr("Search"), &diag);
    lay->addWidget(new QLabel(tr("Search In: ") + leftPathEdit->text()));
    lay->addWidget(nameInput); lay->addWidget(contentInput); lay->addWidget(btn); lay->addWidget(results);
    connect(&syncEngine, &SyncEngine::searchResultFound, results, [results](const QString &path) { results->addItem(path); });
    connect(btn, &QPushButton::clicked, [this, nameInput, contentInput]() { (void)QtConcurrent::run([this, n = nameInput->text(), c = contentInput->text()]() { syncEngine.deepSearch(leftPathEdit->text(), n, c); }); });
    diag.exec();
}

void MainWindow::onMultiRename() {
    QTreeView *view = leftView->hasFocus() ? leftView : rightView; QModelIndexList selected = view->selectionModel()->selectedRows();
    if (selected.isEmpty()) { QMessageBox::warning(this, tr("Multi-Rename"), tr("Select files first.")); return; }
    bool ok; QString pattern = QInputDialog::getText(this, tr("Multi-Rename"), tr("New name pattern (use [n] for counter):"), QLineEdit::Normal, "file_[n]", &ok);
    if (!ok || pattern.isEmpty()) return;
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    int counter = 1;
    for (const QModelIndex &idx : selected) {
        QString oldPath = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(idx));
        QFileInfo info(oldPath); QString newName = pattern;
        if (newName.contains("[n]")) newName.replace("[n]", QString::number(counter++)); else newName = newName + "_" + QString::number(counter++);
        QString newPath = info.absoluteDir().absoluteFilePath(newName + "." + info.suffix()); QFile::rename(oldPath, newPath);
    }
}

void MainWindow::loadSettings() {
    QSettings settings("Hussarya", "NortonCommander");
    updateLeftRoot(settings.value("leftPath", QDir::rootPath()).toString());
    updateRightRoot(settings.value("rightPath", QDir::rootPath()).toString());
    bookmarks = settings.value("bookmarks").toStringList(); updateBookmarksMenu();
}
void MainWindow::saveSettings() {
    QSettings settings("Hussarya", "NortonCommander");
    settings.setValue("leftPath", leftPathEdit->text()); settings.setValue("rightPath", rightPathEdit->text());
    settings.setValue("bookmarks", bookmarks);
}

void MainWindow::onCreateFolderLeft() { createFolder(leftView); }
void MainWindow::onCreateFileLeft() { createFile(leftView); }
void MainWindow::onRenameLeft() { renameItem(leftView); }
void MainWindow::onDeleteLeft() { deleteItem(leftView); }
void MainWindow::onCreateFolderRight() { createFolder(rightView); }
void MainWindow::onCreateFileRight() { createFile(rightView); }
void MainWindow::onRenameRight() { renameItem(rightView); }
void MainWindow::onDeleteRight() { deleteItem(rightView); }

void MainWindow::createFolder(QTreeView *view) {
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    QString path = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(view->currentIndex()));
    if (path.isEmpty() || !QFileInfo(path).isDir()) path = model->rootPath();
    bool ok; QString name = QInputDialog::getText(this, tr("New Folder"), tr("Name:"), QLineEdit::Normal, "", &ok);
    if (ok && !name.isEmpty() && !QDir(path).mkdir(name)) appendToLog(tr("Error: Failed to create folder %1").arg(name));
}
void MainWindow::createFile(QTreeView *view) {
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    QString path = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(view->currentIndex()));
    if (path.isEmpty() || !QFileInfo(path).isDir()) path = model->rootPath();
    bool ok; QString name = QInputDialog::getText(this, tr("New File"), tr("Name:"), QLineEdit::Normal, "", &ok);
    if (ok && !name.isEmpty()) { QFile file(QDir(path).absoluteFilePath(name)); if (!file.open(QIODevice::WriteOnly)) appendToLog(tr("Error: Failed to create file %1").arg(name)); }
}
void MainWindow::renameItem(QTreeView *view) {
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    QString oldPath = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(view->currentIndex()));
    if (oldPath.isEmpty()) return;
    QFileInfo info(oldPath); bool ok; QString newName = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, info.fileName(), &ok);
    if (ok && !newName.isEmpty() && newName != info.fileName()) { if (!QFile::rename(oldPath, info.absoluteDir().absoluteFilePath(newName))) appendToLog(tr("Error: Failed to rename %1").arg(oldPath)); }
}
void MainWindow::deleteItem(QTreeView *view) {
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    QString path = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(view->currentIndex()));
    if (path.isEmpty()) return;
    if (QMessageBox::question(this, tr("Delete"), tr("Delete %1?").arg(path)) == QMessageBox::Yes) { bool ok = QFileInfo(path).isDir() ? QDir(path).removeRecursively() : QFile::remove(path); if (!ok) appendToLog(tr("Error: Failed to delete %1").arg(path)); }
}
void MainWindow::findDuplicates(QTreeView *view) {
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    (void)QtConcurrent::run([this, path = model->rootPath()]() { syncEngine.findDuplicates(path); });
}
void MainWindow::openItem(QTreeView *view) {
    QFileSystemModel *model = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());
    QString path = model->filePath(static_cast<QSortFilterProxyModel*>(view->model())->mapToSource(view->currentIndex()));
    if (!path.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void MainWindow::onLeftContextMenu(const QPoint &pos) {
    QModelIndex index = leftView->indexAt(pos); QMenu menu(this);
    if (index.isValid()) { menu.addAction(style()->standardIcon(QStyle::SP_FileIcon), tr("Open"), this, &MainWindow::onOpenLeft); menu.addSeparator(); }
    menu.addAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder), tr("New Folder"), this, &MainWindow::onCreateFolderLeft);
    menu.addAction(style()->standardIcon(QStyle::SP_FileIcon), tr("New File"), this, &MainWindow::onCreateFileLeft);
    if (index.isValid()) {
        menu.addSeparator(); menu.addAction(style()->standardIcon(QStyle::SP_DialogResetButton), tr("Rename"), this, &MainWindow::onRenameLeft);
        menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete"), this, &MainWindow::onDeleteLeft);
        menu.addSeparator(); menu.addAction(style()->standardIcon(QStyle::SP_FileDialogContentsView), tr("Find Duplicates"), this, &MainWindow::onFindDuplicatesLeft);
    }
    menu.exec(leftView->viewport()->mapToGlobal(pos));
}
void MainWindow::onRightContextMenu(const QPoint &pos) {
    QModelIndex index = rightView->indexAt(pos); QMenu menu(this);
    if (index.isValid()) { menu.addAction(style()->standardIcon(QStyle::SP_FileIcon), tr("Open"), this, &MainWindow::onOpenRight); menu.addSeparator(); }
    menu.addAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder), tr("New Folder"), this, &MainWindow::onCreateFolderRight);
    menu.addAction(style()->standardIcon(QStyle::SP_FileIcon), tr("New File"), this, &MainWindow::onCreateFileRight);
    if (index.isValid()) {
        menu.addSeparator(); menu.addAction(style()->standardIcon(QStyle::SP_DialogResetButton), tr("Rename"), this, &MainWindow::onRenameRight);
        menu.addAction(style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete"), this, &MainWindow::onDeleteRight);
        menu.addSeparator(); menu.addAction(style()->standardIcon(QStyle::SP_FileDialogContentsView), tr("Find Duplicates"), this, &MainWindow::onFindDuplicatesRight);
    }
    menu.exec(rightView->viewport()->mapToGlobal(pos));
}

void MainWindow::copySelected() {
    QTreeView *srcView = leftView->hasFocus() ? leftView : rightView;
    QTreeView *dstView = leftView->hasFocus() ? rightView : leftView;
    QFileSystemModel *srcModel = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(srcView->model())->sourceModel());
    QFileSystemModel *dstModel = static_cast<QFileSystemModel*>(static_cast<QSortFilterProxyModel*>(dstView->model())->sourceModel());
    QString srcPath = srcModel->filePath(static_cast<QSortFilterProxyModel*>(srcView->model())->mapToSource(srcView->currentIndex()));
    QString dstDir = dstModel->rootPath();
    if (!srcPath.isEmpty()) (void)QtConcurrent::run([this, srcPath, dstDir]() { syncEngine.sync(srcPath, dstDir, SyncEngine::SyncMode::OneWay, SyncEngine::ConflictPolicy::Prompt); });
}
void MainWindow::moveSelected() { copySelected(); }
void MainWindow::togglePanelFocus() { if (leftView->hasFocus()) rightView->setFocus(); else leftView->setFocus(); }
