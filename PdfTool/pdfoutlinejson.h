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

#ifndef PDFOUTLINEJSON_H
#define PDFOUTLINEJSON_H

#include "pdfdocument.h"
#include "pdfoutline.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QSharedPointer>
#include <QString>

namespace pdftool
{

/// Converts document outline (bookmarks) to json and back. Format:
///
/// {
///   "version": 1,
///   "bookmarks": [
///     { "title": "Chapter", "page": 1, "color": "#ff0000", "bold": true, "italic": true,
///       "view": { "type": "XYZ", "left": 0, "top": 800, "zoom": 1 },
///       "children": [ ... ] }
///   ]
/// }
///
/// Only title is mandatory. Page is one-based; bookmark without a page is just
/// a heading. If view is missing, whole page is displayed.
class PDFOutlineJson
{
    Q_DECLARE_TR_FUNCTIONS(PDFOutlineJson)

public:
    PDFOutlineJson() = delete;

    /// Converts outline of the document to json
    /// \param document Document
    /// \param[out] lostTargetCount Number of bookmarks, whose target is not a page
    ///             of this document (for example web link), and thus it is not exported
    static QByteArray toJson(const pdf::PDFDocument& document, int& lostTargetCount);

    /// Creates outline from json. Input is validated strictly, unknown keys are
    /// reported as errors, so typing errors are never silently ignored.
    /// \param data Json data
    /// \param document Document, to which bookmarks point
    /// \param[out] errorMessage Error message
    /// \returns Root item, or nullptr if error occurs
    static QSharedPointer<pdf::PDFOutlineItem> fromJson(const QByteArray& data,
                                                        const pdf::PDFDocument& document,
                                                        QString& errorMessage);
};

}   // namespace pdftool

#endif // PDFOUTLINEJSON_H
