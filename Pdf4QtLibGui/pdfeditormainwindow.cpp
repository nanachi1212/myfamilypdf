// MIT License
//
// Copyright (c) 2018-2025 Jakub Melka and Contributors
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "pdfeditormainwindow.h"
#include "pdfwidgettool.h"
#include "ui_pdfeditormainwindow.h"

#include "pdfaboutdialog.h"
#include "pdfsidebarwidget.h"
#include "pdfadvancedfindwidget.h"
#include "pdfviewersettingsdialog.h"
#include "pdfdocumentpropertiesdialog.h"
#include "pdfrendertoimagesdialog.h"

#include "pdfdocumentreader.h"
#include "pdfvisitor.h"
#include "pdfstreamfilters.h"
#include "pdfdrawwidget.h"
#include "pdfdrawspacecontroller.h"
#include "pdfrenderingerrorswidget.h"
#include "pdffont.h"
#include "pdfitemmodels.h"
#include "pdfutils.h"
#include "pdfsendmail.h"
#include "pdfexecutionpolicy.h"
#include "pdfwidgetutils.h"
#include "pdfdocumentwriter.h"
#include "pdfsignaturehandler.h"
#include "pdfadvancedtools.h"
#include "pdfwidgetutils.h"
#include "pdfactioncombobox.h"
#include "pdfsessionmanager.h"
#include "pdfdocumentworkspace.h"
#include "pdfwidgetannotation.h"

#include <QPainter>
#include <QFileDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QApplication>
#include <QStandardPaths>
#include <QDockWidget>
#include <QTreeView>
#include <QLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QSpinBox>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QLockFile>
#include <QtPrintSupport/QPrinter>
#include <QtPrintSupport/QPrintDialog>
#include <QtConcurrent/QtConcurrent>
#include <QToolButton>
#include <QActionGroup>
#include <QPointer>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTimer>

#include <algorithm>

#include "pdfdbgheap.h"

#ifdef Q_OS_WIN
#include "Windows.h"
#endif

namespace pdfviewer
{

namespace
{
QList<QPointer<PDFEditorMainWindow>>& editorDocumentWindows()
{
    static QList<QPointer<PDFEditorMainWindow>> windows;
    return windows;
}

void removeDeletedEditorWindows()
{
    auto& windows = editorDocumentWindows();
    windows.erase(std::remove_if(windows.begin(), windows.end(),
                                 [](const QPointer<PDFEditorMainWindow>& window)
    {
        return window.isNull();
    }), windows.end());
}
}

PDFEditorMainWindow::PDFEditorMainWindow(QWidget* parent) :
    QMainWindow(parent),
    ui(new Ui::PDFEditorMainWindow),
    m_actionManager(new PDFActionManager(this)),
    m_programController(new PDFProgramController(this)),
    m_sidebarWidget(nullptr),
    m_sidebarDockWidget(nullptr),
    m_advancedFindWidget(nullptr),
    m_advancedFindDockWidget(nullptr),
    m_pageNumberSpinBox(nullptr),
    m_pageNumberLabel(nullptr),
    m_pageZoomSpinBox(nullptr),
    m_documentTabBar(new QTabBar(this)),
    m_isLoadingUI(false),
    m_progress(new pdf::PDFProgress(this)),
    m_progressTaskbarIndicator(new PDFWinTaskBarProgress(this)),
    m_progressBarOnStatusBar(nullptr),
    m_progressBarLeftLabelOnStatusBar(nullptr),
    m_isChangingProgressStep(false)
{
    ui->setupUi(this);

    setAcceptDrops(true);

    // Initialize toolbar icon size
    adjustToolbar(ui->mainToolBar);
    ui->mainToolBar->setWindowTitle(tr("Standard"));

    m_documentTabBar->setDocumentMode(true);
    m_documentTabBar->setAutoHide(true);
    m_documentTabBar->setTabsClosable(true);
    m_documentTabBar->setUsesScrollButtons(true);
    m_documentTabBar->setExpanding(false);
    m_documentTabBar->setElideMode(Qt::ElideMiddle);
    m_documentTabBar->setMinimumWidth(pdf::PDFWidgetUtils::scaleDPI_x(this, 240));
    ui->mainToolBar->insertWidget(
        ui->mainToolBar->actions().isEmpty() ? nullptr : ui->mainToolBar->actions().front(),
        m_documentTabBar);
    ui->mainToolBar->addSeparator();

    // Initialize status bar
    m_progressBarOnStatusBar = new QProgressBar(this);
    m_progressBarOnStatusBar->setHidden(true);
    m_progressBarLeftLabelOnStatusBar = new QLabel(this);
    m_progressBarLeftLabelOnStatusBar->setHidden(true);
    statusBar()->addPermanentWidget(m_progressBarLeftLabelOnStatusBar);
    statusBar()->addPermanentWidget(m_progressBarOnStatusBar);

    // Initialize actions
    m_actionManager->setAction(PDFActionManager::Open, ui->actionOpen);
    m_actionManager->setAction(PDFActionManager::Close, ui->actionClose);
    m_actionManager->setAction(PDFActionManager::AutomaticDocumentRefresh, ui->actionAutomaticDocumentRefresh);
    m_actionManager->setAction(PDFActionManager::Quit, ui->actionQuit);
    m_actionManager->setAction(PDFActionManager::ZoomIn, ui->actionZoom_In);
    m_actionManager->setAction(PDFActionManager::ZoomOut, ui->actionZoom_Out);
    m_actionManager->setAction(PDFActionManager::Find, ui->actionFind);
    m_actionManager->setAction(PDFActionManager::FindPrevious, ui->actionFindPrevious);
    m_actionManager->setAction(PDFActionManager::FindNext, ui->actionFindNext);
    m_actionManager->setAction(PDFActionManager::SelectTextAll, ui->actionSelectTextAll);
    m_actionManager->setAction(PDFActionManager::DeselectText, ui->actionDeselectText);
    m_actionManager->setAction(PDFActionManager::CopyText, ui->actionCopyText);
    m_actionManager->setAction(PDFActionManager::RotateRight, ui->actionRotateRight);
    m_actionManager->setAction(PDFActionManager::RotateLeft, ui->actionRotateLeft);
    m_actionManager->setAction(PDFActionManager::Print, ui->actionPrint);
    m_actionManager->setAction(PDFActionManager::ExportPageImages, ui->actionExportPageImages);
    m_actionManager->setAction(PDFActionManager::MergePdfs, ui->actionMergePdfs);
    m_actionManager->setAction(PDFActionManager::Undo, ui->actionUndo);
    m_actionManager->setAction(PDFActionManager::Redo, ui->actionRedo);
    m_actionManager->setAction(PDFActionManager::Save, ui->actionSave);
    m_actionManager->setAction(PDFActionManager::SaveAs, ui->actionSave_As);
    m_actionManager->setAction(PDFActionManager::GoToDocumentStart, ui->actionGoToDocumentStart);
    m_actionManager->setAction(PDFActionManager::GoToDocumentEnd, ui->actionGoToDocumentEnd);
    m_actionManager->setAction(PDFActionManager::GoToNextPage, ui->actionGoToNextPage);
    m_actionManager->setAction(PDFActionManager::GoToPreviousPage, ui->actionGoToPreviousPage);
    m_actionManager->setAction(PDFActionManager::GoToNextLine, ui->actionGoToNextLine);
    m_actionManager->setAction(PDFActionManager::GoToPreviousLine, ui->actionGoToPreviousLine);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteComment, ui->actionStickyNoteComment);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteHelp, ui->actionStickyNoteHelp);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteInsert, ui->actionStickyNoteInsert);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteKey, ui->actionStickyNoteKey);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteNewParagraph, ui->actionStickyNoteNewParagraph);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteNote, ui->actionStickyNoteNote);
    m_actionManager->setAction(PDFActionManager::CreateStickyNoteParagraph, ui->actionStickyNoteParagraph);
    m_actionManager->setAction(PDFActionManager::CreateTextHighlight, ui->actionCreateTextHighlight);
    m_actionManager->setAction(PDFActionManager::CreateTextUnderline, ui->actionCreateTextUnderline);
    m_actionManager->setAction(PDFActionManager::CreateTextStrikeout, ui->actionCreateTextStrikeout);
    m_actionManager->setAction(PDFActionManager::CreateTextSquiggly, ui->actionCreateTextSquiggly);
    m_actionManager->setAction(PDFActionManager::CreateHyperlink, ui->actionCreateHyperlink);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFit, ui->actionCreateHyperlinkToThisPDFFit);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFitH, ui->actionCreateHyperlinkToThisPDFFitH);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFitV, ui->actionCreateHyperlinkToThisPDFFitV);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFitR, ui->actionCreateHyperlinkToThisPDFFitR);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFitB, ui->actionCreateHyperlinkToThisPDFFitB);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFitBH, ui->actionCreateHyperlinkToThisPDFFitBH);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFFitBV, ui->actionCreateHyperlinkToThisPDFFitBV);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFXYZ, ui->actionCreateHyperlinkToThisPDFXYZ);
    m_actionManager->setAction(PDFActionManager::CreateHyperlinkToThisPDFXYZInheritZoom, ui->actionCreateHyperlinkToThisPDFXYZInheritZoom);
    m_actionManager->setAction(PDFActionManager::InsertPageNumbers, ui->actionInsertPageNumbers);
    m_actionManager->setAction(PDFActionManager::CreateInlineText, ui->actionInlineText);
    m_actionManager->setAction(PDFActionManager::CreateStraightLine, ui->actionCreateStraightLine);
    m_actionManager->setAction(PDFActionManager::CreatePolyline, ui->actionCreatePolyline);
    m_actionManager->setAction(PDFActionManager::CreateRectangle, ui->actionCreateRectangle);
    m_actionManager->setAction(PDFActionManager::CreatePolygon, ui->actionCreatePolygon);
    m_actionManager->setAction(PDFActionManager::CreateEllipse, ui->actionCreateEllipse);
    m_actionManager->setAction(PDFActionManager::CreateFreehandCurve, ui->actionCreateFreehandCurve);
    m_actionManager->setAction(PDFActionManager::RenderOptionAntialiasing, ui->actionRenderOptionAntialiasing);
    m_actionManager->setAction(PDFActionManager::RenderOptionTextAntialiasing, ui->actionRenderOptionTextAntialiasing);
    m_actionManager->setAction(PDFActionManager::RenderOptionSmoothPictures, ui->actionRenderOptionSmoothPictures);
    m_actionManager->setAction(PDFActionManager::RenderOptionIgnoreOptionalContentSettings, ui->actionRenderOptionIgnoreOptionalContentSettings);
    m_actionManager->setAction(PDFActionManager::RenderOptionDisplayRenderTimes, ui->actionRenderOptionDisplayRenderTimes);
    m_actionManager->setAction(PDFActionManager::RenderOptionDisplayAnnotations, ui->actionRenderOptionDisplayAnnotations);
    m_actionManager->setAction(PDFActionManager::RenderOptionInvertColors, ui->actionColorInvert);
    m_actionManager->setAction(PDFActionManager::RenderOptionGrayscale, ui->actionColorGrayscale);
    m_actionManager->setAction(PDFActionManager::RenderOptionHighContrast, ui->actionColorHighContrast);
    m_actionManager->setAction(PDFActionManager::RenderOptionBitonal, ui->actionColorBitonal);
    m_actionManager->setAction(PDFActionManager::RenderOptionCustomColors, ui->actionColorCustom);
    m_actionManager->setAction(PDFActionManager::RenderOptionShowTextBlocks, ui->actionShow_Text_Blocks);
    m_actionManager->setAction(PDFActionManager::RenderOptionShowTextLines, ui->actionShow_Text_Lines);
    m_actionManager->setAction(PDFActionManager::Properties, ui->actionProperties);
    m_actionManager->setAction(PDFActionManager::Options, ui->actionOptions);
    m_actionManager->setAction(PDFActionManager::ResetToFactorySettings, ui->actionResetToFactorySettings);
    m_actionManager->setAction(PDFActionManager::ClearRecentFileHistory, ui->actionClearRecentFileHistory);
    m_actionManager->setAction(PDFActionManager::CertificateManager, ui->actionCertificateManager);
    m_actionManager->setAction(PDFActionManager::GetSource, ui->actionGetSource);
    m_actionManager->setAction(PDFActionManager::About, ui->actionAbout);
    m_actionManager->setAction(PDFActionManager::SendByMail, ui->actionSend_by_E_Mail);
    m_actionManager->setAction(PDFActionManager::RenderToImages, ui->actionRender_to_Images);
    m_actionManager->setAction(PDFActionManager::Optimize, ui->actionOptimize);
    m_actionManager->setAction(PDFActionManager::OptimizeImages, ui->actionOptimizeImages);
    m_actionManager->setAction(PDFActionManager::Sanitize, ui->actionSanitize);
    m_actionManager->setAction(PDFActionManager::RemoveExternalLinks, ui->actionRemoveExternalLinks);
    m_actionManager->setAction(PDFActionManager::PageGeometry, ui->actionPageGeometry);
    m_actionManager->setAction(PDFActionManager::CreateBitonalDocument, ui->actionCreateBitonalDocument);
    m_actionManager->setAction(PDFActionManager::Encryption, ui->actionEncryption);
    m_actionManager->setAction(PDFActionManager::FitPage, ui->actionFitPage);
    m_actionManager->setAction(PDFActionManager::FitWidth, ui->actionFitWidth);
    m_actionManager->setAction(PDFActionManager::FitHeight, ui->actionFitHeight);
    m_actionManager->setAction(PDFActionManager::ShowRenderingErrors, ui->actionRendering_Errors);
    m_actionManager->setAction(PDFActionManager::PageLayoutSinglePage, ui->actionPageLayoutSinglePage);
    m_actionManager->setAction(PDFActionManager::PageLayoutContinuous, ui->actionPageLayoutContinuous);
    m_actionManager->setAction(PDFActionManager::PageLayoutTwoPages, ui->actionPageLayoutTwoPages);
    m_actionManager->setAction(PDFActionManager::PageLayoutTwoColumns, ui->actionPageLayoutTwoColumns);
    m_actionManager->setAction(PDFActionManager::PageLayoutFirstPageOnRightSide, ui->actionFirstPageOnRightSide);
    m_actionManager->setAction(PDFActionManager::FullscreenMode, ui->actionFullscreenMode);
    m_actionManager->setAction(PDFActionManager::ToolSelectText, ui->actionSelectText);
    m_actionManager->setAction(PDFActionManager::ToolSelectTable, ui->actionSelectTable);
    m_actionManager->setAction(PDFActionManager::ToolMagnifier, ui->actionMagnifier);
    m_actionManager->setAction(PDFActionManager::ToolScreenshot, ui->actionScreenshot);
    m_actionManager->setAction(PDFActionManager::ToolExtractImage, ui->actionExtractImage);
    m_actionManager->setAction(PDFActionManager::BookmarkPage, ui->actionBookmarkPage);
    m_actionManager->setAction(PDFActionManager::BookmarkGoToNext, ui->actionGotoNextBookmark);
    m_actionManager->setAction(PDFActionManager::BookmarkGoToPrevious, ui->actionGotoPreviousBookmark);
    m_actionManager->setAction(PDFActionManager::BookmarkExport, ui->actionBookmarkExport);
    m_actionManager->setAction(PDFActionManager::BookmarkImport, ui->actionBookmarkImport);
    m_actionManager->setAction(PDFActionManager::BookmarkGenerateAutomatically, ui->actionBookmarkAutoGenerate);
    m_actionManager->initActions(pdf::PDFWidgetUtils::scaleDPI(this, QSize(24, 24)), true);

    for (QAction* action : m_programController->getRecentFileManager()->getActions())
    {
        ui->menuFile->insertAction(ui->actionClearRecentFileHistory, action);
    }
    m_programController->getRecentFileManager()->setClearRecentFileHistoryAction(ui->actionClearRecentFileHistory);
    ui->menuFile->insertSeparator(ui->actionQuit);

    connect(ui->actionQuit, &QAction::triggered, this, &PDFEditorMainWindow::onActionQuitTriggered);

    m_pageNumberSpinBox = new QSpinBox(this);
    m_pageNumberSpinBox->setObjectName("pageNumberSpinBox");
    m_pageNumberLabel = new QLabel(this);
    m_pageNumberLabel->setObjectName("pageNumberLabel");
    m_pageNumberSpinBox->setFixedWidth(pdf::PDFWidgetUtils::scaleDPI_x(m_pageNumberSpinBox, 80));
    m_pageNumberSpinBox->setAlignment(Qt::AlignCenter);
    connect(m_pageNumberSpinBox, &QSpinBox::editingFinished, this, &PDFEditorMainWindow::onPageNumberSpinboxEditingFinished);

    for (QAction* action : m_actionManager->getActionGroup(PDFActionManager::CreateStampGroup)->actions())
    {
        ui->menuStamp->addAction(action);
    }

    // Page control
    ui->mainToolBar->addSeparator();
    ui->mainToolBar->addAction(ui->actionGoToPreviousPage);
    ui->mainToolBar->addWidget(m_pageNumberSpinBox);
    ui->mainToolBar->addWidget(m_pageNumberLabel);
    ui->mainToolBar->addAction(ui->actionGoToNextPage);

    // Zoom
    ui->mainToolBar->addSeparator();

    m_pageZoomSpinBox = new QDoubleSpinBox(this);
    m_pageZoomSpinBox->setObjectName("pageZoomSpinBox");
    m_pageZoomSpinBox->setMinimum(pdf::PDFDrawWidgetProxy::getMinZoom() * 100);
    m_pageZoomSpinBox->setMaximum(pdf::PDFDrawWidgetProxy::getMaxZoom() * 100);
    m_pageZoomSpinBox->setDecimals(2);
    m_pageZoomSpinBox->setSuffix(tr("%"));
    m_pageZoomSpinBox->setFixedWidth(pdf::PDFWidgetUtils::scaleDPI_x(m_pageNumberSpinBox, 80));
    m_pageZoomSpinBox->setAlignment(Qt::AlignVCenter | Qt::AlignRight);
    connect(m_pageZoomSpinBox, &QDoubleSpinBox::editingFinished, this, &PDFEditorMainWindow::onPageZoomSpinboxEditingFinished);
    ui->mainToolBar->addWidget(m_pageZoomSpinBox);

    // Fit page, width, height
    ui->mainToolBar->addAction(ui->actionFitWidth);
    ui->mainToolBar->addSeparator();

    // Tools
    ui->mainToolBar->addAction(ui->actionSelectText);
    if (auto* button = qobject_cast<QToolButton*>(ui->mainToolBar->widgetForAction(ui->actionSelectText)))
    {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    ui->mainToolBar->addAction(ui->actionCreateTextHighlight);
    ui->mainToolBar->addSeparator();

    QAction* ocrAction = ui->menuTools->addAction(tr("Create Searchable PDF with OCR..."));
    connect(ocrAction, &QAction::triggered, m_programController, &PDFProgramController::launchOcrPlugin);

    QAction* extractPagesAction = new QAction(tr("Extract Pages..."), this);
    ui->menuFile->insertAction(ui->actionProperties, extractPagesAction);
    connect(extractPagesAction, &QAction::triggered, m_programController, [this]() { m_programController->extractPages(); });

    QAction* splitDocumentAction = new QAction(tr("Split Document..."), this);
    splitDocumentAction->setObjectName(QStringLiteral("actionSplitDocument"));
    ui->menuFile->insertAction(ui->actionProperties, splitDocumentAction);
    connect(splitDocumentAction, &QAction::triggered, m_programController, [this]() { m_programController->splitDocument(); });

    // Editor only: the Viewer has no page insertion (v11). The current page is the anchor.
    QAction* insertBlankPageAction = new QAction(tr("Insert Blank Page..."), this);
    insertBlankPageAction->setObjectName(QStringLiteral("actionInsertBlankPage"));
    ui->menuEdit->insertAction(ui->actionPageGeometry, insertBlankPageAction);
    connect(insertBlankPageAction, &QAction::triggered, m_programController, [this]() { m_programController->insertBlankPage({}); });
    QAction* insertPagesFromPdfAction = new QAction(tr("Insert Pages from PDF..."), this);
    insertPagesFromPdfAction->setObjectName(QStringLiteral("actionInsertPagesFromPdf"));
    ui->menuEdit->insertAction(ui->actionPageGeometry, insertPagesFromPdfAction);
    connect(insertPagesFromPdfAction, &QAction::triggered, m_programController, [this]() { m_programController->insertPagesFromPdf({}); });
    QAction* insertJpegPageAction = new QAction(tr("Insert Page from JPEG..."), this);
    insertJpegPageAction->setObjectName(QStringLiteral("actionInsertJpegPage"));
    ui->menuEdit->insertAction(ui->actionPageGeometry, insertJpegPageAction);
    connect(insertJpegPageAction, &QAction::triggered, m_programController, [this]() { m_programController->insertJpegPage({}); });
    QAction* insertPngPageAction = new QAction(tr("Insert Page from PNG..."), this);
    insertPngPageAction->setObjectName(QStringLiteral("actionInsertPngPage"));
    ui->menuEdit->insertAction(ui->actionPageGeometry, insertPngPageAction);
    connect(insertPngPageAction, &QAction::triggered, m_programController, [this]() { m_programController->insertPngPage({}); });
    QAction* duplicatePageAction = new QAction(tr("Duplicate Current Page"), this);
    duplicatePageAction->setObjectName(QStringLiteral("actionDuplicatePage"));
    ui->menuEdit->insertAction(ui->actionPageGeometry, duplicatePageAction);
    connect(duplicatePageAction, &QAction::triggered, m_programController, [this]() { m_programController->duplicatePages({}); });
    QAction* reversePageOrderAction = new QAction(tr("Reverse Page Order"), this);
    reversePageOrderAction->setObjectName(QStringLiteral("actionReversePageOrder"));
    ui->menuEdit->insertAction(ui->actionPageGeometry, reversePageOrderAction);
    m_actionManager->setAction(PDFActionManager::ReversePageOrder, reversePageOrderAction);
    connect(reversePageOrderAction, &QAction::triggered, m_programController, [this]() { m_programController->reversePageOrder(getSelectedPages()); });

    // Special tools
    // Annotation variants remain available in the existing Tools menu.

    m_programController->initialize(PDFProgramController::AllFeatures, this, this, m_actionManager, m_progress);
    m_workspace = new PDFDocumentWorkspace(m_programController->getPdfWidget(), ui->actionOpen, this);
    setCentralWidget(m_workspace);
    setFocusProxy(m_workspace);
    m_programController->getPdfWidget()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_programController->getPdfWidget(), &QWidget::customContextMenuRequested, this, &PDFEditorMainWindow::onPdfContextMenuRequested);

    m_sidebarWidget = new PDFSidebarWidget(m_programController->getPdfWidget()->getDrawWidgetProxy(), m_programController->getCertificateStore(), m_programController->getBookmarkManager(), m_programController->getSettings(), true, this);
    m_sidebarDockWidget = new QDockWidget(tr("&Sidebar"), this);
    m_sidebarDockWidget->setObjectName("SidebarDockWidget");
    m_sidebarDockWidget->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_sidebarDockWidget->setWidget(m_sidebarWidget);
    addDockWidget(Qt::LeftDockWidgetArea, m_sidebarDockWidget);
    m_sidebarDockWidget->hide();
    connect(m_sidebarWidget, &PDFSidebarWidget::actionTriggered, m_programController, &PDFProgramController::onActionTriggered);
    connect(m_sidebarWidget, &PDFSidebarWidget::documentModified, m_programController, &PDFProgramController::onDocumentModified);
    connect(m_sidebarWidget, &PDFSidebarWidget::extractPagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages) { m_programController->extractPages(pages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::printPagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages) { m_programController->printPages(pages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::exportPagesAsImagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages) { m_programController->exportPagesAsImages(pages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::deletePagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages) { m_programController->deletePages(pages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::rotatePagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages, int quarterTurns) { m_programController->rotatePages(pages, quarterTurns); });
    connect(m_sidebarWidget, &PDFSidebarWidget::reorderPagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& newPageOrder) { m_programController->reorderPages(newPageOrder); });
    connect(m_sidebarWidget, &PDFSidebarWidget::insertBlankPageRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& anchorPages) { m_programController->insertBlankPage(anchorPages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::insertPagesFromPdfRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& anchorPages) { m_programController->insertPagesFromPdf(anchorPages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::duplicatePagesRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages) { m_programController->duplicatePages(pages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::reversePageOrderRequested, m_programController,
            [this](const std::vector<pdf::PDFInteger>& pages) { m_programController->reversePageOrder(pages); });
    connect(m_sidebarWidget, &PDFSidebarWidget::thumbnailSelectionChanged, m_programController, &PDFProgramController::updateActionsAvailability);
    connect(m_programController, &PDFProgramController::pagesReversed, m_sidebarWidget, [this](const std::vector<pdf::PDFInteger>& pageIndices)
    {
        // Restore the selection after the model reset and current-page update.
        QTimer::singleShot(0, m_sidebarWidget, [this, pageIndices]() { m_sidebarWidget->selectThumbnailPages(pageIndices); });
    });
    connect(m_programController, &PDFProgramController::pagesInserted, m_sidebarWidget, [this](const std::vector<pdf::PDFInteger>& pageIndices)
    {
        // After the thumbnail model was reset by the document update: the old selection is gone, the new pages are selected.
        QTimer::singleShot(0, m_sidebarWidget, [this, pageIndices]() { m_sidebarWidget->selectThumbnailPages(pageIndices); });
    });

    m_advancedFindWidget = new PDFAdvancedFindWidget(m_programController->getPdfWidget()->getDrawWidgetProxy(), this);
    m_advancedFindDockWidget = new QDockWidget(tr("Advanced find"), this);
    m_advancedFindDockWidget->setObjectName("AdvancedFind");
    m_advancedFindDockWidget->setAllowedAreas(Qt::TopDockWidgetArea | Qt::BottomDockWidgetArea);
    m_advancedFindDockWidget->setWidget(m_advancedFindWidget);
    addDockWidget(Qt::BottomDockWidgetArea, m_advancedFindDockWidget);
    m_advancedFindDockWidget->hide();
    QAction* toggleAdvancedFindAction = m_advancedFindDockWidget->toggleViewAction();
    toggleAdvancedFindAction->setObjectName("actionAdvancedFind");
    toggleAdvancedFindAction->setText(tr("Ad&vanced Find..."));
    toggleAdvancedFindAction->setShortcut(QKeySequence("Ctrl+Shift+F"));
    toggleAdvancedFindAction->setIcon(QIcon(":/resources/find-advanced.svg"));
    ui->menuEdit->insertAction(nullptr, toggleAdvancedFindAction);
    m_actionManager->addAdditionalAction(m_advancedFindDockWidget->toggleViewAction());

    ui->menuView->addSeparator();
    ui->menuView->addAction(m_sidebarDockWidget->toggleViewAction());
    m_sidebarDockWidget->toggleViewAction()->setObjectName("actionSidebar");
    m_actionManager->addAdditionalAction(m_sidebarDockWidget->toggleViewAction());

    connect(m_progress, &pdf::PDFProgress::progressStarted, this, &PDFEditorMainWindow::onProgressStarted);
    connect(m_progress, &pdf::PDFProgress::progressStep, this, &PDFEditorMainWindow::onProgressStep);
    connect(m_progress, &pdf::PDFProgress::progressFinished, this, &PDFEditorMainWindow::onProgressFinished);

    PDFActionComboBox* actionComboBox = new PDFActionComboBox(this);
    menuBar()->setCornerWidget(actionComboBox);

    m_programController->finishInitialization();
    m_documentToolbarVisible = !ui->mainToolBar->isHidden();
    ui->mainToolBar->setVisible(m_programController->getDocument() && m_documentToolbarVisible);
    updateDeveloperMenu();

    if (pdf::PDFToolManager* toolManager = m_programController->getToolManager())
    {
        connect(toolManager, &pdf::PDFToolManager::messageDisplayRequest, statusBar(), &QStatusBar::showMessage);
    }

    m_actionManager->styleActions();
    m_programController->initActionComboBox(actionComboBox);
    connect(m_programController,
            &PDFProgramController::openDocumentInNewTabRequested,
            this,
            &PDFEditorMainWindow::openDocumentInNewTab);
    connect(m_programController,
            &PDFProgramController::documentPathChanged,
            this,
            [this](const QString&)
    {
        refreshDocumentTabs(true);
    });
    connect(m_documentTabBar, &QTabBar::currentChanged,
            this, &PDFEditorMainWindow::activateDocumentTab);
    connect(m_documentTabBar, &QTabBar::tabCloseRequested,
            this, &PDFEditorMainWindow::closeDocumentTab);

    editorDocumentWindows().push_back(this);
    refreshDocumentTabs(false);

#ifndef NDEBUG
    pdf::PDFWidgetUtils::checkMenuAccessibility(this);
#endif
}

void PDFEditorMainWindow::onPdfContextMenuRequested(const QPoint& pos)
{
    auto* widget = m_programController->getPdfWidget();
    QMenu menu(widget);
    menu.addAction(ui->actionCopyText);
    menu.addAction(ui->actionSelectTextAll);
    menu.addAction(ui->actionDeselectText);

    // The area of the selected text is exported; it is offered only while text is selected.
    pdf::PDFToolManager* toolManager = m_programController->getToolManager();
    QAction* exportSelectionAction = menu.addAction(tr("Export Selection as Image..."), this, [this]() { m_programController->exportSelectionAsImage(); });
    exportSelectionAction->setObjectName(QStringLiteral("actionExportSelectionImage"));
    exportSelectionAction->setEnabled(ui->actionExportPageImages->isEnabled() && toolManager && !toolManager->getSelectedText().isEmpty());
    menu.addSeparator();
    const bool canMark = ui->actionCopyText->isEnabled() && ui->actionCreateTextHighlight->isEnabled();
    const std::pair<pdf::AnnotationType, QString> markups[] = {
        { pdf::AnnotationType::Highlight, tr("Highlight") },
        { pdf::AnnotationType::Underline, tr("Underline") },
        { pdf::AnnotationType::StrikeOut, tr("Strikeout") }
    };
    for (const auto& markup : markups)
    {
        QAction* action = menu.addAction(markup.second, this, [this, type = markup.first]() {
            m_programController->createSelectionMarkup(type);
        });
        action->setObjectName(QStringLiteral("selectionMarkup%1").arg(int(markup.first)));
        action->setEnabled(canMark);
    }
    menu.addSeparator();
    QAction* note = menu.addAction(tr("Add Comment"), m_actionManager->getAction(PDFActionManager::CreateStickyNoteNote), &QAction::trigger);
    note->setEnabled(m_actionManager->getAction(PDFActionManager::CreateStickyNoteNote)->isEnabled());
    menu.addAction(ui->actionSelectText);

    // Bookmark the page under the cursor, not the current page of the toolbar action:
    // in continuous or two page layouts these differ. The position is relative to the
    // PDFWidget, while the page layout is relative to the draw widget inside it.
    QWidget* drawWidget = widget->getDrawWidget()->getWidget();
    const pdf::PDFInteger pageIndex = widget->getDrawWidgetProxy()->getPageUnderPoint(drawWidget->mapFrom(widget, pos), nullptr);
    QAction* bookmarkAction = menu.addAction(ui->actionBookmarkPage->icon(), ui->actionBookmarkPage->text(), this, [this, pageIndex]() {
        m_programController->getBookmarkManager()->toggleBookmark(pageIndex);
    });
    bookmarkAction->setObjectName(QStringLiteral("actionContextBookmarkPage"));
    bookmarkAction->setEnabled(pageIndex != -1);

    menu.addAction(tr("Annotations"), this, [this]() {
        m_sidebarDockWidget->show();
        m_sidebarWidget->selectPage(PDFSidebarWidget::Notes);
    })->setEnabled(m_programController->getDocument());
    menu.exec(widget->mapToGlobal(pos));
}

PDFEditorMainWindow::~PDFEditorMainWindow()
{
    editorDocumentWindows().removeAll(this);
    removeDeletedEditorWindows();

    // Detach views and models from the document while the controller still
    // owns it. The window can be destroyed directly (for example by tests or
    // an embedding application) without receiving closeEvent() first.
    m_programController->closeDocument();

    delete m_programController;
    m_programController = nullptr;

    delete m_actionManager;
    m_actionManager = nullptr;

    delete ui;
}

void PDFEditorMainWindow::restoreDocumentSession(const QStringList& paths)
{
    const QStringList normalized = PDFSessionManager::normalizePaths(paths, true);
    if (normalized.isEmpty())
    {
        return;
    }

    m_programController->openDocument(normalized.front());
    for (int index = 1; index < normalized.size(); ++index)
    {
        auto* window = new PDFEditorMainWindow();
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
        window->getProgramController()->openDocument(normalized.at(index));
    }
    refreshDocumentTabs(true);
}

void PDFEditorMainWindow::openDocumentInNewTab(const QString& fileName)
{
    const QString requestedPath = QFileInfo(fileName).absoluteFilePath();
    removeDeletedEditorWindows();
    for (const QPointer<PDFEditorMainWindow>& window : editorDocumentWindows())
    {
        if (window &&
            QFileInfo(window->getProgramController()->getOriginalFileName())
                    .absoluteFilePath()
                    .compare(requestedPath, Qt::CaseInsensitive) == 0)
        {
            window->showNormal();
            window->raise();
            window->activateWindow();
            return;
        }
    }

    auto* window = new PDFEditorMainWindow();
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
    window->getProgramController()->openDocument(requestedPath);
    window->refreshDocumentTabs(true);
}

void PDFEditorMainWindow::refreshDocumentTabs(bool persistSession)
{
    removeDeletedEditorWindows();
    QStringList sessionPaths;
    const auto& windows = editorDocumentWindows();
    for (const QPointer<PDFEditorMainWindow>& target : windows)
    {
        if (target)
        {
            const QString path = target->getProgramController()->getOriginalFileName();
            if (!path.isEmpty())
            {
                sessionPaths.push_back(QFileInfo(path).absoluteFilePath());
            }
        }
    }

    for (const QPointer<PDFEditorMainWindow>& target : windows)
    {
        if (!target)
        {
            continue;
        }
        QSignalBlocker blocker(target->m_documentTabBar);
        while (target->m_documentTabBar->count() > 0)
        {
            target->m_documentTabBar->removeTab(0);
        }
        int currentIndex = -1;
        for (int index = 0; index < windows.size(); ++index)
        {
            const QPointer<PDFEditorMainWindow>& documentWindow = windows.at(index);
            if (!documentWindow)
            {
                continue;
            }
            const QString path =
                documentWindow->getProgramController()->getOriginalFileName();
            const QString label =
                path.isEmpty() ? tr("New document") : QFileInfo(path).fileName();
            const int tabIndex = target->m_documentTabBar->addTab(label);
            target->m_documentTabBar->setTabToolTip(
                tabIndex, path.isEmpty() ? label : QDir::toNativeSeparators(path));
            if (documentWindow == target)
            {
                currentIndex = tabIndex;
            }
        }
        target->m_documentTabBar->setCurrentIndex(currentIndex);
    }

    if (persistSession)
    {
        PDFSessionManager::savePaths(sessionPaths);
    }
}

void PDFEditorMainWindow::activateDocumentTab(int index)
{
    removeDeletedEditorWindows();
    const auto& windows = editorDocumentWindows();
    if (index < 0 || index >= windows.size() || !windows.at(index) ||
        windows.at(index) == this)
    {
        return;
    }
    m_programController->getToolManager()->getFindTextTool()->setActive(false);
    windows.at(index)->showNormal();
    windows.at(index)->raise();
    windows.at(index)->activateWindow();
}

void PDFEditorMainWindow::closeDocumentTab(int index)
{
    removeDeletedEditorWindows();
    const auto windows = editorDocumentWindows();
    if (index >= 0 && index < windows.size() && windows.at(index))
    {
        windows.at(index)->close();
    }
}

void PDFEditorMainWindow::onActionQuitTriggered()
{
    QApplication::closeAllWindows();
}

void PDFEditorMainWindow::onPageNumberSpinboxEditingFinished()
{
    if (m_isLoadingUI)
    {
        return;
    }

    if (m_pageNumberSpinBox->hasFocus())
    {
        m_programController->getPdfWidget()->setFocus();
    }

    m_programController->getPdfWidget()->getDrawWidgetProxy()->goToPage(m_pageNumberSpinBox->value() - 1);
}

void PDFEditorMainWindow::onPageZoomSpinboxEditingFinished()
{
    if (m_isLoadingUI)
    {
        return;
    }

    if (m_pageZoomSpinBox->hasFocus())
    {
        m_programController->getPdfWidget()->setFocus();
    }

    m_programController->getPdfWidget()->getDrawWidgetProxy()->zoom(m_pageZoomSpinBox->value() / 100.0);
}

void PDFEditorMainWindow::onProgressStarted(pdf::ProgressStartupInfo info)
{
    m_progressBarLeftLabelOnStatusBar->setText(info.text);
    m_progressBarLeftLabelOnStatusBar->setVisible(!info.text.isEmpty());

    m_progressBarOnStatusBar->setRange(0, 100);
    m_progressBarOnStatusBar->reset();
    m_progressBarOnStatusBar->show();

    m_progressTaskbarIndicator->setRange(0, 100);
    m_progressTaskbarIndicator->reset();
    m_progressTaskbarIndicator->show();

    m_programController->setIsBusy(true);
    m_programController->updateActionsAvailability();
}

void PDFEditorMainWindow::onProgressStep(int percentage)
{
    if (m_isChangingProgressStep)
    {
        return;
    }

    pdf::PDFTemporaryValueChange guard(&m_isChangingProgressStep, true);
    m_progressBarOnStatusBar->setValue(percentage);
    m_progressTaskbarIndicator->setValue(percentage);
}

void PDFEditorMainWindow::onProgressFinished()
{
    m_progressBarLeftLabelOnStatusBar->hide();
    m_progressBarOnStatusBar->hide();
    m_progressTaskbarIndicator->hide();

    m_programController->setIsBusy(false);
    m_programController->updateActionsAvailability();
}

void PDFEditorMainWindow::updateDeveloperMenu()
{
    bool isDeveloperMode = m_programController->getSettings()->getSettings().m_allowDeveloperMode;
    ui->menuDeveloper->menuAction()->setVisible(isDeveloperMode);
}

void PDFEditorMainWindow::updateUI(bool fullUpdate)
{
    pdf::PDFTemporaryValueChange guard(&m_isLoadingUI, true);

    if (fullUpdate)
    {
        if (pdf::PDFDocument* document = m_programController->getDocument())
        {
            size_t pageCount = document->getCatalog()->getPageCount();
            m_pageNumberSpinBox->setMinimum(1);
            m_pageNumberSpinBox->setMaximum(static_cast<int>(pageCount));
            m_pageNumberSpinBox->setEnabled(true);
            m_pageNumberLabel->setText(tr(" / %1").arg(pageCount));
        }
        else
        {
            m_pageNumberSpinBox->setEnabled(false);
            m_pageNumberLabel->setText(QString());
        }
    }
    else
    {
        std::vector<pdf::PDFInteger> currentPages = m_programController->getPdfWidget()->getDrawWidget()->getCurrentPages();
        if (!currentPages.empty())
        {
            m_pageNumberSpinBox->setValue(currentPages.front() + 1);

            // Prefetch pages, if it is enabled
            if (m_programController->getSettings()->isPagePrefetchingEnabled())
            {
                m_programController->getPdfWidget()->getDrawWidgetProxy()->prefetchPages(currentPages.back());
            }
        }

        m_sidebarWidget->setCurrentPages(currentPages);
    }

    m_pageZoomSpinBox->setValue(m_programController->getPdfWidget()->getDrawWidgetProxy()->getZoom() * 100);
}

QMenu* PDFEditorMainWindow::addToolMenu(QString name)
{
    return ui->menuTools->addMenu(name);
}

void PDFEditorMainWindow::setStatusBarMessage(QString message, int time)
{
    statusBar()->showMessage(message, time);
}

void PDFEditorMainWindow::setDocument(const pdf::PDFModifiedDocument& document)
{
    if (m_workspace)
    {
        const bool available = document.getDocument() != nullptr;
        if (m_workspace->hasDocument() != available)
        {
            if (!available)
                m_documentToolbarVisible = !ui->mainToolBar->isHidden();
            ui->mainToolBar->setVisible(available && m_documentToolbarVisible);
        }
        m_workspace->setDocumentAvailable(available);
    }

    if (m_sidebarWidget)
    {
        m_sidebarWidget->setDocument(document, *m_programController->getSignatures());
    }

    if (m_advancedFindWidget)
    {
        m_advancedFindWidget->setDocument(document);
    }

    if (m_sidebarWidget)
    {
        if (!document || m_sidebarWidget->isEmpty())
        {
            m_sidebarDockWidget->hide();
        }
        else if (document.hasReset() && !document.hasPreserveUndoRedo())
        {
            const bool showSidebar = m_programController->getSettings()->getSettings().m_showSidebarOnDocumentOpen;
            m_sidebarDockWidget->setVisible(showSidebar);
        }
    }

    if (!document && m_advancedFindDockWidget)
    {
        m_advancedFindDockWidget->hide();
    }
}

void PDFEditorMainWindow::adjustToolbar(QToolBar* toolbar)
{
    QSize iconSize = pdf::PDFWidgetUtils::scaleDPI(this, QSize(24, 24));
    toolbar->setIconSize(iconSize);
}

pdf::PDFTextSelection PDFEditorMainWindow::getSelectedText() const
{
    if (!m_advancedFindWidget)
    {
        return pdf::PDFTextSelection();
    }

    return m_advancedFindWidget->getSelectedText();
}

std::vector<pdf::PDFInteger> PDFEditorMainWindow::getSelectedPages() const
{
    return m_sidebarWidget ? m_sidebarWidget->getSelectedThumbnailPages() : std::vector<pdf::PDFInteger>();
}

void PDFEditorMainWindow::closeEvent(QCloseEvent* event)
{
    if (!m_programController->canClose())
    {
        // Jakub Melka: Do not allow to close the application, if document
        // reading is running.
        event->ignore();
    }
    else
    {
        if (!m_programController->askForSaveDocumentBeforeClose())
        {
            // User cancelled close operation
            event->ignore();
            return;
        }

        if (!m_programController->isFactorySettingsBeingRestored())
        {
            // Persist the user's document layout, not the temporary empty state.
            if (!m_workspace->hasDocument())
                ui->mainToolBar->setVisible(m_documentToolbarVisible);
            m_programController->writeSettings();
            if (!m_workspace->hasDocument())
                ui->mainToolBar->hide();
        }

        m_programController->closeDocument();
        editorDocumentWindows().removeAll(this);
        refreshDocumentTabs(true);
        event->accept();
    }
}

void PDFEditorMainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    m_progressTaskbarIndicator->setWindow(windowHandle());
}

void PDFEditorMainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls())
    {
        event->setDropAction(Qt::LinkAction);
        event->accept();
    }
}

void PDFEditorMainWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasUrls())
    {
        event->setDropAction(Qt::LinkAction);
        event->accept();
    }
}

void PDFEditorMainWindow::dropEvent(QDropEvent* event)
{
    if (event->mimeData()->hasUrls())
    {
        QList<QUrl> urls = event->mimeData()->urls();
        if (urls.size() == 1)
        {
            m_programController->openDocument(urls.front().toLocalFile());
            event->acceptProposedAction();
        }
    }
}

}   // namespace pdfviewer
