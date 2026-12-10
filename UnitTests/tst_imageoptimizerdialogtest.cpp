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

// Exercises the multi-selection UI from PDF4QT fd7f0bee with FamilyPDF's
// asynchronous optimization and result invalidation retained.
#include "pdfoptimizeimagesdialog.h"
#include "pdfdocumentreader.h"
#include <QtTest>
#include <QBuffer>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QPainter>
#include <QPdfWriter>
#include <QSpinBox>

class ImageOptimizerDialogTest : public QObject
{
    Q_OBJECT
private slots:
    void batchEnableAndMixedSelection();
    void batchOverridesKeepUnselectedAndGlobalSettings();
    void optimizationUsesBatchSelectionAndInvalidatesResult();
};

static pdf::PDFDocument createDocument()
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&buffer);
        writer.setResolution(72);
        QPainter painter(&writer);
        for (int i = 0; i < 3; ++i)
        {
            QImage image(48, 48, QImage::Format_RGB32);
            image.fill(QColor::fromHsv(i * 100, 200, 180));
            painter.drawImage(QRect(20 + i * 60, 20, 48, 48), image);
        }
        painter.end();
    }
    pdf::PDFDocumentReader reader(nullptr, [](bool*) { return QString(); }, true, false);
    return reader.readFromBuffer(data);
}

void ImageOptimizerDialogTest::batchEnableAndMixedSelection()
{
    auto document = createDocument();
    pdfviewer::PDFOptimizeImagesDialog dialog(&document, nullptr, nullptr);
    auto* list = dialog.findChild<QListWidget*>("imageListWidget");
    auto* enabled = dialog.findChild<QCheckBox*>("imageEnabledCheckBox");
    QVERIFY(list && enabled);
    QCOMPARE(list->count(), 3);
    QCOMPARE(list->selectionMode(), QAbstractItemView::ExtendedSelection);

    list->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
    list->item(1)->setSelected(true);
    enabled->click();
    for (int row = 0; row < 3; ++row)
    {
        list->setCurrentRow(row, QItemSelectionModel::ClearAndSelect);
        QCOMPARE(enabled->isChecked(), row == 2);
    }
    list->selectAll();
    QCOMPARE(enabled->checkState(), Qt::PartiallyChecked);
    enabled->click();
    QCOMPARE(enabled->checkState(), Qt::Checked);
    for (int row = 0; row < 3; ++row)
    {
        list->setCurrentRow(row, QItemSelectionModel::ClearAndSelect);
        QVERIFY(enabled->isChecked());
    }
}

void ImageOptimizerDialogTest::batchOverridesKeepUnselectedAndGlobalSettings()
{
    auto document = createDocument();
    pdfviewer::PDFOptimizeImagesDialog dialog(&document, nullptr, nullptr);
    auto* list = dialog.findChild<QListWidget*>("imageListWidget");
    auto* overrideBox = dialog.findChild<QCheckBox*>("imageOverrideCheckBox");
    auto* quality = dialog.findChild<QSpinBox*>("colorJpegQualitySpinBox");
    QVERIFY(list && overrideBox && quality);
    QCOMPARE(list->count(), 3);
    list->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
    quality->setValue(83); // Global default.
    list->setCurrentRow(2, QItemSelectionModel::ClearAndSelect);
    overrideBox->click();
    quality->setValue(61); // Independent, unselected override.
    list->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
    list->item(1)->setSelected(true);
    overrideBox->click();
    QCOMPARE(quality->value(), 83);
    quality->setValue(42);
    for (int row = 0; row < 3; ++row)
    {
        list->setCurrentRow(row, QItemSelectionModel::ClearAndSelect);
        QVERIFY(overrideBox->isChecked());
        QCOMPARE(quality->value(), row == 2 ? 61 : 42);
    }
    list->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
    list->item(1)->setSelected(true);
    overrideBox->click();
    QCOMPARE(quality->value(), 83); // Removing overrides restores the global values.
    list->setCurrentRow(1, QItemSelectionModel::ClearAndSelect);
    QVERIFY(!overrideBox->isChecked());
    list->item(2)->setSelected(true);
    QCOMPARE(overrideBox->checkState(), Qt::PartiallyChecked);
    quality->setValue(75); // Editing global defaults must not affect row 2's override.
    list->setCurrentRow(2, QItemSelectionModel::ClearAndSelect);
    QCOMPARE(quality->value(), 61);
}

void ImageOptimizerDialogTest::optimizationUsesBatchSelectionAndInvalidatesResult()
{
    auto document = createDocument();
    pdfviewer::PDFOptimizeImagesDialog dialog(&document, nullptr, nullptr);
    auto* list = dialog.findChild<QListWidget*>("imageListWidget");
    auto* enabled = dialog.findChild<QCheckBox*>("imageEnabledCheckBox");
    auto* buttons = dialog.findChild<QDialogButtonBox*>("buttonBox");
    QVERIFY(list && enabled && buttons);
    QCOMPARE(list->count(), 3);
    list->selectAll();
    enabled->click(); // All images excluded: the document must survive unchanged.
    QVERIFY(QMetaObject::invokeMethod(&dialog, "onOptimizeButtonClicked", Qt::DirectConnection));
    QVERIFY(!list->isEnabled());
    QVERIFY(!enabled->isEnabled());
    QVERIFY(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(buttons->button(QDialogButtonBox::Ok)->isEnabled(), 30000);
    auto optimized = dialog.takeOptimizedDocument();
    QCOMPARE(optimized.getCatalog()->getPageCount(), document.getCatalog()->getPageCount());
    const auto originalImages = pdf::PDFImageOptimizer::collectImageInfos(&document);
    const auto optimizedImages = pdf::PDFImageOptimizer::collectImageInfos(&optimized);
    QCOMPARE(optimizedImages.size(), originalImages.size());
    for (size_t i = 0; i < originalImages.size(); ++i)
    {
        QCOMPARE(optimizedImages[i].image, originalImages[i].image);
    }
    enabled->click();
    QVERIFY(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
}

QTEST_MAIN(ImageOptimizerDialogTest)
#include "tst_imageoptimizerdialogtest.moc"
