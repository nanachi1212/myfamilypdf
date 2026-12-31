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

#include "pdfaction.h"
#include "pdfdocumentbuilder.h"
#include "pdfdocumentreader.h"
#include "pdfdocumentwriter.h"
#include "pdfoutlinejson.h"
#include "pdfwidgetutils.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

class OutlineTest : public QObject
{
    Q_OBJECT

private slots:
    void importedOutlineIsWrittenAndExportedBack();
    void exportReportsLostTargets();
    void invalidJsonIsRejected_data();
    void invalidJsonIsRejected();
    void textColorIsReadableInDarkTheme();
    void singleComponentColorIsReadAsGray();
    void toolWritesOutline();
    void toolNeverOverwritesSourceFiles();
    void toolWarnsAboutSignature();
    void toolAcceptsDamagedForm();
};

static bool saveToFile(const QString& fileName, const pdf::PDFDocument& document)
{
    pdf::PDFDocumentWriter writer(nullptr);
    return static_cast<bool>(writer.write(fileName, &document, true));
}

static bool writeFile(const QString& fileName, const QByteArray& data)
{
    QFile file(fileName);
    return file.open(QFile::WriteOnly) && file.write(data) == data.size();
}

static QByteArray readFile(const QString& fileName)
{
    QFile file(fileName);
    return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray();
}

/// Runs PdfTool and returns its exit code
static int runTool(const QStringList& arguments, QByteArray* errorOutput = nullptr)
{
    QProcess process;
    process.start(QString::fromUtf8(PDFTOOL_PATH), arguments);
    if (!process.waitForFinished(30000) || process.exitStatus() != QProcess::NormalExit)
    {
        return -1;
    }
    if (errorOutput)
    {
        *errorOutput = process.readAllStandardError();
    }
    return process.exitCode();
}

static const QByteArray SIMPLE_OUTLINE = R"({ "version": 1, "bookmarks": [ { "title": "A", "page": 2 } ] })";

static pdf::PDFDocument createDocument()
{
    pdf::PDFDocumentBuilder builder;
    builder.appendPage(QRectF(0, 0, 595, 842));
    builder.appendPage(QRectF(0, 0, 595, 842));
    builder.appendPage(QRectF(0, 0, 595, 842));
    return builder.build();
}

static pdf::PDFDocument saveAndLoad(const pdf::PDFDocument& document)
{
    QBuffer buffer;
    buffer.open(QBuffer::ReadWrite);
    pdf::PDFDocumentWriter writer(nullptr);
    if (!writer.write(&buffer, &document))
    {
        return pdf::PDFDocument();
    }

    pdf::PDFDocumentReader reader(nullptr, nullptr, false, false);
    return reader.readFromBuffer(buffer.data());
}

void OutlineTest::importedOutlineIsWrittenAndExportedBack()
{
    // Titles are escaped, so test does not depend on the code page of the compiler
    const QByteArray json = R"({
        "version": 1,
        "bookmarks": [
            { "title": "\u7b2c\u4e00\u7ae0", "color": "#ff0000", "bold": true, "children": [
                { "title": "\u8abf\u67e5\u7b46\u9304", "page": 3, "color": "#808080", "italic": true },
                { "title": "XYZ", "page": 2, "view": { "type": "XYZ", "left": 10, "top": 700, "zoom": 1.5 } }
            ] },
            { "title": "Plain", "page": 1 }
        ]
    })";

    pdf::PDFDocument document = createDocument();
    QString errorMessage;
    QSharedPointer<pdf::PDFOutlineItem> outline = pdftool::PDFOutlineJson::fromJson(json, document, errorMessage);
    QVERIFY2(outline, qPrintable(errorMessage));

    pdf::PDFDocumentBuilder builder(&document);
    builder.setOutline(outline.data());
    const pdf::PDFDocument restored = saveAndLoad(builder.build());
    QCOMPARE(restored.getCatalog()->getPageCount(), size_t(3));

    QSharedPointer<pdf::PDFOutlineItem> root = restored.getCatalog()->getOutlineRootPtr();
    QVERIFY(root);
    QCOMPARE(root->getChildCount(), size_t(2));

    const pdf::PDFOutlineItem* folder = root->getChild(0);
    QCOMPARE(folder->getTitle(), QString::fromUtf16(u"\u7b2c\u4e00\u7ae0"));
    QCOMPARE(folder->getTextColor(), QColor("#ff0000"));
    QVERIFY(folder->isFontBold());
    QVERIFY(!folder->isFontItalics());
    QCOMPARE(folder->getChildCount(), size_t(2));

    // Gray color must not be changed to red one
    const pdf::PDFOutlineItem* record = folder->getChild(0);
    QCOMPARE(record->getTextColor().name(), QString("#808080"));
    QVERIFY(!record->isFontBold());
    QVERIFY(record->isFontItalics());
    const auto* action = dynamic_cast<const pdf::PDFActionGoTo*>(record->getAction());
    QVERIFY(action);
    QCOMPARE(action->getDestination().getPageReference(), restored.getCatalog()->getPage(2)->getPageReference());

    // Exported outline must be the same as the imported one
    int lostTargetCount = -1;
    const QByteArray exported = pdftool::PDFOutlineJson::toJson(restored, lostTargetCount);
    QCOMPARE(lostTargetCount, 0);
    QCOMPARE(QJsonDocument::fromJson(exported), QJsonDocument::fromJson(json));
}

void OutlineTest::exportReportsLostTargets()
{
    pdf::PDFDocument document = createDocument();
    pdf::PDFDestination destination = pdf::PDFDestination::createNamed("missing");

    pdf::PDFOutlineItem root;
    QSharedPointer<pdf::PDFOutlineItem> item(new pdf::PDFOutlineItem());
    item->setTitle("Missing");
    item->setAction(pdf::PDFActionPtr(new pdf::PDFActionGoTo(destination, pdf::PDFDestination())));
    root.addChild(item);

    pdf::PDFDocumentBuilder builder(&document);
    builder.setOutline(&root);

    int lostTargetCount = 0;
    const QByteArray exported = pdftool::PDFOutlineJson::toJson(builder.build(), lostTargetCount);
    QCOMPARE(lostTargetCount, 1);
    const QJsonObject bookmark = QJsonDocument::fromJson(exported)["bookmarks"][0].toObject();
    QCOMPARE(bookmark["title"].toString(), QString("Missing"));
    QVERIFY(!bookmark.contains("page"));
}

void OutlineTest::invalidJsonIsRejected_data()
{
    QTest::addColumn<QByteArray>("bookmark");

    QTest::newRow("page zero") << QByteArray(R"({ "title": "A", "page": 0 })");
    QTest::newRow("page out of range") << QByteArray(R"({ "title": "A", "page": 4 })");
    QTest::newRow("fractional page") << QByteArray(R"({ "title": "A", "page": 1.5 })");
    QTest::newRow("page as text") << QByteArray(R"({ "title": "A", "page": "1" })");
    QTest::newRow("missing title") << QByteArray(R"({ "page": 1 })");
    QTest::newRow("named color") << QByteArray(R"({ "title": "A", "color": "red" })");
    QTest::newRow("bold as number") << QByteArray(R"({ "title": "A", "bold": 1 })");
    QTest::newRow("mistyped key") << QByteArray(R"({ "title": "A", "colour": "#ff0000" })");
    QTest::newRow("view without page") << QByteArray(R"({ "title": "A", "view": { "type": "Fit" } })");
    QTest::newRow("unused view value") << QByteArray(R"({ "title": "A", "page": 1, "view": { "type": "FitH", "left": 100 } })");
    QTest::newRow("unknown view") << QByteArray(R"({ "title": "A", "page": 1, "view": { "type": "Zoom" } })");
    QTest::newRow("invalid child") << QByteArray(R"({ "title": "A", "children": [ { "title": "B", "page": 9 } ] })");
    QTest::newRow("broken json") << QByteArray(R"({ "title": )");
}

void OutlineTest::invalidJsonIsRejected()
{
    QFETCH(QByteArray, bookmark);

    const pdf::PDFDocument document = createDocument();
    QString errorMessage;
    const QByteArray json = "{ \"version\": 1, \"bookmarks\": [ " + bookmark + " ] }";
    QVERIFY(!pdftool::PDFOutlineJson::fromJson(json, document, errorMessage));
    QVERIFY(!errorMessage.isEmpty());
}

void OutlineTest::textColorIsReadableInDarkTheme()
{
    using pdf::PDFWidgetUtils;

    // Default color - color of the theme is used
    QVERIFY(!PDFWidgetUtils::convertTextColorForDarkTheme(QColor()).isValid());
    QVERIFY(!PDFWidgetUtils::convertTextColorForDarkTheme(QColor(Qt::black)).isValid());

    // Red stays red
    const QColor red = PDFWidgetUtils::convertTextColorForDarkTheme(QColor("#ff0000"));
    QCOMPARE(red.name(), QString("#ff3333"));

    // Dark blue is lightened, light color is unchanged
    const QColor blue = PDFWidgetUtils::convertTextColorForDarkTheme(QColor("#000080"));
    QVERIFY(blue.lightnessF() > 0.55f);
    QCOMPARE(PDFWidgetUtils::convertTextColorForDarkTheme(QColor("#ffcccc")), QColor("#ffcccc"));
}

void OutlineTest::singleComponentColorIsReadAsGray()
{
    pdf::PDFObjectStorage storage;
    pdf::PDFObjectFactory itemFactory;
    itemFactory.beginDictionary();
    itemFactory.beginDictionaryItem("Title");
    itemFactory << QString("Gray");
    itemFactory.endDictionaryItem();
    itemFactory.beginDictionaryItem("C");
    itemFactory << std::initializer_list<pdf::PDFReal>{ 0.5 };
    itemFactory.endDictionaryItem();
    itemFactory.endDictionary();
    const pdf::PDFObjectReference item = storage.addObject(itemFactory.takeObject());

    pdf::PDFObjectFactory rootFactory;
    rootFactory.beginDictionary();
    rootFactory.beginDictionaryItem("First");
    rootFactory << item;
    rootFactory.endDictionaryItem();
    rootFactory.endDictionary();

    const QSharedPointer<pdf::PDFOutlineItem> root = pdf::PDFOutlineItem::parse(&storage, rootFactory.takeObject());
    QVERIFY(root);
    QCOMPARE(root->getChildCount(), size_t(1));
    QCOMPARE(root->getChild(0)->getTextColor().name(), QString("#808080"));
}

void OutlineTest::toolWritesOutline()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString source = directory.filePath("source.pdf");
    const QString json = directory.filePath("outline.json");
    const QString output = directory.filePath("output.pdf");
    const QString exported = directory.filePath("exported.json");

    QVERIFY(saveToFile(source, createDocument()));
    QVERIFY(writeFile(json, SIMPLE_OUTLINE));
    const QByteArray sourceData = readFile(source);

    QByteArray errorOutput;
    QCOMPARE(runTool({ "outline-import", source, json, output }, &errorOutput), 0);
    QCOMPARE(errorOutput, QByteArray());
    QCOMPARE(readFile(source), sourceData);
    QCOMPARE(runTool({ "outline-export", output, exported }), 0);
    QCOMPARE(QJsonDocument::fromJson(readFile(exported)), QJsonDocument::fromJson(SIMPLE_OUTLINE));

    // Invalid outline must not create any output
    const QString invalidOutput = directory.filePath("invalid.pdf");
    QVERIFY(writeFile(json, R"({ "version": 1, "bookmarks": [ { "title": "A", "page": 99 } ] })"));
    QVERIFY(runTool({ "outline-import", source, json, invalidOutput }) > 0);
    QVERIFY(!QFile::exists(invalidOutput));
}

void OutlineTest::toolNeverOverwritesSourceFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString source = directory.filePath("Source.pdf");
    const QString json = directory.filePath("Outline.json");
    QVERIFY(saveToFile(source, createDocument()));
    QVERIFY(writeFile(json, SIMPLE_OUTLINE));
    const QByteArray sourceData = readFile(source);

    QStringList sourceNames = { source, directory.filePath("./Source.pdf") };
    QStringList jsonNames = { json };
    if (QFile::exists(directory.filePath("SOURCE.PDF")))
    {
        // File system is not case sensitive
        sourceNames << directory.filePath("SOURCE.PDF");
        jsonNames << directory.filePath("OUTLINE.JSON");
    }

    for (const QString& name : sourceNames)
    {
        QVERIFY2(runTool({ "outline-import", source, json, name }) > 0, qPrintable(name));
        QVERIFY2(runTool({ "outline-export", source, name }) > 0, qPrintable(name));
        QCOMPARE(readFile(source), sourceData);
    }
    for (const QString& name : jsonNames)
    {
        QVERIFY2(runTool({ "outline-import", source, json, name }) > 0, qPrintable(name));
        QCOMPARE(readFile(json), SIMPLE_OUTLINE);
    }
}

void OutlineTest::toolWarnsAboutSignature()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString source = QFINDTESTDATA("fixtures/pyhanko-signed.pdf");
    QVERIFY(!source.isEmpty());
    const QString json = directory.filePath("outline.json");
    QVERIFY(writeFile(json, R"({ "version": 1, "bookmarks": [ { "title": "A", "page": 1 } ] })"));

    QByteArray errorOutput;
    QCOMPARE(runTool({ "outline-import", source, json, directory.filePath("output.pdf") }, &errorOutput), 0);
    QVERIFY(errorOutput.contains("digitally signed"));
}

void OutlineTest::toolAcceptsDamagedForm()
{
    // Annotation of the page does not exist
    const QByteArrayList objects = {
        "<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [] >> >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Annots [99 0 R] >>"
    };

    QByteArray data = "%PDF-1.7\n";
    QByteArray table = "0000000000 65535 f \n";
    for (qsizetype i = 0; i < objects.size(); ++i)
    {
        table += QByteArray::number(data.size()).rightJustified(10, '0') + " 00000 n \n";
        data += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const QByteArray tableOffset = QByteArray::number(data.size());
    data += "xref\n0 4\n" + table + "trailer\n<< /Size 4 /Root 1 0 R >>\nstartxref\n" + tableOffset + "\n%%EOF\n";

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString source = directory.filePath("source.pdf");
    const QString json = directory.filePath("outline.json");
    QVERIFY(writeFile(source, data));
    QVERIFY(writeFile(json, R"({ "version": 1, "bookmarks": [ { "title": "A", "page": 1 } ] })"));

    QByteArray errorOutput;
    QCOMPARE(runTool({ "outline-import", source, json, directory.filePath("output.pdf") }, &errorOutput), 0);
    QCOMPARE(errorOutput, QByteArray());
}

QTEST_MAIN(OutlineTest)

#include "tst_outlinetest.moc"
