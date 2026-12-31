// MIT License
//
// Copyright (c) 2018-2026 Jakub Melka and Contributors

#include "pdfdocumentbuilder.h"
#include "pdfdocumentreader.h"
#include "pdfdocumentwriter.h"
#include "pdfform.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class FormBuilderTest : public QObject
{
    Q_OBJECT

private slots:
    void textAndCheckBoxFieldsRoundTrip();
    void radioAndChoiceFieldsRoundTrip();
    void damagedFormIsParsed_data();
    void damagedFormIsParsed();
};

void FormBuilderTest::textAndCheckBoxFieldsRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    pdf::PDFDocumentBuilder builder;
    const pdf::PDFObjectReference page =
        builder.appendPage(QRectF(0, 0, 595, 842));

    const QString textName = QString::fromUtf16(u"\u59D3\u540D");
    const QString textValue = QString::fromUtf16(u"\u7E41\u9AD4\u6E2C\u8A66");
    const pdf::PDFFormField::FieldFlags textFlags{
        pdf::PDFFormField::Required,
        pdf::PDFFormField::Multiline
    };
    const pdf::PDFObjectReference textField =
        builder.createFormFieldText(textName, textValue, textFlags, 120);
    const QString textTooltip =
        QString::fromUtf16(u"\u8ACB\u8F38\u5165\u59D3\u540D");
    builder.setFormFieldTooltip(textField, textTooltip);
    builder.createFormFieldWidget(textField,
                                  page,
                                  QRectF(50, 700, 240, 60),
                                  QByteArrayLiteral("/Helv 12 Tf 0 g"));
    builder.appendAcroFormField(textField);

    const QString checkBoxName = QString::fromUtf16(u"\u540C\u610F");
    const pdf::PDFObjectReference checkBox =
        builder.createFormFieldCheckBox(checkBoxName,
                                        true,
                                        pdf::PDFFormField::Required);
    builder.createFormFieldWidget(checkBox,
                                  page,
                                  QRectF(50, 640, 24, 24),
                                  QByteArray());
    builder.appendAcroFormField(checkBox);

    pdf::PDFDocument document = builder.build();
    QString outputPath = qEnvironmentVariable("FAMILYPDF_FORM_FIXTURE");
    if (outputPath.isEmpty())
    {
        outputPath = directory.filePath(QStringLiteral("form-interop.pdf"));
    }
    else
    {
        QDir().mkpath(QFileInfo(outputPath).absolutePath());
    }

    pdf::PDFDocumentWriter writer(nullptr);
    const pdf::PDFOperationResult writeResult =
        writer.write(outputPath, &document, true);
    QVERIFY2(static_cast<bool>(writeResult),
             qPrintable(writeResult.getErrorMessage()));

    QFile serializedFile(outputPath);
    QVERIFY(serializedFile.open(QFile::ReadOnly));
    const QByteArray serializedPdf = serializedFile.readAll();
    QVERIFY2(serializedPdf.contains(QByteArrayLiteral("<feff59d3540d>")),
             "UTF-16BE field names containing CR/LF bytes must use a hex "
             "PDF string so external readers do not normalize the bytes.");

    pdf::PDFDocumentReader reader(nullptr, nullptr, false, false);
    pdf::PDFDocument restoredDocument = reader.readFromFile(outputPath);
    QVERIFY2(reader.getReadingResult() == pdf::PDFDocumentReader::Result::OK,
             qPrintable(reader.getErrorMessage()));

    const pdf::PDFForm form =
        pdf::PDFForm::parse(&restoredDocument,
                            restoredDocument.getCatalog()->getFormObject());

    QVERIFY(form.isAcroForm());
    QCOMPARE(form.getFormFields().size(), std::size_t(2));

    const pdf::PDFFormField* restoredText = form.getFormFields().at(0).data();
    QCOMPARE(restoredText->getFieldType(), pdf::PDFFormField::FieldType::Text);
    QCOMPARE(restoredText->getName(pdf::PDFFormField::Partial), textName);
    QCOMPARE(restoredText->getName(pdf::PDFFormField::UserCaption),
             textTooltip);
    QVERIFY(restoredText->getFlags().testFlag(pdf::PDFFormField::Required));
    QVERIFY(restoredText->getFlags().testFlag(pdf::PDFFormField::Multiline));
    QCOMPARE(restoredText->getWidgets().size(), std::size_t(1));
    QCOMPARE(restoredText->getWidgets().front().getPage(), page);

    const auto* restoredTextDetails =
        dynamic_cast<const pdf::PDFFormFieldText*>(restoredText);
    QVERIFY(restoredTextDetails);
    QCOMPARE(restoredTextDetails->getTextMaximalLength(), pdf::PDFInteger(120));
    QCOMPARE(restoredTextDetails->getDefaultAppearance(),
             QByteArrayLiteral("/Helv 12 Tf 0 g"));

    const pdf::PDFDocumentDataLoaderDecorator loader(&restoredDocument);
    QCOMPARE(loader.readTextString(restoredText->getValue(), QString()),
             textValue);
    QCOMPARE(loader.readTextString(restoredText->getDefaultValue(), QString()),
             textValue);

    const pdf::PDFFormField* restoredCheckBox =
        form.getFormFields().at(1).data();
    QCOMPARE(restoredCheckBox->getFieldType(),
             pdf::PDFFormField::FieldType::Button);
    QCOMPARE(restoredCheckBox->getName(pdf::PDFFormField::Partial),
             checkBoxName);
    QVERIFY(restoredCheckBox->getFlags().testFlag(pdf::PDFFormField::Required));
    QCOMPARE(restoredCheckBox->getWidgets().size(), std::size_t(1));
    QCOMPARE(restoredCheckBox->getWidgets().front().getPage(), page);

    const auto* restoredButton =
        dynamic_cast<const pdf::PDFFormFieldButton*>(restoredCheckBox);
    QVERIFY(restoredButton);
    QCOMPARE(restoredButton->getButtonType(),
             pdf::PDFFormFieldButton::ButtonType::CheckBox);
    QCOMPARE(loader.readName(restoredCheckBox->getValue()),
             QByteArrayLiteral("Yes"));
    QCOMPARE(loader.readName(restoredCheckBox->getDefaultValue()),
             QByteArrayLiteral("Yes"));

    pdf::PDFFormManager formManager(nullptr);
    formManager.setDocument(pdf::PDFModifiedDocument(
        &restoredDocument,
        nullptr));
    const pdf::PDFFormField* managedCheckBox =
        formManager.getForm()->getFormFields().at(1).data();
    QCOMPARE(
        pdf::PDFFormFieldButton::getOnAppearanceState(
            &formManager,
            &managedCheckBox->getWidgets().front()),
        QByteArrayLiteral("Yes"));
}

void FormBuilderTest::radioAndChoiceFieldsRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    pdf::PDFDocumentBuilder builder;
    const pdf::PDFObjectReference page =
        builder.appendPage(QRectF(0, 0, 595, 842));

    const pdf::PDFObjectReference radioGroup =
        builder.createFormFieldRadioGroup(
            QString::fromUtf16(u"\u914D\u9001\u65B9\u5F0F"),
            QStringLiteral("home"),
            pdf::PDFFormField::FieldFlags{
                pdf::PDFFormField::Required,
                pdf::PDFFormField::NoToggleToOff
            });
    builder.createFormFieldRadioWidget(
        radioGroup, page, QRectF(50, 700, 20, 20),
        QStringLiteral("home"), true);
    builder.createFormFieldRadioWidget(
        radioGroup, page, QRectF(50, 670, 20, 20),
        QStringLiteral("store"), false);
    builder.appendAcroFormField(radioGroup);

    const pdf::PDFFormFieldChoice::Options options{
        { QStringLiteral("tw"), QString::fromUtf16(u"\u53F0\u7063") },
        { QStringLiteral("cn"), QString::fromUtf16(u"\u4E2D\u56FD") },
        { QStringLiteral("other"), QStringLiteral("Other") }
    };
    const pdf::PDFObjectReference combo =
        builder.createFormFieldChoice(
            QString::fromUtf16(u"\u5730\u5340"),
            options,
            { 0 },
            pdf::PDFFormField::FieldFlags{
                pdf::PDFFormField::Required,
                pdf::PDFFormField::Combo
            });
    builder.createFormFieldWidget(
        combo, page, QRectF(100, 700, 160, 24),
        QByteArrayLiteral("/Helv 10 Tf 0 g"));
    builder.appendAcroFormField(combo);

    const pdf::PDFObjectReference list =
        builder.createFormFieldChoice(
            QString::fromUtf16(u"\u8A9E\u8A00"),
            options,
            { 0, 1 },
            pdf::PDFFormField::MultiSelect);
    builder.createFormFieldWidget(
        list, page, QRectF(100, 600, 160, 80),
        QByteArrayLiteral("/Helv 10 Tf 0 g"));
    builder.appendAcroFormField(list);

    pdf::PDFDocument document = builder.build();
    const QString outputPath =
        directory.filePath(QStringLiteral("radio-choice-interop.pdf"));
    pdf::PDFDocumentWriter writer(nullptr);
    const pdf::PDFOperationResult writeResult =
        writer.write(outputPath, &document, true);
    QVERIFY2(static_cast<bool>(writeResult),
             qPrintable(writeResult.getErrorMessage()));

    pdf::PDFDocumentReader reader(nullptr, nullptr, false, false);
    pdf::PDFDocument restoredDocument = reader.readFromFile(outputPath);
    QVERIFY2(reader.getReadingResult() == pdf::PDFDocumentReader::Result::OK,
             qPrintable(reader.getErrorMessage()));
    const pdf::PDFForm form =
        pdf::PDFForm::parse(&restoredDocument,
                            restoredDocument.getCatalog()->getFormObject());
    QCOMPARE(form.getFormFields().size(), std::size_t(3));

    const auto* radio = dynamic_cast<const pdf::PDFFormFieldButton*>(
        form.getFormFields().at(0).data());
    QVERIFY(radio);
    QCOMPARE(radio->getButtonType(),
             pdf::PDFFormFieldButton::ButtonType::RadioButton);
    QCOMPARE(radio->getChildFields().size(), std::size_t(2));
    QCOMPARE(radio->getChildFields().at(0)->getWidgets().size(),
             std::size_t(1));
    QCOMPARE(radio->getChildFields().at(1)->getWidgets().size(),
             std::size_t(1));
    QVERIFY(radio->getFlags().testFlag(pdf::PDFFormField::Required));
    QVERIFY(radio->getFlags().testFlag(pdf::PDFFormField::NoToggleToOff));

    pdf::PDFDocumentDataLoaderDecorator loader(&restoredDocument);
    QCOMPARE(loader.readName(radio->getValue()), QByteArrayLiteral("home"));
    pdf::PDFFormManager formManager(nullptr);
    formManager.setDocument(pdf::PDFModifiedDocument(&restoredDocument,
                                                     nullptr));
    const auto* managedRadio =
        dynamic_cast<const pdf::PDFFormFieldButton*>(
            formManager.getForm()->getFormFields().at(0).data());
    QVERIFY(managedRadio);
    const pdf::PDFFormField* firstRadio =
        managedRadio->getChildFields().at(0).data();
    const pdf::PDFFormField* secondRadio =
        managedRadio->getChildFields().at(1).data();
    QCOMPARE(pdf::PDFFormFieldButton::getOnAppearanceState(
                 &formManager, &firstRadio->getWidgets().at(0)),
             QByteArrayLiteral("home"));
    QCOMPARE(pdf::PDFFormFieldButton::getOnAppearanceState(
                 &formManager, &secondRadio->getWidgets().at(0)),
             QByteArrayLiteral("store"));

    const auto* restoredCombo =
        dynamic_cast<const pdf::PDFFormFieldChoice*>(
            form.getFormFields().at(1).data());
    QVERIFY(restoredCombo);
    QVERIFY(restoredCombo->isComboBox());
    QCOMPARE(restoredCombo->getOptions().size(), std::size_t(3));
    QCOMPARE(restoredCombo->getOptions().at(0).exportString,
             QStringLiteral("tw"));
    QCOMPARE(restoredCombo->getOptions().at(0).userString,
             QString::fromUtf16(u"\u53F0\u7063"));
    QCOMPARE(loader.readTextString(restoredCombo->getValue(), QString()),
             QStringLiteral("tw"));

    const auto* restoredList =
        dynamic_cast<const pdf::PDFFormFieldChoice*>(
            form.getFormFields().at(2).data());
    QVERIFY(restoredList);
    QVERIFY(restoredList->isListBox());
    QVERIFY(restoredList->getFlags().testFlag(
        pdf::PDFFormField::MultiSelect));
    QCOMPARE(loader.readIntegerArray(restoredList->getSelection()),
             (std::vector<pdf::PDFInteger>{ 0, 1 }));
    QCOMPARE(loader.readTextStringList(restoredList->getValue()),
             (QStringList{ QStringLiteral("tw"), QStringLiteral("cn") }));
}

void FormBuilderTest::damagedFormIsParsed_data()
{
    // Objects 1 - 3 are catalog, page tree and page, following objects are defined here
    QTest::addColumn<QByteArray>("fields");
    QTest::addColumn<QByteArray>("annotations");
    QTest::addColumn<QByteArrayList>("objects");
    QTest::addColumn<int>("fieldCount");

    const QByteArray widget = " /Subtype /Widget /Rect [10 10 100 30] >>";

    QTest::newRow("valid form") << QByteArray("4 0 R") << QByteArray("5 0 R")
                                << QByteArrayList{ "<< /FT /Tx /T (a) /Kids [5 0 R] >>", "<< /T (b) /Parent 4 0 R" + widget } << 2;
    QTest::newRow("rogue field") << QByteArray() << QByteArray("4 0 R")
                                 << QByteArrayList{ "<< /FT /Tx /T (a)" + widget } << 1;
    QTest::newRow("missing annotation") << QByteArray() << QByteArray("99 0 R") << QByteArrayList() << 0;
    QTest::newRow("null annotation") << QByteArray() << QByteArray("4 0 R") << QByteArrayList{ "null" } << 0;
    QTest::newRow("annotation is not a dictionary") << QByteArray() << QByteArray("4 0 R") << QByteArrayList{ "5" } << 0;
    QTest::newRow("missing field") << QByteArray("99 0 R") << QByteArray() << QByteArrayList() << 0;
    QTest::newRow("field is its own kid") << QByteArray("4 0 R") << QByteArray()
                                          << QByteArrayList{ "<< /FT /Tx /T (a) /Parent 4 0 R /Kids [4 0 R] >>" } << 1;
    QTest::newRow("cycle of two fields") << QByteArray("4 0 R") << QByteArray()
                                         << QByteArrayList{ "<< /T (a) /Parent 5 0 R /Kids [5 0 R] >>", "<< /T (b) /Parent 4 0 R /Kids [4 0 R] >>" } << 2;
    QTest::newRow("invalid action") << QByteArray("4 0 R") << QByteArray("4 0 R")
                                    << QByteArrayList{ "<< /FT /Btn /T (a) /A 5" + widget } << 1;
    QTest::newRow("invalid additional action") << QByteArray("4 0 R") << QByteArray("4 0 R")
                                               << QByteArrayList{ "<< /FT /Btn /T (a) /AA << /U (x) >>" + widget } << 1;

    QTest::newRow("root field listed twice") << QByteArray("4 0 R 4 0 R") << QByteArray()
                                             << QByteArrayList{ "<< /FT /Tx /T (a) /Kids [5 0 R] >>", "<< /T (b) /Parent 4 0 R >>" } << 2;

    const QByteArray damagedStream = "<< /Length 8 /Filter /FlateDecode >>\nstream\nnotflate\nendstream";
    QTest::newRow("damaged script") << QByteArray("4 0 R") << QByteArray("4 0 R")
                                    << QByteArrayList{ "<< /FT /Btn /T (a) /A << /S /JavaScript /JS 5 0 R >>" + widget, damagedStream } << 1;
    QTest::newRow("damaged rendition script") << QByteArray("4 0 R") << QByteArray("4 0 R")
                                              << QByteArrayList{ "<< /FT /Btn /T (a) /A << /S /Rendition /JS 5 0 R >>" + widget, damagedStream } << 1;

    // Every field references next field twice, so number of paths is exponential
    QByteArrayList repeatedKids;
    // Chain of fields, which is too deep to be processed recursively
    QByteArrayList deepKids;
    for (int i = 5; i < 45; ++i)
    {
        const QByteArray kid = QByteArray::number(i) + " 0 R";
        repeatedKids << "<< /T (a) /Parent 4 0 R /Kids [" + kid + " " + kid + "] >>";
    }
    repeatedKids << "<< /FT /Tx /T (a) /Parent 4 0 R >>";
    for (int i = 5; i < 8000; ++i)
    {
        deepKids << "<< /T (a) /Parent 4 0 R /Kids [" + QByteArray::number(i) + " 0 R] >>";
    }
    deepKids << "<< /FT /Tx /T (a) /Parent 4 0 R >>";
    QTest::newRow("repeated kids") << QByteArray("4 0 R") << QByteArray() << repeatedKids << 41;
    QTest::newRow("too deep kids") << QByteArray("4 0 R") << QByteArray() << deepKids << 100;
}

void FormBuilderTest::damagedFormIsParsed()
{
    QFETCH(QByteArray, fields);
    QFETCH(QByteArray, annotations);
    QFETCH(QByteArrayList, objects);
    QFETCH(int, fieldCount);

    objects.prepend("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Annots [" + annotations + "] >>");
    objects.prepend("<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
    objects.prepend("<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [" + fields + "] >> >>");

    QByteArray data = "%PDF-1.7\n";
    QByteArray table = "0000000000 65535 f \n";
    for (qsizetype i = 0; i < objects.size(); ++i)
    {
        table += QByteArray::number(data.size()).rightJustified(10, '0') + " 00000 n \n";
        data += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const QByteArray size = QByteArray::number(objects.size() + 1);
    const QByteArray tableOffset = QByteArray::number(data.size());
    data += "xref\n0 " + size + "\n" + table + "trailer\n<< /Size " + size + " /Root 1 0 R >>\nstartxref\n" + tableOffset + "\n%%EOF\n";

    pdf::PDFDocumentReader reader(nullptr, nullptr, false, false);
    const pdf::PDFDocument document = reader.readFromBuffer(data);
    QCOMPARE(reader.getReadingResult(), pdf::PDFDocumentReader::Result::OK);

    const pdf::PDFForm form = pdf::PDFForm::parse(&document, document.getCatalog()->getFormObject());
    QVERIFY(form.isAcroForm());

    int count = 0;
    form.apply([&count](const pdf::PDFFormField* field) { ++count; QVERIFY(field); });
    QCOMPARE(count, fieldCount);

    // Annotations are parsed, when page is drawn
    for (const pdf::PDFObjectReference& annotation : document.getCatalog()->getPage(0)->getAnnotations())
    {
        pdf::PDFAnnotation::parse(&document.getStorage(), annotation);
    }
}

QTEST_MAIN(FormBuilderTest)

#include "tst_formbuildertest.moc"
