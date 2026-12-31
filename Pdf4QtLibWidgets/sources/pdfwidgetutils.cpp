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

#include "pdfwidgetutils.h"
#include "pdfcolorconvertor.h"

#include <map>
#include <set>
#include <optional>

#include <QMenu>
#include <QAction>
#include <QDialog>
#include <QLayout>
#include <QPainter>
#include <QPixmap>
#include <QGroupBox>
#include <QMessageBox>
#include <QApplication>
#include <QStyleHints>
#include <QStyleFactory>
#include <QOperatingSystemVersion>

#include "pdfdbgheap.h"

#ifdef Q_OS_MAC
int qt_default_dpi_x() { return 72; }
int qt_default_dpi_y() { return 72; }
#else
int qt_default_dpi_x() { return 96; }
int qt_default_dpi_y() { return 96; }
#endif

namespace pdf
{

static constexpr bool isScalingNeeded()
{
    return QT_VERSION_MAJOR < 6;
}

int PDFWidgetUtils::getPixelSize(const QPaintDevice* device, pdf::PDFReal sizeMM)
{
    const int width = device->width();
    const int height = device->height();

    if (width > height)
    {
        return PDFReal(width) * sizeMM / PDFReal(device->widthMM());
    }
    else
    {
        return PDFReal(height) * sizeMM / PDFReal(device->heightMM());
    }
}

int PDFWidgetUtils::scaleDPI_x(const QPaintDevice* device, int unscaledSize)
{
    if constexpr (isScalingNeeded())
    {
        const double logicalDPI_x = device->logicalDpiX();
        const double defaultDPI_x = qt_default_dpi_x();
        return (logicalDPI_x / defaultDPI_x) * unscaledSize;
    }
    else
    {
        return unscaledSize;
    }
}

int PDFWidgetUtils::scaleDPI_y(const QPaintDevice* device, int unscaledSize)
{
    if constexpr (isScalingNeeded())
    {
        const double logicalDPI_y = device->logicalDpiY();
        const double defaultDPI_y = qt_default_dpi_y();
        return (logicalDPI_y / defaultDPI_y) * unscaledSize;
    }
    else
    {
        return unscaledSize;
    }
}

PDFReal PDFWidgetUtils::scaleDPI_x(const QPaintDevice* device, PDFReal unscaledSize)
{
    if constexpr (isScalingNeeded())
    {
        const double logicalDPI_x = device->logicalDpiX();
        const double defaultDPI_x = qt_default_dpi_x();
        return (logicalDPI_x / defaultDPI_x) * unscaledSize;
    }
    else
    {
        return unscaledSize;
    }
}

void PDFWidgetUtils::scaleWidget(QWidget* widget, QSize unscaledSize)
{
    if constexpr (!isScalingNeeded())
    {
        return;
    }

    const double logicalDPI_x = widget->logicalDpiX();
    const double logicalDPI_y = widget->logicalDpiY();
    const double defaultDPI_x = qt_default_dpi_x();
    const double defaultDPI_y = qt_default_dpi_y();

    const int width = (logicalDPI_x / defaultDPI_x) * unscaledSize.width();
    const int height = (logicalDPI_y / defaultDPI_y) * unscaledSize.height();

    widget->resize(width, height);
}

QSize PDFWidgetUtils::scaleDPI(const QPaintDevice* widget, QSize unscaledSize)
{
    if constexpr (isScalingNeeded())
    {
        const double logicalDPI_x = widget->logicalDpiX();
        const double logicalDPI_y = widget->logicalDpiY();
        const double defaultDPI_x = qt_default_dpi_x();
        const double defaultDPI_y = qt_default_dpi_y();

        const int width = (logicalDPI_x / defaultDPI_x) * unscaledSize.width();
        const int height = (logicalDPI_y / defaultDPI_y) * unscaledSize.height();

        return QSize(width, height);
    }
    else
    {
        return unscaledSize;
    }
}

void PDFWidgetUtils::style(QWidget* widget)
{
    const int dialogMarginX = scaleDPI_x(widget, 12);
    const int dialogMarginY = scaleDPI_y(widget, 12);
    const int dialogSpacing = scaleDPI_y(widget, 12);

    const int groupBoxMarginX = scaleDPI_x(widget, 20);
    const int groupBoxMarginY = scaleDPI_y(widget, 20);
    const int groupBoxSpacing = scaleDPI_y(widget, 12);

    QList<QWidget*> childWidgets = widget->findChildren<QWidget*>();
    childWidgets.append(widget);

    for (QWidget* childWidget : childWidgets)
    {
        if (qobject_cast<QGroupBox*>(childWidget))
        {
            childWidget->layout()->setContentsMargins(groupBoxMarginX, groupBoxMarginY, groupBoxMarginX, groupBoxMarginY);
            childWidget->layout()->setSpacing(groupBoxSpacing);
        }
        else if (qobject_cast<QDialog*>(childWidget))
        {
            childWidget->layout()->setContentsMargins(dialogMarginX, dialogMarginY, dialogMarginX, dialogMarginY);
            childWidget->layout()->setSpacing(dialogSpacing);
        }
    }
}

void PDFWidgetUtils::setDarkTheme(bool isLightTheme, bool isDarkTheme)
{
    if (isLightTheme)
    {
        QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    }

    if (isDarkTheme)
    {
        QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    }

    if (PDFWidgetUtils::isDarkTheme())
    {
#ifdef Q_OS_WIN
        const QOperatingSystemVersion currentOS = QOperatingSystemVersion::current();

        if (currentOS.type() == QOperatingSystemVersion::Windows &&
            currentOS < QOperatingSystemVersion::Windows11)
        {
            if (QStyle* fusionStyle = QStyleFactory::create("Fusion"))
            {
                QApplication::setStyle(fusionStyle);
            }
        }
#endif

        QPalette darkPalette = QApplication::palette();

        // Basic colors
        darkPalette.setColor(QPalette::WindowText, QColor(240, 246, 252));
        darkPalette.setColor(QPalette::Button, QColor(53, 53, 53));
        darkPalette.setColor(QPalette::Light, QColor(70, 70, 70));
        darkPalette.setColor(QPalette::Midlight, QColor(60, 60, 60));
        darkPalette.setColor(QPalette::Dark, QColor(35, 35, 35));
        darkPalette.setColor(QPalette::Mid, QColor(40, 40, 40));

        // Texts
        darkPalette.setColor(QPalette::Text, QColor(220, 220, 220));
        darkPalette.setColor(QPalette::BrightText, Qt::red);
        darkPalette.setColor(QPalette::ButtonText, QColor(220, 220, 220));

        // Background
        darkPalette.setColor(QPalette::Base, QColor(13, 17, 23));
        darkPalette.setColor(QPalette::Window, QColor(1, 4, 9));
        darkPalette.setColor(QPalette::Shadow, QColor(20, 20, 20));

        // Highlight
        darkPalette.setColor(QPalette::Highlight, QColor(42, 130, 218));    // Barva výběru
        darkPalette.setColor(QPalette::HighlightedText, Qt::black);         // Text ve výběru

        // Links
        darkPalette.setColor(QPalette::Link, QColor(42, 130, 218));         // Odkazy
        darkPalette.setColor(QPalette::LinkVisited, QColor(100, 100, 150)); // Navštívené odkazy

        // Alternative background
        darkPalette.setColor(QPalette::AlternateBase, QColor(66, 66, 66));  // Např. střídavé řádky v tabulce

        // Special roles
        darkPalette.setColor(QPalette::NoRole, QColor(0, 0, 0, 0));

        // Help
        darkPalette.setColor(QPalette::ToolTipBase, QColor(53, 53, 53));
        darkPalette.setColor(QPalette::ToolTipText, QColor(220, 220, 220));

        for (int i = 0; i < QPalette::NColorRoles; ++i)
        {
            QColor disabledColor = darkPalette.color(QPalette::Disabled, static_cast<QPalette::ColorRole>(i));
            disabledColor = disabledColor.darker(200);
            darkPalette.setColor(QPalette::Disabled, static_cast<QPalette::ColorRole>(i), disabledColor);

            QColor currentColor = darkPalette.color(QPalette::Current, static_cast<QPalette::ColorRole>(i));
            currentColor = currentColor.lighter(150);
            darkPalette.setColor(QPalette::Current, static_cast<QPalette::ColorRole>(i), currentColor);
        }

        // Placeholder text (Qt 5.12+)
        darkPalette.setColor(QPalette::PlaceholderText, QColor(150, 150, 150));

        // Accents (Qt 6.5+)
        darkPalette.setColor(QPalette::Accent, QColor(42, 130, 218));

        QApplication::setPalette(darkPalette);
    }

    const bool dark = PDFWidgetUtils::isDarkTheme();
    const QString surface = dark ? QStringLiteral("#111827") : QStringLiteral("#F8FAFC");
    const QString elevated = dark ? QStringLiteral("#1F2937") : QStringLiteral("#FFFFFF");
    const QString border = dark ? QStringLiteral("#374151") : QStringLiteral("#D7DEE8");
    const QString text = dark ? QStringLiteral("#F3F4F6") : QStringLiteral("#172033");
    const QString muted = dark ? QStringLiteral("#9CA3AF") : QStringLiteral("#5B667A");
    const QString accent = dark ? QStringLiteral("#60A5FA") : QStringLiteral("#2563EB");
    const QString accentSurface = dark ? QStringLiteral("#1E3A5F") : QStringLiteral("#E8F0FF");

    qApp->setStyleSheet(QStringLiteral(R"(
        QMainWindow, QDialog { background: %1; color: %4; }
        QToolBar {
            background: %1;
            border: 0;
            border-bottom: 1px solid %3;
            spacing: 4px;
            padding: 6px 8px;
        }
        QToolButton {
            background: transparent;
            border: 1px solid transparent;
            border-radius: 6px;
            padding: 6px;
            margin: 0;
        }
        QToolButton:hover, QToolButton:checked {
            background: %7;
            border-color: %3;
        }
        QToolButton:pressed { background: %6; }
        QDockWidget { titlebar-close-icon: none; titlebar-normal-icon: none; }
        QDockWidget::title {
            background: %1;
            color: %4;
            border-bottom: 1px solid %3;
            padding: 8px 10px;
            font-weight: 600;
        }
        QTabBar::tab {
            background: %1;
            color: %5;
            border: 1px solid transparent;
            border-bottom: 2px solid transparent;
            padding: 8px 14px;
            margin-right: 2px;
        }
        QTabBar::tab:hover { color: %4; background: %7; }
        QTabBar::tab:selected { color: %4; border-bottom-color: %6; background: %2; }
        QLineEdit, QPlainTextEdit, QTextEdit, QSpinBox, QDoubleSpinBox, QComboBox {
            background: %2;
            color: %4;
            border: 1px solid %3;
            border-radius: 5px;
            padding: 5px 7px;
            selection-background-color: %6;
        }
        QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus,
        QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
            border: 2px solid %6;
            padding: 4px 6px;
        }
        QPushButton {
            background: %2;
            color: %4;
            border: 1px solid %3;
            border-radius: 5px;
            padding: 7px 14px;
            min-height: 18px;
        }
        QPushButton:hover { background: %7; border-color: %6; }
        QPushButton:pressed { background: %6; color: white; }
        QPushButton:default { background: %6; color: white; border-color: %6; }
        QMenu { background: %2; color: %4; border: 1px solid %3; padding: 5px; }
        QMenu::item { padding: 7px 28px 7px 10px; border-radius: 4px; }
        QMenu::item:selected { background: %7; color: %4; }
        QStatusBar { background: %1; color: %5; border-top: 1px solid %3; }
        QGroupBox { border: 1px solid %3; border-radius: 6px; margin-top: 12px; padding-top: 12px; }
        QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; color: %5; }
        QScrollBar:vertical { background: %1; width: 12px; margin: 2px; }
        QScrollBar::handle:vertical { background: %3; min-height: 30px; border-radius: 5px; }
        QScrollBar::handle:vertical:hover { background: %5; }
        QScrollBar:horizontal { background: %1; height: 12px; margin: 2px; }
        QScrollBar::handle:horizontal { background: %3; min-width: 30px; border-radius: 5px; }
        QToolTip { background: %2; color: %4; border: 1px solid %3; padding: 5px; }
    )").arg(surface, elevated, border, text, muted, accent, accentSurface));
}

QColor PDFWidgetUtils::convertTextColorForDarkTheme(const QColor& color)
{
    constexpr float MINIMAL_LIGHTNESS = 0.6f;

    const QColor hslColor = color.toHsl();
    if (!color.isValid() || hslColor.lightnessF() <= 0.0f)
    {
        return QColor();
    }

    if (hslColor.lightnessF() < MINIMAL_LIGHTNESS)
    {
        return QColor::fromHslF(hslColor.hslHueF(), hslColor.hslSaturationF(), MINIMAL_LIGHTNESS).toRgb();
    }

    return color;
}

bool PDFWidgetUtils::isDarkTheme()
{
    Qt::ColorScheme colorScheme = QApplication::styleHints()->colorScheme();
    return colorScheme == Qt::ColorScheme::Dark;
}

void PDFWidgetUtils::convertActionForDarkTheme(QAction* action, QSize iconSize, qreal devicePixelRatioF)
{
    if (!action)
    {
        return;
    }

    QIcon icon = action->icon();
    if (!icon.isNull())
    {
        icon = pdf::PDFWidgetUtils::convertIconForDarkTheme(icon, iconSize, devicePixelRatioF);
        action->setIcon(icon);
    }
}

QIcon PDFWidgetUtils::convertIconForDarkTheme(QIcon icon, QSize iconSize, qreal devicePixelRatioF)
{
    QPixmap pixmap(iconSize * devicePixelRatioF);
    pixmap.setDevicePixelRatio(devicePixelRatioF);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    icon.paint(&painter, QRect(0, 0, iconSize.width(), iconSize.height()));
    painter.end();

    PDFColorConvertor convertor;
    convertor.setMode(PDFColorConvertor::Mode::InvertedColors);

    QImage image = pixmap.toImage();
    image = convertor.convert(image);
    pixmap = QPixmap::fromImage(image);

    return QIcon(pixmap);
}

void PDFWidgetUtils::checkMenuAccessibility(QWidget* widget)
{
    return;

    QList<QMenu*> menus = widget->findChildren<QMenu*>();

    for (QMenu* menu : menus)
    {
        checkMenuAccessibility(menu);
    }
}

void PDFWidgetUtils::checkMenuAccessibility(QMenu* menu)
{
    QStringList actionsDuplicities;
    QStringList actionsWithNoAmpersands;
    std::map<QChar, std::set<QAction*>> actions;

    for (QAction* action : menu->actions())
    {
        if (action->isSeparator())
        {
            continue;
        }

        if (QMenu* submenu = action->menu())
        {
            checkMenuAccessibility(submenu);
        }

        QString text = action->text();
        int i = text.indexOf(QChar('&'));

        if (text.isEmpty())
        {
            continue;
        }

        if (i == -1)
        {
            actionsWithNoAmpersands << text;
        }
        else
        {
            QString accesibilityChar = text.mid(i + 1, 1);
            if (accesibilityChar.size() == 1)
            {
                actions[accesibilityChar.front().toUpper()].insert(action);
            }
        }
    }

    for (const auto& actionItem : actions)
    {
        if (actionItem.second.size() > 1)
        {
            QStringList actionTexts;
            for (QAction* action : actionItem.second)
            {
                actionTexts << action->text();
            }

            actionsDuplicities << QString("'%1': Duplicities = '%2'").arg(QString(actionItem.first), actionTexts.join("', '"));
        }
    }

    QStringList errors;
    errors.append(std::move(actionsDuplicities));
    errors.append(std::move(actionsWithNoAmpersands));

    if (!errors.isEmpty())
    {
        QMessageBox::warning(nullptr, "Accesibility Check", errors.join("<br>"));
    }
}

} // namespace pdf
