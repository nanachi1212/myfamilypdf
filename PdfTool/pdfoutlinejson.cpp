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

#include "pdfoutlinejson.h"
#include "pdfaction.h"
#include "pdfcatalog.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <array>
#include <cmath>
#include <functional>

namespace pdftool
{

namespace
{

constexpr int OUTLINE_JSON_VERSION = 1;

struct ViewType
{
    pdf::DestinationType type;
    const char* name;
    const char* keys; ///< Allowed keys of the view
};

constexpr std::array<ViewType, 8> VIEW_TYPES = { {
    { pdf::DestinationType::XYZ, "XYZ", "type,left,top,zoom" },
    { pdf::DestinationType::Fit, "Fit", "type" },
    { pdf::DestinationType::FitH, "FitH", "type,top" },
    { pdf::DestinationType::FitV, "FitV", "type,left" },
    { pdf::DestinationType::FitR, "FitR", "type,left,top,right,bottom" },
    { pdf::DestinationType::FitB, "FitB", "type" },
    { pdf::DestinationType::FitBH, "FitBH", "type,top" },
    { pdf::DestinationType::FitBV, "FitBV", "type,left" }
} };

/// Finds page destination of the item. Returns false, if item has some target,
/// which is not a page of this document.
bool findDestination(const pdf::PDFOutlineItem* item,
                     const pdf::PDFCatalog* catalog,
                     pdf::PDFDestination& destination,
                     size_t& pageIndex)
{
    destination = pdf::PDFDestination();

    const pdf::PDFAction* action = item->getAction();
    if (!action)
    {
        return true;
    }

    const pdf::PDFActionGoTo* actionGoTo = dynamic_cast<const pdf::PDFActionGoTo*>(action);
    if (!actionGoTo)
    {
        return false;
    }

    pdf::PDFDestination result = actionGoTo->getDestination();
    if (result.isNamedDestination())
    {
        const pdf::PDFDestination* namedDestination = catalog->getNamedDestination(result.getName());
        if (!namedDestination)
        {
            return false;
        }
        result = *namedDestination;
    }

    if (!result.isValid() || result.isNamedDestination())
    {
        return false;
    }

    if (result.getPageReference().isValid())
    {
        pageIndex = catalog->getPageIndexFromPageReference(result.getPageReference());
    }
    else
    {
        pageIndex = result.getPageIndex() >= 0 ? static_cast<size_t>(result.getPageIndex()) : pdf::PDFCatalog::INVALID_PAGE_INDEX;
    }

    if (pageIndex >= catalog->getPageCount())
    {
        return false;
    }

    destination = result;
    return true;
}

QJsonObject convertViewToJson(const pdf::PDFDestination& destination)
{
    QJsonObject view;

    for (const auto& [type, name, keys] : VIEW_TYPES)
    {
        if (type == destination.getDestinationType())
        {
            view["type"] = QString::fromLatin1(name);
        }
    }

    auto addNumber = [&view](const char* key, pdf::PDFReal value)
    {
        if (std::isfinite(value))
        {
            view[QLatin1String(key)] = value;
        }
    };
    addNumber("left", destination.getLeft());
    addNumber("top", destination.getTop());
    addNumber("right", destination.getRight());
    addNumber("bottom", destination.getBottom());
    addNumber("zoom", destination.getZoom());

    return view;
}

QJsonArray convertChildrenToJson(const pdf::PDFOutlineItem* parent, const pdf::PDFCatalog* catalog, int& lostTargetCount)
{
    QJsonArray result;

    for (size_t i = 0; i < parent->getChildCount(); ++i)
    {
        const pdf::PDFOutlineItem* item = parent->getChild(i);

        QJsonObject json;
        json["title"] = item->getTitle();

        pdf::PDFDestination destination;
        size_t pageIndex = 0;
        if (!findDestination(item, catalog, destination, pageIndex))
        {
            ++lostTargetCount;
        }
        else if (destination.isValid())
        {
            json["page"] = static_cast<qint64>(pageIndex) + 1;
            if (destination.getDestinationType() != pdf::DestinationType::Fit)
            {
                json["view"] = convertViewToJson(destination);
            }
        }

        const QColor color = item->getTextColor();
        if (color.isValid() && color.rgb() != QColor(Qt::black).rgb())
        {
            json["color"] = color.name(QColor::HexRgb);
        }
        if (item->isFontBold())
        {
            json["bold"] = true;
        }
        if (item->isFontItalics())
        {
            json["italic"] = true;
        }
        if (item->getChildCount() > 0)
        {
            json["children"] = convertChildrenToJson(item, catalog, lostTargetCount);
        }

        result.append(json);
    }

    return result;
}

}   // namespace

QByteArray PDFOutlineJson::toJson(const pdf::PDFDocument& document, int& lostTargetCount)
{
    lostTargetCount = 0;

    QJsonObject root;
    root["version"] = OUTLINE_JSON_VERSION;

    const pdf::PDFCatalog* catalog = document.getCatalog();
    QSharedPointer<pdf::PDFOutlineItem> outline = catalog->getOutlineRootPtr();
    root["bookmarks"] = outline ? convertChildrenToJson(outline.data(), catalog, lostTargetCount) : QJsonArray();

    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QSharedPointer<pdf::PDFOutlineItem> PDFOutlineJson::fromJson(const QByteArray& data,
                                                             const pdf::PDFDocument& document,
                                                             QString& errorMessage)
{
    errorMessage.clear();
    const pdf::PDFCatalog* catalog = document.getCatalog();

    // Only the first error is reported
    auto fail = [&errorMessage](const QString& path, const QString& message)
    {
        if (errorMessage.isEmpty())
        {
            errorMessage = QString("%1: %2").arg(path, message);
        }
        return false;
    };

    auto checkKeys = [&fail](const QJsonObject& object, const QStringList& allowedKeys, const QString& path)
    {
        for (const QString& key : object.keys())
        {
            if (!allowedKeys.contains(key))
            {
                return fail(path, tr("Unknown key '%1'.").arg(key));
            }
        }
        return true;
    };

    auto readFlag = [&fail](const QJsonObject& object, const QString& key, const QString& path, bool& value)
    {
        const QJsonValue jsonValue = object[key];
        if (!jsonValue.isUndefined() && !jsonValue.isBool())
        {
            return fail(path, tr("'%1' must be true or false.").arg(key));
        }
        value = jsonValue.toBool(false);
        return true;
    };

    auto readView = [&fail, &checkKeys](const QJsonValue& jsonValue, const QString& path, pdf::PDFDestination& destination)
    {
        destination.setDestinationType(pdf::DestinationType::Fit);
        if (jsonValue.isUndefined())
        {
            return true;
        }

        if (!jsonValue.isObject())
        {
            return fail(path, tr("'view' must be an object."));
        }

        const QJsonObject view = jsonValue.toObject();
        const char* allowedKeys = nullptr;
        const QString typeName = view["type"].toString();
        for (const auto& [type, name, keys] : VIEW_TYPES)
        {
            if (typeName == QLatin1String(name))
            {
                destination.setDestinationType(type);
                allowedKeys = keys;
            }
        }
        if (!allowedKeys)
        {
            return fail(path, tr("Unknown view type '%1'.").arg(typeName));
        }
        if (!checkKeys(view, QString::fromLatin1(allowedKeys).split(','), path + ".view"))
        {
            return false;
        }

        auto readNumber = [&](const char* key, void (pdf::PDFDestination::*setter)(pdf::PDFReal))
        {
            const QJsonValue number = view[QLatin1String(key)];
            if (number.isUndefined())
            {
                return true;
            }
            if (!number.isDouble())
            {
                return fail(path, tr("'%1' must be a number.").arg(QLatin1String(key)));
            }
            (destination.*setter)(number.toDouble());
            return true;
        };

        return readNumber("left", &pdf::PDFDestination::setLeft) &&
               readNumber("top", &pdf::PDFDestination::setTop) &&
               readNumber("right", &pdf::PDFDestination::setRight) &&
               readNumber("bottom", &pdf::PDFDestination::setBottom) &&
               readNumber("zoom", &pdf::PDFDestination::setZoom);
    };

    std::function<bool(const QJsonValue&, const QString&, pdf::PDFOutlineItem*)> readItems;
    readItems = [&](const QJsonValue& jsonValue, const QString& arrayPath, pdf::PDFOutlineItem* parent)
    {
        if (!jsonValue.isArray())
        {
            return fail(arrayPath, tr("List of bookmarks is expected."));
        }

        const QJsonArray array = jsonValue.toArray();
        for (qsizetype i = 0; i < array.size(); ++i)
        {
            const QString path = QString("%1[%2]").arg(arrayPath).arg(i);
            const QJsonValue itemValue = array[i];
            if (!itemValue.isObject())
            {
                return fail(path, tr("Bookmark must be an object."));
            }

            const QJsonObject object = itemValue.toObject();
            if (!checkKeys(object, { "title", "page", "view", "color", "bold", "italic", "children" }, path))
            {
                return false;
            }

            QSharedPointer<pdf::PDFOutlineItem> item(new pdf::PDFOutlineItem());

            const QJsonValue title = object["title"];
            if (!title.isString())
            {
                return fail(path, tr("'title' must be a text."));
            }
            item->setTitle(title.toString());

            const QJsonValue page = object["page"];
            if (!page.isUndefined())
            {
                // Zero is returned also for texts and for numbers, which are not integers
                const qint64 pageNumber = page.toInteger(0);
                const qint64 pageCount = static_cast<qint64>(catalog->getPageCount());
                if (pageNumber < 1 || pageNumber > pageCount)
                {
                    return fail(path, tr("'page' must be an integer from 1 to %1.").arg(pageCount));
                }

                pdf::PDFDestination destination;
                if (!readView(object["view"], path, destination))
                {
                    return false;
                }
                destination.setPageReference(catalog->getPage(static_cast<size_t>(pageNumber - 1))->getPageReference());
                item->setAction(pdf::PDFActionPtr(new pdf::PDFActionGoTo(destination, pdf::PDFDestination())));
            }
            else if (!object["view"].isUndefined())
            {
                return fail(path, tr("'view' can be used only together with 'page'."));
            }

            const QJsonValue color = object["color"];
            if (!color.isUndefined())
            {
                static const QRegularExpression colorExpression("\\A#[0-9a-fA-F]{6}\\z");
                if (!colorExpression.match(color.toString()).hasMatch())
                {
                    return fail(path, tr("'color' must have format #RRGGBB."));
                }
                item->setTextColor(QColor(color.toString()));
            }

            bool isBold = false;
            bool isItalic = false;
            if (!readFlag(object, "bold", path, isBold) || !readFlag(object, "italic", path, isItalic))
            {
                return false;
            }
            item->setFontBold(isBold);
            item->setFontItalics(isItalic);

            const QJsonValue children = object["children"];
            if (!children.isUndefined() && !readItems(children, path + ".children", item.data()))
            {
                return false;
            }

            parent->addChild(item);
        }

        return true;
    };

    QJsonParseError parseError;
    const QJsonDocument jsonDocument = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        errorMessage = tr("Invalid json at position %1. %2").arg(parseError.offset).arg(parseError.errorString());
        return nullptr;
    }

    const QJsonObject rootObject = jsonDocument.object();
    const QString rootPath("root");
    if (!checkKeys(rootObject, { "version", "bookmarks" }, rootPath))
    {
        return nullptr;
    }

    if (rootObject["version"].toInteger(0) != OUTLINE_JSON_VERSION)
    {
        fail(rootPath, tr("'version' must be %1.").arg(OUTLINE_JSON_VERSION));
        return nullptr;
    }

    QSharedPointer<pdf::PDFOutlineItem> root(new pdf::PDFOutlineItem());
    if (!readItems(rootObject["bookmarks"], "bookmarks", root.data()))
    {
        return nullptr;
    }

    return root;
}

}   // namespace pdftool
