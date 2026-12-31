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

#include "pdftooloutline.h"
#include "pdfoutlinejson.h"
#include "pdfdocumentbuilder.h"
#include "pdfdocumentwriter.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <filesystem>

namespace pdftool
{

static PDFToolOutlineExport s_outlineExportApplication;
static PDFToolOutlineImport s_outlineImportApplication;

namespace
{

/// Returns true, if both file names point to the same existing file. Files themselves
/// are compared, not their names, because single file can have many names (letter case,
/// short names, substituted drives, links).
bool isSameFile(const QString& left, const QString& right)
{
    const QFileInfo leftInfo(left);
    const QFileInfo rightInfo(right);
    if (!leftInfo.exists() || !rightInfo.exists())
    {
        return false;
    }

    std::error_code error;
    const bool isSame = std::filesystem::equivalent(leftInfo.filesystemFilePath(), rightInfo.filesystemFilePath(), error);

    // If we can't be sure, that files are different, then we must not overwrite them
    return isSame || error;
}

/// Returns true, if document contains digital signature. Signature dictionaries are
/// searched directly, because interactive form can be damaged, and it is not needed
/// for anything else here.
bool hasSignatures(const pdf::PDFDocument& document)
{
    for (const pdf::PDFObjectStorage::Entry& entry : document.getStorage().getObjects())
    {
        if (!entry.object.isDictionary())
        {
            continue;
        }

        // Signature is usually standalone object, but it can be also stored directly in the field
        const pdf::PDFDictionary* dictionary = entry.object.getDictionary();
        const pdf::PDFDictionary* value = document.getDictionaryFromObject(dictionary->get("V"));
        if (dictionary->hasKey("ByteRange") || (value && value->hasKey("ByteRange")))
        {
            return true;
        }
    }

    return false;
}

}   // namespace

QString PDFToolOutlineExport::getStandardString(StandardString standardString) const
{
    switch (standardString)
    {
        case Command:
            return "outline-export";

        case Name:
            return PDFToolTranslationContext::tr("Export outline");

        case Description:
            return PDFToolTranslationContext::tr("Export document outline (bookmarks) to a json file.");

        default:
            Q_ASSERT(false);
            break;
    }

    return QString();
}

int PDFToolOutlineExport::execute(const PDFToolOptions& options)
{
    if (options.outlineFile.isEmpty())
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Outline file name is not set."), options.outputCodec);
        return ErrorInvalidArguments;
    }

    if (isSameFile(options.outlineFile, options.document))
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Outline file must be different from the source document."), options.outputCodec);
        return ErrorInvalidArguments;
    }

    pdf::PDFDocument document;
    if (!readDocument(options, document, nullptr, false))
    {
        return ErrorDocumentReading;
    }

    int lostTargetCount = 0;
    const QByteArray json = PDFOutlineJson::toJson(document, lostTargetCount);

    QSaveFile file(options.outlineFile);
    if (!file.open(QFile::WriteOnly) || file.write(json) != json.size() || !file.commit())
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Failed to write outline file. %1").arg(file.errorString()), options.outputCodec);
        return ErrorFailedWriteToFile;
    }

    if (lostTargetCount > 0)
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Warning: %1 bookmarks do not point to a page of this document (for example web links). They are exported without a target.").arg(lostTargetCount), options.outputCodec);
    }

    return ExitSuccess;
}

PDFToolAbstractApplication::Options PDFToolOutlineExport::getOptionsFlags() const
{
    return ConsoleFormat | OpenDocument | Outline;
}

QString PDFToolOutlineImport::getStandardString(StandardString standardString) const
{
    switch (standardString)
    {
        case Command:
            return "outline-import";

        case Name:
            return PDFToolTranslationContext::tr("Import outline");

        case Description:
            return PDFToolTranslationContext::tr("Create a copy of the document with outline (bookmarks) replaced by a json file.");

        default:
            Q_ASSERT(false);
            break;
    }

    return QString();
}

int PDFToolOutlineImport::execute(const PDFToolOptions& options)
{
    if (options.outlineFile.isEmpty() || options.outlineOutputDocument.isEmpty())
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Outline file name or output document file name is not set."), options.outputCodec);
        return ErrorInvalidArguments;
    }

    if (isSameFile(options.outlineOutputDocument, options.document) || isSameFile(options.outlineOutputDocument, options.outlineFile))
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Output document must be different from the source files."), options.outputCodec);
        return ErrorInvalidArguments;
    }

    QFile file(options.outlineFile);
    if (!file.open(QFile::ReadOnly))
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Failed to read outline file. %1").arg(file.errorString()), options.outputCodec);
        return ErrorInvalidArguments;
    }
    const QByteArray json = file.readAll();
    file.close();

    pdf::PDFDocument document;
    if (!readDocument(options, document, nullptr, false))
    {
        return ErrorDocumentReading;
    }

    // According to the PDF specification, bookmarks can be created, if document can
    // be either assembled, or modified.
    const pdf::PDFSecurityHandler* securityHandler = document.getStorage().getSecurityHandler();
    if (!securityHandler->isAllowed(pdf::PDFSecurityHandler::Permission::Assemble) &&
        !securityHandler->isAllowed(pdf::PDFSecurityHandler::Permission::Modify))
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Document doesn't allow to change bookmarks."), options.outputCodec);
        return ErrorPermissions;
    }

    QString errorMessage;
    QSharedPointer<pdf::PDFOutlineItem> outline = PDFOutlineJson::fromJson(json, document, errorMessage);
    if (!outline)
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Invalid outline file. %1").arg(errorMessage), options.outputCodec);
        return ErrorInvalidArguments;
    }

    if (hasSignatures(document))
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Warning: Document is digitally signed. Signatures will not be valid in the output document."), options.outputCodec);
    }

    pdf::PDFDocumentBuilder builder(&document);
    if (outline->getChildCount() > 0)
    {
        builder.setOutline(outline.data());
    }
    else
    {
        builder.removeOutline();
    }
    document = builder.build();

    pdf::PDFDocumentWriter writer(nullptr);
    pdf::PDFOperationResult result = writer.write(options.outlineOutputDocument, &document, true);
    if (!result)
    {
        PDFConsole::writeError(PDFToolTranslationContext::tr("Failed to write document. %1").arg(result.getErrorMessage()), options.outputCodec);
        return ErrorDocumentWriting;
    }

    PDFOutputFormatter formatter(options.outputStyle);
    formatter.beginDocument("outline-import", PDFToolTranslationContext::tr("Import Outline"));
    formatter.writeText("bookmark-count", PDFToolTranslationContext::tr("Bookmarks written: %1.").arg(outline->getTotalCount()));
    formatter.endDocument();
    PDFConsole::writeText(formatter.getString(), options.outputCodec);

    return ExitSuccess;
}

PDFToolAbstractApplication::Options PDFToolOutlineImport::getOptionsFlags() const
{
    return ConsoleFormat | OpenDocument | Outline | OutlineImport;
}

}   // namespace pdftool
