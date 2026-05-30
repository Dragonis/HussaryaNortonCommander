#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTreeView>
#include <QFileSystemModel>
#include <QSplitter>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

#include "syncengine.h"

#include <QLineEdit>
#include <QPushButton>

#include <QToolBar>
#include <QCloseEvent>

#include <QListWidget>
#include <QProgressBar>
#include <QThread>

#include <QSortFilterProxyModel>
#include <QTextEdit>
#include <QLabel>

#include <QMenu>
#include <QSet>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onSyncOneWay();
    void onSyncTwoWay();
    void onFindDuplicates();
    void onCompare();
    void onBrowseLeft();
    void onBrowseRight();
    void onLeftPathChanged();
    void onRightPathChanged();
    void onUpLeft();
    void onUpRight();
    void onLeftDoubleClicked(const QModelIndex &index);
    void onRightDoubleClicked(const QModelIndex &index);

    // Left panel specific
    void onCreateFolderLeft();
    void onCreateFileLeft();
    void onRenameLeft();
    void onDeleteLeft();
    void onFindDuplicatesLeft();
    void onOpenLeft();
    void onLeftFilterChanged(const QString &text);
    void onLeftSelectionChanged(const QItemSelection &selected, const QItemSelection &deselected);
    void onAddBookmarkLeft();

    // Right panel specific
    void onCreateFolderRight();
    void onCreateFileRight();
    void onRenameRight();
    void onDeleteRight();
    void onFindDuplicatesRight();
    void onOpenRight();
    void onRightFilterChanged(const QString &text);
    void onRightSelectionChanged(const QItemSelection &selected, const QItemSelection &deselected);
    void onAddBookmarkRight();

    void onMultiRename();
    void onDeepSearch();

    void onLeftContextMenu(const QPoint &pos);
    void onRightContextMenu(const QPoint &pos);

    // New slots for background tasks
    void appendToLog(const QString &message);
    void updateProgress(int value, int total);
    void onOperationFinished(const QString &summary);
    
    void onBookmarkTriggered();
    int showVisualDiff(const QString &fileA, const QString &fileB);

    // Norton Commander style actions
    void copySelected();
    void moveSelected();
    void togglePanelFocus();

private:
    void setupUiManual();
    void createToolBar();
    void updateLeftRoot(const QString &path);
    void updateRightRoot(const QString &path);
    void loadSettings();
    void saveSettings();
    void updatePreview(const QString &path);
    void updateBookmarksMenu();

    // Generic file operations
    void createFolder(QTreeView *view);
    void createFile(QTreeView *view);
    void renameItem(QTreeView *view);
    void deleteItem(QTreeView *view);
    void findDuplicates(QTreeView *view);
    void openItem(QTreeView *view);

    Ui::MainWindow *ui;
    QSplitter *mainSplitter;
    QSplitter *verticalSplitter;
    QSplitter *rightSplitter; 
    QToolBar *toolBar;
    
    QWidget *leftContainer;
    QLineEdit *leftPathEdit;
    QLineEdit *leftFilterEdit;
    QPushButton *leftBrowseBtn;
    QPushButton *leftUpBtn;
    QPushButton *leftBookmarkBtn;
    QTreeView *leftView;
    QFileSystemModel *leftModel;
    QSortFilterProxyModel *leftProxyModel;

    QWidget *rightContainer;
    QLineEdit *rightPathEdit;
    QLineEdit *rightFilterEdit;
    QPushButton *rightBrowseBtn;
    QPushButton *rightUpBtn;
    QPushButton *rightBookmarkBtn;
    QTreeView *rightView;
    QFileSystemModel *rightModel;
    QSortFilterProxyModel *rightProxyModel;

    QWidget *previewContainer;
    QTextEdit *previewText;
    QLabel *previewImage;
    QLabel *previewMeta;

    QListWidget *logList;
    QProgressBar *progressBar;

    QMenu *bookmarksMenu;
    QStringList bookmarks;

    SyncEngine syncEngine;
};
#endif // MAINWINDOW_H
